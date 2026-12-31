// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#ifndef SENSOR_H
#define SENSOR_H

#include <Arduino.h>
#include "config.h"
#include "alde_ci.h"
#include "heater_topics.h"
#include <ArduinoJson.h>

// One published value. The list VALUES[] in sensor.cpp drives everything else:
// MQTT topics, Home Assistant entities and the tiles of the web UI.
struct ValueDef {
    const char* key;       // MQTT sub topic and id: <prefix>/<key>  (a-z, 0-9, _)
    const char* name;      // Name in Home Assistant and in the web UI
    const char* unit;      // "" = none
    const char* devClass;  // Home Assistant device_class, nullptr = none
    const char* icon;      // mdi icon
    uint8_t decimals;      // Digits after the decimal point (MQTT, web UI)
    bool ci;               // true = comes from the external panel bus (only with ci_mode > 0)
};

extern const ValueDef VALUES[];
extern const uint8_t VALUE_COUNT;

void sensorInit();
void sensorLoop();

// Publish the current readings right away (web UI button, MQTT command). Safe to call from the web task.
void sensorRequestMeasure();

// Serial command "sig": log every changed LIN signal frame
void sensorToggleSigLog();

// Serial command "read"
void sensorPrint();

// Debug tab: sensorPrint() into the debug log (run by the loop task), bus statistics
void sensorRequestDump();
void sensorDebugJson(JsonObject o);

// Queue a command for the external panel bus. Safe to call from the web / MQTT task.
// Returns nullptr if accepted, otherwise a German error text for the user.
const char* sensorControl(const AldeCiCommand& cmd);
// Experimental: light of the air conditioning, 0 = off, 1 = on, 2-100 = percent (nullptr = accepted).
// "Off" also works over the panel bus, everything else needs the iNet box experiment (alde_box.h).
const char* sensorLight(int value);
bool sensorBoxActive();        // the iNet box experiment was started at boot
int sensorAcSwitch();          // air conditioning switched on at the panel: 1 / 0, -1 = cannot be controlled
bool sensorLightMeasured();    // the unit reports its light level itself
uint8_t sensorLightState();   // 0 idle, 1 working, 2 done, 3 failed

// The published values in the common heater format (heater_topics.h), and a command in that format
void sensorHeaterState(HeaterState& s);
const char* sensorHeaterCommand(const char* key, const char* value);

// Outcome of a panel command after sending: "applied", "not_applied" or "dropped".
// Returns true once per new result (called by the MQTT task).
bool sensorTakeCmdResult(char* result, size_t rsize, char* cmd, size_t csize, char* msg, size_t msize);

// True while the external panel bus answers (ci_mode > 0), or the iNet X panel is connected
bool sensorCiOk();
// True while another LIN master was heard on the external panel bus (nothing is sent then)
bool sensorCiForeign();

// Connection chosen at boot: true = Truma iNet X over BLE (config.link, change needs a restart)
bool sensorInetx();

// Panel bus mode in effect: config.ci_mode, or 2 (read + control) with the iNet X connection
uint8_t sensorCiMode();

// True if the heater bus was opened at boot (config.lin_enabled)
bool sensorLinActive();

// False on the ESP32-C3 while the heater bus runs (the chip has only one free UART)
bool sensorCiPossible();

// ci_mode 3 (listen only on the panel bus): collected frames, reset of the statistics
struct AldeSniffer;
bool sensorSniffActive();
const AldeSniffer& sensorSniffer();
void sensorSniffReset();

// Heater bus frame table for the debug tab (GET /api/linframes) and its reset
void sensorLinFramesJson(JsonObject o);
int sensorAcState();   // AldeAcState: 0 = nothing seen, 1 = the panel looks for an AC unit, no answer, 2 = present
void sensorLinFramesReset();

#endif // SENSOR_H
