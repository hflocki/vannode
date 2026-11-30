// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>
#include "psstr.h"

// Plugin devices of the BLE nodes, learned from their (retained) discovery messages
// homeassistant/<component>/<node>/<plugin>_<key>/config. Every plugin instance of a BLE node
// (e.g. camper/ble/fridge, camper/ble/rvtech2) becomes one device with its entities, their
// values and commands - for the generic device page and the "dev:<id>" home tiles.
// Device id = "<node prefix>/<plugin id>", the same as the base of its value topics.
namespace bledev {

enum Kind : uint8_t { K_SENSOR, K_BINARY, K_SWITCH, K_SELECT, K_BUTTON, K_COVER };

// all texts and lists in PSRAM (psstr.h)
struct Ent {
  PsStr key, name, unit, devClass;
  PsStr stateTopic, cmdTopic;
  PsStr options;      // select: options separated by '|'
  PsStr value;        // last state ("" = none yet)
  Kind kind = K_SENSOR;
  bool diag = false, config = false, hidden = false;
  bool measure = false;   // state_class measurement: shown on the home tile
};

struct Dev {
  PsStr id;         // "<prefix>/<plugin>"
  PsStr plugin;     // plugin instance id (fridge, rvtech2, ...)
  PsStr model;      // name the BLE node gives the device
  PsVec<Ent> ents;
};

const char* discoveryFilter();                   // subscription
bool onMessage(const char* topic, const char* payload, unsigned int len);   // never consumes a message
void reset();                                    // prefixes changed: learn again
uint32_t version();                              // changes with every new entity or value
uint32_t metaVersion();                          // changes only with new / removed entities
const PsVec<Dev>& devices();
const Dev* find(const String& id);
const Dev* firstOf(const char* plugin);          // first instance of a plugin, any BLE node
String name(const Dev& d);                       // own name (settings) or the node's name
String name(const String& id, const String& fallback);
bool online(const Dev& d);
// left out on the device page (shown elsewhere, e.g. the fridge temperatures on its tile)
bool pageHidden(const Dev& d, const Ent& e);                       // BLE node online and device connected
// command: switch "ON"/"OFF", select option, button "PRESS"
bool command(const String& id, const String& key, const String& value);
void fillJson(JsonArray out, bool withMeta);     // web page: [{id,name,e:[[key,value],...]}]
// JSON in PSRAM as well (the device list with all entities can be several kB)
ArduinoJson::Allocator* jsonAlloc();

}  // namespace bledev
