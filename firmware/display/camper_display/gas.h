// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>
#include "gas_calc.h"

// Gas bottles for the gas tile and its detail page.
//  - Truma LevelControl (BLE plugin trumalc, trumalc2 ...): all bottles, the tile shows the sum
//  - every other source (tank node, other BLE gas plugins): one bottle from the value store
// The tank node wins once it sends gas values, as before.
namespace gas {

struct Bottle {
  String name;
  float pct = NAN, kg = NAN, cap = NAN, litres = NAN;
  float bat = NAN, temp = NAN;
  int   quality = -1;      // 0..3, -1 = unknown
  bool  live = false;      // current values
  String state;            // why not, "" = fine
};

void loop();                        // sums the LevelControl bottles into the value store
std::vector<Bottle> bottles();      // what the detail page shows
gascalc::Total total(const std::vector<Bottle>& b);
const char* qualityText(int q);
void fillJson(JsonArray out);       // web page: LevelControl bottles only (else it uses the values)

}  // namespace gas
