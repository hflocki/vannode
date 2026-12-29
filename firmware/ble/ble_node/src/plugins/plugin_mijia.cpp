// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Plugin "mijia": Xiaomi thermo-hygrometers (LYWSD03MMC, MHO-C401, XMWSDJ04MMC ...), passive
// BLE. Original firmware: encrypted MiBeacon, needs the bindkey. Custom firmware pvvx / ATC:
// format 181A without key (or MiBeacon in pvvx "Mi" mode). Decoding in mijia_decode.h (host
// test in firmware/ble/tests). For pvvx in BTHome mode use the plugin "bthome".

#include "../core/plugin.h"

#if PLUGIN_MIJIA

#include "../core/util.h"
#include "bthome_crypt.h"   // MAC / key parsing helpers
#include "mijia_decode.h"
#include <mbedtls/aes.h>
#include <NimBLEDevice.h>

struct MijiaCfg {
    char mac[18];
    char key[33];        // bindkey, 32 hex digits; empty for custom firmware
    float temp_offset;   // calibration, added to the measured value
    float hum_offset;
};

static const Field MIJIA_FIELDS[] = {
    FLD_MAC(MijiaCfg, mac, "mac", "Sensor-MAC", "Über \"Suchen\" aus der Liste wählen (passt: Dienst FE95 oder 181A)"),
    FLD_TEXT(MijiaCfg, key, "key", "Bindkey (nur Original-Firmware)",
             "32 Zeichen (Hex) aus dem Telink-Flasher (Do Activation). Leer bei pvvx-/ATC-Firmware"),
    FLD_FLOAT(MijiaCfg, temp_offset, "temp_offset", "Korrektur Temperatur", "°C", -10, 10, 0.1f,
              "Wird zum Messwert addiert, z. B. -0,5"),
    FLD_FLOAT(MijiaCfg, hum_offset, "hum_offset", "Korrektur Luftfeuchte", "%", -20, 20, 0.5f, nullptr),
};

static const Entity MIJIA_ENTITIES[] = {
    {E_SENSOR, "temperature", "Temperatur", "°C", "temperature", "measurement", nullptr, 0, nullptr},
    {E_SENSOR, "humidity", "Luftfeuchte", "%", "humidity", "measurement", nullptr, 0, nullptr},
    {E_SENSOR, "battery", "Batterie", "%", "battery", "measurement", nullptr, EF_DIAG, nullptr},
    {E_SENSOR, "rssi", "Bluetooth Signal", "dBm", "signal_strength", "measurement", "mdi:bluetooth", EF_DIAG | EF_HIDDEN, nullptr},
};

#define MI_SRC_FE95 1
#define MI_SRC_181A 2

class MijiaPlugin : public Plugin {
public:
    explicit MijiaPlugin(uint8_t index) : Plugin("mijia", "Thermometer Xiaomi", "Thermometer", index) {
        portMUX_INITIALIZE(&mux);
        mbedtls_aes_init(&aes);
        memset(&c, 0, sizeof(c));
    }

    size_t fields(const Field*& out) override {
        out = MIJIA_FIELDS;
        return sizeof(MIJIA_FIELDS) / sizeof(MIJIA_FIELDS[0]);
    }
    void* cfg() override { return &c; }
    void setDefaults() override { memset(&c, 0, sizeof(c)); }
    void onConfigChanged() override {
        if (strcmp(c.mac, lastMac) != 0) {
            strlcpy(lastMac, c.mac, sizeof(lastMac));
            hasData = false;
            have = 0;
        }
        uint8_t k[16];
        keyOk = bthKeyBytes(c.key, k) && mbedtls_aes_setkey_enc(&aes, k, 128) == 0;
        macOk = bthMacBytes(c.mac, macBytes);
        result = MI_OK;
        haveCnt = false;
        updates++;
    }
    const char* manufacturer() const override { return "Xiaomi"; }
    const char* model() const override {
        const char* m = miModel(productId);
        return m ? m : typeName;
    }

    uint8_t bleUse() const override { return BLE_PASSIVE; }
    const char* bleAddress() const override { return c.mac; }
    bool bleCandidate(int32_t, const char* uuid, const char*) const override {
        return uuid && (containsIgnoreCase(uuid, "fe95") || containsIgnoreCase(uuid, "181a"));
    }

    // NimBLE host task: copy the payload, decoding (and decryption) happens in loop()
    void onAdvertisement(const NimBLEAdvertisedDevice* dev, const char* addr) override {
        if (c.mac[0] == '\0' || strcmp(addr, c.mac) != 0) return;
        uint8_t src = MI_SRC_FE95;
        std::string p = dev->getServiceData(NimBLEUUID((uint16_t)0xFE95));
        if (p.empty()) {
            src = MI_SRC_181A;
            p = dev->getServiceData(NimBLEUUID((uint16_t)0x181A));
        }
        if (p.empty() || p.size() > BLE_RAW_MAX) return;
        portENTER_CRITICAL(&mux);
        memcpy(buf, p.data(), p.size());
        bufLen = p.size();
        bufSrc = src;
        bufRssi = dev->getRSSI();
        pending = true;
        portEXIT_CRITICAL(&mux);
    }

    void loop() override {
        uint8_t d[BLE_RAW_MAX];
        size_t n = 0;
        uint8_t src = 0;
        bool got = false;
        portENTER_CRITICAL(&mux);
        if (pending) {
            memcpy(d, buf, bufLen);
            n = bufLen;
            src = bufSrc;
            rssi = bufRssi;
            pending = false;
            got = true;
        }
        portEXIT_CRITICAL(&mux);
        if (got) handle(src, d, n);

        bool avail = available();
        if (avail != lastAvail) {
            lastAvail = avail;
            updates++;
        }
    }

    bool available() override {
        return hasData && millis() - lastUpdate <= MIJIA_TIMEOUT_MS;
    }

    void live(JsonObject o) override {
        const char* st = c.mac[0] == '\0'          ? "Kein Sensor"
                         : result == MI_ENCRYPTED  ? (c.key[0] ? "Bindkey ungültig (32 Hex-Zeichen)" : "Verschlüsselt: Bindkey fehlt")
                         : result == MI_BAD_KEY    ? "Falscher Bindkey"
                         : result == MI_OLD_CRYPT  ? "Alte Verschlüsselung: pvvx-Firmware flashen"
                         : !hasData                ? "Warte auf Daten"
                         : available()             ? "OK"
                                                   : "Keine Daten";
        o["state"] = st;
        o["ok"] = available();
        liveRowNum(o, "Temperatur", (have & MI_HAS_TEMP) ? temp : NAN, 1, "°C");
        liveRowNum(o, "Luftfeuchte", (have & MI_HAS_HUM) ? hum : NAN, 0, "%");
        liveRowNum(o, "Batterie", (have & MI_HAS_BATT) ? (float)batt : NAN, 0, "%");
        if (have & MI_HAS_MV) liveRowNum(o, "Batteriespannung", battMv / 1000.0f, 2, "V");
        if (hasData) {
            const char* m = miModel(productId);
            if (m) liveRowText(o, "Modell", m);
            liveRowText(o, "Format", format);
        }
        liveRowNum(o, "Bluetooth", hasData ? (float)rssi : NAN, 0, "dBm");
        liveRowNum(o, "Alter", hasData ? (millis() - lastUpdate) / 1000.0f : NAN, 0, "s");
    }

    size_t entities(const Entity*& out) override {
        out = MIJIA_ENTITIES;
        return sizeof(MIJIA_ENTITIES) / sizeof(MIJIA_ENTITIES[0]);
    }
    uint32_t publishIntervalMs() const override { return MQTT_MIJIA_MS; }

    void publish(MqttOut& out) override {
        if (!hasData) return;
        if (have & MI_HAS_TEMP) out.num("temperature", temp, 1);
        if (have & MI_HAS_HUM) out.num("humidity", hum, 1);
        if (have & MI_HAS_BATT) out.integer("battery", batt);
        out.integer("rssi", rssi);
    }

private:
    MijiaCfg c;
    char lastMac[18] = "";

    portMUX_TYPE mux;
    uint8_t buf[BLE_RAW_MAX];
    size_t bufLen = 0;
    uint8_t bufSrc = 0;
    int bufRssi = 0;
    bool pending = false;

    mbedtls_aes_context aes;
    bool keyOk = false, macOk = false, haveCnt = false;
    uint8_t macBytes[6] = {0};
    uint32_t lastCnt = 0;
    unsigned long lastCntAt = 0;
    MiResult result = MI_OK;

    // The original firmware sends temperature, humidity and battery in separate packets
    uint8_t have = 0;
    float temp = NAN, hum = NAN;
    int batt = 0, battMv = 0;
    uint16_t productId = 0;
    const char* format = "";
    int rssi = 0;
    bool hasData = false;
    bool lastAvail = false;
    unsigned long lastUpdate = 0;

    static void aesBlock(void* ctx, const uint8_t in[16], uint8_t out[16]) {
        mbedtls_aes_crypt_ecb((mbedtls_aes_context*)ctx, MBEDTLS_AES_ENCRYPT, in, out);
    }

    void handle(uint8_t src, const uint8_t* d, size_t n) {
        MiReading r;
        MiResult res;
        if (src == MI_SRC_181A) {
            res = miDecode181A(d, n, r);
        } else {
            if (!macOk) return;
            res = miDecodeFE95(keyOk ? aesBlock : nullptr, &aes, macBytes, d, n, r);
        }
        if (res == MI_NO_VALUES || res == MI_BAD_PACKET) return;   // other packets of the sensor
        if (res != result) {
            result = res;
            updates++;
        }
        if (res != MI_OK) return;

        if (r.encrypted) {
            // The sensor repeats each packet several times; replays are dropped as well.
            // After 10 min without a valid packet any counter is taken again (new batteries).
            if (haveCnt && r.counter <= lastCnt && millis() - lastCntAt < 600000UL) return;
            haveCnt = true;
            lastCnt = r.counter;
            lastCntAt = millis();
        }

        bool changed = !hasData;
        if (r.has & MI_HAS_TEMP) {
            float t = r.temperature + c.temp_offset;
            if (!(have & MI_HAS_TEMP) || fabsf(t - temp) >= 0.05f) changed = true;
            temp = t;
        }
        if (r.has & MI_HAS_HUM) {
            float h = constrain(r.humidity + c.hum_offset, 0.0f, 100.0f);
            if (!(have & MI_HAS_HUM) || fabsf(h - hum) >= 0.5f) changed = true;
            hum = h;
        }
        if (r.has & MI_HAS_BATT) {
            if (!(have & MI_HAS_BATT) || r.battery != batt) changed = true;
            batt = r.battery;
        }
        if (r.has & MI_HAS_MV) battMv = r.batteryMv;
        have |= r.has;
        if (r.productId) productId = r.productId;
        format = r.format;
        hasData = true;
        lastUpdate = millis();
        if (changed) updates++;
    }
};

Plugin* createMijia(uint8_t index) {
    return new MijiaPlugin(index);
}

#endif // PLUGIN_MIJIA
