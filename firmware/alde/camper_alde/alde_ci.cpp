// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
//
// Based on daviddootson/alde_3030_plus (MIT), see alde_ci.h.

#include "alde_ci.h"
#include <cstdio>
#include <math.h>
#include <string.h>

void aldeCiCommandClear(AldeCiCommand& c) {
    c.hasTarget = false;
    c.target = 0;
    c.gas = -1;
    c.el_level = -1;
    c.water = -1;
    c.power = -1;
    c.ac = -1;
}

void aldeCiCommandMerge(AldeCiCommand& dst, const AldeCiCommand& src) {
    if (src.hasTarget) { dst.hasTarget = true; dst.target = src.target; }
    if (src.gas >= 0) dst.gas = src.gas;
    if (src.el_level >= 0) dst.el_level = src.el_level;
    if (src.water >= 0) dst.water = src.water;
    if (src.power >= 0) dst.power = src.power;
    if (src.ac >= 0) dst.ac = src.ac;
}

void aldeCiCommandText(const AldeCiCommand& c, char* out, size_t size) {
    int p = 0;
    out[0] = 0;
    if (c.hasTarget && p < (int)size) p += snprintf(out + p, size - p, "target=%.1f ", c.target);
    if (c.gas >= 0 && p < (int)size) p += snprintf(out + p, size - p, "gas=%d ", c.gas);
    if (c.el_level >= 0 && p < (int)size) p += snprintf(out + p, size - p, "el_level=%d ", c.el_level);
    if (c.water >= 0 && p < (int)size) p += snprintf(out + p, size - p, "water=%d ", c.water);
    if (c.power >= 0 && p < (int)size) p += snprintf(out + p, size - p, "power=%d ", c.power);
    if (c.ac >= 0 && p < (int)size) p += snprintf(out + p, size - p, "ac=%d ", c.ac);
    if (p > (int)size - 1) p = (int)size - 1;
    if (p > 0 && out[p - 1] == ' ') out[p - 1] = 0;
}

bool aldeCiCommandEmpty(const AldeCiCommand& c) {
    return !c.hasTarget && c.gas < 0 && c.el_level < 0 && c.water < 0 && c.power < 0 && c.ac < 0;
}

uint8_t aldeCiChecksum(uint8_t id, const uint8_t* d, int n) {
    uint16_t total = id;
    for (int i = 0; i < n; i++) total += d[i];
    while (total > 0xFF) total = (total & 0xFF) + (total >> 8);
    return (uint8_t)(~total & 0xFF);
}

uint8_t aldeCiChecksumClassic(const uint8_t* d, int n) {
    uint16_t total = 0;
    for (int i = 0; i < n; i++) total += d[i];
    while (total > 0xFF) total = (total & 0xFF) + (total >> 8);
    return (uint8_t)(~total & 0xFF);
}

uint8_t aldeCiControlChecksum(const AldeCiState& s, const uint8_t* d, int n) {
    return s.classic ? aldeCiChecksumClassic(d, n) : aldeCiChecksum(ALDE_CI_ID_CONTROL, d, n);
}

float aldeCiTemp(uint8_t raw) {
    if (raw >= 0xFB) return NAN;   // below/above range, no sensor, zone unused, invalid
    return raw * 0.5f - 42.0f;
}

void aldeCiDiagPayload(uint16_t functionId, uint8_t out[8]) {
    out[0] = 0x10;                       // NAD of the panel
    out[1] = 0x06;                       // single frame, 6 bytes
    out[2] = 0xB2;                       // ReadByIdentifier
    out[3] = 0x00;                       // identifier 0 = product info
    out[4] = 0xDE;                       // supplier 0x41DE (Alde), little-endian
    out[5] = 0x41;
    out[6] = (uint8_t)(functionId & 0xFF);
    out[7] = (uint8_t)(functionId >> 8);
}

bool aldeCiParseInfo(const uint8_t* buf, int n, AldeCiState* out) {
    // i = position of the protected id 0x5B; the sync byte 0x55 before it may be missing
    for (int i = 0; i + 1 + 9 <= n; i++) {
        if (buf[i] != ALDE_CI_ID_INFO) continue;
        const uint8_t* d = buf + i + 1;
        uint8_t classic;
        if (aldeCiChecksum(ALDE_CI_ID_INFO, d, 8) == d[8]) classic = 0;
        else if (aldeCiChecksumClassic(d, 8) == d[8]) classic = 1;
        else continue;

        AldeCiState s;
        s.classic = classic;
        memcpy(s.raw, d, 8);
        s.room = aldeCiTemp(d[0]);
        s.outdoor = aldeCiTemp(d[2]);
        uint8_t sp = d[3] & 0x3F;
        s.setpoint = (sp <= 50) ? sp * 0.5f + 5.0f : NAN;
        s.gas = (d[3] >> 6) & 1;
        s.valve = (d[3] >> 7) & 1;
        s.el_level = (d[4] >> 6) & 3;
        s.water = (d[5] >> 3) & 3;           // 3 is not a documented mode: kept as "unknown"
        s.panel_on = d[5] & 1;
        s.busy = (d[5] >> 1) & 1;
        s.error = (d[5] >> 2) & 1;
        s.ac_input = (d[5] >> 5) & 1;
        s.ac_on = (d[5] >> 6) & 1;
        s.pump = (d[5] >> 7) & 1;
        s.valid = true;
        *out = s;
        return true;
    }
    return false;
}

bool aldeCiBlocked(const AldeCiState& s) {
    return !s.valid || s.busy || s.error;
}

bool aldeCiBusyWait(uint32_t& since, uint32_t now_ms, uint32_t max_ms) {
    if (since == 0) {
        since = now_ms ? now_ms : 1;
        return true;
    }
    return now_ms - since < max_ms;
}

float aldeMains(bool compact3020, bool heaterBusUsed, float heaterBus, uint8_t panelBit) {
    if (compact3020 && heaterBusUsed) return heaterBus;
    return panelBit ? 1.0f : 0.0f;
}

static uint8_t setpointRaw(float sp) {
    if (sp < 5.0f) sp = 5.0f;
    if (sp > 30.0f) sp = 30.0f;
    return (uint8_t)lroundf((sp - 5.0f) * 2.0f);
}

bool aldeCiCommandReduce(const AldeCiState& s, AldeCiCommand& c) {
    if (c.hasTarget && !isnan(s.setpoint) && setpointRaw(c.target) == setpointRaw(s.setpoint)) c.hasTarget = false;
    if (c.gas >= 0 && (uint8_t)(c.gas ? 1 : 0) == s.gas) c.gas = -1;
    if (c.el_level >= 0 && (uint8_t)c.el_level == s.el_level) c.el_level = -1;
    if (c.water >= 0 && (uint8_t)c.water == s.water) c.water = -1;
    if (c.power >= 0 && (uint8_t)(c.power ? 1 : 0) == s.panel_on) c.power = -1;
    if (c.ac >= 0 && (uint8_t)(c.ac ? 1 : 0) == s.ac_on) c.ac = -1;
    return !aldeCiCommandEmpty(c);
}

void aldeCiBuildControl(const AldeCiState& s, const AldeCiCommand& c, uint8_t out[8]) {
    uint8_t spRaw = setpointRaw(c.hasTarget ? c.target : (isnan(s.setpoint) ? 20.0f : s.setpoint));
    uint8_t gas = (c.gas >= 0) ? (uint8_t)(c.gas ? 1 : 0) : s.gas;
    uint8_t el = (c.el_level >= 0 && c.el_level <= 3) ? (uint8_t)c.el_level : s.el_level;

    out[0] = 0x00;
    out[1] = 0x00;
    out[2] = 0x00;
    out[3] = (uint8_t)(spRaw | (gas << 6) | (s.valve << 7));    // valve bit copied as reported
    out[4] = (uint8_t)((s.raw[4] & 0x3F) | (el << 6));          // zone 2 unchanged
    uint8_t b5 = s.raw[5];
    if (c.water >= 0 && c.water <= 2) b5 = (uint8_t)((b5 & 0xE7) | (c.water << 3));
    if (c.power >= 0) b5 = (uint8_t)((b5 & 0xFE) | (c.power ? 1 : 0));   // heater on / off
    if (c.ac >= 0) b5 = (uint8_t)((b5 & 0xBF) | (c.ac ? 0x40 : 0));      // air conditioning on / off
    out[5] = b5;
    out[6] = 0xFF;
    out[7] = 0xFF;
}
