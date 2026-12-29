// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#ifndef CT_RUUVI_DECODE_H
#define CT_RUUVI_DECODE_H

// Pure decoding of RuuviTag advertisements (no Arduino types, so it can be tested on a PC:
// firmware/ble/tests/ruuvi_test.cpp). Manufacturer data, company id 0x0499 (Ruuvi Innovations);
// d / n = payload WITHOUT the 2 company id bytes. Formats as published by Ruuvi in the official
// sensor protocol documentation (https://docs.ruuvi.com), own implementation.
//
//   Format 5 (RAWv2), 24 bytes: [0] 0x05, [1..2] temp int16 BE * 0.005 °C, [3..4] hum uint16 BE
//     * 0.0025 %, [5..6] pressure uint16 BE + 50000 Pa, [7..12] acceleration x/y/z int16 BE mG,
//     [13..14] power: bits 15..5 battery mV - 1600, bits 4..0 tx power (dBm + 40) / 2,
//     [15] movement counter, [16..17] sequence, [18..23] MAC. "Not available" values:
//     temp 0x8000, hum / pressure 0xFFFF, battery 0x7FF, movement 0xFF, sequence 0xFFFF.
//   Format 3 (RAWv1), 14 bytes: [0] 0x03, [1] hum * 0.5 %, [2] temp integer part (bit 7 = sign),
//     [3] temp fraction 1/100, [4..5] pressure uint16 BE + 50000 Pa, [6..11] acceleration,
//     [12..13] battery mV.

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#define RUUVI_CID 0x0499

struct RuuviReading {
    float temperature;   // °C, NAN = not available
    float humidity;      // %, NAN = not available
    float pressure;      // hPa, NAN = not available
    float battery;       // V, NAN = not available
    int movement;        // movement counter, -1 = not available (format 3 has none)
    int format;          // 3 or 5
};

static inline uint16_t ruuviBe16(const uint8_t* p) { return (uint16_t)((p[0] << 8) | p[1]); }

// Returns false for other formats, wrong lengths or implausible values
static inline bool ruuviDecode(int32_t company, const uint8_t* d, size_t n, RuuviReading& r) {
    if (company != RUUVI_CID || n < 1) return false;
    if (d[0] == 0x05 && n >= 18) {
        uint16_t t = ruuviBe16(d + 1), h = ruuviBe16(d + 3), p = ruuviBe16(d + 5), pw = ruuviBe16(d + 13);
        r.format = 5;
        r.temperature = t == 0x8000 ? NAN : (int16_t)t * 0.005f;
        r.humidity = h == 0xFFFF ? NAN : h * 0.0025f;
        r.pressure = p == 0xFFFF ? NAN : (p + 50000) / 100.0f;
        r.battery = (pw >> 5) == 0x7FF ? NAN : ((pw >> 5) + 1600) / 1000.0f;
        r.movement = d[15] == 0xFF ? -1 : d[15];
    } else if (d[0] == 0x03 && n >= 14) {
        float frac = d[3] / 100.0f;
        if (d[3] > 99) return false;
        float t = (d[2] & 0x7F) + frac;
        r.format = 3;
        r.temperature = (d[2] & 0x80) ? -t : t;
        r.humidity = d[1] * 0.5f;
        r.pressure = (ruuviBe16(d + 4) + 50000) / 100.0f;
        r.battery = ruuviBe16(d + 12) / 1000.0f;
        r.movement = -1;
    } else {
        return false;
    }
    if (!isnan(r.temperature) && (r.temperature < -45.0f || r.temperature > 90.0f)) return false;
    if (!isnan(r.humidity) && r.humidity > 100.0f) r.humidity = 100.0f;
    if (isnan(r.temperature) && isnan(r.humidity) && isnan(r.pressure)) return false;
    return true;
}

#endif // CT_RUUVI_DECODE_H
