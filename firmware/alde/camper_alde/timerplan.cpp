// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "timerplan.h"
#include "config.h"
#include "sensor.h"
#include "evlog.h"
#include "clockset.h"
#include "wifi_manager.h"
#include <WiFi.h>
#include <LittleFS.h>
#include <time.h>
#include <math.h>

namespace {

const char* const FILE_PATH = "/timer.json";
const char* const DAYS[7] = {"Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"};

struct Slot {
    int16_t m = -1;      // minutes after midnight, -1 = unused
    int8_t  p = -1;      // heating 0/1, -1 = keep
    float   t = NAN;     // setpoint, NAN = keep
    int8_t  w = -1;      // hot water 0/1/2, -1 = keep
};
struct Plan {
    bool on = false;
    Slot d[7][timerplan::SLOTS];
};

Plan plan;
Plan incoming;                   // from the web task / MQTT, taken over in loop()
volatile bool hasIncoming = false;
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
bool dirty = true;
bool ntpStarted = false;
int lastMinute = -1;             // day*1440 + minute of the last check
String lastRun;                  // "Mo 06:30: ok" / reason

bool slotUsed(const Slot& s) { return s.m >= 0 && (s.p >= 0 || !isnan(s.t) || s.w >= 0); }

// parse + validate; "" = ok
String parse(JsonVariantConst v, Plan& out, bool& hasOn) {
    out = plan;   // keep "on" when the JSON has none
    hasOn = v["on"].is<bool>();
    if (hasOn) out.on = v["on"];
    JsonArrayConst days = v["d"];
    if (days.isNull()) return hasOn ? "" : "Kein Zeitplan";
    if (days.size() != 7) return "Zeitplan braucht 7 Tage";
    for (uint8_t i = 0; i < 7; i++) {
        JsonArrayConst sl = days[i];
        if (sl.size() > timerplan::SLOTS) return "Höchstens 3 Schaltzeiten pro Tag";
        for (uint8_t k = 0; k < timerplan::SLOTS; k++) {
            Slot s;
            if (k < sl.size()) {
                JsonObjectConst o = sl[k];
                s.m = o["m"] | -1;
                if (s.m < 0 || s.m >= 1440) s.m = -1;
                if (o["p"].is<int>()) { s.p = o["p"]; if (s.p > 1 || s.p < 0) return "Heizung: 0 oder 1"; }
                if (o["w"].is<int>()) { s.w = o["w"]; if (s.w > 2 || s.w < 0) return "Warmwasser: 0, 1 oder 2"; }
                if (o["t"].is<float>()) {
                    s.t = o["t"];
                    if (!(s.t >= 5.0f && s.t <= 30.0f)) return "Sollwert 5-30 °C";
                    s.t = roundf(s.t * 2.0f) / 2.0f;
                }
            }
            out.d[i][k] = s;
        }
    }
    return "";
}

void toJson(const Plan& p, JsonObject o) {
    o["on"] = p.on;
    JsonArray days = o["d"].to<JsonArray>();
    for (uint8_t i = 0; i < 7; i++) {
        JsonArray sl = days.add<JsonArray>();
        for (uint8_t k = 0; k < timerplan::SLOTS; k++) {
            const Slot& s = p.d[i][k];
            if (s.m < 0) continue;
            JsonObject x = sl.add<JsonObject>();
            x["m"] = s.m;
            if (s.p >= 0) x["p"] = s.p;
            if (!isnan(s.t)) x["t"] = s.t;
            if (s.w >= 0) x["w"] = s.w;
        }
    }
}

void save() {
    JsonDocument d;
    toJson(plan, d.to<JsonObject>());
    File f = LittleFS.open("/timer.tmp", "w");
    if (!f) return;
    serializeJson(d, f);
    f.close();
    LittleFS.remove(FILE_PATH);
    LittleFS.rename("/timer.tmp", FILE_PATH);
}

bool localNow(struct tm& t) {
    if (!clockset::valid()) return false;
    time_t now = time(nullptr);
    localtime_r(&now, &t);
    return true;
}

String hhmm(int m) {
    char b[8];
    snprintf(b, sizeof(b), "%02d:%02d", m / 60, m % 60);
    return b;
}

// next used slot from now on (within a week)
String nextText() {
    if (!plan.on) return "";
    struct tm t;
    if (!localNow(t)) return "";
    int day = (t.tm_wday + 6) % 7, cur = t.tm_hour * 60 + t.tm_min;
    for (int add = 0; add <= 7; add++) {
        int d = (day + add) % 7, best = -1;
        for (uint8_t k = 0; k < timerplan::SLOTS; k++) {
            const Slot& s = plan.d[d][k];
            if (!slotUsed(s) || (add == 0 && s.m <= cur) || (add == 7 && s.m > cur)) continue;
            if (best < 0 || s.m < best) best = s.m;
        }
        if (best >= 0) return String(DAYS[d]) + " " + hhmm(best);
    }
    return "";
}

void fire(uint8_t day, const Slot& s) {
    AldeCiCommand c;
    aldeCiCommandClear(c);
    if (s.p >= 0) c.power = s.p;
    if (!isnan(s.t)) { c.hasTarget = true; c.target = s.t; }
    if (s.w >= 0) c.water = s.w;
    const char* err = sensorControl(c);
    String when = String(DAYS[day]) + " " + hhmm(s.m);
    lastRun = when + (err ? String(": ") + err : String(": gesendet"));
    if (err) evlog::add("Zeitplan %s abgelehnt: %s", when.c_str(), err);
    else evlog::add("Zeitplan %s ausgeführt", when.c_str());
    dirty = true;
}

}  // namespace

namespace timerplan {

void begin() {
    File f = LittleFS.open(FILE_PATH, "r");
    if (!f) return;
    JsonDocument d;
    DeserializationError e = deserializeJson(d, f);
    f.close();
    bool hasOn;
    Plan p;
    if (!e && parse(d.as<JsonVariantConst>(), p, hasOn).isEmpty()) plan = p;
    else evlog::add("Zeitplan: Datei ungültig, leer gestartet");
}

void loop() {
    if (!ntpStarted && WiFi.status() == WL_CONNECTED) {
        // NTP from the configured server, the router (gateway) as second source; clockset notices it
        static String gw;   // configTzTime keeps the pointer
        gw = WiFi.gatewayIP().toString();
        configTzTime(TIME_ZONE, NTP_SERVER, gw == "0.0.0.0" ? nullptr : gw.c_str());
        clockset::begin();
        ntpStarted = true;
    }
    if (hasIncoming) {
        portENTER_CRITICAL(&mux);
        Plan p = incoming;
        hasIncoming = false;
        portEXIT_CRITICAL(&mux);
        bool was = plan.on;
        plan = p;
        save();
        if (was != plan.on) evlog::add(plan.on ? "Zeitplan eingeschaltet" : "Zeitplan ausgeschaltet");
        lastMinute = -1;
        dirty = true;
    }
    static uint32_t lastCheck = 0;
    if (millis() - lastCheck < 1000) return;
    lastCheck = millis();
    struct tm t;
    if (!localNow(t)) return;
    int day = (t.tm_wday + 6) % 7, m = t.tm_hour * 60 + t.tm_min, key = day * 1440 + m;
    if (key == lastMinute) return;
    bool first = lastMinute < 0;
    lastMinute = key;
    if (m == 0) dirty = true;    // "next" moves on at midnight
    if (first || !plan.on) return;   // after a start or a plan change: no catch-up of the current minute
    for (uint8_t k = 0; k < SLOTS; k++) {
        const Slot& s = plan.d[day][k];
        if (slotUsed(s) && s.m == m) fire(day, s);
    }
    dirty = true;
}

String set(const char* json, size_t len) {
    JsonDocument d;
    if (deserializeJson(d, json, len)) return "Kein gültiges JSON";
    Plan p;
    bool hasOn;
    String err = parse(d.as<JsonVariantConst>(), p, hasOn);
    if (err.length()) return err;
    portENTER_CRITICAL(&mux);
    incoming = p;
    hasIncoming = true;
    portEXIT_CRITICAL(&mux);
    return "";
}

String setOn(bool on) {
    portENTER_CRITICAL(&mux);
    incoming = hasIncoming ? incoming : plan;
    incoming.on = on;
    hasIncoming = true;
    portEXIT_CRITICAL(&mux);
    return "";
}

void planJson(JsonObject o) { toJson(plan, o); }

void stateJson(JsonObject o) {
    o["on"] = plan.on;
    o["clock"] = clockset::valid();
    String n = nextText();
    if (n.length()) o["next"] = n;
    if (lastRun.length()) o["last"] = lastRun;
}

bool changed() {
    bool c = dirty;
    dirty = false;
    return c;
}

}  // namespace timerplan
