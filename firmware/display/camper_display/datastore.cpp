// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "datastore.h"
#include "settings.h"
#include <vector>

namespace {

struct DpDef {
  const char* key;   // short key for the web page
  Dev         dev;
  const char* sub;   // topic below the device prefix; '#' is replaced by the fan port
  bool        any;   // DEV_BLE only: from any BLE node (ble, ble2, ble3), not just the hatch's
};

// Must match the order of DpId
const DpDef DEFS[DP_COUNT] = {
  {"tank_status", DEV_TANK, "status"},
  {"water_pct",   DEV_TANK, "water/percent"},
  {"water_l",     DEV_TANK, "water/liters"},
  {"grey_pct",    DEV_TANK, "grey/percent"},
  {"grey_l",      DEV_TANK, "grey/liters"},
  {"black_pct",   DEV_TANK, "black/percent"},   // toilet tank (tanklevel 1.16.0+)
  {"black_l",     DEV_TANK, "black/liters"},
  {"black_full",  DEV_TANK, "black/full"},
  {"gas_pct",     DEV_TANK, "gas/level"},
  {"gas_l",       DEV_TANK, "gas/content"},
  {"gas_bat",     DEV_TANK, "gas/battery"},
  {"gas_kg",      DEV_TANK, ""},   // set by setTrumaGas
  {"gas_n",       DEV_TANK, ""},
  {"gas_status",  DEV_TANK, ""},   // set in onMessage: tank status, or that of the BLE gas node

  {"lvl_status",  DEV_LEVEL, "status"},
  {"lvl_pitch",   DEV_LEVEL, "pitch"},
  {"lvl_roll",    DEV_LEVEL, "roll"},
  {"lvl_ok",      DEV_LEVEL, "is_level"},
  {"lvl_tol",     DEV_LEVEL, "tolerance"},
  {"lvl_fl",      DEV_LEVEL, "wedge_fl"},
  {"lvl_fr",      DEV_LEVEL, "wedge_fr"},
  {"lvl_rl",      DEV_LEVEL, "wedge_rl"},
  {"lvl_rr",      DEV_LEVEL, "wedge_rr"},

  {"heat_status", DEV_HEATER, "status"},
  {"heat_alive",  DEV_HEATER, "control_status/alive"},
  {"heat_room",   DEV_HEATER, "control_status/current_temp_room"},
  {"heat_set",    DEV_HEATER, "control_status/room_setpoint"},
  {"heat_hvac",   DEV_HEATER, "control_status/hvac_mode"},
  {"heat_action", DEV_HEATER, "control_status/hvac_action"},
  {"heat_fan",    DEV_HEATER, "control_status/fan_mode"},
  {"heat_wmode",  DEV_HEATER, "control_status/water_mode"},
  {"heat_water",  DEV_HEATER, "control_status/current_temp_water"},
  {"heat_op",     DEV_HEATER, "control_status/operating_status_text"},
  {"heat_err",    DEV_HEATER, "control_status/error_code"},
  {"heat_errflag",DEV_HEATER, "control_status/heater_error"},
  {"heat_nosrc",  DEV_HEATER, "control_status/no_heat_source"},  // ON = heat asked for, gas and electric off
  {"heat_decoke", DEV_HEATER, "control_status/decoke"},
  {"heat_drem",   DEV_HEATER, "control_status/decoke_remaining"},
  {"heat_model",  DEV_HEATER, "control_status/heater_model"},   // fault code meaning per family
  {"heat_timer",  DEV_HEATER, "control_status/timer"},          // "22:00-06:30" or "off" (CP Plus timer)
  {"heat_ttimes", DEV_HEATER, "control_status/timer_times"},    // stored window, also while the timer is off
  {"al_gas",      DEV_HEATER, ""},                              // only with HEAT_SRC_ALDE, see aldeSub()
  {"al_el",       DEV_HEATER, ""},
  {"al_mains",    DEV_HEATER, ""},
  {"al_out",      DEV_HEATER, ""},
  {"al_msg",      DEV_HEATER, ""},
  {"ac_mode",     DEV_HEATER, "control_status/aircon_mode"},     // off / cool / heat / auto / fan_only
  {"ac_set",      DEV_HEATER, "control_status/aircon_setpoint"},
  {"ac_temp",     DEV_HEATER, "control_status/aircon_current_temp"},
  {"ac_action",   DEV_HEATER, "control_status/aircon_action"},   // off / fan / cooling / heating / idle
  {"ac_online",   DEV_HEATER, "control_status/aircon_online"},   // OFF = no shore power
  {"ac_fan",      DEV_HEATER, "control_status/aircon_fan"},      // low / medium / high / night / auto (heater 1.15+)
  {"ac_light",    DEV_HEATER, "control_status/aircon_light"},    // 0-5

  {"fan_status",  DEV_FAN, "status"},
  {"fan_hold",    DEV_FAN, "p#/auto_hold"},
  {"fan_led",     DEV_FAN, "p#/led"},

  {"temp_status", DEV_TEMP, "status"},
  {"temp_list",   DEV_TEMP, "sensors"},
  {"temp_alarm",  DEV_TEMP, "alarm_text"},

  {"bat_status",  DEV_BATTERY, "status"},
  {"bat_list",    DEV_BATTERY, "batteries"},
  {"bat_alarm",   DEV_BATTERY, "alarm_text"},       // "Name: meldet sich nicht; ..."

  {"tb_status",   DEV_BLE, "status"},
  {"tb_alarm",    DEV_BLE, "alarm_text"},           // "Name: meldet sich nicht; ..."
  {"heki_cover",  DEV_BLE, "rvtech/cover"},            // open / closed / opening / closing
  {"heki_pos",    DEV_BLE, "rvtech/cover_position"},   // 0 .. 100 %
  {"heki_rep",    DEV_BLE, "rvtech/reported"},         // raw value, 102 = ventilation
  {"heki_conn",   DEV_BLE, "rvtech/connected"},        // Bluetooth link ON / OFF
  // second roof hatch: plugin instance rvtech2 on any BLE node; the node's status is set in onMessage
  {"tb2_status",  DEV_BLE, "", true},
  {"heki2_cover", DEV_BLE, "rvtech2/cover", true},
  {"heki2_pos",   DEV_BLE, "rvtech2/cover_position", true},
  {"heki2_rep",   DEV_BLE, "rvtech2/reported", true},
  {"heki2_conn",  DEV_BLE, "rvtech2/connected", true},

  // home tiles of further BLE plugins (first instance of each plugin, docs/TOPICS.md)
  {"wp_armed",    DEV_BLE, "wipro/armed", true},         // alarm WiPro III: ON / OFF
  {"wp_reason",   DEV_BLE, "wipro/reason", true},        // alarm reason text
  {"wp_open",     DEV_BLE, "wipro/open", true},          // open contacts (names)
  {"wp_conn",     DEV_BLE, "wipro/connected", true},
  {"fr_t1",       DEV_BLE, "fridge/temp1", true},        // fridge WCS: zone 1 / 2 temperature
  {"fr_t2",       DEV_BLE, "fridge/temp2", true},
  {"fr_s1",       DEV_BLE, "fridge/set1", true},
  {"fr_s2",       DEV_BLE, "fridge/set2", true},
  {"fr_err",      DEV_BLE, "fridge/error", true},
  {"fr_conn",     DEV_BLE, "fridge/connected", true},
  {"pu_run",      DEV_BLE, "pump/running", true},        // water pump CaraWater
  {"pu_en",       DEV_BLE, "pump/enable", true},
  {"pu_pres",     DEV_BLE, "pump/pressure", true},
  {"pu_conn",     DEV_BLE, "pump/connected", true},
  {"sh_out",      DEV_BLE, "shelly/output", true},       // Shelly over Bluetooth
  {"sh_pow",      DEV_BLE, "shelly/power", true},
  {"sh_conn",     DEV_BLE, "shelly/connected", true},
  {"tp_warn",     DEV_BLE, "tpms/warning", true},        // tyre pressure: ON / OFF
  {"tp_text",     DEV_BLE, "tpms/warning_text", true},
  {"ob_run",      DEV_BLE, "obd/running", true},         // vehicle (OBD2): engine running
  {"ob_fuel",     DEV_BLE, "obd/fuel", true},            // fuel level %
  {"ob_adb",      DEV_BLE, "obd/adblue", true},          // AdBlue %
  {"ob_speed",    DEV_BLE, "obd/speed", true},           // km/h
  {"ob_conn",     DEV_BLE, "obd/connected", true},
};

// CampMatic box (ESPHome style climate topics below <heater prefix>), used instead of the
// "sub" column above for the heater when settings.heaterSrc == HEAT_SRC_CAMPMATIC.
// "" = not available. Hot water (40 / 60 °C / off) is put together from two topics, see cmWater*.
const char* const CM_WATER   = "climate/truma_wasser/";
const char* campmaticSub(int i) {
  switch (i) {
    case DP_HEAT_STATUS:   return "status";
    case DP_HEAT_ROOM:     return "climate/truma_heizung/current_temperature/state";
    case DP_HEAT_SETPOINT: return "climate/truma_heizung/target_temperature/state";
    case DP_HEAT_HVAC:     return "climate/truma_heizung/mode/state";
    case DP_HEAT_ACTION:   return "climate/truma_heizung/action/state";
    case DP_HEAT_FANMODE:  return "climate/truma_heizung/fan_mode/state";
    case DP_HEAT_WATER:    return "climate/truma_wasser/current_temperature/state";
    default:               return "";
  }
}
// alde-node (panel bus topics below <alde prefix>) as the heater, settings.heaterSrc == HEAT_SRC_ALDE
const char* aldeSub(int i) {
  switch (i) {
    case DP_HEAT_STATUS:    return "status";
    case DP_HEAT_ALIVE:     return "ci_ok";        // the panel answers
    case DP_HEAT_ROOM:      return "panel_room";
    case DP_HEAT_SETPOINT:  return "target";
    case DP_HEAT_HVAC:      return "panel_on";
    case DP_HEAT_WATERMODE: return "water_mode";
    case DP_HEAT_WATER:     return "water";
    case DP_HEAT_ERROR:     return "error";
    case DP_HEAT_NOSRC:     return "no_heat_source";
    case DP_AL_GAS:         return "gas_enabled";
    case DP_AL_EL:          return "el_level";
    case DP_AL_MAINS:       return "ac_input";
    case DP_AL_OUT:         return "outdoor";
    case DP_AL_MSG:         return "cmd_result";
    default:                return "";
  }
}
// Same values as the heater-node, so tile, page, rules and warnings need no second version
String aldeValue(int i, const String& v, const char* payload, unsigned int len) {
  switch (i) {
    case DP_HEAT_ALIVE: case DP_HEAT_ERROR: case DP_HEAT_NOSRC: case DP_AL_GAS: case DP_AL_MAINS:
      return v == "1" ? "ON" : v == "0" ? "OFF" : "";
    case DP_HEAT_HVAC:      return v == "1" ? "heat" : v == "0" ? "off" : "";
    case DP_HEAT_WATERMODE: return v == "0" ? "off" : v == "1" ? "eco" : v == "2" ? "boost" : "";
    case DP_AL_MSG: {   // {"cmd":..,"result":..,"msg":..}: only what went wrong is shown
      JsonDocument d;
      if (deserializeJson(d, payload, len)) return "";
      String r = d["result"] | "", m = d["msg"] | "";
      if (r != "rejected" && r != "not_applied" && r != "dropped") return "";
      return m.length() ? m : String(r == "not_applied" ? "Bedienteil hat den Wert nicht \xC3\xBC" "bernommen" : "Befehl nicht gesendet");
    }
    default: return v;
  }
}

String cmWaterModeTopic, cmWaterSetTopic;   // full topics, empty unless CampMatic
String cmWaterMode, cmWaterSet;             // last values ("heat"/"off", "40"/"60"/"nan")
float lastHeatSet = NAN;                    // last real heater setpoint (CampMatic: "nan" while off)

String values[DP_COUNT];
String topics[DP_COUNT];
bool   dirty[2][DP_COUNT];

std::vector<String> tileVals;
std::vector<bool>   tileSeen;
std::vector<uint32_t> tileAt;             // millis() of the last message
std::vector<String> tileRawVals;          // as received, before valMap

// "close=Zu,open=Offen": shown text for a received value (case ignored), unchanged if not listed
String mapValue(const String& map, const String& v) {
  int pos = 0;
  while (pos < (int)map.length()) {
    int end = map.indexOf(',', pos);
    if (end < 0) end = map.length();
    String part = map.substring(pos, end);
    pos = end + 1;
    int eq = part.indexOf('=');
    if (eq <= 0) continue;
    String from = part.substring(0, eq), to = part.substring(eq + 1);
    from.trim();
    to.trim();
    if (from.equalsIgnoreCase(v)) return to;
  }
  return v;
}
std::vector<bool>   tileDirtyF[2];

const String EMPTY;

// BLE node with the roof hatch: ble, ble2 or ble3 - the one an rvtech topic came from
// (tool until then)
String bleActive;
// BLE node with the second roof hatch (rvtech2) and the last status of every BLE node
String heki2Node;
String bleStatus[3];
// Gas from a BLE gas plugin (dimes, mopeka, mopeka_std, senso4s, trumalc) when the tank node
// sends no gas values: the BLE node it came from. The tank node always wins once it sends gas.
const char* const BLE_GAS_TYPES[] = {"dimes/", "mopeka/", "mopeka_std/", "senso4s/", "trumalc/"};
bool tankGas = false;
int gasNode = -1;   // 0..2 = ble, ble2, ble3
int trumaN = 0, trumaLive = 0;   // LevelControl bottles known / with current values (gas.cpp)
const String& blePrefixNow() {
  const String* all[] = {&settings.prefixBle, &settings.prefixBle2, &settings.prefixBle3};
  for (auto p : all) if (p->length() && *p == bleActive) return *p;
  return settings.prefixBle.length() ? settings.prefixBle : settings.prefixBle2.length() ? settings.prefixBle2 : settings.prefixBle3;
}

const String& prefixOf(Dev d) {
  switch (d) {
    case DEV_TANK:   return settings.prefixTank;
    case DEV_LEVEL:  return settings.prefixLevel;
    case DEV_HEATER: return settings.heaterSrc == HEAT_SRC_ALDE ? settings.prefixAlde : settings.prefixHeater;
    case DEV_TEMP:   return settings.prefixTemp;
    case DEV_BATTERY: return settings.prefixBattery;
    case DEV_BLE: return blePrefixNow();
    default:         return settings.prefixFan;
  }
}

void setDp(int i, const String& v) {
  if (values[i] == v) return;
  values[i] = v;
  dirty[0][i] = dirty[1][i] = true;
}

// Resolve a dotted JSON path ("a.b.c") and return the value as text.
bool extractJson(const char* payload, unsigned int len, const String& key, int8_t decimals, String& out) {
  JsonDocument doc;
  if (deserializeJson(doc, payload, len)) return false;
  JsonVariant v = doc.as<JsonVariant>();
  int start = 0;
  while (start <= (int)key.length()) {
    int dot = key.indexOf('.', start);
    String part = key.substring(start, dot < 0 ? key.length() : dot);
    if (v.is<JsonArray>()) v = v[part.toInt()];
    else                   v = v[part];
    if (v.isNull()) return false;
    if (dot < 0) break;
    start = dot + 1;
  }
  if (v.is<bool>())        out = v.as<bool>() ? "ON" : "OFF";
  else if (v.is<float>() && decimals >= 0) out = String(v.as<float>(), (unsigned)decimals);
  else if (v.is<const char*>()) out = v.as<const char*>();
  else { out = ""; serializeJson(v, out); }
  return true;
}

String formatRaw(const char* payload, unsigned int len, int8_t decimals) {
  String s;
  s.reserve(len);
  for (unsigned int i = 0; i < len; i++) s += payload[i];
  s.trim();
  if (decimals >= 0 && s.length()) {
    char* end;
    float f = strtof(s.c_str(), &end);
    if (end != s.c_str() && *end == 0) s = String(f, (unsigned)decimals);
  }
  return s;
}

} // namespace

// online state of the gas source
static void setGasStatus() {
  setDp(DP_GAS_STATUS, tankGas ? values[DP_TANK_STATUS]
                     : trumaN ? String(trumaLive ? "online" : "offline")
                     : gasNode < 0 ? values[DP_TANK_STATUS] : bleStatus[gasNode]);
}

namespace store {

void begin() {
  rebuildTopics();
}

void rebuildTopics() {
  bool cm = settings.heaterSrc == HEAT_SRC_CAMPMATIC, al = settings.heaterSrc == HEAT_SRC_ALDE;
  for (int i = 0; i < DP_COUNT; i++) {
    const String& pre = prefixOf(DEFS[i].dev);
    String sub = DEFS[i].dev != DEV_HEATER ? DEFS[i].sub : cm ? campmaticSub(i) : al ? aldeSub(i) : DEFS[i].sub;
    String t;
    if (pre.length() && sub.length()) {
      sub.replace("#", String(settings.fanPort));
      t = pre + "/" + sub;
      // inetx-node: values below the heater topic, the node itself is online / offline on its own
      if (i == DP_HEAT_STATUS && settings.heaterSrc == HEAT_SRC_INETX)
        t = settings.prefixInetx.length() ? settings.prefixInetx + "/status" : String("");
    }
    if (t != topics[i]) setDp(i, "");   // value of a topic that is no longer read
    topics[i] = t;
  }
  const String& hp = settings.prefixHeater;
  cmWaterModeTopic = cm && hp.length() ? hp + "/" + CM_WATER + "mode/state" : String("");
  cmWaterSetTopic  = cm && hp.length() ? hp + "/" + CM_WATER + "target_temperature/state" : String("");
  cmWaterMode = cmWaterSet = "";
  heki2Node = "";   // found again from the (retained) rvtech2 topics after resubscribing
  for (auto& b : bleStatus) b = "";
  tankGas = false;
  gasNode = -1;
  trumaN = trumaLive = 0;
  setDp(DP_GAS_KG, "");
  setDp(DP_GAS_N, "");
  size_t n = settings.tiles.size();
  tileVals.assign(n, String());
  tileSeen.assign(n, false);
  tileAt.assign(n, millis());
  tileRawVals.assign(n, String());
  tileDirtyF[0].assign(n, true);
  tileDirtyF[1].assign(n, true);
}

bool onMessage(const char* topic, const char* payload, unsigned int len) {
  bool used = false;
  // Roof hatch on another BLE node (ble2 / ble3): follow it
  {
    const String* all[] = {&settings.prefixBle, &settings.prefixBle2, &settings.prefixBle3};
    for (auto p : all) {
      if (p->isEmpty() || *p == blePrefixNow()) continue;
      String hatch = *p + "/rvtech/";
      if (strncmp(topic, hatch.c_str(), hatch.length()) == 0) {
        bleActive = *p;
        for (int i = 0; i < DP_COUNT; i++) {   // only the BLE datapoints (tiles keep their values)
          if (DEFS[i].dev != DEV_BLE || DEFS[i].any) continue;
          String t = blePrefixNow() + "/" + DEFS[i].sub;
          if (t != topics[i]) setDp(i, "");
          topics[i] = t;
        }
        break;
      }
    }
  }
  // "<ble prefix>/..." of any BLE node: rest of the topic for the plugins read from every node
  const char* bleRest = nullptr;
  {
    const String* all[] = {&settings.prefixBle, &settings.prefixBle2, &settings.prefixBle3};
    for (auto p : all) {
      size_t n = p->length();
      if (n && strncmp(topic, p->c_str(), n) == 0 && topic[n] == '/') { bleRest = topic + n + 1; break; }
    }
  }
  // second roof hatch: remember its node, its online state is that node's status
  {
    const String* all[] = {&settings.prefixBle, &settings.prefixBle2, &settings.prefixBle3};
    for (int k = 0; k < 3; k++) {
      const String& p = *all[k];
      size_t n = p.length();
      if (!n || strncmp(topic, p.c_str(), n) != 0 || topic[n] != '/') continue;
      if (!strcmp(topic + n + 1, "status")) bleStatus[k] = formatRaw(payload, len, -1);
      if (!strncmp(topic + n + 1, "rvtech2/", 8)) heki2Node = p;
      if (heki2Node.length() && heki2Node == p) setDp(DP_TB2_STATUS, bleStatus[k]);
      break;
    }
  }
  for (int i = 0; i < DP_COUNT; i++) {
    bool hit = DEFS[i].any ? (bleRest && strcmp(bleRest, DEFS[i].sub) == 0)
                           : (topics[i].length() && topics[i] == topic);
    if (hit) {
      String v = formatRaw(payload, len, -1);
      // "nan" = no value (CampMatic sends it as setpoint while heating or water is off)
      if (v.equalsIgnoreCase("nan") || v.equalsIgnoreCase("inf") || v.equalsIgnoreCase("-inf")) v = "";
      if (settings.heaterSrc == HEAT_SRC_ALDE && DEFS[i].dev == DEV_HEATER) v = aldeValue(i, v, payload, len);
      setDp(i, v);
      if (i == DP_HEAT_SETPOINT && v.length() && v.toFloat() >= 5) lastHeatSet = v.toFloat();
      if ((i == DP_GAS_PCT || i == DP_GAS_L) && v.length() && !tankGas) {
        tankGas = true;
        setDp(DP_GAS_KG, "");
        setDp(DP_GAS_N, "");
      }
      used = true;
    }
  }
  // Gas from a BLE gas plugin (first instance, any BLE node), only while the tank node sends none.
  // level -> gas_pct, content (litres) -> gas_l, battery -> gas_bat; trumalc has no litres.
  // LevelControl bottles known from their discovery are summed in gas.cpp instead.
  if (bleRest && !tankGas && !trumaN) {
    for (auto g : BLE_GAS_TYPES) {
      size_t n = strlen(g);
      if (strncmp(bleRest, g, n) != 0) continue;
      const char* k = bleRest + n;
      int dp = !strcmp(k, "level") ? DP_GAS_PCT : !strcmp(k, "content") ? DP_GAS_L
             : !strcmp(k, "battery") ? DP_GAS_BAT : -1;
      if (dp >= 0) {
        const String* all[] = {&settings.prefixBle, &settings.prefixBle2, &settings.prefixBle3};
        for (int j = 0; j < 3; j++) {
          size_t pn = all[j]->length();
          if (pn && strncmp(topic, all[j]->c_str(), pn) == 0 && topic[pn] == '/') { gasNode = j; break; }
        }
        String v = formatRaw(payload, len, -1);
        if (v.equalsIgnoreCase("nan")) v = "";
        setDp(dp, v);
        used = true;
      }
      break;
    }
  }
  setGasStatus();
  // CampMatic hot water: mode heat/off plus setpoint 40 / 60 -> water_mode off / eco / high
  bool wm = cmWaterModeTopic.length() && cmWaterModeTopic == topic;
  bool ws = cmWaterSetTopic.length() && cmWaterSetTopic == topic;
  if (wm || ws) {
    (wm ? cmWaterMode : cmWaterSet) = formatRaw(payload, len, -1);
    float set = cmWaterSet.toFloat();
    String mode = cmWaterMode.isEmpty() ? String("")
                : cmWaterMode != "heat" ? String("off")
                : set >= 50 ? String("high") : String("eco");
    setDp(DP_HEAT_WATERMODE, mode);
    used = true;
  }
  for (size_t i = 0; i < settings.tiles.size() && i < tileVals.size(); i++) {
    const Tile& t = settings.tiles[i];
    if (t.topic.isEmpty() || t.topic != topic) continue;
    String v;
    bool ok = t.key.length() ? extractJson(payload, len, t.key, t.decimals, v)
                             : (v = formatRaw(payload, len, t.decimals), true);
    if (!ok) continue;   // key not in this message (z2m sends partial updates too)
    tileAt[i] = millis();
    tileRawVals[i] = v;
    if (t.valMap.length()) v = mapValue(t.valMap, v);
    if (!tileSeen[i] || tileVals[i] != v) {
      tileVals[i] = v;
      tileSeen[i] = true;
      tileDirtyF[0][i] = tileDirtyF[1][i] = true;
    }
    used = true;
  }
  return used;
}

const String& blePrefix()       { return blePrefixNow(); }
const String& heki2Prefix()     { return heki2Node; }
const String& get(DpId id)      { return values[id]; }
bool has(DpId id)               { return values[id].length() > 0; }
float lastHeaterSetpoint()      { return lastHeatSet; }
float getf(DpId id, float def) {
  if (!has(id)) return def;
  char* end;
  float f = strtof(values[id].c_str(), &end);
  return end == values[id].c_str() ? def : f;
}

bool devOnline(Dev d) {
  static const DpId st[DEV_COUNT] = {DP_TANK_STATUS, DP_LVL_STATUS, DP_HEAT_STATUS, DP_FAN_STATUS, DP_TEMP_STATUS,
                                         DP_BAT_STATUS, DP_TB_STATUS};
  return values[st[d]] == "online";
}

bool tankGasActive()            { return tankGas; }
void setTrumaGas(int n, int live, const String& pct, const String& kg) {
  bool had = trumaN > 0;
  trumaN = n;
  trumaLive = live;
  if (!tankGas && (n || had)) {
    setDp(DP_GAS_PCT, pct);
    setDp(DP_GAS_L, "");
    setDp(DP_GAS_BAT, "");
    setDp(DP_GAS_KG, kg);
    setDp(DP_GAS_N, live && live < n ? String(live) + "/" + String(n) : String(""));
  }
  setGasStatus();
}
bool gasOnline()                { return values[DP_GAS_STATUS] == "online"; }

size_t tileCount()              { return tileVals.size(); }
const String& tile(size_t i)    { return i < tileVals.size() ? tileVals[i] : EMPTY; }
bool tileHas(size_t i)          { return i < tileSeen.size() && tileSeen[i]; }
uint32_t tileAgeMs(size_t i)    { return i < tileAt.size() ? millis() - tileAt[i] : 0; }
const String& tileRaw(size_t i) { return i < tileRawVals.size() ? tileRawVals[i] : EMPTY; }
bool tileOn(size_t i) {
  if (i >= tileVals.size() || i >= settings.tiles.size()) return false;
  return tileVals[i].equalsIgnoreCase(settings.tiles[i].stateOn);
}

const char*   dpKey(DpId id)    { return DEFS[id].key; }
const String& dpTopic(DpId id)  { return topics[id]; }
const char*   devPrefix(Dev d)  { return prefixOf(d).c_str(); }

bool takeDirty(Consumer c, bool& anyDp, bool& anyTile) {
  anyDp = anyTile = false;
  for (int i = 0; i < DP_COUNT; i++) if (dirty[c][i]) { anyDp = true; break; }
  for (size_t i = 0; i < tileDirtyF[c].size(); i++) if (tileDirtyF[c][i]) { anyTile = true; break; }
  return anyDp || anyTile;
}

bool dpDirty(Consumer c, DpId id)     { return dirty[c][id]; }
bool tileDirty(Consumer c, size_t i)  { return i < tileDirtyF[c].size() && tileDirtyF[c][i]; }

void clearDirty(Consumer c) {
  for (int i = 0; i < DP_COUNT; i++) dirty[c][i] = false;
  for (size_t i = 0; i < tileDirtyF[c].size(); i++) tileDirtyF[c][i] = false;
}

void markAllDirty() {
  for (int c = 0; c < 2; c++) {
    for (int i = 0; i < DP_COUNT; i++) dirty[c][i] = true;
    for (size_t i = 0; i < tileDirtyF[c].size(); i++) tileDirtyF[c][i] = true;
  }
}

void fillJson(JsonObject vals, bool onlyDirty) {
  for (int i = 0; i < DP_COUNT; i++) {
    if (onlyDirty && !dirty[C_WEB][i]) continue;
    vals[DEFS[i].key] = values[i];
  }
  for (size_t i = 0; i < tileVals.size(); i++) {
    if (onlyDirty && !tileDirtyF[C_WEB][i]) continue;
    if (!tileSeen[i]) continue;
    vals["t" + String(i)] = tileVals[i];
  }
}

bool extract(const char* payload, unsigned int len, const String& key, String& out) {
  if (key.isEmpty()) { out = formatRaw(payload, len, -1); return true; }
  return extractJson(payload, len, key, -1, out);
}

} // namespace store
