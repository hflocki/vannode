// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "rutos.h"
#include "cerbo.h"
#include "config.h"
#include "depart.h"
#include "evlog.h"
#include "mqtt_client.h"
#include "router.h"
#include "settings.h"
#include "weather.h"
#include "wifi_manager.h"
#include <HTTPClient.h>
#include <NetworkClient.h>
#include <NetworkClientSecure.h>
#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <map>
#include <vector>

namespace rutos {
namespace {

// ---- country table (MCC of the serving cell) -----------------------------------------------
// grp 1 = EU / EEA (EU roaming rules), 2 = Switzerland and United Kingdom, 0 = other
struct Mcc { uint16_t mcc; const char* cc; uint8_t grp; };
const Mcc MCCS[] = {
  {202, "GR", 1}, {204, "NL", 1}, {206, "BE", 1}, {208, "FR", 1}, {212, "MC", 0}, {213, "AD", 0},
  {214, "ES", 1}, {216, "HU", 1}, {218, "BA", 0}, {219, "HR", 1}, {220, "RS", 0}, {221, "XK", 0},
  {222, "IT", 1}, {225, "VA", 0}, {226, "RO", 1}, {228, "CH", 2}, {230, "CZ", 1}, {231, "SK", 1},
  {232, "AT", 1}, {234, "GB", 2}, {235, "GB", 2}, {238, "DK", 1}, {240, "SE", 1}, {242, "NO", 1},
  {244, "FI", 1}, {246, "LT", 1}, {247, "LV", 1}, {248, "EE", 1}, {250, "RU", 0}, {255, "UA", 0},
  {257, "BY", 0}, {259, "MD", 0}, {260, "PL", 1}, {262, "DE", 1}, {266, "GI", 0}, {268, "PT", 1},
  {270, "LU", 1}, {272, "IE", 1}, {274, "IS", 1}, {276, "AL", 0}, {278, "MT", 1}, {280, "CY", 1},
  {282, "GE", 0}, {283, "AM", 0}, {284, "BG", 1}, {286, "TR", 0}, {292, "SM", 0}, {293, "SI", 1},
  {294, "MK", 0}, {295, "LI", 1}, {297, "ME", 0}, {302, "CA", 0}, {310, "US", 0}, {311, "US", 0},
  {312, "US", 0}, {313, "US", 0}, {314, "US", 0}, {315, "US", 0}, {316, "US", 0}, {400, "AZ", 0},
  {602, "EG", 0}, {603, "DZ", 0}, {604, "MA", 0}, {605, "TN", 0},
};
const Mcc* findMcc(const String& mcc) {
  int m = mcc.toInt();
  for (auto& e : MCCS) if (e.mcc == m) return &e;
  return nullptr;
}

// ---- timing ---------------------------------------------------------------------------------
const uint32_t LIMIT_EVERY      = 4;                  // data limits every 4th poll
const uint32_t WAN_DOWN_MS      = 60UL * 1000;        // WiFi uplink without internet this long: mobile on
const uint32_t WAN_UP_MS        = 120UL * 1000;       // WiFi uplink with internet this long: mobile off
const uint32_t APPLY_GAP_MS     = 30UL * 1000;        // at most one change per interface in this time
const uint32_t SWITCH_GAP_MS    = 5UL * 60 * 1000;    // SIM switch because of the country
const uint32_t NOINET_SWITCH_MS = 4UL * 60 * 1000;    // mobile without internet this long: try the other SIM
const uint32_t NOINET_GAP_MS    = 10UL * 60 * 1000;
const uint32_t STOP_REMIND_MS   = 20UL * 60 * 1000;   // reminder after stopping
const uint32_t OFFLINE_WARN_MS  = 5UL * 60 * 1000;    // router not reachable this long: warning
const uint32_t GPS_FRESH_MS     = 2UL * 60 * 1000;

// ---- state ----------------------------------------------------------------------------------
struct Iface {
  String id, name;
  bool   wan = false, enabled = false;
  int    sim = 0;          // 1 / 2 for mobile interfaces, 0 = other
  int    metric = 0;
  String fo;               // failover state: online, offline, standby, notracking, disabled, "" = unknown
};
struct Limit { String iface; double used = 0, limit = 0; bool en = false; };

struct State {
  bool     ok = false;              // last poll worked
  String   err;
  uint32_t okAt = 0;                // millis of the last good poll
  uint32_t seq = 0;                 // counts good polls
  String   model, fw;
  bool     inet = false;            // router has internet (IPv4)
  bool     inetKnown = false;       // the router gave a clear answer (its internet check can be off)
  // modem
  String   modem;                   // id like "1-1"
  int      sim = 0, simCount = 0;
  String   oper, operState, mcc, net, band, conn;
  bool     reg = false, roam = false;
  float    rssi = NAN, rsrp = NAN, sinr = NAN, sq = NAN;
  std::vector<Iface> ifs;
  std::vector<Limit> lims;
  // gps
  float    lat = NAN, lon = NAN, spd = NAN;
  int      fix = -1, sats = -1;
  uint32_t gpsAt = 0, gpsSeq = 0;
  // automation
  String   pref;                    // id of the preferred WAN
  bool     prefOk = false;          // preferred WAN passes traffic
  bool     need = false;            // mobile data wanted right now
  bool     blk[2] = {false, false}; // SIM wanted but not allowed in this country
  String   note;                    // what the automation did last
};

SemaphoreHandle_t mtx = nullptr;
void take() { if (!mtx) mtx = xSemaphoreCreateMutex(); xSemaphoreTake(mtx, portMAX_DELAY); }
void give() { xSemaphoreGive(mtx); }
struct Lock { Lock() { take(); } ~Lock() { give(); } };

State st;
volatile bool relogin = false;
volatile bool pollNow = false;
volatile uint32_t boostUntil = 0;   // millis, 0 = no boost
TaskHandle_t task = nullptr;
volatile bool held = false;          // no requests while somebody else needs the RAM (hold())
volatile bool working = false;       // requests running right now

struct Action { char k[16]; char v[16]; };
QueueHandle_t actions = nullptr;

// parking place (main loop only)
Preferences prefs;
float parkLat = NAN, parkLon = NAN;
time_t parkAt = 0;
bool lastDriving = false;
uint32_t stoppedAt = 0;
uint32_t lastPub = 0, pubSeq = 0, lastGpsSeq = 0;

// ---- HTTP -----------------------------------------------------------------------------------
class Api {
 public:
  String err;

  void reset() { token = ""; release(); }

  // Close the connection but keep the login. An open TLS session holds about 40 kB of internal
  // RAM; kept between two polls it leaves too little for weather, Pushover and GitHub (error -1).
  void release() { http.end(); tls.stop(); plain.stop(); }

  // GET / PUT / POST <base>/api<path>; data = the "data" member of the answer (filtered)
  bool call(const char* method, const String& path, const String& body, JsonDocument& out,
            JsonDocument* filter = nullptr) {
    if (!setup()) return false;
    for (int attempt = 0; attempt < 2; attempt++) {
      if (token.isEmpty() && !login()) return false;
      int code = send(method, path, body);
      if (code == 401 && attempt == 0) { token = ""; http.end(); continue; }
      if (code <= 0) { err = "Keine Verbindung (" + String(code) + ")"; http.end(); return false; }
      String s = http.getString();
      if (code == 404) { err = "Nicht vorhanden: " + path; return false; }
      if (code >= 400) { err = "HTTP " + String(code) + " " + path; return false; }
      DeserializationError e = filter ? deserializeJson(out, s, DeserializationOption::Filter(*filter))
                                      : deserializeJson(out, s);
      if (e) { err = String("JSON ") + e.c_str() + " " + path; return false; }
      if (!(out["success"] | false)) {
        const char* m = out["errors"][0]["error"] | "Anfrage abgelehnt";
        err = String(m) + " (" + path + ")";
        if (out["errors"][0]["source"] == "Authorization") token = "";
        return false;
      }
      return true;
    }
    err = "Anmeldung abgelaufen";
    return false;
  }

 private:
  NetworkClientSecure tls;
  NetworkClient plain;
  HTTPClient http;
  String base, token, user, pass;
  bool isTls = true;

  bool setup() {
    String h = settings.rtHost;
    h.trim();
    while (h.endsWith("/")) h.remove(h.length() - 1);
    bool t = true;
    if (h.startsWith("http://")) { t = false; h = h.substring(7); }
    else if (h.startsWith("https://")) h = h.substring(8);
    if (h.isEmpty()) { err = "Keine Router-Adresse"; return false; }
    String b = String(t ? "https://" : "http://") + h;
    if (b != base || settings.rtUser != user || settings.rtPass != pass || relogin) {
      relogin = false;
      base = b;
      isTls = t;
      user = settings.rtUser;
      pass = settings.rtPass;
      token = "";
      http.end();
    }
    return true;
  }

  int send(const char* method, const String& path, const String& body) {
    // The router uses a self-signed certificate: the address in the settings is trusted instead.
    if (isTls) { tls.setInsecure(); http.begin(tls, base + "/api" + path); }
    else       { http.begin(plain, base + "/api" + path); }
    http.setReuse(true);
    http.setTimeout(15000);
    http.setConnectTimeout(5000);
    http.addHeader("Content-Type", "application/json");
    if (token.length()) http.addHeader("Authorization", "Bearer " + token);
    return http.sendRequest(method, body.length() ? (uint8_t*)body.c_str() : nullptr, body.length());
  }

  bool login() {
    if (user.isEmpty()) { err = "Kein Benutzer eingestellt"; return false; }
    JsonDocument b;
    b["username"] = user;
    b["password"] = pass;
    String body;
    serializeJson(b, body);
    int code = send("POST", "/login", body);
    if (code <= 0) { err = "Router nicht erreichbar (" + String(code) + ")"; http.end(); return false; }
    String s = http.getString();
    JsonDocument d;
    if (deserializeJson(d, s) || !(d["success"] | false)) {
      if (code == 401 || code == 200) err = "Anmeldung abgelehnt (Benutzer / Passwort / API-Zugriff?)";
      else err = "Anmeldung: HTTP " + String(code);
      return false;
    }
    token = d["data"]["token"] | "";
    if (token.isEmpty()) { err = "Kein Token vom Router"; return false; }
    Serial.println("[rutos] logged in");
    return true;
  }
};

Api api;

float num(JsonVariantConst v) {
  if (v.is<float>() || v.is<int>()) return v.as<float>();
  if (v.is<const char*>()) {
    const char* s = v.as<const char*>();
    char* end;
    float f = strtof(s, &end);
    if (end != s) return f;
  }
  return NAN;
}
int inum(JsonVariantConst v, int def) { float f = num(v); return isnan(f) ? def : (int)lroundf(f); }
String str(JsonVariantConst v) {
  if (v.is<bool>()) return v.as<bool>() ? "1" : "0";
  if (v.is<const char*>()) return v.as<const char*>();
  if (v.is<int>()) return String(v.as<int>());
  return "";
}

// ---- poll -----------------------------------------------------------------------------------
bool readModem(State& s) {
  JsonDocument f;
  JsonObject m = f["data"].add<JsonObject>();
  for (const char* k : {"id", "active_sim", "sim_count", "operator", "operator_state", "operator_state_id", "conntype", "ntype", "band",
                        "rssi", "rsrp", "sinr", "signal_quality", "data_conn_state", "primary", "builtin"})
    m[k] = true;
  m["cell_info"].add<JsonObject>()["mcc"] = true;
  f["success"] = true;
  f["errors"] = true;
  JsonDocument d;
  if (!api.call("GET", "/modems/status", "", d, &f)) return false;
  JsonArrayConst a = d["data"].as<JsonArrayConst>();
  if (a.size() == 0) { s.modem = ""; return true; }   // router without modem
  JsonVariantConst mo = a[0];
  for (JsonVariantConst x : a) if (inum(x["primary"], 0) == 1) { mo = x; break; }
  s.modem = str(mo["id"]);
  s.sim = inum(mo["active_sim"], 0);
  s.simCount = inum(mo["sim_count"], 0);
  s.oper = str(mo["operator"]);
  s.operState = str(mo["operator_state"]);
  String os = s.operState;
  os.toLowerCase();
  int osId = inum(mo["operator_state_id"], -1);   // 1 = registered (home), 5 = roaming
  s.roam = osId >= 0 ? osId == 5 : os.indexOf("roaming") >= 0;
  s.reg = s.roam || (osId >= 0 ? osId == 1 : os.startsWith("registered"));   // not "Not registered"
  s.net = str(mo["conntype"]);
  if (s.net.isEmpty()) s.net = str(mo["ntype"]);
  s.band = str(mo["band"]);
  s.conn = str(mo["data_conn_state"]);
  s.rssi = num(mo["rssi"]);
  s.rsrp = num(mo["rsrp"]);
  s.sinr = num(mo["sinr"]);
  s.sq = num(mo["signal_quality"]);
  s.mcc = s.reg ? str(mo["cell_info"][0]["mcc"]) : String("");
  return true;
}

// SIM slot of a mobile interface. "modem" only exists on routers with two modems, so the protocol
// decides (wwan, connm on some models). Without "sim": from the name (mob1s2a1), else slot 1.
int simOf(JsonVariantConst x) {
  String proto = str(x["proto"]);
  if (proto != "wwan" && proto != "connm" && str(x["modem"]).isEmpty()) return 0;
  int sim = inum(x["sim"], 0);
  if (sim > 0) return sim;
  int m, n;
  if (sscanf(str(x["id"]).c_str(), "mob%ds%d", &m, &n) == 2 && n > 0) return n;
  return 1;
}

bool readIfaces(State& s) {
  JsonDocument f;
  JsonObject i = f["data"].add<JsonObject>();
  for (const char* k : {"id", "name", "enabled", "proto", "modem", "sim", "metric", "area_type"}) i[k] = true;
  f["success"] = true;
  f["errors"] = true;
  JsonDocument d;
  if (!api.call("GET", "/interfaces/config", "", d, &f)) return false;
  s.ifs.clear();
  for (JsonVariantConst x : d["data"].as<JsonArrayConst>()) {
    Iface it;
    it.id = str(x["id"]);
    it.name = str(x["name"]);
    if (it.name.isEmpty()) it.name = it.id;
    it.wan = str(x["area_type"]) == "wan";
    it.enabled = str(x["enabled"]) != "0";   // missing = enabled (UCI default)
    it.metric = inum(x["metric"], 0);
    it.sim = simOf(x);
    if (it.id.length() && (it.wan || it.sim)) s.ifs.push_back(it);
  }
  // failover (mwan3) state of each interface: online = passes traffic; optional
  JsonDocument fo;
  if (api.call("GET", "/failover/status", "", fo)) {
    for (auto& it : s.ifs) it.fo = str(fo["data"][it.id]["status"]);
  }
  return true;
}

// Internet state: the router's own check plus the failover (call after readIfaces). The check can be
// switched off in the router, then only an interface that failover reports as online counts.
void readInternet(State& s) {
  s.inet = s.inetKnown = false;
  JsonDocument d;
  if (api.call("GET", "/internet_connection/status", "", d)) {
    String v = str(d["data"]["ipv4_status"]);
    v.toLowerCase();
    s.inet = v == "connected" || v == "online" || v == "up";
    s.inetKnown = s.inet || v == "disconnected" || v == "offline" || v == "down";
  }
  for (auto& i : s.ifs) if (i.enabled && i.fo == "online") s.inet = s.inetKnown = true;
}

void readLimits(State& s) {
  JsonDocument d;
  if (!api.call("GET", "/data_limit/status", "", d)) return;
  s.lims.clear();
  for (JsonVariantConst x : d["data"].as<JsonArrayConst>()) {
    Limit l;
    l.iface = str(x["interface"]);
    l.used = num(x["data_used"]);
    l.limit = num(x["data_limit"]);
    JsonVariantConst e = x["enabled"];
    l.en = e.is<bool>() ? e.as<bool>() : str(e) == "1";
    if (isnan(l.used)) l.used = 0;
    if (isnan(l.limit)) l.limit = 0;
    s.lims.push_back(l);
  }
}

void readGps(State& s) {
  JsonDocument d;
  if (!api.call("GET", "/gps/position/status", "", d)) return;
  JsonVariantConst g = d["data"];
  float la = num(g["latitude"]), lo = num(g["longitude"]);
  s.fix = inum(g["fix_status"], -1);
  s.sats = inum(g["satellites"], -1);
  s.spd = num(g["speed"]);
  if (!isnan(la) && !isnan(lo) && !(la == 0 && lo == 0)) { s.lat = la; s.lon = lo; }
  s.gpsAt = millis();
  s.gpsSeq++;
}

void readDevice(State& s) {
  JsonDocument f;
  f["data"]["static"]["device_name"] = true;
  f["data"]["static"]["model"] = true;
  f["data"]["static"]["fw_version"] = true;
  f["success"] = true;
  JsonDocument d;
  if (!api.call("GET", "/system/device/status", "", d, &f)) return;
  s.model = str(d["data"]["static"]["device_name"]);
  if (s.model.isEmpty()) s.model = str(d["data"]["static"]["model"]);
  s.fw = str(d["data"]["static"]["fw_version"]);
}

const Iface* simIf(const State& s, int sim) {
  for (auto& i : s.ifs) if (i.sim == sim) return &i;
  return nullptr;
}

String prefId(const State& s) {
  if (settings.rtWan.length()) return settings.rtWan;
  const Iface* best = nullptr;   // the non-mobile WAN with the highest priority (lowest metric)
  for (auto& i : s.ifs) if (i.wan && !i.sim && i.enabled && (!best || i.metric < best->metric)) best = &i;
  return best ? best->id : String("");
}

// ---- commands to the router -----------------------------------------------------------------
bool setIface(const String& id, bool on) {
  JsonDocument d;
  String body = String("{\"data\":{\"enabled\":\"") + (on ? "1" : "0") + "\"}}";
  bool ok = api.call("PUT", "/interfaces/config/" + id, body, d);
  Serial.printf("[rutos] %s %s: %s\n", id.c_str(), on ? "on" : "off", ok ? "ok" : api.err.c_str());
  return ok;
}

bool modemAction(const String& modem, const char* action) {
  if (modem.isEmpty()) { api.err = "Kein Modem"; return false; }
  JsonDocument d;
  bool ok = api.call("POST", "/modems/" + modem + "/actions/" + action, "", d);
  Serial.printf("[rutos] %s: %s\n", action, ok ? "ok" : api.err.c_str());
  return ok;
}

// ---- automation (task) ----------------------------------------------------------------------
uint32_t prefDownAt = 0, prefUpAt = 0, lastSwitch = 0, noInetAt = 0;
bool prefStable = false;   // preferred WAN state after the hysteresis
std::map<String, uint32_t> appliedAt;

void setNote(const String& n) {
  Lock l;
  if (st.note != n) { st.note = n; evlog::add("Router: %s", n.c_str()); }
}

void automate(State& s) {
  uint32_t now = millis();
  s.pref = prefId(s);
  const Iface* p = nullptr;
  for (auto& i : s.ifs) if (i.id == s.pref) p = &i;
  bool anyMobOnline = false;
  for (auto& i : s.ifs) if (i.sim && i.fo == "online") anyMobOnline = true;
  // preferred WAN passes traffic: failover says online; without failover data: internet and no mobile in use
  s.prefOk = p && (p->fo.length() ? p->fo == "online" : (p->enabled && s.inet && !anyMobOnline));

  // hysteresis: a short drop of the WiFi uplink does not switch mobile data on at once
  if (s.prefOk) { prefDownAt = 0; if (!prefUpAt) prefUpAt = now; if (now - prefUpAt >= WAN_UP_MS) prefStable = true; }
  else          { prefUpAt = 0; if (!prefDownAt) prefDownAt = now; if (now - prefDownAt >= WAN_DOWN_MS) prefStable = false; }
  if (!p) prefStable = false;

  uint8_t mode = settings.rtMode;
  bool boost = boostUntil && (int32_t)(boostUntil - now) > 0;
  if (!boost) boostUntil = 0;
  s.need = boost || mode == MODE_ON || (mode == MODE_AUTO && (!settings.rtSave || !prefStable));
  s.blk[0] = s.blk[1] = false;
  if (!settings.rtAuto) return;

  bool known = s.reg && s.mcc.length();
  bool allowed[2];
  for (int n = 1; n <= 2; n++) {
    uint8_t al = n == 1 ? settings.rtAllow1 : settings.rtAllow2;
    allowed[n - 1] = known ? mccAllowed(s.mcc, al, settings.rtMcc) : al == AL_ALL;
    const Iface* i = simIf(s, n);
    if (!i) continue;
    bool want = s.need && allowed[n - 1];
    if (s.need && known && !allowed[n - 1]) s.blk[n - 1] = true;
    // country unknown (modem not registered yet): only switch off, never on, except "everywhere"
    if (!known && want == false && i->enabled && al != AL_NEVER && s.need) continue;
    if (i->enabled == want) continue;
    uint32_t& at = appliedAt[i->id];
    if (at && now - at < APPLY_GAP_MS) continue;
    at = now;
    if (setIface(i->id, want)) {
      const char* why = !s.need ? (mode == MODE_OFF ? "Mobilfunk aus" : "WLAN-Uplink hat Internet")
                      : !allowed[n - 1] ? "Land nicht freigegeben" : boost ? "kurz freigegeben"
                      : mode == MODE_ON ? "Mobilfunk an" : "kein WLAN-Uplink";
      setNote("SIM " + String(n) + (want ? " an (" : " aus (") + why + ")");
      pollNow = true;
    }
  }

  // active SIM not allowed here, the other one is: switch
  int a = s.sim, o = a == 1 ? 2 : 1;
  if (s.need && known && (a == 1 || a == 2) && simIf(s, o) && !allowed[a - 1] && allowed[o - 1] &&
      (!lastSwitch || now - lastSwitch > SWITCH_GAP_MS)) {
    lastSwitch = now;
    if (modemAction(s.modem, "switch_sim")) setNote("auf SIM " + String(o) + " gewechselt (Land)");
  }
  // mobile in use but no internet for a while: try the other SIM (if it is allowed)
  const Iface* ai = (a == 1 || a == 2) ? simIf(s, a) : nullptr;
  bool noInet = !s.inet && (s.inetKnown || (ai && ai->fo == "offline"));   // unknown is not "no internet"
  if (s.need && !prefStable && ai && ai->enabled && noInet) {
    if (!noInetAt) noInetAt = now;
    if (now - noInetAt > NOINET_SWITCH_MS && simIf(s, o) && (known ? allowed[o - 1] : false) &&
        (!lastSwitch || now - lastSwitch > NOINET_GAP_MS)) {
      lastSwitch = now;
      noInetAt = 0;
      if (modemAction(s.modem, "switch_sim")) setNote("auf SIM " + String(o) + " gewechselt (kein Internet)");
    }
  } else noInetAt = 0;
}

// The router clears one counter per call, the interface goes into the body.
bool clearData(State& s) {
  if (s.lims.empty()) readLimits(s);
  int n = 0;
  for (auto& l : s.lims) {
    if (l.iface.isEmpty()) continue;
    JsonDocument b, d;
    b["data"]["interface"] = l.iface;
    String body;
    serializeJson(b, body);
    if (!api.call("POST", "/data_limit/actions/clear", body, d)) return false;
    n++;
  }
  if (!n) api.err = "kein Datenlimit im Router eingerichtet";
  return n > 0;
}

void runAction(const Action& a, State& s) {
  String k = a.k, v = a.v;
  bool ok = true;
  if (k == "sim1" || k == "sim2") {
    const Iface* i = simIf(s, k == "sim1" ? 1 : 2);
    ok = i && setIface(i->id, v == "on");
  } else if (k == "switch_sim")   ok = modemAction(s.modem, "switch_sim");
  else if (k == "restart")        ok = modemAction(s.modem, "restart_connection");
  else if (k == "modem_reboot")   ok = modemAction(s.modem, "reboot");
  else if (k == "clear_data")     ok = clearData(s);
  String what;
  if (k == "sim1" || k == "sim2") what = "SIM " + String(k == "sim1" ? 1 : 2) + " " + v;
  else if (k == "switch_sim")     what = "SIM gewechselt";
  else if (k == "restart")        what = "Mobilverbindung neu aufgebaut";
  else if (k == "modem_reboot")   what = "Modem neu gestartet";
  else                            what = "Datenz\xC3\xA4hler gel\xC3\xB6scht";
  if (!ok) what = "Fehler: " + what + " (" + api.err + ")";
  setNote(what);
}

void taskFn(void*) {
  uint32_t lastPoll = 0, polls = 0;
  bool wasOn = false;
  for (;;) {
    Action a;
    bool got = actions && xQueueReceive(actions, &a, pdMS_TO_TICKS(1000)) == pdTRUE;
    if (!enabled() || !wifimgr::staConnected()) {
      if (wasOn) { api.reset(); wasOn = false; Lock l; st.ok = false; st.err = enabled() ? "Kein WLAN" : ""; }
      continue;
    }
    wasOn = true;
    if (held && !got) continue;
    working = true;
    State s;
    { Lock l; s = st; }
    if (got) { runAction(a, s); api.release(); }
    working = false;
    uint32_t every = constrain(settings.rtPoll, 10, 300) * 1000UL;
    if (!got && !pollNow && lastPoll && millis() - lastPoll < every) continue;
    pollNow = false;
    lastPoll = millis();

    working = true;
    bool ok = readModem(s) && readIfaces(s);
    if (ok) {
      readInternet(s);
      if (got || polls % LIMIT_EVERY == 0) readLimits(s);   // after a button: show the new counters at once
      if (settings.rtGps) readGps(s);
      if (s.model.isEmpty()) readDevice(s);
      polls++;
      automate(s);
    }
    api.release();
    working = false;
    Lock l;
    // keep what the automation noted in between (setNote writes st directly)
    String note = st.note;
    st = s;
    st.note = note;
    st.ok = ok;
    st.err = ok ? "" : api.err;
    if (ok) { st.okAt = millis(); st.seq++; }
    if (!ok) Serial.println("[rutos] " + api.err);
  }
}

String fmtBytes(double b) {
  if (b >= 1e9) return String(b / 1e9, 2) + " GB";
  if (b >= 1e6) return String(b / 1e6, 0) + " MB";
  return String(b / 1e3, 0) + " kB";
}

String limitName(const State& s, const String& iface) {
  for (auto& i : s.ifs) if (i.id == iface && i.sim) return "SIM " + String(i.sim);
  return iface;
}

}  // namespace

// ---- public ---------------------------------------------------------------------------------
const char* countryOf(const String& mcc) {
  const Mcc* m = findMcc(mcc);
  return m ? m->cc : "";
}

bool mccAllowed(const String& mcc, uint8_t allow, const String& extra) {
  if (allow == AL_ALL) return true;
  if (allow == AL_NEVER || mcc.isEmpty()) return false;
  String ex = "," + extra + ",";
  ex.replace(" ", "");
  if (ex.indexOf("," + mcc + ",") >= 0) return true;
  const Mcc* m = findMcc(mcc);
  if (!m) return false;
  return m->grp == 1 || (allow == AL_EU_PLUS && m->grp == 2);
}

bool enabled() { return settings.rtOn && settings.rtHost.length(); }

bool online() { Lock l; return st.ok; }

bool gpsActive() {
  if (!enabled() || !settings.rtGps || cerbo::active()) return false;
  Lock l;
  return st.gpsAt && millis() - st.gpsAt < GPS_FRESH_MS;
}

void settingsChanged() { relogin = true; pollNow = true; }

void begin() {
  take(); give();   // create the mutex
  actions = xQueueCreate(6, sizeof(Action));
  prefs.begin("rutos", false);
  parkLat = prefs.getFloat("plat", NAN);
  parkLon = prefs.getFloat("plon", NAN);
  parkAt = (time_t)prefs.getULong64("pat", 0);
}

bool hold(bool on, uint32_t waitMs) {
  held = on;
  uint32_t t0 = millis();
  while (on && working && millis() - t0 < waitMs) delay(50);
  return !working;
}

bool command(const String& key, const String& value) {
  String k = key, v = value;
  k.trim(); v.trim(); v.toLowerCase();
  if (k == "mode") {
    uint8_t m = v == "off" ? MODE_OFF : v == "on" ? MODE_ON : v == "auto" ? MODE_AUTO : 255;
    if (m == 255) return false;
    if (m != settings.rtMode) { settings.rtMode = m; cfg::save(); }
    boostUntil = 0;
    pollNow = true;
    return true;
  }
  if (k == "boost") {
    long mins = constrain(v.toInt(), 0L, 240L);
    boostUntil = mins ? millis() + (uint32_t)mins * 60000UL : 0;
    if (boostUntil == 0 && mins) boostUntil = 1;
    pollNow = true;
    return true;
  }
  if (k == "refresh") { pollNow = true; return true; }
  if (k == "sim1" || k == "sim2") {
    if (settings.rtAuto) return false;   // the automation would undo it
    if (v != "on" && v != "off") return false;
  } else if (k != "switch_sim" && k != "restart" && k != "modem_reboot" && k != "clear_data") return false;
  if (!enabled() || !actions) return false;
  Action a{};
  strlcpy(a.k, k.c_str(), sizeof(a.k));
  strlcpy(a.v, v.c_str(), sizeof(a.v));
  return xQueueSend(actions, &a, 0) == pdTRUE;
}

void loop() {
  if (!enabled()) return;
  // Started on first use only: its stack (TLS) takes 12 kB of internal RAM
  static uint32_t lastStart = 0;
  if (!task && (!lastStart || millis() - lastStart > 10000)) {
    lastStart = millis() | 1;
    if (xTaskCreatePinnedToCore(taskFn, "rutos", 12288, nullptr, 1, &task, 0) != pdPASS) task = nullptr;
  }
  State s;
  { Lock l; s = st; }
  uint32_t now = millis();

  // GPS of the router as position and speed source (only if no GX device is used)
  if (settings.rtGps && !cerbo::active() && s.gpsSeq != lastGpsSeq) {
    lastGpsSeq = s.gpsSeq;
    bool fix = s.fix > 0 && !isnan(s.lat);
    depart::feedGps(fix ? s.spd : NAN, s.fix);
    if (fix) wx::setPosition(s.lat, s.lon, "Router (API)");
  }
  // mobile signal for the bars in the header
  if (s.ok && s.modem.length()) rt::feed(s.rsrp, s.rssi, s.net);

  // parking place: position when the driving detection ends
  bool drv = depart::driving();
  if (lastDriving && !drv) {
    stoppedAt = now ? now : 1;
    if (!isnan(s.lat) && s.gpsAt && now - s.gpsAt < GPS_FRESH_MS) {
      parkLat = s.lat;
      parkLon = s.lon;
      parkAt = time(nullptr);
      prefs.putFloat("plat", parkLat);
      prefs.putFloat("plon", parkLon);
      prefs.putULong64("pat", (uint64_t)parkAt);
      evlog::add("Geparkt: %.5f, %.5f", parkLat, parkLon);
      pubSeq = 0;   // publish at once
    }
  }
  if (drv) stoppedAt = 0;
  lastDriving = drv;

  // MQTT: on every new poll (at most every 5 s) and every minute
  if (mqttc::connected() && ((s.seq != pubSeq && now - lastPub > 5000) || now - lastPub > 60000)) {
    pubSeq = s.seq;
    lastPub = now;
    mqttc::publishRetained(settings.prefixSelf + "/router", mqttJson());
  }
}

String warnings() {
  if (!enabled()) return "";
  State s;
  { Lock l; s = st; }
  String w;
  auto add = [&](const String& t) { if (w.length()) w += "\n"; w += t; };
  uint32_t now = millis();
  if (!s.ok && (!s.okAt || now - s.okAt > OFFLINE_WARN_MS) && now > OFFLINE_WARN_MS)
  {
    String t = "Router nicht erreichbar";
    if (s.err.length()) t += ": " + s.err;
    add(t);
  }
  if (s.ok) {
    for (auto& l : s.lims) {
      if (!l.en || l.limit <= 0 || !settings.rtWarnPct) continue;
      int pct = (int)(l.used * 100.0 / l.limit);
      if (pct >= settings.rtWarnPct)
        add("Datenvolumen " + limitName(s, l.iface) + ": " + String(pct) + " % (" + fmtBytes(l.used) + " von " + fmtBytes(l.limit) + ")");
    }
    for (int n = 0; n < 2; n++)
      if (s.blk[n]) {
        String cc = countryOf(s.mcc);
        if (cc.isEmpty()) cc = "MCC " + s.mcc;
        add("SIM " + String(n + 1) + " gesperrt in " + cc);
      }
    if (settings.rtSave && settings.rtStop && stoppedAt && now - stoppedAt < STOP_REMIND_MS && !s.prefOk)
      add("Angehalten ohne WLAN-Uplink: WLAN suchen?");
  }
  return w;
}

void fillJson(JsonObject o) {
  State s;
  { Lock l; s = st; }
  uint32_t now = millis();
  o["on"] = enabled();
  o["ok"] = s.ok;
  if (s.err.length()) o["err"] = s.err;
  if (s.okAt) o["age"] = (now - s.okAt) / 1000;
  if (s.model.length()) o["model"] = s.model;
  if (s.fw.length()) o["fw"] = s.fw;
  o["inet"] = s.inet;
  o["inetKnown"] = s.inetKnown;
  if (s.modem.length()) {
    JsonObject m = o["mob"].to<JsonObject>();
    m["id"] = s.modem;
    m["sim"] = s.sim;
    m["sims"] = s.simCount;
    m["op"] = s.oper;
    m["ost"] = s.operState;
    m["roam"] = s.roam;
    m["mcc"] = s.mcc;
    m["cc"] = countryOf(s.mcc);
    m["net"] = s.net;
    m["band"] = s.band;
    m["conn"] = s.conn;
    if (!isnan(s.rsrp)) m["rsrp"] = s.rsrp;
    if (!isnan(s.rssi)) m["rssi"] = s.rssi;
    if (!isnan(s.sinr)) m["sinr"] = s.sinr;
    if (!isnan(s.sq)) m["sq"] = s.sq;
  }
  JsonArray ia = o["ifs"].to<JsonArray>();
  for (auto& i : s.ifs) {
    JsonObject x = ia.add<JsonObject>();
    x["id"] = i.id;
    x["n"] = i.name;
    x["sim"] = i.sim;
    x["wan"] = i.wan;
    x["en"] = i.enabled;
    x["fo"] = i.fo;
  }
  JsonArray la = o["lim"].to<JsonArray>();
  for (auto& l : s.lims) {
    if (!l.en) continue;
    JsonObject x = la.add<JsonObject>();
    x["n"] = limitName(s, l.iface);
    x["used"] = l.used;
    x["lim"] = l.limit;
  }
  if (settings.rtGps && s.gpsAt) {
    JsonObject g = o["gps"].to<JsonObject>();
    if (!isnan(s.lat)) { g["lat"] = s.lat; g["lon"] = s.lon; }
    if (!isnan(s.spd)) g["spd"] = s.spd;
    g["fix"] = s.fix;
    g["sats"] = s.sats;
    g["age"] = (now - s.gpsAt) / 1000;
  }
  JsonObject a = o["auto"].to<JsonObject>();
  a["on"] = settings.rtAuto;
  a["save"] = settings.rtSave;
  a["mode"] = settings.rtMode;
  if (boostUntil && (int32_t)(boostUntil - now) > 0) a["boost"] = (boostUntil - now + 59999) / 60000;
  a["pref"] = s.pref;
  a["prefOk"] = s.prefOk;
  a["need"] = s.need;
  if (s.blk[0]) a["blk1"] = true;
  if (s.blk[1]) a["blk2"] = true;
  if (s.note.length()) a["note"] = s.note;
  if (parkAt && !isnan(parkLat)) {
    JsonObject p = o["park"].to<JsonObject>();
    p["lat"] = parkLat;
    p["lon"] = parkLon;
    p["t"] = (uint32_t)parkAt;
  }
}

Brief brief() {
  State s;
  { Lock l; s = st; }
  Brief b;
  b.on = enabled();
  b.ok = s.ok;
  b.autoOn = settings.rtAuto;
  b.mode = settings.rtMode;
  uint32_t now = millis();
  if (boostUntil && (int32_t)(boostUntil - now) > 0) b.boost = (boostUntil - now + 59999) / 60000;
  if (!b.on) { b.head = "Router aus"; b.sub = "Einstellungen \xE2\x86\x92 Dienste \xE2\x86\x92 Router"; return b; }
  if (!s.okAt) { b.head = "Router"; b.sub = s.err.length() ? s.err : String("Verbinde \xE2\x80\xA6"); return b; }
  String cc = countryOf(s.mcc);
  b.head = s.modem.length() ? (s.oper.length() ? s.oper : String("Kein Netz")) : (s.model.length() ? s.model : String("Router"));
  if (cc.length()) b.head += " \xC2\xB7 " + cc;
  if (s.roam) b.head += " (Roaming)";
  String sub;
  auto addSub = [&](const String& t) { if (t.isEmpty()) return; if (sub.length()) sub += " \xC2\xB7 "; sub += t; };
  addSub(s.net + (s.band.length() ? " " + s.band : String("")));
  if (!isnan(s.rsrp)) addSub("RSRP " + String((int)lroundf(s.rsrp)) + " dBm");
  if (s.sim) addSub("SIM " + String(s.sim));
  if (s.inetKnown) addSub(s.inet ? "Internet" : "kein Internet");
  if (!s.ok) sub = s.err;
  b.sub = sub;
  for (auto& i : s.ifs) {
    if (!i.wan && !i.sim) continue;
    if (b.wans.length()) b.wans += "\n";
    String stt = !i.enabled ? "aus" : i.fo == "online" ? "online" : i.fo == "offline" ? "offline"
               : i.fo == "standby" ? "Bereitschaft" : i.fo.length() ? i.fo : String("an");
    b.wans += i.name + (i.id == s.pref && settings.rtSave ? " (bevorzugt)" : "") + ": " + stt;
  }
  auto addInfo = [&](const String& t) { if (b.info.length()) b.info += "\n"; b.info += t; };
  for (auto& l : s.lims) {
    if (!l.en || l.limit <= 0) continue;
    addInfo(limitName(s, l.iface) + ": " + fmtBytes(l.used) + " / " + fmtBytes(l.limit) + " (" + String((int)(l.used * 100.0 / l.limit)) + " %)");
  }
  if (settings.rtAuto) {
    String a = s.need ? "Mobile Daten gebraucht" : "Mobile Daten aus";
    if (s.blk[0] || s.blk[1]) a += " \xC2\xB7 SIM gesperrt (Land)";
    addInfo(a);
    if (s.note.length()) addInfo("Zuletzt: " + s.note);
  }
  if (parkAt && !isnan(parkLat)) {
    struct tm t;
    localtime_r(&parkAt, &t);
    char buf[64];
    snprintf(buf, sizeof(buf), "Geparkt %02d.%02d. %02d:%02d \xC2\xB7 %.4f, %.4f", t.tm_mday, t.tm_mon + 1, t.tm_hour, t.tm_min, parkLat, parkLon);
    addInfo(buf);
  }
  return b;
}

String mqttJson() {
  JsonDocument d;
  fillJson(d.to<JsonObject>());
  String out;
  serializeJson(d, out);
  return out;
}

}  // namespace rutos
