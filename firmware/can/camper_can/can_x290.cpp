// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
//
// See can_x290.h.

#include "can_x290.h"
#include <math.h>

static inline uint16_t be16(const uint8_t* d) { return (uint16_t)((d[0] << 8) | d[1]); }

bool x290Private(uint32_t id) {
    return id == 0x03254000                         // vehicle identification number
        || id == 0x0A094005 || id == 0x0A114000     // immobiliser
        || (id & 0x1FFFF000) == 0x1E114000;         // module identification
}

void X290::reset() {
    for (int i = 0; i < X_COUNT; i++) v_[i] = NAN;
    known_ = 0;
    blink_ = 0;
    blinkMs_[0] = blinkMs_[1] = 0;
}

bool X290::frame(uint32_t id, const uint8_t* d, int len, uint32_t now) {
    switch (id) {
    case 0x08014000:
        if (len < 1) return false;
        v_[X_IGNITION] = (d[0] & 0x40) ? 1 : 0;
        break;

    case 0x06214000:
        if (len < 6) return false;
        if (v_[X_IGNITION] == 1) v_[X_HANDBRAKE] = (d[0] & 0x20) ? 1 : 0;    // only valid with ignition on
        v_[X_DOOR_DRIVER] = (d[1] & 0x04) ? 1 : 0;
        v_[X_DOOR_PASSENGER] = (d[1] & 0x08) ? 1 : 0;
        v_[X_DOOR_SLIDING] = (d[1] & 0x30) ? 1 : 0;
        v_[X_DOOR_REAR] = (d[1] & 0x40) ? 1 : 0;
        if (d[5] >= 1 && d[5] <= 100) v_[X_FUEL] = d[5];    // 0 = not ready right after "ignition on"
        break;

    case 0x02214000:
        if (len < 3) return false;
        v_[X_LOW_BEAM] = (d[1] & 0x08) ? 1 : 0;
        v_[X_HIGH_BEAM] = (d[1] & 0x10) ? 1 : 0;
        v_[X_REAR_FOG] = (d[1] & 0x02) ? 1 : 0;
        if (d[2] & 0x40) { blink_ |= 1; blinkMs_[0] = now; }
        if (d[2] & 0x20) { blink_ |= 2; blinkMs_[1] = now; }
        v_[X_INDICATOR] = blink_;
        break;

    case 0x0621401A:
        if (len < 3) return false;
        v_[X_BELT_OPEN] = (d[2] & 0x01) ? 1 : 0;
        break;

    case 0x04214001:
        if (len < 7) return false;
        if (d[3] != 0xFF) v_[X_COOLANT] = d[3] - 40.0f;
        if (d[6] != 0xFF) v_[X_RPM] = d[6] * 32.0f;
        break;

    case 0x04394000: {
        if (len < 2) return false;
        const uint16_t raw = be16(d);
        if (raw < 300 * 16) v_[X_SPEED] = raw / 16.0f;
        break;
    }

    case 0x063D4000:
        if (len < 2) return false;
        if (d[0] != 0xFF) v_[X_OUTSIDE] = d[0] / 2.0f - 40.0f;
        if (d[1] != 0xFF && d[1] != 0) v_[X_VOLTAGE] = d[1] * 0.16f;
        break;

    case 0x0C054003: {
        if (len < 6) return false;
        const uint32_t km = ((uint32_t)(d[1] & 0x0F) << 16) | be16(d + 2);
        if (km != 0 && km != 0xFFFFF) v_[X_ODOMETER] = km;
        const uint16_t range = be16(d + 4) & 0x7FFF;
        if (range != 0x7FFF) v_[X_RANGE] = range;
        v_[X_ENGINE] = (d[4] & 0x80) ? 0 : 1;
        // Three decimal digits, 133 = 13.3 l/100 km
        const uint8_t a = d[0] >> 4, b = d[0] & 0x0F, c = d[1] >> 4;
        if (a < 10 && b < 10 && c < 10) v_[X_CONSUMPTION] = a * 10 + b + c / 10.0f;
        break;
    }

    case 0x06254000:
        if (len < 3) return false;
        if (be16(d + 1) != 0xFFFF) v_[X_OIL_KM] = be16(d + 1);
        break;

    case 0x0A194003:
        if (len < 2) return false;
        if (be16(d) != 0xFFFF && be16(d) != 0) v_[X_SERVICE_KM] = be16(d) * 2.0f;
        break;

    case 0x06314018:
        if (len < 1) return false;
        v_[X_REVERSE] = d[0] != 0xC0 ? 1 : 0;
        break;

    default:
        return false;
    }
    known_++;
    return true;
}

void X290::tick(uint32_t now) {
    if (!blink_) return;
    for (int i = 0; i < 2; i++)
        if ((blink_ & (1 << i)) && now - blinkMs_[i] > BLINK_HOLD_MS) blink_ &= ~(1 << i);
    v_[X_INDICATOR] = blink_;
}
