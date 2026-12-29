// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// Central value store. Everything shown on the display and on the web page
// comes from here; MQTT writes into it, the UI and the WebSocket read from it.
// Only touched from the Arduino loop task.

enum Dev : uint8_t { DEV_TANK, DEV_LEVEL, DEV_HEATER, DEV_FAN, DEV_TEMP, DEV_BATTERY, DEV_BLE, DEV_COUNT };

// Fixed datapoint ids (index into the table in datastore.cpp)
enum DpId : uint8_t {
  // tank firmware
  DP_TANK_STATUS, DP_WATER_PCT, DP_WATER_L, DP_GREY_PCT, DP_GREY_L, DP_BLACK_PCT, DP_BLACK_L, DP_BLACK_FULL, DP_GAS_PCT, DP_GAS_L, DP_GAS_BAT,
  DP_GAS_KG, DP_GAS_N,   // Truma LevelControl: gas left (kg), "1/2" if not all bottles answer
  DP_GAS_STATUS,   // online state of the gas source: tank node, or the BLE node with a gas plugin
  // level sensor
  DP_LVL_STATUS, DP_LVL_PITCH, DP_LVL_ROLL, DP_LVL_OK, DP_LVL_TOL, DP_LVL_FL, DP_LVL_FR, DP_LVL_RL, DP_LVL_RR,
  // heater
  DP_HEAT_STATUS, DP_HEAT_ALIVE, DP_HEAT_ROOM, DP_HEAT_SETPOINT, DP_HEAT_HVAC, DP_HEAT_ACTION,
  DP_HEAT_FANMODE, DP_HEAT_WATERMODE, DP_HEAT_WATER, DP_HEAT_OPSTATUS, DP_HEAT_ERRCODE, DP_HEAT_ERROR, DP_HEAT_NOSRC,
  DP_HEAT_DECOKE, DP_HEAT_DECOKE_REM, DP_HEAT_MODEL, DP_HEAT_TIMER, DP_HEAT_TIMES,
  // Alde (alde-node) as the heater: gas release, electric level 0-3 kW, 230 V, outdoor, last refused command
  DP_AL_GAS, DP_AL_EL, DP_AL_MAINS, DP_AL_OUT, DP_AL_MSG,
  // aircon (Truma Aventa) via the heater-node, only sent when the CP Plus lists an aircon
  DP_AC_MODE, DP_AC_SET, DP_AC_TEMP, DP_AC_ACTION, DP_AC_ONLINE, DP_AC_FAN, DP_AC_LIGHT,
  // maxxfan
  DP_FAN_STATUS, DP_FAN_HOLD, DP_FAN_LED,
  // temp-node: JSON list of all sensors + readable alarm text
  DP_TEMP_STATUS, DP_TEMP_LIST, DP_TEMP_ALARM,
  // battery-node: JSON list of all batteries
  DP_BAT_STATUS, DP_BAT_LIST, DP_BAT_ALARM,
  // ble-node: roof hatch (plugin rvtech)
  DP_TB_STATUS, DP_TB_ALARM, DP_HEKI_COVER, DP_HEKI_POS, DP_HEKI_REP, DP_HEKI_CONN,
  // second roof hatch (plugin instance rvtech2, on any BLE node) + status of its node
  DP_TB2_STATUS, DP_HEKI2_COVER, DP_HEKI2_POS, DP_HEKI2_REP, DP_HEKI2_CONN,
  // further plugins of the BLE nodes for home tiles (taken from ble, ble2 or ble3)
  DP_WP_ARMED, DP_WP_REASON, DP_WP_OPEN, DP_WP_CONN,
  DP_FR_T1, DP_FR_T2, DP_FR_S1, DP_FR_S2, DP_FR_ERR, DP_FR_CONN,
  DP_PU_RUN, DP_PU_EN, DP_PU_PRES, DP_PU_CONN,
  DP_SH_OUT, DP_SH_POW, DP_SH_CONN,
  DP_TP_WARN, DP_TP_TEXT,
  DP_OB_RUN, DP_OB_FUEL, DP_OB_ADB, DP_OB_SPEED, DP_OB_CONN,
  DP_COUNT
};

namespace store {
  void begin();
  void rebuildTopics();                    // after prefix / tile changes

  // MQTT input. Returns true if the topic belonged to a datapoint or tile.
  bool onMessage(const char* topic, const char* payload, unsigned int len);

  const String& get(DpId id);
  float         getf(DpId id, float def = NAN);
  bool          has(DpId id);
  bool          devOnline(Dev d);          // device status topic says "online"
  bool          gasOnline();               // gas values come from an online node (tank or BLE)
  bool          tankGasActive();           // the tank node sends gas values
  void          setTrumaGas(int n, int live, const String& pct, const String& kg);   // sum of the bottles (gas.cpp)
  const String& blePrefix();               // BLE node with the roof hatch (ble, ble2 or ble3)
  const String& heki2Prefix();             // BLE node with the second roof hatch (rvtech2), "" = none seen
  float         lastHeaterSetpoint();      // last setpoint >= 5 °C seen (NAN = none), kept while the heater is off

  size_t        tileCount();
  const String& tile(size_t i);
  bool          tileHas(size_t i);
  bool          tileOn(size_t i);          // for switch tiles
  uint32_t      tileAgeMs(size_t i);       // since the last message for this tile (or since start)
  const String& tileRaw(size_t i);         // value as received, before the tile's text mapping
  // value of a JSON key ("a.b" for nested objects) or the whole payload if key is empty
  bool extract(const char* payload, unsigned int len, const String& key, String& out);

  const char*   dpKey(DpId id);            // short key used on the web page

  // full topic for a datapoint (empty if disabled)
  const String& dpTopic(DpId id);
  const char*   devPrefix(Dev d);

  // Change tracking: two independent consumers (display, web)
  enum Consumer : uint8_t { C_UI = 0, C_WEB = 1 };
  bool takeDirty(Consumer c, bool& anyDp, bool& anyTile);
  bool dpDirty(Consumer c, DpId id);       // read without clearing
  bool tileDirty(Consumer c, size_t i);
  void clearDirty(Consumer c);
  void markAllDirty();

  // JSON snapshot / delta for the web page
  void fillJson(JsonObject vals, bool onlyDirty);
}
