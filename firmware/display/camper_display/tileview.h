// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>
#include "bledev.h"

// Tile classes for the devices of all nodes (bledev.*): what a home tile of a device shows.
// Pure logic without LVGL - the panel (ui.cpp) maps colours and icons and draws.
//  - Special classes for known plugins (alarm, fridge, pump, Shelly, tyre pressure, vehicle):
//    own value line and status texts. Picked by the plugin id (also fridge2, shelly2 ...).
//  - Generic classes for everything else, from the entities the discovery announced:
//    MULTI  two measured values side by side (e.g. two temperatures)
//    VALUE  one measured value (sensor with state_class measurement)
//    SWITCH on / off of the first switch or binary sensor
//    STATE  first other state (text sensor)
// New plugins and nodes get a tile without any change here; a special class is only worth it
// when the generic look is not good enough.
namespace tileview {

enum Cls : uint8_t { CL_ALARM, CL_FRIDGE, CL_PUMP, CL_SHELLY, CL_TPMS, CL_VEHICLE,
                     CL_MULTI, CL_VALUE, CL_SWITCH, CL_STATE };
// colours and icons by meaning; the panel and the web page have their own palette
enum Col : uint8_t { TC_TEXT, TC_MUTED, TC_OK, TC_WARN, TC_WATER, TC_YELLOW, TC_GAS, TC_SLATE, TC_PURPLE };
enum Ico : uint8_t { TI_BT, TI_LIST, TI_WARN, TI_THERMO, TI_TINT, TI_POWER, TI_LOOP, TI_GAS, TI_BATTERY };

struct View {
  Cls cls = CL_STATE;
  String title;            // own name (settings), else the name of the device / class
  String val, sub;         // value line ("" = "--"), line below
  Col valCol = TC_TEXT;
  Col badgeCol = TC_SLATE;
  Ico icon = TI_BT;
  bool badgeOn = false;    // badge in colour (else grey)
  bool two = false;        // two values on the value line: smaller font, no badge
  bool small = false;      // value line in the smallest tile font (long generic values)
};

// Old fixed home tiles ("alarm", "fridge" ...) -> plugin id of the device they show ("" = none).
// They show the first instance of that plugin on any plugin node (ble, ble2, ble3, battery).
const char* aliasPlugin(const String& tileId);
// Device shown by a home tile: "dev:<id>" or an old fixed tile; nullptr while not discovered
const bledev::Dev* deviceOf(const String& tileId);
// What the tile shows
View make(const String& tileId);
// Class of a device (for lists and later for the web page)
Cls classOf(const bledev::Dev& d);
const char* className(Cls c);

}  // namespace tileview
