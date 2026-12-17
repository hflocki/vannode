// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Plugin "fridge": WCS compressor fridge via BLE connection.
//
// Protocol (devices named "WCS..." / "75L..."), plain ASCII, every command ends with "\n":
//   GATT:   service E530, write E531, notify E532 (no Bluetooth pairing)
//   Login:  "/SC0/U"            -> fridge answers with a 32-character id (no "/S" prefix)
//           "/SC0/P<password>"  -> "/SC0/P/001" = ok, "/SC0/P/000" = wrong password
//           The password is the app password (factory default 1234), not a Bluetooth PIN.
//           Without a successful login the fridge sends nothing.
//   Status: "/SC0/1/-01" (poll every 5 s) -> "/SC0/.../f0,f1,...,f18"
//           f0 zones (1/2), f1 power (1/0), f2 unit (1 = C, 2 = F), f3/f4 temperature
//           zone 1/2, f5/f6 set point zone 1/2, f7 battery protection level (1-3),
//           f8 voltage x10, f9 mode ("11" = sleep, 2 digits: "3" first / last = zone 1 / 2
//           in cool mode), f10 battery %, f11 zones running (bit mask: 1 = zone 1,
//           2 = zone 2, 3 = both, 0 = none), f12 fan (circulation, off in sleep mode),
//           f13 door heating, f15..f18 max / min set point zone 1, max / min zone 2
//   Error:  "/SCE/<zone>/<code>" or "/SEE/<zone>/<code>", code 1-7 (see errorText())
//   Commands: "/SC1/1/001|000" power on / off, "/SC3/<u>/+NN" set point zone 1,
//           "/SC5/<u>/+NN" set point zone 2. The value is always Fahrenheit with u = 1
//           (tested: "/SC5/1/+46" sets 8 C, "/SC5/2/..." is ignored); the fridge converts
//           and rounds to its display unit. "/SC4/1/00<1-3>" battery protection,
//           "/SCA/1/00<0-3>" zones on / off (same bit mask as f11, always both zones),
//           "/SC2/2/001|000" fan on / off, "/SC6/1/011|022" sleep mode on / off,
//           "/SC2/3/001|000" door frame heating on / off (f13),
//           "/SC8/1/0<z1><z2>" quick cooling per zone (1 = on; shown as "3" in f9).
// Frames may be split over several notifications: collected from "/S" to "\n".

#include "../core/plugin.h"

#if PLUGIN_WCS_FRIDGE

#include "../core/ble_link.h"
#include "../core/devlog.h"
#include "../core/util.h"
#include "../core/wifi_manager.h"
#include <time.h>

#define WCS_LINE_MAX      200
#define WCS_IDLE_FLUSH    300    // ms without new data: drop / evaluate an unfinished frame
#define WCS_MIN_FIELDS    10     // Minimum number of status fields
#define WCS_ID_LEN        32     // Length of the id answer to "/SC0/U"
#define WCS_STEP_MS       1000   // Login step interval
#define WCS_ID_TRIES      3      // "/SC0/U" attempts before the password is sent anyway
#define WCS_LOGIN_TRIES   3      // Password attempts without answer before polling anyway
#define WCS_LOGIN_WAIT_MS 4000   // Wait for the password answer
#define WCS_DEFAULT_PWD   "1234" // Factory default of the app password (printed in the manual)
#define WCS_SET_MIN       -22    // Allowed set point range (°C). The limits the fridge reports
#define WCS_SET_MAX       10     // (f15..f18) are only shown and logged, not used to clamp

// GATT layout of the fridge, used when the web UI fields are empty
#define WCS_SERVICE_UUID "0000e530-1212-efde-1523-785feabcd123"
#define WCS_NOTIFY_UUID  "0000e532-1212-efde-1523-785feabcd123"
#define WCS_WRITE_UUID   "0000e531-1212-efde-1523-785feabcd123"

// Options of the set point selects in Home Assistant (WCS_SET_MIN .. WCS_SET_MAX)
#define WCS_SET_OPTIONS "-22|-21|-20|-19|-18|-17|-16|-15|-14|-13|-12|-11|-10|-9|-8|-7|-6|-5|-4|-3|-2|-1|0|1|2|3|4|5|6|7|8|9|10"
#define WCS_BPD_OPTIONS "Stufe 1|Stufe 2|Stufe 3"
#define WCS_ERR_HIST      5             // Error history entries (RAM only, lost at restart)
#define WCS_ERR_MERGE_MS  (10 * 60000UL) // Same error again within this time: same entry
#define WCS_ERR_HOLD_MS   60000UL         // Active error ends when no error frame came for this time
                                          // while status frames still arrive (history keeps it)

struct WcsCfg {
    char mac[18];
    char pin[8];           // App password (digits), empty = factory default 1234
    bool fridge;           // Fridge has a fridge compartment
    bool freezer;          // Fridge has a freezer (JSON key "zone2": before 2.8.2 "second zone")
                           // Both = two zones (zone 1 freezer, zone 2 fridge), one = zone 1 only
    char name1[24];        // Display name of zone 1, empty = "Gefrierfach" / "Kühlfach" (see zoneName())
    char name2[24];        // Display name of zone 2, empty = "Kühlfach"
    char service[40];      // GATT service UUID, empty = E530, "*" = all services
    char notify[40];       // Notify characteristic, empty = E532, "*" = every one that can notify
    char write[40];        // Write characteristic, empty = E531
    char poll[24];         // Status command, empty = "/SC0/1/-01"
    int32_t poll_s;        // Poll interval in s
    bool night_auto;       // Night schedule: sleep mode on at night_on, off (and fan on) at night_off
    char night_on[6];      // "HH:MM", local time of the ESP (NTP, TIME_ZONE)
    char night_off[6];     // "HH:MM"
    bool bpd_ctrl;         // Expert: battery protection level can be changed (web, MQTT, HA)
};

static const Field WCS_FIELDS[] = {
    FLD_MAC(WcsCfg, mac, "mac", "Kühlschrank-MAC", "Über \"Suchen\" aus der Liste wählen"),
    FLD_TEXT(WcsCfg, pin, "pin", "App-Passwort", "Das Passwort der WCS-App (Werkseinstellung 1234). "
                                            "Leer = 1234. Keine Bluetooth-Kopplung nötig."),
    // The key of "freezer" stays "zone2": old settings (zone2 = second compartment) keep their meaning
    FLD_BOOL(WcsCfg, fridge, "fridge", "Kühlfach", "Der Kühlschrank hat ein Kühlfach."),
    FLD_BOOL(WcsCfg, freezer, "zone2", "Gefrierfach", "Der Kühlschrank hat ein Gefrierfach. "
                                       "Beide an = zwei Zonen: Zone 1 Gefrierfach, Zone 2 Kühlfach. "
                                       "Nur eins an = eine Zone (Zone 1)."),
    FLD_TEXT(WcsCfg, name1, "name1", "Name Zone 1", "Leer = Gefrierfach bzw. bei nur einem Fach dessen Name. "
                                              "Nur die Anzeige, die MQTT-Topics bleiben zone1 / temp1 …"),
    FLD_TEXT(WcsCfg, name2, "name2", "Name Zone 2", "Leer = Kühlfach. Nur mit beiden Fächern."),
    // Expert settings: only shown with "Expertenmodus" in the web UI
    fieldExpert(FLD_TEXT(WcsCfg, service, "service", "Service-UUID", "Leer = E530 (Standard), * = alle Services")),
    fieldExpert(FLD_TEXT(WcsCfg, notify, "notify", "Notify-UUID", "Leer = E532 (Standard), * = jede, die senden kann")),
    fieldExpert(FLD_TEXT(WcsCfg, write, "write", "Write-UUID", "Leer = E531 (Standard)")),
    fieldExpert(FLD_TEXT(WcsCfg, poll, "poll", "Abfragebefehl", "Leer = /SC0/1/-01 (Standard). \\r und \\n erlaubt")),
    FLD_INT(WcsCfg, poll_s, "poll_s", "Abfrage alle", "s", 2, 3600, "Standard 5 s"),
    FLD_BOOL(WcsCfg, night_auto, "night_auto", "Nachtschaltung automatisch",
             "Schaltet zur Beginn-Zeit den Nachtmodus ein (die Umluft geht dabei aus) und zur Ende-Zeit "
             "wieder aus und die Umluft ein. Nur zu diesen Zeiten, von Hand Geschaltetes bleibt bis zur nächsten Zeit."),
    FLD_TEXT(WcsCfg, night_on, "night_on", "Nachtmodus ab", "Uhrzeit HH:MM, Standard 22:00"),
    FLD_TEXT(WcsCfg, night_off, "night_off", "Nachtmodus bis", "Uhrzeit HH:MM, Standard 08:00 (Umluft startet)"),
    fieldExpert(FLD_BOOL(WcsCfg, bpd_ctrl, "bpd_ctrl", "Batterieschutz einstellbar",
                         "Zeigt die Auswahl Batterieschutz (Stufe 1-3) und nimmt den Befehl an. Aus = nur Anzeige, "
                         "schützt vor versehentlichem Umstellen. Die Stufe passend zur Bordspannung wählen.")),
};

static const Entity WCS_ENTITIES[] = {
    {E_SENSOR, "temp1",     "Ist-Temperatur {1}", "°C", "temperature",     "measurement", nullptr, 0, nullptr},
    {E_SENSOR, "temp2",     "Ist-Temperatur {2}", "°C", "temperature",     "measurement", nullptr, 0, nullptr},
    {E_SENSOR, "set1",      "Soll-Temperatur {1}", "°C", "temperature",     nullptr,       "mdi:thermometer-check", 0, nullptr},
    {E_SENSOR, "set2",      "Soll-Temperatur {2}", "°C", "temperature",     nullptr,       "mdi:thermometer-check", 0, nullptr},
    {E_SENSOR, "voltage",   "Spannung",               "V",  "voltage",         "measurement", nullptr, 0, nullptr},
    {E_SENSOR, "battery",   "Batterie",               "%",  "battery",         "measurement", nullptr, 0, nullptr},
    {E_SWITCH, "fan",       "Umluft",                 nullptr, nullptr,        nullptr,       "mdi:fan", 0, nullptr},
    {E_SWITCH, "night",     "Nachtmodus",             nullptr, nullptr,        nullptr,       "mdi:weather-night", 0, nullptr},
    {E_SWITCH, "quick1",    "Schnellkühlen {1}",      nullptr, nullptr,        nullptr,       "mdi:snowflake-alert", 0, nullptr},
    {E_SWITCH, "quick2",    "Schnellkühlen {2}",      nullptr, nullptr,        nullptr,       "mdi:snowflake", 0, nullptr},
    {E_SWITCH, "doorheat",  "Türheizung",             nullptr, nullptr,        nullptr,       "mdi:door", 0, nullptr},
    {E_SENSOR, "error",     "Fehler",                 nullptr, nullptr,        nullptr,       "mdi:alert-circle", EF_ALWAYS, nullptr},
    {E_SENSOR, "error_last", "Letzter Fehler",        nullptr, nullptr,        nullptr,       "mdi:alert-circle-outline", EF_DIAG | EF_ALWAYS, nullptr},
    {E_SWITCH, "power",     "Power Gesamt",           nullptr, nullptr,        nullptr,       "mdi:fridge", 0, nullptr},
    {E_SWITCH, "zone1",     "{1} an",                 nullptr, nullptr,        nullptr,       "mdi:fridge-top", 0, nullptr},
    {E_SWITCH, "zone2",     "{2} an",                 nullptr, nullptr,        nullptr,       "mdi:fridge-bottom", 0, nullptr},
    {E_SELECT, "target1",   "Soll {1} einstellen", nullptr, nullptr,        nullptr,       "mdi:thermometer-lines", 0, WCS_SET_OPTIONS},
    {E_SELECT, "target2",   "Soll {2} einstellen", nullptr, nullptr,        nullptr,       "mdi:thermometer-lines", 0, WCS_SET_OPTIONS},
    {E_SELECT, "bpd",       "Batterieschutz",         nullptr, nullptr,        nullptr,       "mdi:battery-lock", EF_CONFIG, WCS_BPD_OPTIONS},
    {E_BINARY, "connected", "Verbindung",             nullptr, "connectivity", nullptr,       nullptr, EF_DIAG | EF_ALWAYS, nullptr},
    {E_SENSOR, "state",     "Status",                 nullptr, nullptr,        nullptr,       "mdi:bluetooth-connect", EF_DIAG | EF_ALWAYS, nullptr},
    {E_SENSOR, "ble_rssi",  "Bluetooth Signal",       "dBm", "signal_strength","measurement", "mdi:bluetooth", EF_DIAG | EF_HIDDEN, nullptr},
    {E_SENSOR, "message",   "Letzte Nachricht",       nullptr, nullptr,        nullptr,       "mdi:message-text", EF_DIAG | EF_HIDDEN | EF_ALWAYS, nullptr},
    {E_SWITCH, "release",   "Bluetooth für App freigeben", nullptr, nullptr,   nullptr,       "mdi:bluetooth-off", EF_CONFIG | EF_ALWAYS, nullptr},
};

// Login state after each (re)connect
enum WcsLogin : uint8_t {
    WL_IDLE,       // Not connected
    WL_ID,         // Asking for the id ("/SC0/U")
    WL_PASSWORD,   // Password sent, waiting for "/SC0/P/..."
    WL_OK,         // Logged in (or no answer: polling anyway)
    WL_FAILED,     // Wrong password: stays disconnected until the settings change
};

class WcsFridgePlugin : public Plugin {
public:
    explicit WcsFridgePlugin(uint8_t index) : Plugin("fridge", "WCS Kühlschrank", "Kühlschrank", index) {}

    size_t fields(const Field*& out) override {
        out = WCS_FIELDS;
        return sizeof(WCS_FIELDS) / sizeof(WCS_FIELDS[0]);
    }
    void* cfg() override { return &c; }
    void setDefaults() override {
        memset(&c, 0, sizeof(c));
        c.fridge = true;
        c.freezer = true;
        c.poll_s = 5;
        strlcpy(c.night_on, "22:00", sizeof(c.night_on));
        strlcpy(c.night_off, "08:00", sizeof(c.night_off));
    }
    void onConfigChanged() override {
        if (!c.fridge && !c.freezer) c.fridge = true;   // At least one compartment
        if (strcmp(c.mac, lastMac) != 0) {
            strlcpy(lastMac, c.mac, sizeof(lastMac));
            hasData = false;
            updates++;
        }
        unescape(c.poll[0] ? c.poll : "/SC0/1/-01\\n", pollCmd, sizeof(pollCmd));
        // Every command ends with "\n": add it if the field has none
        size_t n = strlen(pollCmd);
        if (n && pollCmd[n - 1] != '\n' && n < sizeof(pollCmd) - 1) { pollCmd[n] = '\n'; pollCmd[n + 1] = '\0'; }
        if (login == WL_FAILED) login = WL_IDLE;   // New password: try again
        if (begun) applyTarget();
        // Night schedule: parse the times, a new setting is applied at once (night state of now)
        nightOnMin = parseHm(c.night_on, 22 * 60);
        nightOffMin = parseHm(c.night_off, 8 * 60);
        nightLast = -1;
        nightPending = -1;
        fanAt = 0;
    }

    uint8_t bleUse() const override { return BLE_LINK; }
    const char* bleAddress() const override { return c.mac; }
    bool bleCandidate(int32_t company, const char* uuid, const char* name) const override {
        return containsIgnoreCase(name, "WCS") || !strncmp(name, "75L", 3);
    }
    const char* manufacturer() const override { return "WCS"; }

    void begin() override {
        link.begin(id, effUuid(c.service, WCS_SERVICE_UUID), effUuid(c.notify, WCS_NOTIFY_UUID),
                   effUuid(c.write, WCS_WRITE_UUID));
        link.setSilenceTimeout(WCS_OFFLINE_MS);   // Connected but silent: reconnect
        begun = true;
        applyTarget();
    }

    void loop() override {
        link.loop();
        if (link.changes != lastLinkChanges) {
            lastLinkChanges = link.changes;
            lineLen = 0;
            zoneHint = false;
            if (login != WL_FAILED) login = WL_IDLE;
            // An error is reported again after the next connect if it is still active
            errorCode = 0;
            errorLine[0] = '\0';
            updates++;
        }

        BlePacket pkt;
        while (link.receive(pkt)) feed(pkt.data, pkt.len);
        if (lineLen && millis() - lastByte > WCS_IDLE_FLUSH) idleFlush();

        if (link.canWrite()) loginStep();

        if (login == WL_OK && link.canWrite() && (lastPoll == 0 || millis() - lastPoll > (uint32_t)c.poll_s * 1000UL)) {
            lastPoll = millis();
            if (!link.write(pollCmd, true)) devlogf(id, "Status request failed");
        }

        // A short error (e.g. a voltage dip when the compressor starts) is sent once and not
        // cleared by the fridge: drop it when status frames keep coming without a new error frame.
        uint32_t hold = (uint32_t)c.poll_s * 3000UL;
        if (hold < WCS_ERR_HOLD_MS) hold = WCS_ERR_HOLD_MS;
        if (errorCode && (int32_t)(statusMs - errorMs) > 0 && millis() - errorMs > hold) {
            devlogf(id, "Error no longer reported: %s", errorLine);
            errorCode = 0;
            errorLine[0] = '\0';
            updates++;
        }

        nightLoop();

        bool avail = available();
        if (avail != lastAvailable) {
            lastAvailable = avail;
            updates++;
        }
    }

    bool missPaused() override { return link.released(); }   // released for the phone app

    bool available() override {
        return link.connected() && hasData && millis() - lastMsg <= WCS_OFFLINE_MS;
    }

    void live(JsonObject o) override {
        o["state"] = stateText();
        o["ok"] = available();
        // One panel per compartment: actual temperature big, set point below; with two
        // zones each panel has its own on / off switch (only once the zone state is known)
        bool ctl = hasData && login == WL_OK;
        char sub[24];
        if (hasData && !isnan(set1)) snprintf(sub, sizeof(sub), "Soll %.0f °C", set1);
        else strlcpy(sub, "Soll –", sizeof(sub));
        // Set point with - / + in 1 °C steps instead of a slider
        JsonObject z = liveZone(o, zoneName(1), hasData ? temp1 : NAN, 0, "°C", sub,
                                twoZones() && ctl && zonesKnown ? "zone1" : nullptr, (zones & 1) != 0);
        if (ctl && !isnan(set1)) liveZoneStep(z, "target1", (int)lroundf(set1), WCS_SET_MIN, WCS_SET_MAX);
        if (twoZones()) {
            if (hasData && !isnan(set2)) snprintf(sub, sizeof(sub), "Soll %.0f °C", set2);
            else strlcpy(sub, "Soll –", sizeof(sub));
            z = liveZone(o, zoneName(2), hasData ? temp2 : NAN, 0, "°C", sub,
                         ctl && zonesKnown ? "zone2" : nullptr, (zones & 2) != 0);
            if (ctl && !isnan(set2)) liveZoneStep(z, "target2", (int)lroundf(set2), WCS_SET_MIN, WCS_SET_MAX);
        }
        liveRowNum(o, "Spannung", hasData ? voltage : NAN, 1, "V");
        liveRowNum(o, "Batterie", hasData ? battery : NAN, 0, "%");
        if (hasData) liveRowText(o, "Modus", modeText());
        if (hasData && !c.bpd_ctrl && bpd >= 1 && bpd <= 3) {
            char b[10];
            snprintf(b, sizeof(b), "Stufe %d", bpd);
            liveRowText(o, "Batterieschutz", b);
        }
        if (c.night_auto) {
            char nt[40];
            snprintf(nt, sizeof(nt), "%02d:%02d – %02d:%02d%s", nightOnMin / 60, nightOnMin % 60,
                     nightOffMin / 60, nightOffMin % 60, timeValid() ? "" : " (keine Uhrzeit)");
            liveRowText(o, "Nachtschaltung", nt);
        }
        if (errorCode) liveRowText(o, "Fehler", errorLine);
        if (errN) {
            JsonObject l = o["list"].to<JsonObject>();
            l["l"] = "Letzte Fehler";
            JsonArray items = l["items"].to<JsonArray>();
            char b[96];
            for (uint8_t i = 0; i < errN; i++) items.add(String(errEntryText(errs[i], b, sizeof(b))));
        }
        if (limitsKnown) {
            char lim[40];
            if (twoZones()) snprintf(lim, sizeof(lim), "%d…%d / %d…%d °C", min1, max1, min2, max2);
            else snprintf(lim, sizeof(lim), "%d…%d °C", min1, max1);
            liveRowText(o, "Grenzen laut Gerät", lim);
        }
        liveRowNum(o, "Bluetooth", link.connected() ? (float)link.rssi() : NAN, 0, "dBm");
        liveRowNum(o, "Nachrichten", (float)messages, 0, "");
        if (link.lastError()) liveRowText(o, "Letzter BT-Fehler", link.lastErrorText());
        if (ctl) {
            if (fanKnown) liveCtrl(o, "switch", "fan", "Umluft")["v"] = fanOn;
            liveCtrl(o, "switch", "night", "Nachtmodus")["v"] = sleepOn();
            char ql[48];
            if (twoZones()) snprintf(ql, sizeof(ql), "Schnellkühlen %s", zoneName(1));
            else strlcpy(ql, "Schnellkühlen", sizeof(ql));
            liveCtrl(o, "switch", "quick1", ql)["v"] = quickOn(0);
            if (twoZones()) {
                snprintf(ql, sizeof(ql), "Schnellkühlen %s", zoneName(2));
                liveCtrl(o, "switch", "quick2", ql)["v"] = quickOn(1);
            }
            if (doorKnown) liveCtrl(o, "switch", "doorheat", "Türheizung")["v"] = doorOn;
            if (c.bpd_ctrl) {
                JsonObject s = liveCtrl(o, "select", "bpd", "Batterieschutz");
                s["o"] = WCS_BPD_OPTIONS;
                s["v"] = bpd >= 1 && bpd <= 3 ? bpd - 1 : 0;
            }
            // Whole fridge on / off (the zone switches only control one compartment)
            liveCtrl(o, "switch", "power", "Power Gesamt")["v"] = powerOn;
        }
        liveCtrl(o, "switch", "release", "Bluetooth für App freigeben")["v"] = link.released();
        o["raw"] = (const char*)lastLine;
    }

    size_t entities(const Entity*& out) override {
        out = WCS_ENTITIES;
        return sizeof(WCS_ENTITIES) / sizeof(WCS_ENTITIES[0]);
    }
    bool entityActive(const Entity& e) override {
        if (!strcmp(e.key, "bpd")) return c.bpd_ctrl;
        if (!strcmp(e.key, "temp2") || !strcmp(e.key, "set2") || !strcmp(e.key, "target2") ||
            !strcmp(e.key, "quick2") ||
            !strcmp(e.key, "zone1") || !strcmp(e.key, "zone2")) return twoZones();
        return true;
    }
    // "{1}" / "{2}" in the entity names become the zone names from the settings
    const char* entityName(const Entity& e, char* buf, size_t size) override {
        const char* m = strchr(e.name, '{');
        if (!m || (m[1] != '1' && m[1] != '2') || m[2] != '}') return e.name;
        snprintf(buf, size, "%.*s%s%s", (int)(m - e.name), e.name, zoneName(m[1] - '0'), m + 3);
        return buf;
    }
    uint32_t publishIntervalMs() const override { return MQTT_WCS_MS; }

    void publish(MqttOut& out) override {
        out.text("state", stateText());
        out.onoff("connected", link.connected());
        out.onoff("release", link.released());
        out.text("message", lastLine);
        out.text("error", errorCode ? errorLine : "Kein Fehler");
        publishErrors(out);
        if (link.connected()) out.integer("ble_rssi", link.rssi());
        if (!hasData) return;
        out.num("temp1", temp1, 0);
        out.num("set1", set1, 0);
        if (!isnan(set1)) out.integer("target1", lroundf(set1));
        if (fanKnown) out.onoff("fan", fanOn);
        out.onoff("night", sleepOn());
        out.onoff("quick1", quickOn(0));
        if (twoZones()) out.onoff("quick2", quickOn(1));
        if (doorKnown) out.onoff("doorheat", doorOn);
        if (twoZones()) {
            if (zonesKnown) {
                out.onoff("zone1", (zones & 1) != 0);
                out.onoff("zone2", (zones & 2) != 0);
            }
            out.num("temp2", temp2, 0);
            out.num("set2", set2, 0);
            if (!isnan(set2)) out.integer("target2", lroundf(set2));
        }
        out.num("voltage", voltage, 1);
        out.num("battery", battery, 0);
        out.onoff("power", powerOn);
        if (bpd >= 1 && bpd <= 3) {
            char b[10];
            snprintf(b, sizeof(b), "Stufe %d", bpd);
            out.text("bpd", b);
        }
    }

    void command(const char* key, const char* value) override {
        if (!strcmp(key, "raw")) {
            // Diagnosis (MQTT only, no web UI field): send any text to the fridge and log its answer
            if (login != WL_OK || !link.canWrite() || !value[0]) {
                devlogf(id, "Test command ignored: not connected / empty");
                return;
            }
            char raw[48];
            snprintf(raw, sizeof(raw), "%s", value);
            size_t n = strlen(raw);
            while (n && (raw[n - 1] == '\n' || raw[n - 1] == '\r' || raw[n - 1] == ' ')) raw[--n] = '\0';
            if (n + 1 < sizeof(raw)) { raw[n++] = '\n'; raw[n] = '\0'; }
            logCmd("Test command", raw);
            link.logNextRx(10);
            if (!link.write(raw, true)) devlogf(id, "Command failed");
            lastPoll = millis() - (uint32_t)c.poll_s * 1000UL + 1500;   // Fresh status shortly after
            return;
        }
        if (!strcmp(key, "release")) {
            link.setReleased(payloadOn(value));
            updates++;
            return;
        }
        // Device commands only once logged in and the current state is known
        if (login != WL_OK || !hasData || !link.canWrite()) {
            devlogf(id, "Command %s ignored: not ready", key);
            return;
        }
        char cmd[24];
        if (!strcmp(key, "power")) {
            snprintf(cmd, sizeof(cmd), "/SC1/1/%s\n", payloadOn(value) ? "001" : "000");
        } else if (!strcmp(key, "target1") || !strcmp(key, "target2")) {
            bool z2 = key[6] == '2';
            int t = atoi(value);   // Degrees Celsius from the web UI / Home Assistant
            // Only the fixed range is enforced; the fridge limits the value itself
            if (t < WCS_SET_MIN) t = WCS_SET_MIN;
            if (t > WCS_SET_MAX) t = WCS_SET_MAX;
            int lo = z2 ? min2 : min1, hi = z2 ? max2 : max1;
            if (limitsKnown && (t < lo || t > hi))
                devlogf(id, "Set point %d outside reported limits %d..%d - sent anyway", t, lo, hi);
            // The fridge takes the set point in Fahrenheit only (rounded back to C by the fridge)
            int dev = (int)lroundf(t * 9.0f / 5.0f + 32.0f);
            snprintf(cmd, sizeof(cmd), "/SC%c/1/%c%02d\n", z2 ? '5' : '3',
                     dev >= 0 ? '+' : '-', abs(dev));
        } else if (!strcmp(key, "bpd")) {
            if (!c.bpd_ctrl) {
                devlogf(id, "Command bpd ignored: enable \"Batterieschutz einstellbar\" (expert mode)");
                return;
            }
            int l = 0;
            if (!strncmp(value, "Stufe ", 6)) l = atoi(value + 6);
            else if (value[0] >= '0' && value[0] <= '2' && !value[1]) l = value[0] - '0' + 1;   // Select index
            if (l < 1 || l > 3) return;
            snprintf(cmd, sizeof(cmd), "/SC4/1/00%d\n", l);
        } else if (!strcmp(key, "zone1") || !strcmp(key, "zone2")) {
            // The command always sets both zones: keep the other one as reported
            if (!zonesKnown) {
                devlogf(id, "Command %s ignored: zone state not reported yet", key);
                return;
            }
            int bit = key[4] == '2' ? 2 : 1;
            zones = payloadOn(value) ? (zones | bit) : (zones & ~bit);
            snprintf(cmd, sizeof(cmd), "/SCA/1/00%d\n", zones);
        } else if (!strcmp(key, "fan")) {
            fanOn = payloadOn(value);
            snprintf(cmd, sizeof(cmd), "/SC2/2/%s\n", fanOn ? "001" : "000");
        } else if (!strcmp(key, "night")) {
            bool on = payloadOn(value);
            strlcpy(mode, on ? "11" : "22", sizeof(mode));
            snprintf(cmd, sizeof(cmd), "/SC6/1/%s\n", on ? "011" : "022");
        } else if (!strcmp(key, "quick1") || !strcmp(key, "quick2")) {
            // Quick cooling per zone; the other zone keeps its state
            bool q1 = quickOn(0), q2 = quickOn(1);
            if (key[5] == '1') q1 = payloadOn(value); else q2 = payloadOn(value);
            mode[0] = q1 ? '3' : '2';
            mode[1] = q2 ? '3' : '2';
            mode[2] = '\0';
            snprintf(cmd, sizeof(cmd), "/SC8/1/0%d%d\n", q1 ? 1 : 0, q2 ? 1 : 0);
        } else if (!strcmp(key, "doorheat")) {
            doorOn = payloadOn(value);
            snprintf(cmd, sizeof(cmd), "/SC2/3/%s\n", doorOn ? "001" : "000");
        } else {
            return;
        }
        // The new state is shown at once (a second switch in quick succession builds on
        // it); the next status overwrites it with what the fridge really does
        updates++;
        logCmd("Command", cmd);
        link.logNextRx(6);   // The answer and the next status frames go into the log
        if (!link.write(cmd, true)) devlogf(id, "Command failed");
        lastPoll = millis() - (uint32_t)c.poll_s * 1000UL + 500;   // Fresh status shortly after
    }

private:
    // Effective UUID: empty field = default, "*" = no filter (all services / every
    // notifying characteristic, for diagnosis), otherwise the value as entered
    static const char* effUuid(const char* field, const char* def) {
        if (!field[0]) return def;
        if (!strcmp(field, "*")) return "";
        return field;
    }

    // ---- Night schedule ----
    // "HH:MM" -> minutes of the day, invalid = def
    static int parseHm(const char* t, int def) {
        int h, m;
        char extra;
        if (sscanf(t, "%d:%d%c", &h, &m, &extra) != 2 || h < 0 || h > 23 || m < 0 || m > 59) return def;
        return h * 60 + m;
    }
    // Night window [on, off), also across midnight; on == off = no window
    bool inNight(int now) const {
        if (nightOnMin == nightOffMin) return false;
        if (nightOnMin < nightOffMin) return now >= nightOnMin && now < nightOffMin;
        return now >= nightOnMin || now < nightOffMin;
    }
    // Switches only when the window changes (and at night once after start / a new setting), so manual
    // changes stay until the next switching time. A switch that is due while the fridge is not
    // connected is sent as soon as it is ready again.
    void nightLoop() {
        if (fanAt && (long)(millis() - fanAt) >= 0) {
            fanAt = 0;
            if (login == WL_OK && hasData && link.canWrite() && !sleepOn() && !(fanKnown && fanOn)) {
                devlogf(id, "Night schedule: circulation fan on");
                command("fan", "ON");
            }
        }
        if (!c.night_auto || !timeValid()) return;
        if (millis() - nightCheck < 5000 && nightLast >= 0) return;
        nightCheck = millis();
        time_t t = time(nullptr);
        struct tm tm;
        localtime_r(&t, &tm);
        int8_t want = inNight(tm.tm_hour * 60 + tm.tm_min) ? 1 : 0;
        if (want != nightLast) {
            // First check after start / a new setting: only catch up on the night mode, during
            // the day nothing is touched (a manual setting survives a restart)
            nightPending = (nightLast >= 0 || want) ? want : -1;
            nightLast = want;
        }
        if (nightPending < 0 || login != WL_OK || !hasData || !link.canWrite()) return;
        bool on = nightPending == 1;
        nightPending = -1;
        if (on) {
            if (!sleepOn()) {
                devlogf(id, "Night schedule: sleep mode on");
                command("night", "ON");
            }
        } else {
            if (sleepOn()) {
                devlogf(id, "Night schedule: sleep mode off");
                command("night", "OFF");
            }
            fanAt = millis() + 4000;   // Fan on after the mode change has been answered
            if (!fanAt) fanAt = 1;
        }
    }

    WcsCfg c;
    BleLink link;
    int nightOnMin = 22 * 60, nightOffMin = 8 * 60;
    int8_t nightLast = -1;        // Window state of the last check, -1 = not checked yet
    int8_t nightPending = -1;     // Switch still to be sent: 1 = night on, 0 = night off
    unsigned long nightCheck = 0;
    unsigned long fanAt = 0;      // millis() for "fan on" after the night ends, 0 = none
    bool begun = false;
    char lastMac[18] = "";
    char pollCmd[28] = "";
    uint32_t lastLinkChanges = 0;
    unsigned long lastPoll = 0;
    bool lastAvailable = false;

    WcsLogin login = WL_IDLE;
    uint8_t loginTries = 0;
    unsigned long loginAt = 0;
    bool gotId = false;

    char line[WCS_LINE_MAX + 1];
    size_t lineLen = 0;
    unsigned long lastByte = 0;
    char lastLine[WCS_LINE_MAX + 1] = "";

    bool hasData = false;
    float temp1 = NAN, temp2 = NAN, set1 = NAN, set2 = NAN, voltage = NAN, battery = NAN;
    bool powerOn = false;
    int unit = 1;                 // 1 = Celsius, 2 = Fahrenheit (as reported by the fridge)
    int bpd = 0;                  // Battery protection level 1-3
    char mode[4] = "";
    bool fanOn = false;           // Circulation fan (status field 12); off in sleep mode
    bool fanKnown = false;
    bool doorOn = false;          // Door frame heating (status field 13)
    bool doorKnown = false;
    int zones = 0;                // Zones running (status field 11): bit 1 = zone 1, bit 2 = zone 2
    bool zonesKnown = false;
    bool zoneHint = false;        // Zone count hint logged in this connection
    int min1 = WCS_SET_MIN, max1 = WCS_SET_MAX, min2 = WCS_SET_MIN, max2 = WCS_SET_MAX;
    bool limitsKnown = false;   // f15..f18 received (shown and logged only)
    int rawLim[4] = {0, 0, 0, 0};
    int errorCode = 0;
    uint32_t errorMs = 0;      // last error frame
    uint32_t statusMs = 0;     // last status frame
    char errorLine[48] = "";

    // Error history, newest first. One entry per error; repeats within WCS_ERR_MERGE_MS
    // only update "last" and the count
    struct ErrEntry {
        uint8_t code, zone;
        uint16_t count;
        time_t first, last;        // Wall clock (0 = clock not set yet)
        uint32_t firstMs, lastMs;  // millis() for entries without wall clock
    };
    ErrEntry errs[WCS_ERR_HIST];
    uint8_t errN = 0;

    void recordError(int code, int zone) {
        time_t now = timeValid() ? time(nullptr) : 0;
        uint32_t ms = millis();
        if (errN && errs[0].code == code && errs[0].zone == zone && ms - errs[0].lastMs < WCS_ERR_MERGE_MS) {
            errs[0].last = now;
            errs[0].lastMs = ms;
            if (errs[0].count < 65535) errs[0].count++;
            return;
        }
        if (errN < WCS_ERR_HIST) errN++;
        for (int i = errN - 1; i > 0; i--) errs[i] = errs[i - 1];
        errs[0] = {(uint8_t)code, (uint8_t)zone, 1, now, now, ms, ms};
    }

    // "15.11. 09:30" with wall clock, otherwise "vor 12 min"
    static void fmtWhen(time_t t, uint32_t ms, char* buf, size_t size) {
        if (t) {
            struct tm tm;
            localtime_r(&t, &tm);
            strftime(buf, size, "%d.%m. %H:%M", &tm);
        } else {
            snprintf(buf, size, "vor %lu min", (unsigned long)((millis() - ms) / 60000UL));
        }
    }

    const char* errEntryText(const ErrEntry& e, char* buf, size_t size) const {
        char when[20];
        fmtWhen(e.first, e.firstMs, when, sizeof(when));
        int n = snprintf(buf, size, "%s  E%d %s (%s)", when, e.code, errorText(e.code), zoneName(e.zone));
        if (e.count > 1 && n > 0 && (size_t)n < size) {
            char last[20];
            fmtWhen(e.last, e.lastMs, last, sizeof(last));
            snprintf(buf + n, size - n, ", %u×, zuletzt %s", (unsigned)e.count, last);
        }
        return buf;
    }

    // "error_last": newest entry as text; "errors": the whole history as JSON
    void publishErrors(MqttOut& out) {
        char b[96];
        out.text("error_last", errN ? errEntryText(errs[0], b, sizeof(b)) : "Keiner");
        JsonDocument doc;
        JsonArray a = doc.to<JsonArray>();
        for (uint8_t i = 0; i < errN; i++) {
            const ErrEntry& e = errs[i];
            JsonObject x = a.add<JsonObject>();
            x["code"] = e.code;
            x["text"] = errorText(e.code);
            x["zone"] = e.zone;
            x["zone_name"] = zoneName(e.zone);
            char t[24];
            if (e.first) { struct tm tm; localtime_r(&e.first, &tm); strftime(t, sizeof(t), "%Y-%m-%dT%H:%M:%S", &tm); x["first"] = String(t); }
            if (e.last) { struct tm tm; localtime_r(&e.last, &tm); strftime(t, sizeof(t), "%Y-%m-%dT%H:%M:%S", &tm); x["last"] = String(t); }
            x["ago_s"] = (millis() - e.lastMs) / 1000UL;
            x["count"] = e.count;
        }
        String js;
        serializeJson(doc, js);
        out.text("errors", js.c_str());
    }
    unsigned long lastMsg = 0;
    uint32_t messages = 0;

    void applyTarget() {
        link.setUuids(effUuid(c.service, WCS_SERVICE_UUID), effUuid(c.notify, WCS_NOTIFY_UUID),
                      effUuid(c.write, WCS_WRITE_UUID));
        // No Bluetooth pairing. After a wrong password: stay away until the settings change
        link.setTarget(login == WL_FAILED ? "" : c.mac, BLE_NO_PIN);
    }

    const char* password() const { return c.pin[0] ? c.pin : WCS_DEFAULT_PWD; }

    // Log a command without the password
    void logCmd(const char* what, const char* cmd) {
        char b[52];
        printableCopy((const uint8_t*)cmd, strlen(cmd), b, sizeof(b));
        devlogf(id, "%s: %s", what, b);
    }

    // Login sequence: ask for the id each second (max 3 times), then send the
    // password; the fridge only sends status after a successful login
    void loginStep() {
        unsigned long now = millis();
        switch (login) {
        case WL_IDLE:
            login = WL_ID;
            loginTries = 0;
            gotId = false;
            loginAt = 0;
            lastPoll = 0;
            // fall through
        case WL_ID:
            if (gotId || loginTries >= WCS_ID_TRIES) {
                if (!gotId) devlogf(id, "No id answer to /SC0/U, sending the password anyway");
                sendPassword();
                return;
            }
            if (loginAt == 0 || now - loginAt >= WCS_STEP_MS) {
                loginAt = now;
                loginTries++;
                logCmd("Login step 1", "/SC0/U\n");
                link.write("/SC0/U\n", true);
            }
            break;
        case WL_PASSWORD:
            if (now - loginAt >= WCS_LOGIN_WAIT_MS) {
                if (loginTries < WCS_LOGIN_TRIES) {
                    sendPassword();
                } else {
                    devlogf(id, "No answer to the password, polling status anyway");
                    login = WL_OK;
                    updates++;
                }
            }
            break;
        default:
            break;
        }
    }

    void sendPassword() {
        if (login != WL_PASSWORD) loginTries = 0;
        login = WL_PASSWORD;
        loginTries++;
        loginAt = millis();
        char cmd[24];
        snprintf(cmd, sizeof(cmd), "/SC0/P%s\n", password());
        devlogf(id, "Login step 2: password (%s, attempt %u)", c.pin[0] ? "from settings" : "default", loginTries);
        link.write(cmd, true);
    }

    const char* stateText() {
        if (login == WL_FAILED) return "Passwort falsch";
        if (link.connected() && login == WL_ID) return "Anmelden";
        if (link.connected() && login == WL_PASSWORD) return "Passwort prüfen";
        if (link.connected() && !hasData) return "Warte auf Daten";
        if (link.connected() && millis() - lastMsg > WCS_OFFLINE_MS) return "Keine Daten";
        return link.state();
    }

    bool sleepOn() const { return !strcmp(mode, "11"); }
    // Quick cooling of zone 0 / 1: digit "3" in the mode field
    bool quickOn(int z) const { return strlen(mode) == 2 && mode[z] == '3'; }

    // Two zones only with both compartments switched on
    bool twoZones() const { return c.fridge && c.freezer; }

    // Compartment names from the settings; defaults: with two zones zone 1 is the
    // freezer, zone 2 the fridge; with one zone the compartment that is switched on
    const char* zoneName(int zone) const {
        if (zone == 2) return c.name2[0] ? c.name2 : "Kühlfach";
        if (c.name1[0]) return c.name1;
        return c.freezer ? "Gefrierfach" : "Kühlfach";
    }

    const char* modeText() const {
        if (sleepOn()) return "Nachtmodus";
        if (strlen(mode) == 2) {
            static char b[48];
            if (mode[0] == '3' && mode[1] == '3') return "Schnellkühlen beide Fächer";
            if (mode[0] == '3') {
                if (!twoZones()) return "Schnellkühlen";
                snprintf(b, sizeof(b), "Schnellkühlen %s", zoneName(1));
                return b;
            }
            if (mode[1] == '3') {
                snprintf(b, sizeof(b), "Schnellkühlen %s", zoneName(2));
                return b;
            }
        }
        return mode[0] ? mode : "-";
    }

    static const char* errorText(int code) {
        switch (code) {
        case 1: return "Unterspannung";
        case 2: return "Lüfter";
        case 3: return "Anlauf Kompressor";
        case 4: return "Kompressor";
        case 5: return "Kompressorsteuerung";
        case 6: return "Temperaturfühler";
        case 7: return "Tür offen";
        default: return "Unbekannt";
        }
    }

    // "\r" and "\n" in the web UI field become real control characters
    static void unescape(const char* in, char* out, size_t size) {
        size_t o = 0;
        for (size_t i = 0; in[i] && o < size - 1; i++) {
            if (in[i] == '\\' && in[i + 1] == 'r') { out[o++] = '\r'; i++; }
            else if (in[i] == '\\' && in[i + 1] == 'n') { out[o++] = '\n'; i++; }
            else out[o++] = in[i];
        }
        out[o] = '\0';
    }

    // Collect bytes; a frame runs from "/S" to "\n". Text before "/S" is dropped, except
    // the 32-character id the fridge sends without prefix.
    void feed(const uint8_t* d, size_t n) {
        lastByte = millis();
        for (size_t i = 0; i < n; i++) {
            char ch = (char)d[i];
            if (ch == '\0') continue;
            if (ch == '\n') {
                line[lineLen] = '\0';
                handleChunk();
                lineLen = 0;
                continue;
            }
            if (ch == '\r') continue;
            // A new frame starts in the middle of the buffer: finish the text before it
            if (ch == 'S' && lineLen && line[lineLen - 1] == '/' && lineLen > 1) {
                line[lineLen - 1] = '\0';
                handleChunk();
                line[0] = '/';
                lineLen = 1;
            }
            if (lineLen < WCS_LINE_MAX) line[lineLen++] = ch;
        }
        // The id has no terminator: exactly 32 characters, no "/S"
        if (lineLen == WCS_ID_LEN && line[0] != '/') {
            line[lineLen] = '\0';
            handleChunk();
            lineLen = 0;
        }
    }

    void idleFlush() {
        line[lineLen] = '\0';
        handleChunk();
        lineLen = 0;
    }

    void handleChunk() {
        if (!line[0]) return;
        printableCopy((const uint8_t*)line, strlen(line), lastLine, sizeof(lastLine));
        updates++;
        const char* f = strstr(line, "/S");
        if (!f) {
            if (strlen(line) == WCS_ID_LEN) {
                gotId = true;
                devlogf(id, "Id received (%u characters)", (unsigned)WCS_ID_LEN);
            } else {
                devlogf(id, "Text without frame: %s", lastLine);
            }
            return;
        }
        parseFrame(f);
    }

    static bool toInt(const char* s, int& out) {
        char* end;
        long v = strtol(s, &end, 10);
        if (end == s) return false;
        out = (int)v;
        return true;
    }

    float toCelsius(int v) const { return unit == 2 ? (v - 32) * 5.0f / 9.0f : (float)v; }

    void parseFrame(const char* f) {
        // Error frame "/SCE/r/e" or "/SEE/r/e"
        if (!strncmp(f, "/SCE/", 5) || !strncmp(f, "/SEE/", 5)) {
            if (strlen(f) >= 8 && f[6] == '/') {
                int zone = f[5] - '0', code = f[7] - '0';
                errorCode = code;
                errorMs = millis();
                snprintf(errorLine, sizeof(errorLine), "E%d %s (%s)", code, errorText(code), zoneName(zone));
                devlogf(id, "Error: %s", errorLine);
                recordError(code, zone);
                updates++;
            } else {
                devlogf(id, "Error frame not understood: %s", lastLine);
            }
            return;
        }
        if (!strncmp(f, "/SC0/", 5) && strncmp(f, "/SC0/P/", 7)) statusMs = millis();
        if (strncmp(f, "/SC0/", 5) != 0) {
            devlogf(id, "Frame: %s", lastLine);   // Answers to commands, e.g. "/SC1/1/001"
            return;
        }
        // Password answer
        if (!strncmp(f, "/SC0/P/", 7)) {
            if (!strncmp(f + 7, "001", 3)) {
                devlogf(id, "Password ok");
                login = WL_OK;
                lastPoll = 0;
            } else if (!strncmp(f + 7, "000", 3)) {
                devlogf(id, "Password wrong: set the app password in the settings");
                login = WL_FAILED;
                link.disconnect();
                applyTarget();
            }
            updates++;
            return;
        }

        // Status: fields after the last '/'
        const char* p = strrchr(f, '/');
        char buf[WCS_LINE_MAX + 1];
        strlcpy(buf, p + 1, sizeof(buf));
        // Split by hand: strtok() would skip empty fields and shift the positions
        const char* tok[20];
        int n = 0;
        char* s = buf;
        while (n < 20) {
            tok[n++] = s;
            char* comma = strchr(s, ',');
            if (!comma) break;
            *comma = '\0';
            s = comma + 1;
        }
        if (n < WCS_MIN_FIELDS) {
            devlogf(id, "Frame with %d fields: %s", n, lastLine);
            return;
        }
        if (login != WL_OK) { login = WL_OK; updates++; }   // Status arrives: logged in

        // Remember the switchable states to log every change (not only every 60th status)
        int oldZones = zones;
        bool oldFan = fanOn, oldPower = powerOn;
        char oldMode[sizeof(mode)];
        strlcpy(oldMode, mode, sizeof(oldMode));

        int v;
        // Number of zones does not match the settings: hint once per connection
        if (toInt(tok[0], v) && !zoneHint && (v == 2) != twoZones() && (v == 1 || v == 2)) {
            zoneHint = true;
            if (v == 2) devlogf(id, "Fridge reports 2 zones: switch on \"Kühlfach\" and \"Gefrierfach\"");
            else devlogf(id, "Fridge reports 1 zone: switch off \"Kühlfach\" or \"Gefrierfach\"");
        }
        if (toInt(tok[1], v)) powerOn = v == 1;
        if (toInt(tok[2], v)) unit = v == 2 ? 2 : 1;
        temp1 = toInt(tok[3], v) ? toCelsius(v) : NAN;
        temp2 = toInt(tok[4], v) ? toCelsius(v) : NAN;
        if (toInt(tok[5], v)) set1 = toCelsius(v);
        if (toInt(tok[6], v)) set2 = toCelsius(v);
        if (toInt(tok[7], v)) bpd = v;
        if (toInt(tok[8], v)) voltage = v / 10.0f;
        strlcpy(mode, tok[9], sizeof(mode));
        if (n > 11 && toInt(tok[11], v) && v >= 0 && v <= 3) { zones = v; zonesKnown = true; }
        if (n > 12 && toInt(tok[12], v)) { fanOn = v == 1; fanKnown = true; }
        if (n > 13 && toInt(tok[13], v)) { doorOn = v == 1; doorKnown = true; }
        if (n > 10 && toInt(tok[10], v)) battery = v < 0 ? 0 : (v > 100 ? 100 : v);
        if (n > 18) {
            int a, b, cc, d;
            if (toInt(tok[15], a) && toInt(tok[16], b) && toInt(tok[17], cc) && toInt(tok[18], d)) {
                max1 = (int)lroundf(toCelsius(a)); min1 = (int)lroundf(toCelsius(b));
                max2 = (int)lroundf(toCelsius(cc)); min2 = (int)lroundf(toCelsius(d));
                if (!limitsKnown || a != rawLim[0] || b != rawLim[1] || cc != rawLim[2] || d != rawLim[3]) {
                    devlogf(id, "Limits f15..f18: %d %d %d %d (unit %d)", a, b, cc, d, unit);
                    rawLim[0] = a; rawLim[1] = b; rawLim[2] = cc; rawLim[3] = d;
                    limitsKnown = true;
                }
            }
        }
        hasData = true;
        lastMsg = millis();
        messages++;
        // Full status only now and then, it repeats every few seconds
        bool changed = messages > 1 && (zones != oldZones || fanOn != oldFan || powerOn != oldPower ||
                                        strcmp(mode, oldMode) != 0);
        if (messages <= 3 || messages % 60 == 0 || changed) {
            devlogf(id, "Status: %s | zone 1 %.0f (set %.0f) | zone 2 %.0f (set %.0f) | %.1f V | %.0f%% | protection %d | mode %s | zones %d | fan %d",
                    powerOn ? "on" : "off", temp1, set1, temp2, set2, voltage, battery, bpd, mode, zones, fanOn ? 1 : 0);
        }
    }
};

Plugin* createWcsFridge(uint8_t index) {
    return new WcsFridgePlugin(index);
}

#endif // PLUGIN_WCS_FRIDGE
