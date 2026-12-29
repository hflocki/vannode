// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "tileview.h"

namespace {

using bledev::Dev;
using bledev::Ent;
using namespace tileview;

const char* DEG = "\xC2\xB0";

const Ent* ent(const Dev& d, const char* key) {
  for (auto& e : d.ents) if (e.key == key) return &e;
  return nullptr;
}
String get(const Dev& d, const char* key) {
  const Ent* e = ent(d, key);
  return e ? String(e->value) : String("");
}

// "12.34" -> "12,3 bar" (decimals, unit), "" when there is no number
String num(const String& v, int decimals, const char* unit) {
  if (!v.length()) return "";
  char* end;
  float f = strtof(v.c_str(), &end);
  if (end == v.c_str()) return "";
  String s = String(f, (unsigned)decimals);
  s.replace(".", ",");
  return unit && unit[0] ? s + " " + unit : s;
}
String num(const Dev& d, const char* key, int decimals, const char* unit) { return num(get(d, key), decimals, unit); }

// "" while all is well, else "offline" (node) / "Bluetooth getrennt" (node to the device) / "keine Daten"
String linkState(const Dev& d, bool has) {
  if (!bledev::online(d)) return get(d, "connected") == "OFF" ? "Bluetooth getrennt" : "offline";
  return has ? "" : "keine Daten";
}

// ---- special classes (same texts as the fixed tiles before) ------------------------------------

void fmtAlarm(const Dev& d, View& v) {
  String armed = get(d, "armed"), reason = get(d, "reason"), open = get(d, "open");
  bool alarm = reason.length() && reason != "Kein Alarm" && reason != "-";
  String st = linkState(d, armed.length());
  v.val = !armed.length() ? String("") : alarm ? String("ALARM") : armed == "ON" ? String("Scharf") : String("Unscharf");
  v.sub = st.length() ? st : alarm ? reason : (open.length() && open != "-" && open != "keine") ? String("offen: ") + open : String("alles zu");
  v.valCol = alarm ? TC_WARN : armed == "ON" ? TC_OK : TC_TEXT;
  v.badgeCol = alarm ? TC_WARN : TC_SLATE;
  v.badgeOn = alarm || armed == "ON";
}

void fmtFridge(const Dev& d, View& v) {
  // both zones the same size on the value line: "-17,0° 8,0°", the set points below
  String t1 = num(d, "temp1", 1, DEG), t2 = num(d, "temp2", 1, DEG);
  String err = get(d, "error");
  bool bad = err.length() && err != "Kein Fehler" && err != "-" && err != "0";
  String st = linkState(d, t1.length());
  String s1 = num(d, "set1", 0, DEG), s2 = num(d, "set2", 0, DEG);
  String soll = s1.length() ? String("Soll ") + s1 + (t2.length() && s2.length() ? String(" / ") + s2 : String("")) : String("");
  v.sub = st.length() ? st : bad ? String("Fehler ") + err : soll;
  v.val = t2.length() ? t1 + "  " + t2 : t1.length() ? t1 + "C" : t1;
  v.two = t2.length() > 0;
  v.valCol = bad ? TC_WARN : TC_TEXT;
  v.badgeCol = bad ? TC_WARN : TC_WATER;
  v.badgeOn = t1.length() > 0;
}

void fmtPump(const Dev& d, View& v) {
  String run = get(d, "running"), en = get(d, "enable");
  bool on = run == "ON";
  // pressure large on the value line, the state ("bereit", "läuft", "aus") small below
  String state = !run.length() && !en.length() ? String("") : on ? String("l\xC3\xA4uft") : en == "OFF" ? String("aus") : String("bereit");
  String bar = num(d, "pressure", 1, "bar");
  String st = linkState(d, state.length() || bar.length());
  v.val = bar.length() ? bar : state;
  v.sub = st.length() ? st : bar.length() ? state : String("");
  v.valCol = on ? TC_WATER : TC_TEXT;
  v.badgeCol = TC_WATER;
  v.badgeOn = on;
}

void fmtShelly(const Dev& d, View& v) {
  String out = get(d, "output");
  bool on = out == "ON";
  String st = linkState(d, out.length());
  v.val = !out.length() ? String("") : on ? String("An") : String("Aus");
  v.sub = st.length() ? st : num(d, "power", 0, "W");
  v.valCol = on ? TC_YELLOW : TC_TEXT;
  v.badgeCol = TC_YELLOW;
  v.badgeOn = on;
}

void fmtTpms(const Dev& d, View& v) {
  String warn = get(d, "warning");
  bool bad = warn == "ON";
  String st = !bledev::online(d) ? String("offline") : warn.length() ? String("") : String("keine Daten");
  v.val = !warn.length() ? String("") : bad ? String("Warnung") : String("OK");
  v.sub = st.length() ? st : bad ? get(d, "warning_text") : String("alle R\xC3\xA4""der ok");
  v.valCol = bad ? TC_WARN : TC_OK;
  v.badgeCol = bad ? TC_WARN : TC_SLATE;
  v.badgeOn = bad;
}

void fmtVehicle(const Dev& d, View& v) {
  String fuel = num(d, "fuel", 0, "%");
  String runV = get(d, "running");
  bool run = runV == "ON";
  String adb = num(d, "adblue", 0, "%");
  String st = linkState(d, fuel.length() || runV.length());
  v.val = fuel;
  v.sub = st.length() ? st : String(run ? "Motor l\xC3\xA4uft" : "Motor aus") + (adb.length() ? String(" \xE2\x80\xA2 AdBlue ") + adb : String(""));
  v.valCol = TC_TEXT;
  v.badgeCol = TC_GAS;
  v.badgeOn = run;
}

struct Special {
  const char* tile;     // old fixed home tile
  const char* plugin;   // plugin id (instances: plugin + number, e.g. fridge2)
  Cls cls;
  const char* title;
  Ico icon;
  Col col;
  void (*fmt)(const Dev&, View&);
};
const Special SPECIAL[] = {
  {"alarm",   "wipro",  CL_ALARM,   "Alarm",                 TI_WARN,   TC_SLATE,  fmtAlarm},
  {"fridge",  "fridge", CL_FRIDGE,  "K\xC3\xBChlschrank",    TI_THERMO, TC_WATER,  fmtFridge},
  {"pump",    "pump",   CL_PUMP,    "Wasserpumpe",           TI_TINT,   TC_WATER,  fmtPump},
  {"shelly",  "shelly", CL_SHELLY,  "Shelly",                TI_POWER,  TC_YELLOW, fmtShelly},
  {"tpms",    "tpms",   CL_TPMS,    "Reifendruck",           TI_LOOP,   TC_SLATE,  fmtTpms},
  {"vehicle", "obd",    CL_VEHICLE, "Fahrzeug",              TI_GAS,    TC_GAS,    fmtVehicle},
};

// plugin id "fridge" or an instance "fridge2"
bool ofPlugin(const Dev& d, const char* plugin) {
  if (d.whole) return false;
  size_t n = strlen(plugin);
  const char* p = d.plugin.c_str();
  if (strncmp(p, plugin, n)) return false;
  for (p += n; *p; p++) if (!isdigit((unsigned char)*p)) return false;
  return true;
}

const Special* specialOf(const Dev& d) {
  for (auto& s : SPECIAL) if (ofPlugin(d, s.plugin)) return &s;
  return nullptr;
}

// ---- generic classes ---------------------------------------------------------------------------

bool shown(const Ent& e) { return !e.diag && !e.hidden && !e.config; }

String withUnit(const Ent& e) {
  String v = e.value;
  v.replace(".", ",");
  if (!e.unit.length()) return v;
  if (e.unit == "\xC2\xB0""C") return v + DEG;
  return v + " " + (e.unit == "l" ? String("L") : String(e.unit));   // litres always "L"
}

Ico iconOf(const Dev& d) {
  for (auto& e : d.ents) {
    if (!e.measure || !shown(e)) continue;
    if (e.devClass == "temperature") return TI_THERMO;
    if (e.devClass == "battery" || e.devClass == "voltage") return TI_BATTERY;
    if (e.devClass == "humidity" || e.devClass == "volume" || e.devClass == "water") return TI_TINT;
    if (e.devClass == "power" || e.devClass == "energy" || e.devClass == "current") return TI_POWER;
    if (e.devClass == "pressure") return TI_LOOP;
    break;
  }
  return d.whole ? TI_LIST : TI_BT;
}

Cls genericClass(const Dev& d) {
  int n = 0;
  for (auto& e : d.ents) if (e.measure && shown(e)) n++;
  if (n >= 2) return CL_MULTI;
  if (n == 1) return CL_VALUE;
  for (auto& e : d.ents)
    if ((e.kind == bledev::K_SWITCH || e.kind == bledev::K_BINARY) && shown(e)) return CL_SWITCH;
  return CL_STATE;
}

void fmtGeneric(const Dev& d, View& v) {
  int n = 0;
  for (auto& e : d.ents) {
    if (!e.measure || e.value.isEmpty() || !shown(e) || n >= 2) continue;
    v.val += (n ? "  " : "") + withUnit(e);
    n++;
  }
  bool on = false;
  if (v.val.isEmpty())
    for (auto& e : d.ents) {
      bool fit = v.cls == CL_SWITCH ? (e.kind == bledev::K_SWITCH || e.kind == bledev::K_BINARY)
                                    : (e.kind == bledev::K_SWITCH || e.kind == bledev::K_BINARY || e.kind == bledev::K_SENSOR);
      if (!fit || !shown(e) || e.value.isEmpty()) continue;
      v.val = e.value == "ON" ? String("An") : e.value == "OFF" ? String("Aus") : withUnit(e);
      on = e.value == "ON";
      break;
    }
  bool live = bledev::online(d);
  v.two = n > 1;
  v.small = v.two;   // e.g. two tank contents "90,4 L  164,1 L" do not fit the normal font
  v.sub = live ? String("") : String("offline");
  v.valCol = TC_TEXT;
  v.badgeCol = v.cls == CL_SWITCH ? TC_YELLOW : TC_SLATE;
  v.badgeOn = live && (on || n);
}

}  // namespace

namespace tileview {

const char* aliasPlugin(const String& tileId) {
  for (auto& s : SPECIAL) if (tileId == s.tile) return s.plugin;
  return "";
}

const bledev::Dev* deviceOf(const String& tileId) {
  if (tileId.startsWith("dev:")) return bledev::find(tileId.substring(4));
  const char* p = aliasPlugin(tileId);
  return *p ? bledev::firstOf(p) : nullptr;
}

Cls classOf(const bledev::Dev& d) {
  const Special* s = specialOf(d);
  return s ? s->cls : genericClass(d);
}

const char* className(Cls c) {
  static const char* N[] = {"alarm", "fridge", "pump", "shelly", "tpms", "vehicle", "multi", "value", "switch", "state"};
  return c <= CL_STATE ? N[c] : "state";
}

View make(const String& tileId) {
  View v;
  const bledev::Dev* d = deviceOf(tileId);
  const Special* s = nullptr;
  const char* alias = aliasPlugin(tileId);
  if (d) s = specialOf(*d);
  else if (*alias)
    for (auto& x : SPECIAL) if (!strcmp(x.plugin, alias)) s = &x;

  if (s) {
    v.cls = s->cls;
    v.icon = s->icon;
    v.badgeCol = s->col;
    // own name of the device, else the name of the class (as the fixed tiles before)
    v.title = d ? bledev::name(String(d->id), s->title) : String(s->title);
  } else {
    String id = tileId.startsWith("dev:") ? tileId.substring(4) : tileId;
    v.title = d ? bledev::name(*d) : bledev::name(id, id.substring(id.lastIndexOf('/') + 1));
  }
  if (!d) {   // not discovered (yet): node offline, plugin not set up or retained messages missing
    v.sub = "keine Daten";
    return v;
  }
  if (s) {
    s->fmt(*d, v);
    return v;
  }
  v.cls = genericClass(*d);
  v.icon = iconOf(*d);
  fmtGeneric(*d, v);
  return v;
}

}  // namespace tileview
