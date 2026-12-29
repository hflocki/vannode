// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Host test of the Ruuvi decoding (plugin "ruuvi", no ESP32 needed): ./run.sh
// Test vectors from the official Ruuvi data format documentation.
#include <cmath>
#include <cstdio>
#include "../ble_node/src/plugins/ruuvi_decode.h"

static int fails = 0;
static void check(bool ok, const char* what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}
static bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }

int main() {
    RuuviReading r;
    // Format 5 "valid data": 24.3 °C, 53.49 %, 1000.44 hPa, 2.977 V, movement 66
    const uint8_t v5[] = {0x05, 0x12, 0xFC, 0x53, 0x94, 0xC3, 0x7C, 0x00, 0x04, 0xFF, 0xFC, 0x04, 0x0C,
                          0xAC, 0x36, 0x42, 0x00, 0xCD, 0xCB, 0xB8, 0x33, 0x4C, 0x88, 0x4F};
    check(ruuviDecode(0x0499, v5, sizeof(v5), r) && r.format == 5 && near(r.temperature, 24.3f) &&
              near(r.humidity, 53.49f) && near(r.pressure, 1000.44f) && near(r.battery, 2.977f) && r.movement == 66,
          "format 5 valid data");
    // Format 5 "minimum values": -163.835 °C is outside the sensor range -> rejected
    const uint8_t v5min[] = {0x05, 0x80, 0x01, 0x00, 0x00, 0x00, 0x00, 0x80, 0x01, 0x80, 0x01, 0x80, 0x01,
                             0x00, 0x00, 0x00, 0x00, 0x00, 0xCB, 0xB8, 0x33, 0x4C, 0x88, 0x4F};
    check(!ruuviDecode(0x0499, v5min, sizeof(v5min), r), "format 5 minimum (out of range) rejected");
    // Format 5 "invalid values": everything not available -> rejected
    const uint8_t v5inv[] = {0x05, 0x80, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0x80, 0x00, 0x80, 0x00, 0x80, 0x00,
                             0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    check(!ruuviDecode(0x0499, v5inv, sizeof(v5inv), r), "format 5 all invalid rejected");
    // Format 3 "valid data": 26.3 °C, 20.5 %, 1027.66 hPa, 2.899 V
    const uint8_t v3[] = {0x03, 0x29, 0x1A, 0x1E, 0xCE, 0x1E, 0xFC, 0x18, 0xF9, 0x42, 0x02, 0xCA, 0x0B, 0x53};
    check(ruuviDecode(0x0499, v3, sizeof(v3), r) && r.format == 3 && near(r.temperature, 26.3f) &&
              near(r.humidity, 20.5f) && near(r.pressure, 1027.66f) && near(r.battery, 2.899f) && r.movement == -1,
          "format 3 valid data");
    // Format 3 below zero: sign bit, -5.25 °C
    const uint8_t v3neg[] = {0x03, 0x50, 0x85, 0x19, 0xC3, 0x50, 0, 0, 0, 0, 0, 0, 0x0B, 0xB8};
    check(ruuviDecode(0x0499, v3neg, sizeof(v3neg), r) && near(r.temperature, -5.25f) && near(r.humidity, 40.0f) &&
              near(r.pressure, 1000.0f) && near(r.battery, 3.0f),
          "format 3 below zero");
    check(!ruuviDecode(0x0499, v5, 10, r), "short packet rejected");
    check(!ruuviDecode(0x004C, v5, sizeof(v5), r), "Apple beacon rejected");
    const uint8_t other[] = {0xE1, 0x00};
    check(!ruuviDecode(0x0499, other, sizeof(other), r), "unknown format rejected");
    printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
