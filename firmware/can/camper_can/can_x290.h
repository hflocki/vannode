// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
//
// Body CAN of the X290 vans (Fiat Ducato, Citroen Jumper, Peugeot Boxer from 2014):
// 50 kbit/s, 29-bit identifiers. Meaning of the frames: signal map of rene-o/x290-body-can
// (CC BY 4.0), oil and service distance from schleeh.de; own implementation.
//
// Plain C++ without Arduino dependencies, host test: tests/x290_test.cpp
#ifndef CAN_X290_H
#define CAN_X290_H

#include <stdint.h>
#include <stddef.h>

// Same order as VALUES[] in sensor.cpp
enum X290Value : uint8_t {
    X_BUS = 0,          // frames arrive (set by sensor.cpp)
    X_IGNITION, X_ENGINE, X_SPEED, X_RPM, X_ODOMETER, X_RANGE, X_FUEL, X_CONSUMPTION,
    X_COOLANT, X_OUTSIDE, X_VOLTAGE, X_OIL_KM, X_SERVICE_KM,
    X_HANDBRAKE, X_REVERSE, X_DOOR_DRIVER, X_DOOR_PASSENGER, X_DOOR_SLIDING, X_DOOR_REAR,
    X_BELT_OPEN, X_LOW_BEAM, X_HIGH_BEAM, X_REAR_FOG, X_INDICATOR,
    X_COUNT
};

class X290 {
public:
    X290() { reset(); }
    void reset();

    // One frame with a 29-bit identifier. Returns true if it is one of the known ones.
    bool frame(uint32_t id, const uint8_t* d, int len, uint32_t now_ms);

    // Turn signals blink: the lamp counts as off after a pause
    void tick(uint32_t now_ms);

    // NAN = not received yet
    float value(X290Value v) const { return v_[v]; }
    uint32_t known() const { return known_; }

    static const uint32_t BLINK_HOLD_MS = 1000;

private:
    float v_[X_COUNT];
    uint32_t known_;
    uint8_t blink_;             // bits seen lately: 1 = left, 2 = right
    uint32_t blinkMs_[2];
};

// Frames that identify the vehicle or belong to the immobiliser: never stored or shown
bool x290Private(uint32_t id);

#endif // CAN_X290_H
