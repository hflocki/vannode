// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Plugin "ruuvi": RuuviTag environment sensors (data formats 5 and 3), passive BLE
// advertising. Only the MAC is set. Decoding in ruuvi_decode.h (host test in firmware/ble/tests).

#include "../core/plugin.h"

#if PLUGIN_RUUVI

#include "../core/util.h"
#include "ruuvi_decode.h"
#include <NimBLEDevice.h>

struct RuuviCfg {
    char mac[18];
    float temp_offset;   // calibration, added to the measured value
    float hum_offset;
};

static const Field RUUVI_FIELDS[] = {
    FLD_MAC(RuuviCfg, mac, "mac", "Sensor-MAC", "Über \"Suchen\" aus der Liste wählen (Name Ruuvi XXXX)"),
    FLD_FLOAT(RuuviCfg, temp_offset, "temp_offset", "Korrektur Temperatur", "°C", -10, 10, 0.1f,
              "Wird zum Messwert addiert, z. B. -0,5"),
    FLD_FLOAT(RuuviCfg, hum_offset, "hum_offset", "Korrektur Luftfeuchte", "%", -20, 20, 0.5f, nullptr),
};

static const Entity RUUVI_ENTITIES[] = {
    {E_SENSOR, "temperature", "Temperatur", "°C", "temperature", "measurement", nullptr, 0, nullptr},
    {E_SENSOR, "humidity", "Luftfeuchte", "%", "humidity", "measurement", nullptr, 0, nullptr},
    {E_SENSOR, "pressure", "Luftdruck", "hPa", "atmospheric_pressure", "measurement", nullptr, 0, nullptr},
    {E_SENSOR, "battery_voltage", "Batteriespannung", "V", "voltage", "measurement", nullptr, EF_DIAG, nullptr},
    {E_SENSOR, "movement", "Bewegungszähler", nullptr, nullptr, "measurement", "mdi:run", EF_DIAG | EF_HIDDEN, nullptr},
    {E_SENSOR, "rssi", "Bluetooth Signal", "dBm", "signal_strength", "measurement", "mdi:bluetooth", EF_DIAG | EF_HIDDEN, nullptr},
};

class RuuviPlugin : public Plugin {
public:
    explicit RuuviPlugin(uint8_t index) : Plugin("ruuvi", "Thermometer Ruuvi", "Thermometer", index) {
        portMUX_INITIALIZE(&mux);
        memset(&c, 0, sizeof(c));
    }

    size_t fields(const Field*& out) override {
        out = RUUVI_FIELDS;
        return sizeof(RUUVI_FIELDS) / sizeof(RUUVI_FIELDS[0]);
    }
    void* cfg() override { return &c; }
    void setDefaults() override { memset(&c, 0, sizeof(c)); }
    void onConfigChanged() override {
        if (strcmp(c.mac, lastMac) != 0) {
            strlcpy(lastMac, c.mac, sizeof(lastMac));
            hasData = false;
        }
        updates++;
    }
    const char* manufacturer() const override { return "Ruuvi"; }
    const char* model() const override { return hasData ? (cur.format == 5 ? "RuuviTag (Format 5)" : "RuuviTag (Format 3)") : typeName; }

    uint8_t bleUse() const override { return BLE_PASSIVE; }
    const char* bleAddress() const override { return c.mac; }
    bool bleCandidate(int32_t company, const char* uuid, const char* name) const override {
        (void)uuid;
        return company == RUUVI_CID || (name && containsIgnoreCase(name, "Ruuvi"));
    }

    // NimBLE host task: decode (cheap, no allocation) and hand the result to loop()
    void onAdvertisement(const NimBLEAdvertisedDevice* dev, const char* addr) override {
        if (c.mac[0] == '\0' || strcmp(addr, c.mac) != 0) return;
        for (uint8_t i = 0; i < dev->getManufacturerDataCount(); i++) {
            std::string m = dev->getManufacturerData(i);
            if (m.size() < 2) continue;
            int32_t cid = (uint8_t)m[0] | ((uint8_t)m[1] << 8);
            RuuviReading r;
            if (!ruuviDecode(cid, (const uint8_t*)m.data() + 2, m.size() - 2, r)) continue;
            portENTER_CRITICAL(&mux);
            next = r;
            nextRssi = dev->getRSSI();
            pending = true;
            portEXIT_CRITICAL(&mux);
            return;
        }
    }

    void loop() override {
        bool have = false;
        RuuviReading r;
        int rs = 0;
        portENTER_CRITICAL(&mux);
        if (pending) {
            r = next;
            rs = nextRssi;
            pending = false;
            have = true;
        }
        portEXIT_CRITICAL(&mux);

        if (have) {
            float t = isnan(r.temperature) ? NAN : r.temperature + c.temp_offset;
            float h = isnan(r.humidity) ? NAN : constrain(r.humidity + c.hum_offset, 0.0f, 100.0f);
            // Publish right away when a shown value changes (0.1 °C, 1 %, 1 hPa, movement)
            bool changed = !hasData || diff(t, temp, 0.05f) || diff(h, hum, 0.5f) ||
                           diff(r.pressure, cur.pressure, 0.5f) || r.movement != cur.movement;
            cur = r;
            temp = t;
            hum = h;
            rssi = rs;
            hasData = true;
            lastUpdate = millis();
            if (changed) updates++;
        }

        bool avail = available();
        if (avail != lastAvail) {
            lastAvail = avail;
            updates++;
        }
    }

    bool available() override {
        return hasData && millis() - lastUpdate <= RUUVI_TIMEOUT_MS;
    }

    void live(JsonObject o) override {
        o["state"] = c.mac[0] == '\0' ? "Kein Sensor" : !hasData ? "Warte auf Daten" : available() ? "OK" : "Keine Daten";
        o["ok"] = available();
        liveRowNum(o, "Temperatur", hasData ? temp : NAN, 1, "°C");
        liveRowNum(o, "Luftfeuchte", hasData ? hum : NAN, 0, "%");
        liveRowNum(o, "Luftdruck", hasData ? cur.pressure : NAN, 0, "hPa");
        liveRowNum(o, "Batterie", hasData ? cur.battery : NAN, 2, "V");
        if (hasData && cur.movement >= 0) liveRowNum(o, "Bewegungen", (float)cur.movement, 0, nullptr);
        liveRowNum(o, "Bluetooth", hasData ? (float)rssi : NAN, 0, "dBm");
        liveRowNum(o, "Alter", hasData ? (millis() - lastUpdate) / 1000.0f : NAN, 0, "s");
    }

    size_t entities(const Entity*& out) override {
        out = RUUVI_ENTITIES;
        return sizeof(RUUVI_ENTITIES) / sizeof(RUUVI_ENTITIES[0]);
    }
    uint32_t publishIntervalMs() const override { return MQTT_RUUVI_MS; }

    void publish(MqttOut& out) override {
        if (!hasData) return;
        if (!isnan(temp)) out.num("temperature", temp, 1);
        if (!isnan(hum)) out.num("humidity", hum, 1);
        if (!isnan(cur.pressure)) out.num("pressure", cur.pressure, 1);
        if (!isnan(cur.battery)) out.num("battery_voltage", cur.battery, 2);
        if (cur.movement >= 0) out.integer("movement", cur.movement);
        out.integer("rssi", rssi);
    }

private:
    static bool diff(float a, float b, float step) {
        if (isnan(a) || isnan(b)) return isnan(a) != isnan(b);
        return fabsf(a - b) >= step;
    }

    RuuviCfg c;
    char lastMac[18] = "";

    portMUX_TYPE mux;
    RuuviReading next = {NAN, NAN, NAN, NAN, -1, 0};
    int nextRssi = 0;
    bool pending = false;

    RuuviReading cur = {NAN, NAN, NAN, NAN, -1, 0};
    float temp = NAN, hum = NAN;
    int rssi = 0;
    bool hasData = false;
    bool lastAvail = false;
    unsigned long lastUpdate = 0;
};

Plugin* createRuuvi(uint8_t index) {
    return new RuuviPlugin(index);
}

#endif // PLUGIN_RUUVI
