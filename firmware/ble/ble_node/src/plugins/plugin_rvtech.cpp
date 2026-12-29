// SPDX-License-Identifier: GPL-3.0-only AND MIT
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// Portions Copyright (c) 2026 C64Axel (MIT) - see firmware/ble/LICENSE-rvtech-MIT.
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Plugin "rvtech": RV Tech roof hatch / skylight motor control via BLE connection.
// Ported from the Home Assistant integration rvtech-hacs (https://github.com/C64Axel/rvtech-hacs):
//   ASCII over a BLE UART bridge (HM-10 module), characteristic FFE1 (notify + write)
//   send    "P_d=NNN\r\n"  target position (3 digits)
//   receive "P_a=NNN\r\n"  reported position (3 digits)
// Positions 0-100. Special codes:
//   101 = go to favourite position, 102 = vent ("Lüften", each press extends the vent time),
//   103 = store the current position as favourite.
// Rain, vent and favourite can be set to fixed positions in the settings (per hatch);
// 0 for vent / favourite keeps the hatch's own function (102 / 101).
// There is no stop command: sending "open" (100) or "close" (000) again while the hatch
// moves stops it (handled by the hatch itself).
// Pairing is only needed if the hatch asks for it (insufficient authentication on subscribe).

#include "../core/plugin.h"

#if PLUGIN_RVTECH

#include "../core/ble_link.h"
#include "../core/devlog.h"
#include <NimBLEDevice.h>

#define RV_MAX_POSITION 102   // Highest reported value (vent)
#define RV_CODE_FAV      101
#define RV_CODE_VENT     102
#define RV_CODE_FAV_SET  103
#define RV_SEND_RETRY_MS 1000

struct RvCfg {
    char mac[18];
    char pin[8];           // Optional pairing PIN (digits), empty = no pairing
    int32_t pos_rain;      // Position for "Regen" in %
    int32_t pos_vent;      // Position for "Lüften" in %, 0 = vent function of the hatch
    int32_t pos_fav;       // Position for "Favorit" in %, 0 = favourite stored in the hatch
};

#define RV_DEFAULT_RAIN 12

static const Field RV_FIELDS[] = {
    FLD_MAC(RvCfg, mac, "mac", "Hauben-MAC", "Über \"Suchen\" aus der Liste wählen"),
    FLD_TEXT(RvCfg, pin, "pin", "PIN", "Nur Ziffern (1-6, auch 000000). Leer lassen, wenn keine nötig ist. "
                                       "Kein anderes Gerät (Handy) darf gleichzeitig verbunden sein."),
    FLD_INT(RvCfg, pos_rain, "pos_rain", "Stellung Regen", "%", 1, 100, "Standard 12 %"),
    FLD_INT(RvCfg, pos_vent, "pos_vent", "Stellung Lüften", "%", 0, 100,
            "0 = Lüften-Funktion der Haube (jedes Drücken verlängert die Lüftzeit)"),
    FLD_INT(RvCfg, pos_fav, "pos_fav", "Stellung Favorit", "%", 0, 100,
            "0 = in der Haube gespeicherter Favorit (\"Favorit speichern\")"),
};

// Presets: key, name, value (same telegrams as the HA integration)
struct RvPreset {
    const char* key;
    const char* name;
    int value;
};
static const RvPreset RV_PRESETS[] = {
    {"auf", "Auf", 100},
    {"zu", "Zu", 0},
    {"regen", "Regen", RV_DEFAULT_RAIN},   // Value from the settings, see presetValue()
    {"lueften", "Lüften", RV_CODE_VENT},
    {"fav", "Favorit", RV_CODE_FAV},
    {"fav_set", "Favorit speichern", RV_CODE_FAV_SET},
    {"stop", "Stopp", -2},   // Repeats the running open / close command
};

static const Entity RV_ENTITIES[] = {
    {E_COVER,  "cover",     nullptr,         nullptr, "window",          nullptr,       nullptr, 0, nullptr},
    {E_BUTTON, "auf",       "Auf",           nullptr, nullptr,           nullptr,       "mdi:window-open", 0, nullptr},
    {E_BUTTON, "zu",        "Zu",            nullptr, nullptr,           nullptr,       "mdi:window-closed", 0, nullptr},
    {E_BUTTON, "regen",     "Regen",         nullptr, nullptr,           nullptr,       "mdi:weather-rainy", 0, nullptr},
    {E_BUTTON, "lueften",   "Lüften",        nullptr, nullptr,           nullptr,       "mdi:fan", 0, nullptr},
    {E_BUTTON, "fav",       "Favorit",       nullptr, nullptr,           nullptr,       "mdi:star", 0, nullptr},
    {E_BUTTON, "fav_set",   "Favorit speichern", nullptr, nullptr,       nullptr,       "mdi:star-plus", EF_CONFIG, nullptr},
    {E_BUTTON, "stop",      "Stopp",         nullptr, nullptr,           nullptr,       "mdi:stop", 0, nullptr},
    {E_SENSOR, "reported",  "Position (gemeldet)", nullptr, nullptr,     nullptr,       "mdi:numeric", EF_DIAG | EF_HIDDEN, nullptr},
    {E_BINARY, "connected", "Verbindung",    nullptr, "connectivity",    nullptr,       nullptr, EF_DIAG | EF_ALWAYS, nullptr},
    {E_SENSOR, "rssi",      "Signalstärke",  "dBm",   "signal_strength", "measurement", nullptr, EF_DIAG | EF_HIDDEN | EF_ALWAYS, nullptr},
    {E_SENSOR, "state",     "Status",        nullptr, nullptr,           nullptr,       "mdi:bluetooth-connect", EF_DIAG | EF_ALWAYS, nullptr},
    {E_SWITCH, "release",   "Bluetooth für App freigeben", nullptr, nullptr, nullptr,   "mdi:bluetooth-off", EF_CONFIG | EF_ALWAYS, nullptr},
};

class RvTechPlugin : public Plugin {
public:
    explicit RvTechPlugin(uint8_t index) : Plugin("rvtech", "RV Tech Dachhaube", "Dachhaube", index) {}

    size_t fields(const Field*& out) override {
        out = RV_FIELDS;
        return sizeof(RV_FIELDS) / sizeof(RV_FIELDS[0]);
    }
    void* cfg() override { return &c; }
    void setDefaults() override {
        memset(&c, 0, sizeof(c));
        c.pos_rain = RV_DEFAULT_RAIN;
    }
    void onConfigChanged() override {
        pinValue = blePinParse(c.pin);
        if (strcmp(c.mac, lastMac) != 0) {
            strlcpy(lastMac, c.mac, sizeof(lastMac));
            position = -1;
            target = -1;
            updates++;
        }
        if (begun) link.setTarget(c.mac, pinValue);
    }

    uint8_t bleUse() const override { return BLE_LINK; }
    const char* bleAddress() const override { return c.mac; }
    
    // Check BLE UUID advertising candidate (looking for UART service FFE0)
    bool bleCandidate(int32_t company, const char* uuid, const char* name) const override {
        return strstr(uuid, "ffe0") != nullptr;
    }
    
    // Update RSSI from advertising packets even when disconnected
    void onAdvertisement(const NimBLEAdvertisedDevice* dev, const char* addr) override {
        if (c.mac[0] && strcmp(addr, c.mac) == 0) advRssi = dev->getRSSI();
    }
    const char* manufacturer() const override { return "RV Tech"; }

    void begin() override {
        // Initialize BLE link using Service FFE0 and Characteristic FFE1
        link.begin(id, RVTECH_SERVICE_UUID, RVTECH_CHAR_UUID, RVTECH_CHAR_UUID);
        begun = true;
        link.setTarget(c.mac, pinValue);
    }

    void loop() override {
        link.loop();

        // Connection state changed: publish at once (status, availability) and start
        // with an empty telegram buffer
        if (link.changes != lastLinkChanges) {
            lastLinkChanges = link.changes;
            rxLen = 0;
            updates++;
        }
        // Clear RX buffer when disconnected to prevent stale fragments
        if (!link.connected()) {
            rxLen = 0;
        }

        // Process incoming BLE UART packets from ESP32 BLE task
        BlePacket pkt;
        while (link.receive(pkt)) feed(pkt.data, pkt.len);

        // Reset target position state if timeout reached
        if (target >= 0 && millis() - targetSince > RVTECH_TARGET_TIMEOUT_MS) {
            target = -1;
            updates++;
        }

        // Retry or queue outgoing write commands over BLE
        if (sendValue >= 0) {
            if (link.canWrite() && millis() >= sendNotBefore) {
                if (writeValue(sendValue)) {
                    lastCmd = sendValue;
                    // Favourite: target position unknown; store: hatch does not move
                    if (sendValue == RV_CODE_FAV || sendValue == RV_CODE_FAV_SET) {
                        target = -1;
                        updates++;
                    } else {
                        setTarget(sendValue);
                    }
                    sendValue = -1;
                } else if (++sendAttempts >= 2) {
                    devlogf(id, "Sending %d failed", sendValue);
                    sendValue = -1;
                } else {
                    sendNotBefore = millis() + RV_SEND_RETRY_MS;
                }
            } else if (millis() - sendQueued > RVTECH_SEND_WAIT_MS) {
                devlogf(id, "Not connected - command %d dropped", sendValue);
                sendValue = -1;
                updates++;
            }
        }

        // Position changed while moving: publish at most every RVTECH_POS_MIN_MS
        if (posPending && millis() - lastPosPublish >= RVTECH_POS_MIN_MS) publishPosition();

        // RSSI only triggers an extra publish on a big jump; small changes go out
        // with the periodic publish (MQTT_RVTECH_MS)
        int rssi = link.connected() ? link.rssi() : advRssi;
        if (rssi && abs(rssi - lastRssi) >= RVTECH_RSSI_DELTA &&
            millis() - lastRssiPublish > RVTECH_RSSI_MIN_MS) {
            lastRssi = rssi;
            lastRssiPublish = millis();
            updates++;
        }
    }

    bool missPaused() override { return link.released(); }   // released for the phone app

    bool available() override {
        return link.connected();
    }

    void live(JsonObject o) override {
        o["state"] = link.state();
        o["ok"] = link.connected();
        JsonObject g = o["gauge"].to<JsonObject>();
        if (position >= 0) g["v"] = displayPosition();
        else g["v"] = nullptr;
        g["unit"] = "%";
        static const char* const LABELS[][2] = {
            {"open", "Offen"}, {"closed", "Geschlossen"}, {"opening", "Öffnet..."}, {"closing", "Schließt..."},
        };
        const char* st = coverState();
        g["label"] = position == RV_MAX_POSITION ? "Lüften" : "Unbekannt";
        for (const auto& l : LABELS) if (!strcmp(st, l[0]) && position != RV_MAX_POSITION) g["label"] = l[1];
        liveRowNum(o, "Gemeldet", position >= 0 ? (float)position : NAN, 0, "");
        liveRowNum(o, "Ziel", target >= 0 ? (float)target : NAN, 0, "");
        int rssi = link.connected() ? link.rssi() : advRssi;
        liveRowNum(o, "Bluetooth", rssi ? (float)rssi : NAN, 0, "dBm");

        JsonObject b = liveCtrl(o, "buttons", "preset", nullptr);
        JsonArray arr = b["b"].to<JsonArray>();
        for (const RvPreset& p : RV_PRESETS) {
            // "Favorit speichern" only makes sense while the hatch's own favourite is used
            if (!strcmp(p.key, "fav_set") && c.pos_fav > 0) continue;
            JsonArray x = arr.add<JsonArray>();
            x.add(p.key);
            int v = presetValue(p);
            if (v >= 0 && v <= 100 && strcmp(p.key, "auf") && strcmp(p.key, "zu")) {
                char lbl[32];
                snprintf(lbl, sizeof(lbl), "%s (%d %%)", p.name, v);
                x.add(String(lbl));
            } else {
                x.add(p.name);
            }
        }
        JsonObject s = liveCtrl(o, "slider", "cover_position", "Position");
        s["min"] = 0;
        s["max"] = 100;
        s["v"] = position >= 0 ? displayPosition() : 0;
        if (link.lastError()) liveRowText(o, "Letzter BT-Fehler", link.lastErrorText());
        liveCtrl(o, "switch", "release", "Bluetooth für App freigeben")["v"] = link.released();
    }

    size_t entities(const Entity*& out) override {
        out = RV_ENTITIES;
        return sizeof(RV_ENTITIES) / sizeof(RV_ENTITIES[0]);
    }
    bool entityActive(const Entity& e) override {
        return strcmp(e.key, "fav_set") != 0 || c.pos_fav == 0;
    }
    uint32_t publishIntervalMs() const override { return MQTT_RVTECH_MS; }

    void publish(MqttOut& out) override {
        posPending = false;
        lastPosPublish = millis();
        int r = link.connected() ? link.rssi() : advRssi;
        if (r) lastRssi = r;
        out.text("state", link.state());
        out.onoff("connected", link.connected());
        out.onoff("release", link.released());
        int rssi = link.connected() ? link.rssi() : advRssi;
        if (rssi) out.integer("rssi", rssi);
        if (position < 0) return;
        out.text("cover", coverState());
        out.integer("cover_position", displayPosition());
        out.integer("reported", position);
    }

    void command(const char* key, const char* value) override {
        int v = -1;
        if (!strcmp(key, "release")) {
            link.setReleased(payloadOn(value));
            updates++;
            return;
        } else if (!strcmp(key, "cover")) {
            if (!strcasecmp(value, "OPEN")) v = 100;
            else if (!strcasecmp(value, "CLOSE")) v = 0;
            else if (!strcasecmp(value, "STOP")) key = "stop";
        } else if (!strcmp(key, "cover_position")) {
            char* end;
            long x = strtol(value, &end, 10);
            if (end != value && x >= 0 && x <= 100) v = (int)x;
        } else if (!strcmp(key, "preset")) {
            key = value;   // Web UI: preset key as value
        }
        for (const RvPreset& p : RV_PRESETS) {
            if (!strcmp(key, p.key)) v = presetValue(p);
        }
        if (v == -2) {
            // Stop: the hatch stops when the running open / close command arrives again.
            // Moves to other positions (slider, favourite) have no known stop.
            if (lastCmd == 100 || lastCmd == 0) {
                devlogf(id, "Stop: repeat %d", lastCmd);
                v = lastCmd;
            } else {
                devlogf(id, "Stop only possible while opening / closing with Auf / Zu");
                return;
            }
        }
        if (v < 0 || v > RV_CODE_FAV_SET) return;
        // Queue target value to be transmitted inside loop()
        sendValue = v;
        sendAttempts = 0;
        sendQueued = millis();
        sendNotBefore = 0;
    }

private:
    RvCfg c;
    BleLink link;
    bool begun = false;
    char lastMac[18] = "";
    int32_t pinValue = BLE_NO_PIN;
    uint32_t lastLinkChanges = 0;

    int position = -1;               // Reported position (0-102), -1 = unknown
    int target = -1;                 // Sent target while moving, -1 = none
    unsigned long targetSince = 0;
    volatile int advRssi = 0;
    int lastRssi = 0;
    unsigned long lastRssiPublish = 0;
    bool posPending = false;         // Position changed, publish still due (rate limit)
    unsigned long lastPosPublish = 0;

    int sendValue = -1;
    int lastCmd = -1;                // Last code sent (for stop)
    uint8_t sendAttempts = 0;
    unsigned long sendQueued = 0;
    unsigned long sendNotBefore = 0;

    // Buffer for assembling fragmented UART ASCII telegrams from ESP32 BLE link
    char rx[32];
    size_t rxLen = 0;

    // Value sent for a preset: rain / vent / favourite from the settings if set
    int presetValue(const RvPreset& p) const {
        if (!strcmp(p.key, "regen")) return c.pos_rain >= 1 && c.pos_rain <= 100 ? c.pos_rain : RV_DEFAULT_RAIN;
        if (!strcmp(p.key, "lueften") && c.pos_vent > 0 && c.pos_vent <= 100) return c.pos_vent;
        if (!strcmp(p.key, "fav") && c.pos_fav > 0 && c.pos_fav <= 100) return c.pos_fav;
        return p.value;
    }

    // Cap position display at 100% (preset 102 represents "vent" state)
    int displayPosition() const { return position > 100 ? 100 : position; }

    const char* coverState() const {
        if (position < 0) return "unbekannt";
        if (target >= 0 && position < target) return "opening";
        if (target >= 0 && position > target) return "closing";
        return position == 0 ? "closed" : "open";
    }

    void setTarget(int t) {
        target = t;
        targetSince = millis();
        updates++;
    }

    // Format target command into ASCII payload "P_d=NNN\r\n" and send via BLE UART
    bool writeValue(int v) {
        char buf[12];
        snprintf(buf, sizeof(buf), "P_d=%03d\r\n", v);
        bool ok = link.write(buf, true);   // Write with response
        devlogf(id, "Send %d: %s", v, ok ? "OK" : "FAILED");
        return ok;
    }

    void publishPosition() {
        posPending = false;
        lastPosPublish = millis();
        updates++;
    }

    // The hatch repeats its position telegram: only changes count. While moving,
    // intermediate positions are rate limited; reaching the target goes out at once.
    void onPosition(int pos) {
        if (pos == position) return;
        position = pos;
        if (target >= 0 && pos == target) {
            target = -1;
            publishPosition();
        } else if (millis() - lastPosPublish >= RVTECH_POS_MIN_MS) {
            publishPosition();
        } else {
            posPending = true;
        }
    }

    // Reassemble incoming BLE byte stream and parse "P_a=NNN\r\n" status telegrams
    void feed(const uint8_t* d, size_t n) {
        for (size_t i = 0; i < n; i++) {
            // Prevent buffer overflow while preserving room for null terminator
            if (rxLen >= sizeof(rx) - 1) {
                memmove(rx, rx + 1, sizeof(rx) - 2);
                rxLen = sizeof(rx) - 2;
            }
            if (d[i] == 0) continue;   // A zero byte would end the string search early
            rx[rxLen++] = (char)d[i];
            rx[rxLen] = '\0';

            // Scan buffer for line end indicator "\r\n"
            char* lineEnd = strstr(rx, "\r\n");
            if (lineEnd) {
                // Use the LAST "P_a=" before the line end: a cut-off fragment in front of
                // a complete telegram (e.g. "P_a=0P_a=050\r\n") must not hide it
                char* match = nullptr;
                for (char* m = strstr(rx, "P_a="); m && m < lineEnd; m = strstr(m + 1, "P_a=")) match = m;
                if (match && (lineEnd - match) == 7 &&
                    isdigit((unsigned char)match[4]) &&
                    isdigit((unsigned char)match[5]) &&
                    isdigit((unsigned char)match[6])) {
                    int v = (match[4] - '0') * 100 + (match[5] - '0') * 10 + (match[6] - '0');
                    if (v <= RV_MAX_POSITION) {
                        onPosition(v);
                    } else {
                        devlogf(id, "Invalid position %d ignored", v);
                    }
                }
                // Shift processed line out of buffer
                size_t processed = (lineEnd + 2) - rx;
                memmove(rx, rx + processed, rxLen - processed);
                rxLen -= processed;
            }
        }
    }
};

Plugin* createRvTech(uint8_t index) {
    return new RvTechPlugin(index);
}

#endif // PLUGIN_RVTECH
