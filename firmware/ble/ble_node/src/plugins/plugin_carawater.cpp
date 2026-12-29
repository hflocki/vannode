// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Plugin "pump": CaraWater water pump (ISP 10 / 15 / 20 / 51) via BLE connection.
// Protocol sources (no code copied), see also NOTICE.md:
//   github.com/toms2k84/Blackforest-Vanlife-SmartCamper (carawater-isp-ble, MIT): command AA 39, frame AA 45
//   github.com/geierwally1978/carawater-isp15-ble: telemetry AA 93, status bits, checksum
// First version ported from the Home Assistant integration "carawater_isp15":
//   notify FF01 (FF02 also notifies, both are subscribed): status frame AA 93 <status> .. <U16LE values at 6..19>
//   write  FF02: 60 byte frame AA 39 <status> .. 22 12 07 .. <checksum>
// ISP 51 (TD5322A): status frame AA 45 with the same layout (2D idle / 3D running).
// AA 45 is also the answer of the ISP 15 in the capture with working control (first source
// above), so AA 39 is used for both.
// Command: AA 39 MODE 00 00 00 <minute> <hour> <weekday 1=Mon..7=Sun> 00.. <sum of bytes 0..58>
//   MODE bit 0x01 = pump on, bits 0x60 = pressure level 1..3 (0x20 / 0x40 / 0x60).
// Status bits 0x04 and 0x08 are not understood (second source) and are never written. Byte 149 of the 150-byte status frame: sum of bytes 0..148.
// Some pumps use FFF0/FFF1/FFF2 or FFE0/FFE1 instead; all layouts are tried automatically.

#include "../core/plugin.h"

#if PLUGIN_CARAWATER

#include "../core/ble_link.h"
#include "../core/devlog.h"
#include "../core/registry.h"
#include "../core/settings.h"
#include "../core/util.h"
#include "../core/wifi_manager.h"
#include "../../evlog.h"
#include <math.h>
#include <time.h>

// Known GATT layouts: FF00/FF01/FF02 (ISP 15, as in the HA integration),
// FFF0/FFF1/FFF2 (other Seaflo based pumps) and FFE0/FFE1 (BLE UART bridge).
// The plugin starts with the first one and switches to the next one if the service is not found ("Falsches Gerät?").
struct PumpUuids {
    const char* service;
    const char* notify;
    const char* write;
};

static const PumpUuids PUMP_LAYOUTS[] = {
    {PUMP_SERVICE_UUID, PUMP_NOTIFY_UUID, PUMP_WRITE_UUID},             // FF00 / FF01 / FF02
    {PUMP_ALT_SERVICE_UUID, PUMP_ALT_NOTIFY_UUID, PUMP_ALT_WRITE_UUID}, // FFF0 / FFF1 / FFF2
    {PUMP_UART_SERVICE_UUID, PUMP_UART_CHAR_UUID, PUMP_UART_CHAR_UUID},   // FFE0 / FFE1 (notify + write)
};

// Notifications: every characteristic of the pump service that can notify is subscribed,
// not only the documented one. The ISP 15 offers NOTIFY on FF01 and FF02 (nRF Connect),
// and status frames may come on either. parseFrame() only takes "AA 93" frames anyway.
static const char* notifyFilter(const PumpUuids&) { return ""; }

struct PumpCfg {
    char mac[18];
    char model[24];        // Model label for Home Assistant only (empty = "Pumpe")
    int32_t mqtt_interval; // Periodic MQTT publish in seconds (0 = MQTT_PUMP_MS)
    float pressure_delta;  // Pressure change in bar that is published right away (0 = off)
    float warn1;           // Pressure warning (level 1), bar
    float warn2;           // Pressure alarm (level 2), bar, above warn1
    bool relief_auto;      // Automatic pressure relief via a drain valve
    char valve_dev[16];    // Device id of the Shelly that switches the drain valve
    float relief_open;     // Open the valve (and block the pump) from this pressure
    float relief_close;    // Close the valve again below this pressure
    int32_t relief_max;    // Longest time the valve may stay open, seconds
    int32_t relief_resume; // Pump enable comes back this many seconds after closing
};

static const Field PUMP_FIELDS[] = {
    FLD_MAC(PumpCfg, mac, "mac", "Pumpen-MAC", "Über \"Suchen\" aus der Liste wählen"),
    FLD_TEXT(PumpCfg, model, "model", "Modell", "Nur Anzeige in Home Assistant, z. B. ISP 15"),
    FLD_INT(PumpCfg, mqtt_interval, "mqtt_interval", "MQTT-Intervall", "s", 2, 3600,
            "Alle Werte regelmäßig senden, Standard 10 s"),
    FLD_FLOAT(PumpCfg, pressure_delta, "pressure_delta", "Druck sofort senden ab", "bar", 0, 2, 0.05f,
              "Druckänderung, die sofort gesendet wird (höchstens 1× pro Sekunde); 0 = nur im Intervall"),
    FLD_FLOAT(PumpCfg, warn1, "warn1", "Druckwarnung ab", "bar", 1, 4, 0.05f,
              "Stufe 1, Standard 2,85 bar (Pumpe schaltet bei etwa 2,8 bar ab)"),
    FLD_FLOAT(PumpCfg, warn2, "warn2", "Druckalarm ab", "bar", 1, 4, 0.05f,
              "Stufe 2, größer als Stufe 1, Standard 3,0 bar"),
    FLD_BOOL(PumpCfg, relief_auto, "relief_auto", "Druckentlastung automatisch",
             "Öffnet bei Überdruck ein Ablassventil (Shelly per Bluetooth) und sperrt so lange die Pumpe"),
    FLD_TEXT(PumpCfg, valve_dev, "valve_dev", "Ventil-Gerät",
             "Gerät, das das Ablassventil schaltet, z. B. shelly oder shelly2 (Ventil stromlos geschlossen)"),
    FLD_FLOAT(PumpCfg, relief_open, "relief_open", "Ventil öffnen ab", "bar", 1, 4, 0.05f,
              "Standard 2,9 bar"),
    FLD_FLOAT(PumpCfg, relief_close, "relief_close", "Ventil schließen unter", "bar", 1, 4, 0.05f,
              "Kleiner als „Ventil öffnen ab“, Standard 2,6 bar"),
    FLD_INT(PumpCfg, relief_max, "relief_max", "Ventil höchstens offen", "s", 1, 120,
            "Danach schließt das Ventil auf jeden Fall, Standard 10 s"),
    FLD_INT(PumpCfg, relief_resume, "relief_resume", "Pumpe wieder frei nach", "s", 1, 300,
            "Wartezeit nach dem Schließen, Standard 5 s"),
};

static const Entity PUMP_ENTITIES[] = {
    {E_SENSOR, "voltage",      "Spannung",         "V",     "voltage",          "measurement",      nullptr, 0, nullptr},
    {E_SENSOR, "current",      "Strom",            "A",     "current",          "measurement",      nullptr, 0, nullptr},
    {E_SENSOR, "temperature",  "Wassertemperatur", "°C",    "temperature",      "measurement",      nullptr, 0, nullptr},
    {E_SENSOR, "pressure",     "Wasserdruck",      "bar",   "pressure",         "measurement",      nullptr, 0, nullptr},
    {E_SENSOR, "flow",         "Durchfluss",       "L/min", "volume_flow_rate", "measurement",      nullptr, 0, nullptr},
    {E_SENSOR, "daily_liters", "Tagesverbrauch",   "L",     "water",            "total_increasing", nullptr, 0, nullptr},
    {E_SENSOR, "total_liters", "Gesamtverbrauch",  "L",     "water",            "total_increasing", nullptr, 0, nullptr},
    {E_SENSOR, "ble_rssi",     "Bluetooth Signal", "dBm",   "signal_strength",  "measurement",      "mdi:bluetooth", EF_DIAG | EF_HIDDEN, nullptr},
    {E_SENSOR, "state",        "Status",           nullptr, nullptr,            nullptr,            "mdi:bluetooth-connect", EF_DIAG | EF_ALWAYS, nullptr},
    {E_BINARY, "running",      "Pumpe läuft",      nullptr, "running",          nullptr,            "mdi:water-pump", 0, nullptr},
    {E_BINARY, "connected",    "Verbindung",       nullptr, "connectivity",     nullptr,            "mdi:bluetooth-connect", EF_DIAG | EF_ALWAYS, nullptr},
    {E_SWITCH, "enable",       "Pumpenfreigabe",   nullptr, nullptr,            nullptr,            "mdi:water-pump", 0, nullptr},
    {E_SWITCH, "release",      "Bluetooth für App freigeben", nullptr, nullptr, nullptr,            "mdi:bluetooth-off", EF_CONFIG | EF_ALWAYS, nullptr},
    {E_SELECT, "pressure_level","Konstantdruck",   nullptr, nullptr,            nullptr,            "mdi:gauge", EF_CONFIG, "Stufe 1|Stufe 2|Stufe 3"},
    {E_SENSOR, "pressure_alarm","Druckalarm",      nullptr, nullptr,            nullptr,            "mdi:gauge-full", 0, nullptr},
    {E_BINARY, "relief_valve", "Ablassventil",     nullptr, "opening",          nullptr,            "mdi:valve", 0, nullptr},
    {E_SENSOR, "relief_state", "Druckentlastung",  nullptr, nullptr,            nullptr,            "mdi:valve", EF_DIAG, nullptr},
    {E_SWITCH, "relief_auto",  "Druckentlastung automatisch", nullptr, nullptr, nullptr,            "mdi:valve", EF_CONFIG, nullptr},
    {E_BUTTON, "relief_reset", "Druckentlastung entsperren", nullptr, nullptr,  nullptr,            "mdi:lock-reset", EF_CONFIG, nullptr},
};

class CaraWaterPlugin : public Plugin {
public:
    explicit CaraWaterPlugin(uint8_t index) : Plugin("pump", "CaraWater Pumpe", "Wasserpumpe", index) {}

    size_t fields(const Field*& out) override {
        out = PUMP_FIELDS;
        return sizeof(PUMP_FIELDS) / sizeof(PUMP_FIELDS[0]);
    }
    void* cfg() override { return &c; }
    void setDefaults() override {
        memset(&c, 0, sizeof(c));
        c.mqtt_interval = MQTT_PUMP_MS / 1000;
        c.pressure_delta = 0;
        c.warn1 = 2.85f;
        c.warn2 = 3.0f;
        c.relief_auto = false;
        strlcpy(c.valve_dev, "shelly", sizeof(c.valve_dev));
        c.relief_open = 2.9f;
        c.relief_close = 2.6f;
        c.relief_max = 10;
        c.relief_resume = 5;
    }
    void onConfigChanged() override {
        // Keep the thresholds consistent: level 2 above level 1, close below open
        if (c.warn2 < c.warn1 + 0.05f) c.warn2 = c.warn1 + 0.05f;
        if (c.relief_close > c.relief_open - 0.05f) c.relief_close = c.relief_open - 0.05f;
        if (c.relief_max < 1) c.relief_max = 10;
        if (c.relief_resume < 1) c.relief_resume = 5;
        if (!c.relief_auto && relief != R_IDLE) stopRelief("automatic switched off");
        // Other pump: forget the old status
        if (strcmp(c.mac, lastMac) != 0) {
            strlcpy(lastMac, c.mac, sizeof(lastMac));
            hasData = false;
            updates++;
        }
        if (begun) link.setTarget(c.mac);
    }

    uint8_t bleUse() const override { return BLE_LINK; }
    const char* bleAddress() const override { return c.mac; }
    bool bleCandidate(int32_t company, const char* uuid, const char* name) const override {
        if (strstr(uuid, "ff00") || strstr(uuid, "fff0")) return true;
        // FFE0 is a generic BLE UART service (roof hatch and fridge use it too):
        // only list such devices when the name points to a pump
        return strstr(uuid, "ffe0") && (containsIgnoreCase(name, "ISP") || containsIgnoreCase(name, "cara") ||
                                         containsIgnoreCase(name, "pump") || containsIgnoreCase(name, "seaflo"));
    }
    const char* manufacturer() const override { return "CaraWater"; }
    const char* model() const override { return c.model[0] ? c.model : "Pumpe"; }

    void begin() override {
        const PumpUuids& u = PUMP_LAYOUTS[layout];
        link.begin(id, u.service, notifyFilter(u), u.write);
        link.setSilenceTimeout(PUMP_OFFLINE_MS * 4);   // Connected but silent: reconnect
        begun = true;
        link.setTarget(c.mac);
    }

    void loop() override {
        link.loop();
        BlePacket pkt;
        while (link.receive(pkt)) parseFrame(pkt.data, pkt.len);

        // No "handshake" write here: before the first status frame statusRaw is 0, and
        // writing it would switch the pump OFF (enable bit cleared, invalid pressure level).
        // The pump sends its status frames on its own once notifications are subscribed.

        updateAlarm();
        runRelief();

        bool avail = available();
        if (avail != lastAvailable || link.changes != lastLinkChanges) {
            lastAvailable = avail;
            lastLinkChanges = link.changes;
            // Service not found: try the other known GATT layout on the next attempt
            if (!strcmp(link.state(), "Falsches Gerät?")) {
                layout = (layout + 1) % (sizeof(PUMP_LAYOUTS) / sizeof(PUMP_LAYOUTS[0]));
                const PumpUuids& u = PUMP_LAYOUTS[layout];
                devlogf(id, "Trying GATT layout %s", u.service);
                link.setUuids(u.service, notifyFilter(u), u.write);
            }
            updates++;
        }
    }

    bool missPaused() override { return link.released(); }   // released for the phone app

    bool available() override {
        return link.connected() && hasData && millis() - lastFrame <= (PUMP_OFFLINE_MS * 2);
    }

    void live(JsonObject o) override {
        o["state"] = stateText();
        o["ok"] = available();
        if (hasData) {
            JsonObject g = o["gauge"].to<JsonObject>();
            g["v"] = roundf(pressure * 100.0f) / 100.0f;
            g["unit"] = "bar";
            g["label"] = running ? "Druck - läuft" : "Druck";
            g["max"] = 4;
            liveRowNum(o, "Durchfluss", flow, 1, "L/min");
            liveRowNum(o, "Spannung", voltage, 1, "V");
            liveRowNum(o, "Strom", current, 1, "A");
            liveRowNum(o, "Wassertemperatur", temperature, 1, "°C");
            liveRowNum(o, "Heute", dailyLiters, 0, "L");
            liveRowNum(o, "Gesamt", totalLiters, 0, "L");
            liveRowText(o, "Druckalarm", alarmText());
        }
        if (c.relief_auto || relief != R_IDLE) liveRowText(o, "Druckentlastung", reliefText());
        liveRowNum(o, "Bluetooth", link.connected() ? (float)link.rssi() : NAN, 0, "dBm");
        if (hasData) {
            liveCtrl(o, "switch", "enable", "Pumpenfreigabe")["v"] = pumpEnabled;
            JsonObject s = liveCtrl(o, "select", "pressure_level", "Konstantdruck");
            s["o"] = "Stufe 1|Stufe 2|Stufe 3";
            s["v"] = pressureLevel >= 1 && pressureLevel <= 3 ? pressureLevel - 1 : 0;
        }
        if (link.lastError()) liveRowText(o, "Letzter BT-Fehler", link.lastErrorText());
        liveCtrl(o, "switch", "release", "Bluetooth für App freigeben")["v"] = link.released();
        liveCtrl(o, "switch", "relief_auto", "Druckentlastung automatisch")["v"] = c.relief_auto;
    }

    size_t entities(const Entity*& out) override {
        out = PUMP_ENTITIES;
        return sizeof(PUMP_ENTITIES) / sizeof(PUMP_ENTITIES[0]);
    }
    uint32_t publishIntervalMs() const override {
        return c.mqtt_interval >= 2 ? (uint32_t)c.mqtt_interval * 1000UL : MQTT_PUMP_MS;
    }

    void publish(MqttOut& out) override {
        out.text("state", stateText());
        out.integer("mqtt_interval", publishIntervalMs() / 1000);
        out.num("pressure_delta", c.pressure_delta, 2);
        out.onoff("connected", link.connected());
        out.onoff("release", link.released());
        out.onoff("relief_auto", c.relief_auto);
        out.onoff("relief_valve", relief == R_OPEN);
        out.text("relief_state", reliefText());
        // Values only once a real status frame exists
        if (!hasData) return;
        out.onoff("enable", pumpEnabled);
        out.onoff("running", running);
        char buf[12];
        snprintf(buf, sizeof(buf), "Stufe %u", (unsigned)pressureLevel);
        out.text("pressure_level", buf);
        out.num("voltage", voltage, 1);
        out.num("current", current, 1);
        out.num("temperature", temperature, 1);
        out.num("pressure", pressure, 2);
        sentPressure = pressure;
        out.num("flow", flow, 1);
        out.integer("daily_liters", dailyLiters);
        out.integer("total_liters", totalLiters);
        out.text("pressure_alarm", alarmText());
        if (link.connected()) out.integer("ble_rssi", link.rssi());
    }

    void command(const char* key, const char* value) override {
        // Settings via MQTT (same as the web UI fields), stored permanently
        if (!strcmp(key, "mqtt_interval")) {
            long v = atol(value);
            if (v < 2 || v > 3600) {
                devlogf(id, "mqtt_interval '%s' ignored (2..3600 s)", value);
            } else if (v != c.mqtt_interval) {
                c.mqtt_interval = (int32_t)v;
                saveConfig();
                devlogf(id, "MQTT interval set to %ld s", v);
            }
            updates++;
            return;
        }
        if (!strcmp(key, "pressure_delta")) {
            char buf[16];
            strlcpy(buf, value, sizeof(buf));
            for (char* q = buf; *q; q++) if (*q == ',') *q = '.';   // Accept "0,1" as well
            char* end = nullptr;
            float v = strtof(buf, &end);
            if (end == buf || !(v >= 0.0f && v <= 2.0f)) {
                devlogf(id, "pressure_delta '%s' ignored (0..2 bar)", value);
            } else if (v != c.pressure_delta) {
                c.pressure_delta = v;
                saveConfig();
                devlogf(id, "Pressure delta set to %.2f bar", v);
            }
            updates++;
            return;
        }
        if (!strcmp(key, "relief_auto")) {
            bool on = payloadOn(value);
            if (on != c.relief_auto) {
                c.relief_auto = on;
                if (!on && relief != R_IDLE) stopRelief("automatic switched off");
                saveConfig();
                evlog::add("Pumpe: Druckentlastung automatisch %s", on ? "an" : "aus");
            }
            updates++;
            return;
        }
        if (!strcmp(key, "relief_reset")) {
            if (relief == R_LOCKED) {
                relief = R_IDLE;
                openCount = 0;
                evlog::add("Pumpe: Druckentlastung entsperrt");
            }
            updates++;
            return;
        }
        if (!strcmp(key, "release")) {
            link.setReleased(payloadOn(value));
            updates++;
            return;
        }
        // Only the known MODE bits: 0x01 on/off, 0x60 pressure level (never 0 = invalid)
        uint8_t status = statusRaw & 0x61;
        if (!(status & 0x60)) status |= 0x20;
        if (!strcmp(key, "enable")) {
            status = payloadOn(value) ? (status | 0x01) : (status & ~0x01);
        } else if (!strcmp(key, "pressure_level")) {
            // Accepts "2" as well as "Stufe 2" (select option)
            size_t n = strlen(value);
            int level = n ? value[n - 1] - '0' : 0;
            if (level < 1 || level > 3) return;
            status = (status & ~0x60) | ((level & 0x03) << 5);
        } else {
            return;
        }
        if (!link.connected()) {
            devlogf(id, "Command ignored - pump not connected");
            updates++;   // Re-publish the real state so HA switches snap back
            return;
        }
        if (!hasData) {
            // Without a status frame the current level is unknown; a write could change it
            devlogf(id, "Command ignored - no status from the pump yet");
            updates++;
            return;
        }
        if (status != (statusRaw & 0x61) && writeStatus(status)) {
            applyStatus((statusRaw & ~0x61) | status);   // Optimistic; the next frame confirms
        }
        updates++;
    }

private:
    PumpCfg c;
    BleLink link;
    uint8_t layout = 0;    // Index into PUMP_LAYOUTS
    bool begun = false;
    char lastMac[18] = "";

    bool hasData = false;
    uint8_t statusRaw = 0;
    uint8_t pressureLevel = 0;
    bool pumpEnabled = false;
    bool running = false;
    float voltage = 0, current = 0, temperature = 0, pressure = 0, flow = 0;
    uint16_t dailyLiters = 0, totalLiters = 0;
    bool lastBit10 = false;        // Status bit 0x10, logged to check its meaning
    uint8_t lastIgnoredType = 0;   // Last non-status frame type that was logged
    uint8_t frameType = 0;         // Status frame type seen: 0x93 (ISP 15) or 0x45 (ISP 51)
    unsigned long lastFrame = 0;
    bool lastAvailable = false;
    bool lastRunning = false;
    uint32_t lastLinkChanges = 0;

    // Pressure alarm: 0 = OK, 1 = warning (warn1), 2 = alarm (warn2)
    uint8_t alarmLevel = 0;

    // Automatic pressure relief
    enum Relief : uint8_t { R_IDLE, R_OPEN, R_WAIT, R_LOCKED };
    Relief relief = R_IDLE;
    unsigned long reliefAt = 0;        // Valve opened / closed at
    bool blockedPump = false;          // The pump enable was taken away by the relief
    uint8_t openCount = 0;             // Openings in the current window
    unsigned long countWindowAt = 0;   // Start of the counting window
    char reliefErr[40] = "";
    float sentPressure = 0;            // Pressure of the last publish (for pressure_delta)
    unsigned long lastDeltaPush = 0;   // Last publish triggered by a pressure change

    static constexpr float ALARM_HYST = 0.05f;              // Alarm clears this far below its level
    static constexpr unsigned long RELIEF_WINDOW_MS = 600000UL;   // 10 min counting window
    static constexpr uint8_t RELIEF_MAX_OPENINGS = 3;       // More openings in the window: lock

    bool freshPressure() const {
        return hasData && link.connected() && millis() - lastFrame <= PUMP_OFFLINE_MS;
    }

    const char* alarmText() const {
        return alarmLevel == 2 ? "Alarm" : alarmLevel == 1 ? "Warnung" : "OK";
    }

    const char* reliefText() const {
        if (reliefErr[0]) return reliefErr;
        switch (relief) {
            case R_OPEN:   return "Ventil offen";
            case R_WAIT:   return "Ventil zu, Pumpe gesperrt";
            case R_LOCKED: return "Gesperrt - zu oft ausgelöst";
            default:       return c.relief_auto ? "Bereit" : "Aus";
        }
    }

    void updateAlarm() {
        if (!hasData) return;
        // Rise at the level, fall only ALARM_HYST below it
        uint8_t up = pressure >= c.warn2 ? 2 : pressure >= c.warn1 ? 1 : 0;
        uint8_t down = pressure >= c.warn2 - ALARM_HYST ? 2 : pressure >= c.warn1 - ALARM_HYST ? 1 : 0;
        uint8_t lvl = up > alarmLevel ? up : (down < alarmLevel ? down : alarmLevel);
        if (lvl != alarmLevel) {
            if (lvl > alarmLevel) evlog::add("Pumpe: Druck%s %.2f bar", lvl == 2 ? "alarm" : "warnung", pressure);
            devlogf(id, "Pressure alarm level %u -> %u at %.2f bar", alarmLevel, lvl, pressure);
            alarmLevel = lvl;
            updates++;
        }
    }

    // Shelly plugin that switches the drain valve, nullptr if missing
    Plugin* valvePlugin() {
        if (!c.valve_dev[0]) return nullptr;
        Plugin* p = pluginById(c.valve_dev);
        if (!p || !p->enabled || p->removed || strcmp(p->type, "shelly") != 0) return nullptr;
        return p;
    }

    void setValve(bool open) {
        Plugin* v = valvePlugin();
        if (!v) {
            strlcpy(reliefErr, "Ventil-Gerät fehlt", sizeof(reliefErr));
            devlogf(id, "Valve device '%s' not found or not a Shelly", c.valve_dev);
            return;
        }
        v->command("output", open ? "ON" : "OFF");
    }

    void setPumpEnable(bool on) {
        command("enable", on ? "ON" : "OFF");
    }

    // Close the valve right away and give the pump back if the relief took it
    void stopRelief(const char* why) {
        if (relief == R_OPEN) setValve(false);
        devlogf(id, "Relief stopped: %s", why);
        openCount = 0;   // Fresh start after switching the automatic off or a reset
        if (blockedPump && !freshPressure()) {
            // Pump not reachable: R_WAIT gives the enable back as soon as it is
            relief = R_WAIT;
            reliefAt = millis() - (unsigned long)c.relief_resume * 1000UL;
        } else {
            if (blockedPump) {
                blockedPump = false;
                setPumpEnable(true);
            }
            relief = R_IDLE;
        }
        updates++;
    }

    void runRelief() {
        unsigned long now = millis();
        switch (relief) {
            case R_IDLE: {
                if (!c.relief_auto) {
                    if (reliefErr[0]) { reliefErr[0] = '\0'; updates++; }
                    return;
                }
                if (!freshPressure() || pressure < c.relief_open) return;
                if (!valvePlugin()) {
                    if (!reliefErr[0]) {   // Log once, not on every frame
                        strlcpy(reliefErr, "Ventil-Gerät fehlt", sizeof(reliefErr));
                        devlogf(id, "Overpressure %.2f bar, but valve device '%s' is missing", pressure, c.valve_dev);
                        updates++;
                    }
                    return;
                }
                if (reliefErr[0]) reliefErr[0] = '\0';
                if (now - countWindowAt > RELIEF_WINDOW_MS) {
                    countWindowAt = now;
                    openCount = 0;
                }
                if (++openCount > RELIEF_MAX_OPENINGS) {
                    relief = R_LOCKED;
                    evlog::add("Pumpe: Druckentlastung gesperrt (zu oft in 10 min)");
                    updates++;
                    return;
                }
                if (pumpEnabled) {
                    blockedPump = true;
                    setPumpEnable(false);
                }
                setValve(true);
                evlog::add("Pumpe: Ablassventil auf bei %.2f bar", pressure);
                relief = R_OPEN;
                reliefAt = now;
                updates++;
                return;
            }
            case R_OPEN: {
                bool timeout = now - reliefAt >= (unsigned long)c.relief_max * 1000UL;
                bool lost = !freshPressure();
                if (!timeout && !lost && pressure >= c.relief_close) return;
                setValve(false);
                if (timeout) evlog::add("Pumpe: Ablassventil nach %ld s zwangsweise zu (%.2f bar)", (long)c.relief_max, pressure);
                else if (lost) evlog::add("Pumpe: Ablassventil zu - keine Druckwerte");
                else evlog::add("Pumpe: Ablassventil zu bei %.2f bar", pressure);
                relief = R_WAIT;
                reliefAt = now;
                updates++;
                return;
            }
            case R_WAIT: {
                if (now - reliefAt < (unsigned long)c.relief_resume * 1000UL) return;
                if (blockedPump) {
                    if (!freshPressure()) return;   // Give the enable back only with a working link
                    blockedPump = false;
                    setPumpEnable(true);
                }
                relief = R_IDLE;
                updates++;
                return;
            }
            case R_LOCKED:
                return;   // Until "relief_reset" or the automatic is switched off and on
        }
    }

    const char* stateText() {
        if (link.connected() && hasData && millis() - lastFrame > PUMP_OFFLINE_MS) return "Keine Daten";
        return link.state();
    }

    static uint16_t u16le(const uint8_t* d, size_t off) {
        return (uint16_t)d[off] | ((uint16_t)d[off + 1] << 8);
    }

    // Derived fields from the status byte (also used after an optimistic write)
    void applyStatus(uint8_t status) {
        statusRaw = status;
        pressureLevel = (status & 0x60) >> 5;
        pumpEnabled = (status & 0x01) != 0;
    }

    // Status frame: AA 93 (ISP 15) or AA 45 (ISP 51) <status> ... U16LE at 6 voltage, 8 current, 10 pressure raw (psi*10),
    // 12 temperature, 14 flow, 16 daily liters, 18 total liters
    void parseFrame(const uint8_t* d, size_t n) {
        // Only status frames: with the FFE1 layout notify and write share one characteristic,
        // other frames (e.g. acknowledgements) must not be taken as status
        // Status frame types: 93 = ISP 15, 45 = ISP 51 (TD5322A), same value layout
        bool known = n >= 20 && d[0] == 0xAA && (d[1] == 0x93 || d[1] == 0x45);
        if (!known) {
            if (n >= 2 && d[0] == 0xAA && d[1] != lastIgnoredType) {   // Log each type once
                lastIgnoredType = d[1];
                devlogf(id, "Frame type %02X ignored", d[1]);
            }
            return;
        }
        if (n >= 150) {
            uint8_t sum = 0;
            for (int i = 0; i < 149; i++) sum += d[i];
            if (sum != d[149]) {
                devlogf(id, "Status frame with wrong checksum ignored (%02X != %02X)", sum, d[149]);
                return;
            }
        }
        uint8_t oldStatus = statusRaw;
        bool hadData = hasData;
        if (d[1] != frameType) {
            frameType = d[1];
            devlogf(id, "Status frames of type %02X (%s)", frameType, frameType == 0x45 ? "ISP 51" : "ISP 15");
        }

        applyStatus(d[2]);

        // Measured values (little endian)
        voltage = u16le(d, 6) / 10.0f;
        current = u16le(d, 8) / 10.0f;
        pressure = u16le(d, 10) / 10.0f * 0.0689476f;   // psi x10 -> bar
        temperature = u16le(d, 12) / 10.0f;
        flow = u16le(d, 14) / 10.0f;
        dailyLiters = u16le(d, 16);
        totalLiters = u16le(d, 18);

        // Running: status bit 0x10 (confirmed on the ISP 51: 2D idle, 3D running).
        // Current / flow as a fallback for pumps that do not set the bit.
        bool bit10 = (d[2] & 0x10) != 0;
        running = bit10 || current > 0.2f || flow > 0.0f;
        if (bit10 != lastBit10 || !hadData) {
            lastBit10 = bit10;
            devlogf(id, "Status %02X: bit 0x10 %s, current %.1f A, flow %.1f l/min", d[2], bit10 ? "set" : "clear", current, flow);
        }

        lastFrame = millis();
        hasData = true;

        if (!hadData || oldStatus != statusRaw || lastRunning != running) {
            lastRunning = running;
            updates++;
        } else if (c.pressure_delta > 0 && fabsf(pressure - sentPressure) >= c.pressure_delta &&
                   millis() - lastDeltaPush >= 1000) {
            // Pressure moved by the configured step: publish now instead of waiting for the interval
            lastDeltaPush = millis();
            updates++;
        }
    }

    // 60 byte command frame, same layout as the Home Assistant integration
    bool writeStatus(uint8_t mode) {
        uint8_t cmd[60] = {0};
        cmd[0] = 0xAA;
        cmd[1] = 0x39;
        cmd[2] = mode;
        // Local time; fixed value if the clock is not set (no NTP)
        uint8_t minute = 0x22, hour = 0x12, weekday = 7;
        if (timeValid()) {
            time_t now = time(nullptr);
            struct tm t;
            localtime_r(&now, &t);
            minute = t.tm_min;
            hour = t.tm_hour;
            weekday = t.tm_wday == 0 ? 7 : t.tm_wday;   // tm: 0 = Sunday; pump: 1 = Monday .. 7 = Sunday
        }
        cmd[6] = minute;
        cmd[7] = hour;
        cmd[8] = weekday;
        uint8_t sum = 0;
        for (int i = 0; i < 59; i++) sum += cmd[i];
        cmd[59] = sum;
        // Kept in the event log (survives a restart), so a crash during the write shows up
        evlog::add("Pumpe: sende %s, Stufe %u", (mode & 0x01) ? "an" : "aus", (unsigned)((mode >> 5) & 0x03));
        bool ok = link.write(cmd, sizeof(cmd), true);
        devlogf(id, "Write mode 0x%02X (%s, level %u, time %02u:%02u day %u): %s", mode,
                (mode & 0x01) ? "on" : "off", (unsigned)((mode & 0x60) >> 5), hour, minute, weekday,
                ok ? "OK" : "FAILED");
        return ok;
    }
};

Plugin* createCaraWater(uint8_t index) {
    return new CaraWaterPlugin(index);
}

#endif // PLUGIN_CARAWATER