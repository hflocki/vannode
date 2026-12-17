// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "fwhub.h"
#include "netdev.h"
#include "settings.h"
#include "mqtt_client.h"
#include "wifi_manager.h"
#include "evlog.h"
#include <FFat.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <map>
#include <algorithm>
#include <esp_heap_caps.h>

namespace {

const char* const REPO_TAGS = "https://api.github.com/repos/hflocki/vannode/git/matching-refs/tags/";
const char* const REPO_DL   = "https://github.com/hflocki/vannode/releases/download/";
const char* const DIR = "/fw";
const uint32_t CHECK_EVERY_MS  = 60UL * 60UL * 1000UL;   // automatic check: hourly
const uint32_t FIRST_CHECK_MS  = 2UL * 60UL * 1000UL;    // ... first one 2 min after the start
const uint32_t ANSWER_MS       = 20UL * 1000UL;          // node must report <id>/update by then
const uint32_t JOB_MS          = 5UL * 60UL * 1000UL;    // whole node update incl. restart
const uint32_t TASK_STACK      = 8 * 1024;               // TLS + HTTP, task exists only while working

extern const uint8_t x509_crt_bundle_start[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t x509_crt_bundle_end[]   asm("_binary_x509_crt_bundle_end");

struct Job {
  String st;          // loading, ready, sent, flashing, ok, error ("" = none)
  String ver, bin, web, lang, err;   // lang: language file "en" (the node takes it only if it has one)
  uint32_t kb = 0, at = 0;
};

SemaphoreHandle_t mtx = nullptr;
struct Lock {
  Lock() { if (!mtx) mtx = xSemaphoreCreateMutex(); xSemaphoreTake(mtx, portMAX_DELAY); }
  ~Lock() { xSemaphoreGive(mtx); }
};

bool fsOk = false;
std::map<String, String> rel;     // firmware id -> newest version
std::map<String, Job> jobs;       // node id -> job
String chkMsg;                    // result of the last check
time_t chkAt = 0;
bool checking = false;
uint32_t lastAuto = 0;
TaskHandle_t task = nullptr;
enum Act { A_NONE, A_CHECK, A_FETCH };
volatile Act act = A_NONE;
String actId;                     // node id for A_FETCH

String root() {
  int i = settings.prefixSelf.indexOf('/');
  return i > 0 ? settings.prefixSelf.substring(0, i) : String();
}

int vcmp(const String& a, const String& b) {
  int x[3] = {0, 0, 0}, y[3] = {0, 0, 0};
  sscanf(a.c_str(), "%d.%d.%d", &x[0], &x[1], &x[2]);
  sscanf(b.c_str(), "%d.%d.%d", &y[0], &y[1], &y[2]);
  for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] - y[i];
  return 0;
}

bool validVer(const char* s) {
  int a, b, c;
  char end;
  return sscanf(s, "%d.%d.%d%c", &a, &b, &c, &end) == 3;
}

void setJob(const String& id, const String& st, const String& err = "") {
  Lock l;
  Job& j = jobs[id];
  j.st = st;
  j.err = err;
  j.at = millis();
}

bool findNode(const String& id, netdev::Entry& out) {
  for (auto& e : netdev::list()) if (e.id == id) { out = e; return true; }
  return false;
}

void removeFiles(const String& id) {
  Lock l;
  Job& j = jobs[id];
  if (fsOk) {
    if (j.bin.length()) FFat.remove(String(DIR) + "/" + j.bin);
    if (j.web.length()) FFat.remove(String(DIR) + "/" + j.web);
    if (j.lang.length()) FFat.remove(String(DIR) + "/" + j.lang);
  }
  j.bin = j.web = j.lang = "";
  j.kb = 0;
}

// ---------- work of the task (network) ----------

// One small request per device: the tags <fw>-v* (the list of all tags is too big for the display)
String fetchTags(const String& fw, String& ver) {
  NetworkClientSecure client;
  client.setCACertBundle(x509_crt_bundle_start, x509_crt_bundle_end - x509_crt_bundle_start);
  HTTPClient http;
  http.setTimeout(15000);
  http.setUserAgent("VanNode-Display");
  if (!http.begin(client, String(REPO_TAGS) + fw + "-v")) return "GitHub nicht erreichbar";
  int code = http.GET();
  if (code != 200) {
    http.end();
    return code == 403 || code == 429 ? "GitHub: zu viele Abfragen, später erneut" : "GitHub: Fehler " + String(code);
  }
  String body = http.getString();   // a few kB, read completely before parsing
  http.end();
  JsonDocument filter;
  filter[0]["ref"] = true;
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, body, DeserializationOption::Filter(filter));
  if (e) return String("GitHub: ") + e.c_str();
  String prefix = "refs/tags/" + fw + "-v";
  for (JsonVariantConst t : doc.as<JsonArrayConst>()) {
    String r = t["ref"] | "";
    if (!r.startsWith(prefix)) continue;
    String v = r.substring(prefix.length());
    if (!validVer(v.c_str())) continue;
    if (ver.isEmpty() || vcmp(v, ver) > 0) ver = v;
  }
  return "";
}

void doCheck() {
  // devices the display knows (status / info on the broker)
  std::vector<String> fws;
  for (auto& e : netdev::list()) {
    String fw = fwhub::fwName(e.id);
    if (fw.length() && std::find(fws.begin(), fws.end(), fw) == fws.end()) fws.push_back(fw);
  }
  std::map<String, String> found;
  String msg;
  for (auto& fw : fws) {
    String ver;
    String e = fetchTags(fw, ver);
    if (e.length()) { msg = e; if (e.indexOf("zu viele") >= 0) break; continue; }
    if (ver.length()) found[fw] = ver;
  }
  if (fws.empty()) msg = "Noch keine Geräte bekannt";
  Lock l;
  for (auto& kv : found) rel[kv.first] = kv.second;
  if (!found.empty()) chkAt = time(nullptr);
  chkMsg = msg;
  checking = false;
}

// Downloads url into path (via a .tmp file). Returns "" or the reason; 404 -> "404".
// GitHub answers release files with a redirect to another host: followed here by hand with a
// fresh TLS connection (the built-in redirect of HTTPClient reuses the client and fails).
String download(const String& startUrl, const String& path, const String& id, bool progress) {
  String url = startUrl;
  NetworkClientSecure client;
  HTTPClient http;
  int code = 0;
  for (int hop = 0; hop < 3; hop++) {
    client.stop();
    client.setCACertBundle(x509_crt_bundle_start, x509_crt_bundle_end - x509_crt_bundle_start);
    http.setTimeout(15000);
    http.useHTTP10(true);   // no chunked encoding: the stream is the file
    http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
    http.setUserAgent("VanNode-Display");
    const char* hdr[] = {"Location"};
    http.collectHeaders(hdr, 1);
    if (!http.begin(client, url)) return "Adresse ungültig";
    code = http.GET();
    if (code == 301 || code == 302 || code == 303 || code == 307 || code == 308) {
      url = http.header("Location");
      http.end();
      if (!url.startsWith("https://")) return "Weiterleitung ungültig";
      continue;
    }
    break;
  }
  if (code == 404) { http.end(); return "404"; }
  if (code != 200) {
    String e = "Fehler " + String(code) + (code < 0 ? " (" + http.errorToString(code) + ")" : String("")) +
               ", frei " + String(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL) / 1024) + " kB";
    http.end();
    return e;
  }
  int total = http.getSize();
  if (total > 0 && (size_t)total + 64 * 1024 > FFat.totalBytes() - FFat.usedBytes()) { http.end(); return "Speicher im Display voll"; }
  String tmp = path + ".tmp";
  File f = FFat.open(tmp, FILE_WRITE);
  if (!f) { http.end(); return "Datei im Display nicht anlegbar"; }
  NetworkClient* s = http.getStreamPtr();
  uint8_t* buf = (uint8_t*)malloc(4096);
  String err;
  int got = 0;
  uint32_t last = millis();
  while (buf && http.connected() && (total < 0 || got < total)) {
    size_t n = s->available();
    if (!n) {
      if (millis() - last > 15000) { err = "Verbindung abgebrochen"; break; }
      delay(5);
      continue;
    }
    int r = s->readBytes(buf, n < 4096 ? n : 4096);
    if (r <= 0) continue;
    if (f.write(buf, r) != (size_t)r) { err = "Speicher im Display voll"; break; }
    got += r;
    last = millis();
    if (progress) { Lock l; jobs[id].kb = got / 1024; }
  }
  if (!buf) err = "kein Speicher";
  free(buf);
  f.close();
  http.end();
  if (!err.length() && total > 0 && got != total) err = "Download unvollständig";
  if (!err.length() && got == 0) err = "Datei leer";
  if (err.length()) { FFat.remove(tmp); return err; }
  FFat.remove(path);
  if (!FFat.rename(tmp, path)) { FFat.remove(tmp); return "Datei im Display nicht speicherbar"; }
  return "";
}

void doFetch(const String& id) {
  netdev::Entry e;
  String fw = fwhub::fwName(id), ver;
  {
    Lock l;
    auto it = rel.find(fw);
    if (it != rel.end()) ver = it->second;
  }
  if (!findNode(id, e) || !e.hw.length() || !ver.length()) { setJob(id, "error", "Version oder Board unbekannt"); return; }
  removeFiles(id);
  String tag = fw + "-v" + ver;
  String bin = fw + "-node-" + e.hw + "-v" + ver + ".bin";
  String web = fw + "-node-web-v" + ver + ".html.gz";
  { Lock l; Job& j = jobs[id]; j.ver = ver; j.kb = 0; }
  String r = download(String(REPO_DL) + tag + "/" + bin, String(DIR) + "/" + bin, id, true);
  if (r.length()) {
    setJob(id, "error", r == "404" ? "Datei " + bin + " gibt es im Release nicht (noch nicht gebaut?)" : r);
    evlog::add("Update %s: Download fehlgeschlagen", id.c_str());
    return;
  }
  String rw = download(String(REPO_DL) + tag + "/" + web, String(DIR) + "/" + web, id, false);
  // Language file: only English exists so far (tools/web/pack_lang.py); add codes here when more come
  String lang = fw + "-node-lang-en-v" + ver + ".json.gz";
  String rl = rw.length() ? String("skip") : download(String(REPO_DL) + tag + "/" + lang, String(DIR) + "/" + lang, id, false);
  Lock l;
  Job& j = jobs[id];
  j.bin = bin;
  j.web = rw.length() ? "" : web;   // no page in the release: the node keeps its page
  j.lang = rl.length() ? "" : lang;
  j.st = "ready";
  j.err = "";
  j.at = millis();
  evlog::add("Update %s %s geladen (%u kB)", id.c_str(), ver.c_str(), (unsigned)j.kb);
}

void run(void*) {
  for (;;) {
    Act a = act;
    String id = actId;
    act = A_NONE;
    if (a == A_CHECK) doCheck();
    else if (a == A_FETCH) doFetch(id);
    else break;
  }
  task = nullptr;
  vTaskDelete(nullptr);
}

String kick(Act a, const String& id) {
  if (act != A_NONE || task) return "Display ist noch beschäftigt";
  if (!wifimgr::staConnected()) return "Display ohne WLAN-Verbindung";
  actId = id;
  act = a;
  if (xTaskCreatePinnedToCore(run, "fwhub", TASK_STACK, nullptr, 1, &task, 0) != pdPASS) {
    act = A_NONE;
    task = nullptr;
    return "Kein Speicher für den Download";
  }
  return "";
}

bool nodeBusy() {
  for (auto& kv : jobs)
    if (kv.second.st == "loading" || kv.second.st == "sent" || kv.second.st == "flashing") return true;
  return false;
}

}  // namespace

namespace fwhub {

const char* fsRoot() { return DIR; }
bool ready() { return fsOk; }

String fwName(const String& id) { return id == "roadbuddy" ? String("pocket") : id; }

void begin() {
  fsOk = FFat.begin(true);   // formats an empty partition on the first start (takes a few s)
  if (!fsOk) { Serial.println("[fwhub] FAT partition not available"); return; }
  if (!FFat.exists(DIR)) FFat.mkdir(DIR);
  // left-overs from before the restart are no longer known: start empty
  File d = FFat.open(DIR);
  std::vector<String> old;
  for (File f = d.openNextFile(); f; f = d.openNextFile()) old.push_back(String(DIR) + "/" + f.name());
  d.close();
  for (auto& p : old) FFat.remove(p);
}

void loop() {
  uint32_t now = millis();
  if (settings.fwAuto && wifimgr::staConnected() && now > FIRST_CHECK_MS &&
      (lastAuto == 0 || now - lastAuto > CHECK_EVERY_MS) && !task) {
    lastAuto = now;
    check();
  }
  static uint32_t lastScan = 0;
  if (now - lastScan < 2000) return;
  lastScan = now;
  std::vector<netdev::Entry> nodes = netdev::list();
  Lock l;
  for (auto& kv : jobs) {
    Job& j = kv.second;
    if (j.st != "sent" && j.st != "flashing") continue;
    for (auto& e : nodes) {
      if (e.id != kv.first || e.online != 1 || !e.hasInfo || e.version != j.ver) continue;
      j.st = "ok";
      j.err = "";
      evlog::add("Update %s auf %s fertig", kv.first.c_str(), j.ver.c_str());
      if (fsOk) {
        if (j.bin.length()) FFat.remove(String(DIR) + "/" + j.bin);
        if (j.web.length()) FFat.remove(String(DIR) + "/" + j.web);
        if (j.lang.length()) FFat.remove(String(DIR) + "/" + j.lang);
      }
      j.bin = j.web = j.lang = "";
    }
    if (j.st == "sent" && now - j.at > ANSWER_MS) {
      j.st = "error";
      j.err = "Gerät antwortet nicht – seine Firmware kann noch kein Update über das Display (einmal von Hand aktualisieren)";
    } else if (j.st == "flashing" && now - j.at > JOB_MS) {
      j.st = "error";
      j.err = "Gerät meldet die neue Version nicht";
    }
  }
}

std::vector<String> topics() {
  String r = root();
  if (r.isEmpty()) return {};
  return {r + "/+/update"};
}

bool onMessage(const char* topic, const char* payload, unsigned int len) {
  String r = root();
  size_t rl = r.length();
  if (!rl || strncmp(topic, r.c_str(), rl) != 0 || topic[rl] != '/') return false;
  const char* id = topic + rl + 1;
  const char* slash = strchr(id, '/');
  if (!slash || strcmp(slash, "/update") != 0) return false;
  String devId(id, slash - id);
  JsonDocument d;
  if (deserializeJson(d, payload, len)) return true;
  String st = d["state"] | "";
  Lock l;
  auto it = jobs.find(devId);
  if (it == jobs.end()) return true;
  Job& j = it->second;
  if (j.st != "sent" && j.st != "flashing") return true;
  if (st == "loading" || st == "done") { j.st = "flashing"; j.at = millis(); }
  else if (st == "error") { j.st = "error"; j.err = String("Gerät: ") + (d["error"] | "Fehler"); }
  return true;
}

String check() {
  {
    Lock l;
    if (checking) return "";
    checking = true;
  }
  String r = kick(A_CHECK, "");
  if (r.length()) { Lock l; checking = false; }
  return r;
}

String fetch(const String& id) {
  if (!fsOk) return "Speicher im Display nicht verfügbar";
  netdev::Entry e;
  if (!findNode(id, e)) return "Gerät unbekannt";
  if (e.online != 1) return "Gerät ist offline";
  if (!e.hw.length()) return "Gerät meldet sein Board nicht (ältere Firmware)";
  {
    Lock l;
    if (nodeBusy()) return "Es läuft schon ein Update";
    if (rel.find(fwName(id)) == rel.end()) return "Keine Version bekannt – erst „Updates prüfen“";
  }
  setJob(id, "loading");
  String r = kick(A_FETCH, id);
  if (r.length()) { Lock l; jobs.erase(id); }
  return r;
}

String start(const String& id) {
  String bin, web, lang, ver;
  {
    Lock l;
    auto it = jobs.find(id);
    if (it == jobs.end() || it->second.st != "ready") return "Erst „Update holen“";
    for (auto& kv : jobs) if (kv.first != id && (kv.second.st == "sent" || kv.second.st == "flashing")) return "Es läuft schon ein Update";
    bin = it->second.bin; web = it->second.web; lang = it->second.lang; ver = it->second.ver;
  }
  netdev::Entry e;
  if (!findNode(id, e) || e.online != 1) return "Gerät ist offline";
  String r = root();
  if (r.isEmpty()) return "Eigenes Topic ohne gemeinsamen Anfang";
  String base = "http://" + wifimgr::ipString() + DIR + "/";
  JsonDocument d;
  d["bin"] = base + bin;
  if (web.length()) d["web"] = base + web;
  if (lang.length()) d["lang"]["en"] = base + lang;
  String p;
  serializeJson(d, p);
  if (!mqttc::publishTo(r + "/" + id + "/cmd/update", p)) return "MQTT nicht verbunden";
  setJob(id, "sent");
  evlog::add("Update %s auf %s gestartet", id.c_str(), ver.c_str());
  return "";
}

String remove(const String& id) {
  {
    Lock l;
    auto it = jobs.find(id);
    if (it == jobs.end()) return "";
    if (it->second.st == "loading" || it->second.st == "sent" || it->second.st == "flashing") return "Update läuft gerade";
  }
  removeFiles(id);
  Lock l;
  jobs.erase(id);
  return "";
}

void json(JsonObject o) {
  Lock l;
  o["auto"] = settings.fwAuto;
  o["busy"] = task != nullptr;
  o["chk"] = checking;
  if (chkAt) o["at"] = (long)chkAt;
  if (chkMsg.length()) o["msg"] = chkMsg;
  o["fs"] = fsOk;
  JsonObject r = o["rel"].to<JsonObject>();
  for (auto& kv : rel) r[kv.first] = kv.second;
  JsonObject js = o["jobs"].to<JsonObject>();
  for (auto& kv : jobs) {
    JsonObject j = js[kv.first].to<JsonObject>();
    j["st"] = kv.second.st;
    j["ver"] = kv.second.ver;
    if (kv.second.kb) j["kb"] = kv.second.kb;
    if (kv.second.err.length()) j["err"] = kv.second.err;
    if (kv.second.web.length()) j["web"] = true;
  }
}

}  // namespace fwhub
