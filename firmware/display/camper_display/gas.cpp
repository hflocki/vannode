// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "gas.h"
#include "bledev.h"
#include "datastore.h"
#include <map>

namespace {

std::map<String, float> capSeen;   // last known capacity per device: an empty bottle has none to derive

float toF(const String& v) {
  char* end;
  float f = strtof(v.c_str(), &end);
  return end == v.c_str() ? NAN : f;
}

String val(const bledev::Dev& d, const char* key) {
  for (auto& e : d.ents) if (e.key == key) return String(e.value);
  return "";
}

std::vector<gas::Bottle> truma() {
  std::vector<gas::Bottle> out;
  for (auto& d : bledev::devices()) {
    if (d.whole || !d.plugin.startsWith("trumalc")) continue;
    gas::Bottle b;
    b.name = bledev::name(d);
    b.pct = toF(val(d, "level"));
    b.kg = toF(val(d, "kg"));
    b.bat = toF(val(d, "battery"));
    b.temp = toF(val(d, "temperature"));
    float q = toF(val(d, "quality"));
    if (!isnan(q)) b.quality = (int)q;
    // size: sent by ble-node 2.13.0+, else derived, else the last known one, else 11 kg
    String id = d.id;
    b.cap = toF(val(d, "size"));
    if (isnan(b.cap) || b.cap <= 0) b.cap = gascalc::capacity(b.kg, b.pct);
    if (!isnan(b.cap)) capSeen[id] = b.cap;
    else if (capSeen.count(id)) b.cap = capSeen[id];
    else if (!isnan(b.kg)) b.cap = 11;
    String st = val(d, "state");
    if (!bledev::online(d)) b.state = "offline";
    else if (isnan(b.pct)) b.state = st.length() ? st : String("keine Daten");
    else if (st == "Keine Daten" || st == "Kein Sensor" || st == "Keine Antwort" || st == "Warte auf Messung") b.state = st;
    b.live = b.state.isEmpty();
    out.push_back(b);
  }
  return out;
}

}  // namespace

namespace gas {

gascalc::Total total(const std::vector<Bottle>& b) {
  std::vector<gascalc::Item> it;
  for (auto& x : b) it.push_back({x.pct, x.kg, x.cap, x.live});
  return gascalc::total(it.data(), it.size());
}

void loop() {
  static uint32_t ver = 0;
  if (ver == bledev::version()) return;
  ver = bledev::version();
  gascalc::Total t = total(truma());
  store::setTrumaGas(t.n, t.live, isnan(t.pct) ? String("") : String(t.pct, 0), isnan(t.kg) ? String("") : String(t.kg, 1));
}

std::vector<Bottle> bottles() {
  if (!store::tankGasActive()) {
    std::vector<Bottle> t = truma();
    if (!t.empty()) return t;
  }
  std::vector<Bottle> out;
  if (!store::has(DP_GAS_PCT)) return out;
  Bottle b;
  b.name = "Gasflasche";
  b.pct = store::getf(DP_GAS_PCT);
  b.litres = store::getf(DP_GAS_L);
  b.bat = store::getf(DP_GAS_BAT);
  b.live = store::gasOnline();
  if (!b.live) b.state = "offline";
  out.push_back(b);
  return out;
}

const char* qualityText(int q) {
  static const char* const T[] = {"keine", "schlecht", "mittel", "gut"};
  return q >= 0 && q <= 3 ? T[q] : "";
}

void fillJson(JsonArray out) {
  if (store::tankGasActive()) return;
  for (auto& b : truma()) {
    JsonObject o = out.add<JsonObject>();
    o["n"] = b.name;
    auto num = [&](const char* k, float v) { if (!isnan(v)) o[k] = v; };
    num("pct", b.pct);
    num("kg", b.kg);
    num("cap", b.cap);
    num("bat", b.bat);
    num("t", b.temp);
    if (b.quality >= 0) o["q"] = b.quality;
    o["on"] = b.live;
    if (b.state.length()) o["st"] = b.state;
  }
}

}  // namespace gas
