// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#ifndef SIMARINE_LINK_H
#define SIMARINE_LINK_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include "config.h"

// Simarine STR1 / STR2 / STR3 radar sensor as source of a tank (tank type TANK_TYPE_SIMARINE),
// read from its Bluetooth broadcast without a connection. The scan of gas_sensor.cpp hands the
// packets over; readings land in sensorData.<tank> (ss_* fields, ss_raw = level in permille) and
// water_sensor.cpp turns them into percent and liters. Protocol: simarine_decode.h.
// Tanks: 0 fresh, 1 grey, 2 toilet.

// A switched-on tank uses a Simarine sensor (Bluetooth must be started for it)
bool simUsed();
// Call after gasInit()
void simInit();
void simLoop();
// Scan callback (NimBLE host task): service data of a Simarine sensor, rsp = nullptr if missing
void simFeed(const char* mac, const uint8_t* adv, size_t advLen, const uint8_t* rsp, size_t rspLen, int rssi);
// Values for the live view of the web UI
void simJson(uint8_t tank, JsonObject o);

#endif // SIMARINE_LINK_H
