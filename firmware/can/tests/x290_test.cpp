// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
//
// Host test of the frame decoder. Bit positions as in the signal map of rene-o/x290-body-can (CC BY 4.0).
#include "can_x290.h"
#include <cmath>
#include <cstdio>
#include <vector>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static X290 x;
static uint32_t now = 1000;
static bool f(uint32_t id, std::vector<uint8_t> d) { return x.frame(id, d.data(), (int)d.size(), now); }
static float v(X290Value i) { return x.value(i); }
static bool none(X290Value i) { return std::isnan(v(i)); }

int main() {
    for (int i = 0; i < X_COUNT; i++) CHECK(none((X290Value)i));

    // Odometer, range and consumption: dash of the example showed 56655 km
    CHECK(f(0x0C054003, {0x06, 0x30, 0xDD, 0x4F, 0x84, 0xD4, 0x00, 0x00}));
    CHECK(v(X_ODOMETER) == 56655);
    CHECK(v(X_RANGE) == 1236 && v(X_ENGINE) == 0);
    CHECK(std::fabs(v(X_CONSUMPTION) - 6.3f) < 0.01f);
    CHECK(f(0x0C054003, {0x13, 0x35, 0x1A, 0xDE, 0x01, 0x95, 0, 0}));
    CHECK(v(X_ODOMETER) == 334558 && v(X_RANGE) == 405 && v(X_ENGINE) == 1);
    CHECK(std::fabs(v(X_CONSUMPTION) - 13.3f) < 0.01f);
    CHECK(f(0x0C054003, {0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0xFF, 0, 0}));      // placeholders change nothing
    CHECK(v(X_ODOMETER) == 334558 && v(X_RANGE) == 405 && std::fabs(v(X_CONSUMPTION) - 13.3f) < 0.01f);

    // Handbrake only counts with the ignition on
    CHECK(f(0x06214000, {0x20, 0x04, 0, 0, 0, 0, 0, 0}));
    CHECK(none(X_HANDBRAKE) && v(X_DOOR_DRIVER) == 1 && v(X_DOOR_PASSENGER) == 0);
    CHECK(none(X_FUEL));                                                   // 0 = not ready
    CHECK(f(0x08014000, {0x40, 0, 0, 0}) && v(X_IGNITION) == 1);
    CHECK(f(0x06214000, {0x20, 0x78, 0, 0, 0, 63, 0, 0}));
    CHECK(v(X_HANDBRAKE) == 1 && v(X_FUEL) == 63);
    CHECK(v(X_DOOR_DRIVER) == 0 && v(X_DOOR_PASSENGER) == 1 && v(X_DOOR_SLIDING) == 1 && v(X_DOOR_REAR) == 1);
    CHECK(f(0x06214000, {0x00, 0x00, 0, 0, 0, 0, 0, 0}));
    CHECK(v(X_HANDBRAKE) == 0 && v(X_FUEL) == 63 && v(X_DOOR_SLIDING) == 0);

    // Speed, engine, temperatures
    CHECK(f(0x04394000, {0x05, 0x08, 0, 0}) && std::fabs(v(X_SPEED) - 80.5f) < 0.01f);
    CHECK(f(0x04394000, {0xFF, 0xFF}) && std::fabs(v(X_SPEED) - 80.5f) < 0.01f);
    CHECK(f(0x04214001, {0, 0, 0, 130, 0, 0, 62, 0}) && v(X_COOLANT) == 90 && v(X_RPM) == 1984);
    CHECK(f(0x063D4000, {70, 85}) && v(X_OUTSIDE) == -5 && std::fabs(v(X_VOLTAGE) - 13.6f) < 0.01f);

    // Service: placeholders are not shown
    CHECK(f(0x06254000, {0, 0xFF, 0xFF}) && none(X_OIL_KM));
    CHECK(f(0x06254000, {0, 0xAA, 0x5F}) && v(X_OIL_KM) == 43615);
    CHECK(f(0x0A194003, {0xFF, 0xFF}) && none(X_SERVICE_KM));
    CHECK(f(0x0A194003, {0, 0}) && none(X_SERVICE_KM));
    CHECK(f(0x0A194003, {0x10, 0x00}) && v(X_SERVICE_KM) == 8192);

    // Lights, reverse, belt
    CHECK(f(0x02214000, {0, 0x6A, 0, 0, 0, 0}));
    CHECK(v(X_LOW_BEAM) == 1 && v(X_REAR_FOG) == 1 && v(X_HIGH_BEAM) == 0 && v(X_INDICATOR) == 0);
    CHECK(f(0x06314018, {0xC0, 0, 0, 0}) && v(X_REVERSE) == 0);
    CHECK(f(0x06314018, {0x00, 0, 0, 0x0F}) && v(X_REVERSE) == 1);
    CHECK(f(0x0621401A, {0, 0, 1}) && v(X_BELT_OPEN) == 1);

    // The turn signal stays on between two flashes and ends after the last one
    CHECK(f(0x02214000, {0, 0, 0x40}) && v(X_INDICATOR) == 1);
    now += 340; x.tick(now); f(0x02214000, {0, 0, 0});
    CHECK(v(X_INDICATOR) == 1);
    now += 1000; x.tick(now);
    CHECK(v(X_INDICATOR) == 0);
    f(0x02214000, {0, 0, 0x60});
    CHECK(v(X_INDICATOR) == 3);                                            // hazard lights

    // Unknown or short frames
    uint32_t k = x.known();
    CHECK(!f(0x12345678, {1, 2, 3}) && !f(0x0C054003, {1, 2}) && !f(0x06214000, {}) && x.known() == k);

    // Never show frames that identify the vehicle
    CHECK(x290Private(0x03254000) && x290Private(0x0A094005) && x290Private(0x0A114000) && x290Private(0x1E114003));
    CHECK(!x290Private(0x0C054003));

    x.reset();
    CHECK(none(X_SPEED) && x.known() == 0);
    printf(fails ? "x290: %d checks failed\n" : "x290: all checks passed\n", fails);
    return fails ? 1 : 0;
}
