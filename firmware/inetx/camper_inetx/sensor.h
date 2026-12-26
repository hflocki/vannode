// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#ifndef SENSOR_H
#define SENSOR_H

#include <Arduino.h>
#include "config.h"
#include "heater_topics.h"
#include "inetx.h"

// One published value: topic <heater prefix>/control_status/<key>, Home Assistant entity
// and line of the web UI
struct KeyDef {
    const char* key;
    const char* name;
    const char* unit;      // "" = none
    const char* devClass;  // Home Assistant device_class, nullptr = none
    const char* icon;      // mdi icon
    char kind;             // 'n' number, 'b' ON / OFF, 't' text
};
extern const KeyDef KEYS[];
extern const uint8_t KEY_COUNT;

void sensorInit();
void sensorLoop();

// Current text of every key, "" = not reported by this heater
const String& sensorValue(uint8_t i);

// True once per change of the value list (called by the MQTT task)
bool sensorTakeChanged();

// Serial command "read"
void sensorPrint();

#endif // SENSOR_H
