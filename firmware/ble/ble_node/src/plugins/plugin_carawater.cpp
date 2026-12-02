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
};

static const Field PUMP_FIELDS[] = {
    FLD_MAC(PumpCfg, mac, "mac", "Pumpen-MAC", "Über \"Suchen\" aus der Liste wählen"),
    FLD_TEXT(PumpCfg, model, "model", "Modell", "Nur Anzeige in Home Assistant, z. B. ISP 15"),
    FLD_INT(PumpCfg, mqtt_interval, "mqtt_interval", "MQTT-Intervall", "s", 2, 3600,
            "Alle Werte regelmäßig senden, Standard 10 s"),
    FLD_FLOAT(PumpCfg, pressure_delta, "pressure_delta", "Druck sofort senden ab", "bar", 0, 2, 0.05f,
              "Druckänderung, die sofort gesendet wird (höchstens 1× pro Sekunde); 0 = nur im Intervall"),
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
    }
    void onConfigChanged() override {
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
        }
        liveRowNum(o, "Bluetooth", link.connected() ? (float)link.rssi() : NAN, 0, "dBm");
        if (hasData) {
            liveCtrl(o, "switch", "enable", "Pumpenfreigabe")["v"] = pumpEnabled;
            JsonObject s = liveCtrl(o, "select", "pressure_level", "Konstantdruck");
            s["o"] = "Stufe 1|Stufe 2|Stufe 3";
            s["v"] = pressureLevel >= 1 && pressureLevel <= 3 ? pressureLevel - 1 : 0;
        }
        if (link.lastError()) liveRowText(o, "Letzter BT-Fehler", link.lastErrorText());
        liveCtrl(o, "switch", "release", "Bluetooth für App freigeben")["v"] = link.released();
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
    float sentPressure = 0;            // Pressure of the last publish (for pressure_delta)
    unsigned long lastDeltaPush = 0;   // Last publish triggered by a pressure change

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