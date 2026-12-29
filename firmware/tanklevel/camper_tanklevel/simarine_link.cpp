// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "simarine_link.h"
#include "simarine_decode.h"
#include "supersense_decode.h"
#include "gas_sensor.h"
#include "webserver.h"
#include <mbedtls/aes.h>

#define SIM_TANKS 3

// Latest packets of a tank's sensor, handed over from the scan callback
struct SimBox {
    bool advNew, rspNew;
    uint8_t adv[SIM_ADV_LEN], rsp[SIM_RSP_LEN];
    uint8_t rspLen, rspCfg;
    int rssi;
};
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
static SimBox box[SIM_TANKS];

struct SimTank {
    bool active;                 // fixed at boot
    char mac[18], key[33];       // settings the reader works with
    bool hasKey;
    mbedtls_aes_context aes;
    SimReader reader;
    unsigned long lastSeen;      // millis() of the last packet, 0 = none
};
static SimTank tanks[SIM_TANKS];

static TankConfig& tankCfg(uint8_t t) { return t == 0 ? config.fresh : t == 1 ? config.grey : config.black; }
static WaterData& tankData(uint8_t t) { return t == 0 ? sensorData.water : t == 1 ? sensorData.grey : sensorData.black; }

static bool tankUses(uint8_t t) {
    if (t == 0) return config.water_enabled && config.fresh_type == TANK_TYPE_SIMARINE;
    if (t == 1) return config.grey_enabled && config.grey_type == TANK_TYPE_SIMARINE;
    return config.black_enabled && config.black_type == TANK_TYPE_SIMARINE;
}

static void aesBlock(void* ctx, const uint8_t in[16], uint8_t out[16]) {
    mbedtls_aes_crypt_ecb((mbedtls_aes_context*)ctx, MBEDTLS_AES_ENCRYPT, in, out);
}

bool simUsed() {
    return tankUses(0) || tankUses(1) || tankUses(2);
}

// (Re)starts a tank with the current settings
static void applySettings(uint8_t t) {
    SimTank& s = tanks[t];
    strlcpy(s.mac, tankCfg(t).sim_mac, sizeof(s.mac));
    strlcpy(s.key, tankCfg(t).sim_key, sizeof(s.key));
    uint8_t k[16];
    s.hasKey = simKeyBytes(s.key, k) && mbedtls_aes_setkey_enc(&s.aes, k, 128) == 0;
    s.reader.reset();
    s.lastSeen = 0;
    portENTER_CRITICAL(&mux);
    box[t].advNew = box[t].rspNew = false;
    portEXIT_CRITICAL(&mux);
    WaterData& w = tankData(t);
    w.ss_has_data = false;
    w.ss_raw = SS_NONE;
    w.ss_rssi = 0;
    Serial.printf("[SIM] Tank %u: sensor %s, key %s\n", t, s.mac[0] ? s.mac : "(not set)", s.hasKey ? "set" : "none");
}

void simInit() {
    for (uint8_t t = 0; t < SIM_TANKS; t++) {
        tanks[t].active = tankUses(t);
        if (!tanks[t].active) continue;
        mbedtls_aes_init(&tanks[t].aes);
        tankData(t).ss_temp = NAN;
        applySettings(t);
    }
}

void simFeed(const char* mac, const uint8_t* adv, size_t advLen, const uint8_t* rsp, size_t rspLen, int rssi) {
    if (!adv || advLen < SIM_ADV_LEN) return;
    for (uint8_t t = 0; t < SIM_TANKS; t++) {
        if (!tanks[t].active || strcmp(tankCfg(t).sim_mac, mac) != 0) continue;
        portENTER_CRITICAL(&mux);
        SimBox& b = box[t];
        memcpy(b.adv, adv, SIM_ADV_LEN);
        b.advNew = true;
        b.rssi = rssi;
        if (rsp && rspLen) {
            b.rspLen = rspLen > SIM_RSP_LEN ? SIM_RSP_LEN : rspLen;
            memcpy(b.rsp, rsp, b.rspLen);
            b.rspCfg = adv[9];
            b.rspNew = true;
        }
        portEXIT_CRITICAL(&mux);
    }
}

// Texts for the web UI and MQTT (WaterData::ss_state holds 23 bytes)
static const char* stateText(const SimTank& s) {
    if (!s.mac[0]) return "Kein Sensor";
    if (!s.lastSeen) return "Warte auf Daten";
    if (millis() - s.lastSeen > SS_SILENCE_MS) return "Keine Daten";
    switch (s.reader.state) {
        case SIM_OK:            return "OK";
        case SIM_STATE_OFF:     return "Senden ist aus";
        case SIM_NO_LEVEL:      return "Keine Messung";
        case SIM_KEY_MISSING:   return "Schlüssel fehlt";
        case SIM_KEY_WRONG:     return "Schlüssel falsch";
        case SIM_OPEN_WITH_KEY: return "Offen trotz Schlüssel";
        case SIM_UNKNOWN:       return "Protokoll unbekannt";
        default:                return "Warte auf Daten";
    }
}

// The sensor knows its tank size (set in the app): take it over and store it, because it is not
// always sent (High Security never, Medium Security only for a minute after a change).
// Only with a valid level, and only written to flash when the size really changed.
static void takeTankSize(uint8_t t) {
    const SimReader& r = tanks[t].reader;
    if (!r.hasInfo || r.state != SIM_OK) return;
    const uint16_t v = r.info.volume;
    if (v < 1 || v > 5000 || tankCfg(t).tank_size == (float)v) return;
    tankCfg(t).tank_size = v;
    saveConfig();
    Serial.printf("[SIM] Tank %u: tank size %u l taken from the sensor\n", t, v);
}

void simLoop() {
    bool askResponse = false;
    for (uint8_t t = 0; t < SIM_TANKS; t++) {
        SimTank& s = tanks[t];
        if (!s.active) continue;
        if (strcmp(s.mac, tankCfg(t).sim_mac) != 0 || strcmp(s.key, tankCfg(t).sim_key) != 0) applySettings(t);

        WaterData& w = tankData(t);
        SimBox b;
        portENTER_CRITICAL(&mux);
        b = box[t];
        box[t].advNew = box[t].rspNew = false;
        portEXIT_CRITICAL(&mux);
        if (b.rspNew) s.reader.onResponse(b.rsp, b.rspLen, b.rspCfg, millis());
        if (b.advNew) {
            s.lastSeen = millis();
            w.ss_rssi = b.rssi;
            uint16_t level;
            if (s.reader.onAdvert(b.adv, sizeof(b.adv), s.hasKey ? aesBlock : nullptr, &s.aes, millis(), level)) {
                if (!w.ss_has_data) Serial.printf("[SIM] Tank %u: first level %u permille\n", t, level);
                w.ss_raw = level;
                w.ss_last = millis();
                w.ss_updates++;
                w.ss_has_data = true;
                takeTankSize(t);
            }
        }
        const char* text = stateText(s);
        if (strcmp(w.ss_state, text) != 0) {
            strlcpy(w.ss_state, text, sizeof(w.ss_state));
            Serial.printf("[SIM] Tank %u: %s\n", t, text);
        }
        // Without a chosen sensor the scan also asks, so the list shows the names (STR1-1234)
        if (!s.mac[0] || s.reader.wantsResponse()) askResponse = true;
    }
    gasScanActive(askResponse);
}

void simJson(uint8_t tank, JsonObject o) {
    if (tank >= SIM_TANKS) return;
    const SimTank& s = tanks[tank];
    const WaterData& w = tankData(tank);
    o["state"] = (const char*)w.ss_state;
    if (w.ss_rssi) o["rssi"] = w.ss_rssi;
    o["age"] = w.ss_has_data ? (long)((millis() - w.ss_last) / 1000) : -1;
    if (w.ss_has_data && w.ss_raw >= 0) o["raw"] = w.ss_raw / 10.0f;
    if (!s.reader.hasInfo) return;
    const SimInfo i = s.reader.info;
    char name[12];
    simName(i, name, sizeof(name));
    o["name"] = String(name);
    if (i.major != SIM_MAJOR) return;
    o["mode"] = i.mode;
    if (i.volume != SIM_NONE) o["volume"] = i.volume;
    if (i.type != SIM_TYPE_NONE) o["type"] = i.type;
}
