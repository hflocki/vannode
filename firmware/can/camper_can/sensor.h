// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#ifndef SENSOR_H
#define SENSOR_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include "config.h"

// One published value. The list VALUES[] in sensor.cpp (same order as X290Value in can_x290.h)
// drives MQTT topics, Home Assistant entities and the tiles of the web UI.
struct ValueDef {
    const char* key;       // MQTT sub topic and id: <prefix>/<key>  (a-z, 0-9, _)
    const char* name;      // Name in Home Assistant and in the web UI
    const char* unit;      // "" = none
    const char* devClass;  // Home Assistant device_class, nullptr = none
    const char* icon;      // mdi icon
    uint8_t decimals;      // Digits after the decimal point (MQTT, web UI)
    bool binary;           // on/off value: 1 / 0, sent at once
    bool total;            // counter that only grows (odometer)
};

extern const ValueDef VALUES[];
extern const uint8_t VALUE_COUNT;

void sensorInit();
void sensorLoop();

// Bus state for the web UI
enum CanState : uint8_t {
    CAN_NO_DRIVER = 0,     // CAN controller did not start
    CAN_SEARCH,            // trying the bit rates, nothing readable yet
    CAN_OK,                // known frames of the vehicle arrive
    CAN_UNKNOWN,           // 50 kbit/s, but no known frame: other vehicle
    CAN_WRONG_BUS,         // another bit rate: engine bus or something else
    CAN_SLEEP,             // was fine, the bus is quiet now (ignition off)
};
CanState canState();
void canStatusJson(JsonObject o);   // state, bit rate, counters
void canIdsJson(JsonArray a);       // every identifier seen with count and last data

// Serial commands "read" and "ids"
void sensorPrint();
void canPrintIds();

#endif // SENSOR_H
