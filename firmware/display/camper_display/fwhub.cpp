// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "fwhub.h"
#include "netdev.h"
#include "rutos.h"
#include "settings.h"
#include "mqtt_client.h"
#include "wifi_manager.h"
#include "evlog.h"
#include "fwcheck.h"
#include "otaprog.h"
#include "safeguard.h"
#include "web.h"
#include "config.h"
#include <SD.h>
#include <SPI.h>
#include <FFat.h>
#include <WiFi.h>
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
// Language files of a release (tools/web/pack_lang.py --langs); a node takes only its own language
const char* const LANGS[]      = {"en", "fr", "nl"};

extern const uint8_t x509_crt_bundle_start[] asm("_binary_x509_crt_bundle_start");
extern const uint8_t x509_crt_bundle_end[]   asm("_binary_x509_crt_bundle_end");

struct Job {
  String st;          // loading, ready, sent, flashing, self, ok, error ("" = none)
  bool fromSd = false;   // files came from the SD card
  String ver, bin, web, err;
  std::map<String, String> lang;     // code -> language file (the node takes only the one it already has)
  uint32_t kb = 0, at = 0;
  uint32_t tkb = 0;   // size of the .bin in kB (progress bars), 0 = unknown
  uint32_t skb = 0;   // kB of the .bin the node has fetched from /fw/ so far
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
enum Act { A_NONE, A_CHECK, A_FETCH, A_SELF };

// ---- SD card ----
// Mounted only for one job at a time (update files in this task, stops in the router task)
SemaphoreHandle_t sdMtx = nullptr;
const char* const SD_DIR = "/vannode";
struct SdFile { String fw, hw, ver; };
std::vector<SdFile> sdFiles;      // <fw>-node-<hw>-v<ver>.bin found on the card (no -full.bin)
bool sdSeen = false;              // card readable at the last check
SPIClass* sdSpi = nullptr;

bool sdMount() {
#if SD_CS >= 0
  if (sdMtx) xSemaphoreTake(sdMtx, portMAX_DELAY);
  if (!sdSpi) sdSpi = new SPIClass(FSPI);
  sdSpi->begin(SD_CLK, SD_MISO, SD_MOSI, SD_CS);
  if (SD.begin(SD_CS, *sdSpi, 20000000, "/sd", 5, false)) return true;
  sdSpi->end();
  if (sdMtx) xSemaphoreGive(sdMtx);
#endif
  return false;
}
void sdUnmount() {
#if SD_CS >= 0
  SD.end();
  if (sdSpi) sdSpi->end();
  if (sdMtx) xSemaphoreGive(sdMtx);
#endif
}

// "temp-node-esp32c3-v1.9.3.bin" -> fw temp, hw esp32c3, ver 1.9.3
bool parseBin(const String& n, SdFile& f) {
  if (!n.endsWith(".bin") || n.endsWith("-full.bin")) return false;
  int a = n.indexOf("-node-"), v = n.lastIndexOf("-v");
  if (a <= 0 || v <= a + 6) return false;
  f.fw = n.substring(0, a);
  f.hw = n.substring(a + 6, v);
  f.ver = n.substring(v + 2, n.length() - 4);
  return f.ver.length() > 4;
}

void sdScan() {
  sdFiles.clear();
  sdSeen = false;
  if (!sdMount()) return;
  sdSeen = true;
  File d = SD.open(SD_DIR);
  if (d && d.isDirectory()) {
    for (File f = d.openNextFile(); f; f = d.openNextFile()) {
      SdFile x;
      if (!f.isDirectory() && parseBin(String(f.name()), x)) sdFiles.push_back(x);
    }
  }
  if (d) d.close();
  sdUnmount();
}

// copy <SD_DIR>/name -> FAT path; "" = ok, "404" = not on the card
String sdCopy(const String& name, const String& path, const String& id, bool progress);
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
    for (auto& f : j.lang) FFat.remove(String(DIR) + "/" + f.second);
  }
  j.bin = j.web = "";
  j.lang.clear();
  j.kb = 0;
  j.tkb = j.skb = 0;
}

// ---------- work of the task (network) ----------

// Why a TLS request failed (HTTPClient only says -1): name lookup, TLS error or too little RAM.
// Contains "Fehler -" so that doCheck() stops asking.
String tlsReason(NetworkClientSecure& client, int code, size_t freeRam, size_t block) {
  char err[80] = "";
  int e = client.lastError(err, sizeof(err));
  String s = "GitHub: Fehler " + String(code) + " (";
  if (e != 0) s += "TLS " + String(e) + ": " + err;
  else        s += HTTPClient::errorToString(code);
  return s + ", RAM frei " + String((unsigned)(freeRam / 1024)) + " kB, am St\xC3\xBC" "ck " + String((unsigned)(block / 1024)) + " kB)";
}

// One small request per device: the tags <fw>-v* (the list of all tags is too big for the display)
String fetchTagsOnce(const String& fw, String& ver, int& code) {
  code = 0;
  size_t freeRam = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  size_t block = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  NetworkClientSecure client;
  client.setCACertBundle(x509_crt_bundle_start, x509_crt_bundle_end - x509_crt_bundle_start);
  HTTPClient http;
  http.setTimeout(15000);
  http.setUserAgent("VanNode-Display");
  if (!http.begin(client, String(REPO_TAGS) + fw + "-v")) return "GitHub nicht erreichbar";
  code = http.GET();
  if (code < 0) {
    String e = tlsReason(client, code, freeRam, block);
    http.end();
    Serial.println("[fwhub] " + e);
    return e;
  }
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

// A failed connection (code < 0) is often only a moment without enough RAM: try again
String fetchTags(const String& fw, String& ver) {
  IPAddress ip;
  if (!WiFi.hostByName("api.github.com", ip)) return "GitHub nicht erreichbar (kein Internet oder DNS)";
  String e;
  int code = 0;
  for (int i = 0; i < 3; i++) {
    if (i) delay(3000);
    e = fetchTagsOnce(fw, ver, code);
    if (code >= 0) break;
  }
  return e;
}

// Result of the last check, kept across restarts in the FAT partition (/rel.json). Written only
// when it changed, a few times a week at most: no wear worth mentioning.
const char* const REL_FILE = "/rel.json";

void relLoad() {
  File f = FFat.open(REL_FILE, FILE_READ);
  if (!f) return;
  JsonDocument d;
  if (!deserializeJson(d, f)) {
    chkAt = d["at"] | 0L;
    for (JsonPairConst kv : d["rel"].as<JsonObjectConst>())
      if (kv.value().is<const char*>()) rel[kv.key().c_str()] = kv.value().as<const char*>();
  }
  f.close();
}

void relSave() {
  JsonDocument d;
  d["at"] = (long)chkAt;
  JsonObject o = d["rel"].to<JsonObject>();
  for (auto& kv : rel) o[kv.first] = kv.second;
  File f = FFat.open("/rel.tmp", FILE_WRITE);
  if (!f) return;
  serializeJson(d, f);
  f.close();
  FFat.remove(REL_FILE);
  FFat.rename("/rel.tmp", REL_FILE);
}

// Enough room for a file of <need> bytes (64 kB spare)? "" = yes, else the reason with numbers
String noRoom(size_t need) {
  size_t have = FFat.freeBytes();
  if (need + 64 * 1024 <= have) return "";
  return "Speicher im Display voll (" + String((unsigned)(have / 1024)) + " kB frei, " + String((unsigned)(need / 1024 + 64)) +
         " kB nötig). Andere geladene Updates verwerfen oder das Display neu starten";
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
    if (e.length()) {
      msg = e;
      // rate limit or no internet at all: stop asking (the SD card may still have files)
      if (e.indexOf("zu viele") >= 0 || e.indexOf("Fehler -") >= 0 || e.indexOf("nicht erreichbar") >= 0) break;
      continue;
    }
    if (ver.length()) found[fw] = ver;
  }
  if (fws.empty()) msg = "Noch keine Nodes bekannt";
  // SD card: newer files there count too (e.g. without internet)
  sdScan();
  for (auto& f : sdFiles) {
    auto it = found.find(f.fw);
    if (it == found.end() || vcmp(f.ver, it->second) > 0) found[f.fw] = f.ver;
  }
  if (sdSeen) msg = (msg.length() ? msg + " · " : String("")) + "SD-Karte: " + String((unsigned)sdFiles.size()) + " Dateien";
  Lock l;
  bool changed = false;
  for (auto& kv : found) {
    auto it = rel.find(kv.first);
    if (it == rel.end() || it->second != kv.second) { rel[kv.first] = kv.second; changed = true; }
  }
  if (!found.empty()) chkAt = time(nullptr);
  if (changed && fsOk) relSave();   // only on a new version, not on every check
  chkMsg = msg;
  checking = false;
}

// After a check: drop fetched updates that are not the newest version any more, or that the
// device already runs (e.g. installed over its own web page). Running jobs stay.
void pruneJobs() {
  std::vector<netdev::Entry> nodes = netdev::list();
  std::vector<String> drop;
  {
    Lock l;
    for (auto& kv : jobs) {
      const Job& j = kv.second;
      if (j.st != "ready" && j.st != "error" && j.st != "ok") continue;
      auto r = rel.find(fwhub::fwName(kv.first));
      bool stale = r != rel.end() && j.ver.length() && vcmp(j.ver, r->second) < 0;
      for (auto& e : nodes)
        if (e.id == kv.first && e.hasInfo && e.version.length() && j.ver.length() && vcmp(e.version, j.ver) >= 0) stale = true;
      if (stale || j.st == "ok") drop.push_back(kv.first);
    }
  }
  for (auto& id : drop) {
    removeFiles(id);
    Lock l;
    jobs.erase(id);
    Serial.printf("[fwhub] dropped old update of %s\n", id.c_str());
  }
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
  if (total > 0) {
    String full = noRoom(total);
    if (full.length()) { http.end(); return full; }
  }
  if (progress && total > 0) { Lock l; jobs[id].tkb = (uint32_t)total / 1024; }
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
  // the same file on the SD card: copy it from there (no internet needed)
  bool onSd = false;
  for (auto& f : sdFiles) if (f.fw == fw && f.hw == e.hw && f.ver == ver) onSd = true;
  String bin = fw + "-node-" + e.hw + "-v" + ver + ".bin";
  String web = fw + "-node-web-v" + ver + ".html.gz";
  { Lock l; Job& j = jobs[id]; j.ver = ver; j.kb = 0; }
  String r = onSd ? sdCopy(bin, String(DIR) + "/" + bin, id, true)
                  : download(String(REPO_DL) + tag + "/" + bin, String(DIR) + "/" + bin, id, true);
  if (r.length()) {
    setJob(id, "error", r == "404" ? "Datei " + bin + " gibt es im Release nicht (noch nicht gebaut?)" : r);
    evlog::add("Update %s: Download fehlgeschlagen", id.c_str());
    return;
  }
  String rw = onSd ? sdCopy(web, String(DIR) + "/" + web, id, false)
                   : download(String(REPO_DL) + tag + "/" + web, String(DIR) + "/" + web, id, false);
  // Language files (7-20 kB each); one that is not in the release is left out
  std::map<String, String> langs;
  for (const char* code : LANGS) {
    if (rw.length()) break;
    String f = fw + "-node-lang-" + code + "-v" + ver + ".json.gz";
    String rl = onSd ? sdCopy(f, String(DIR) + "/" + f, id, false)
                     : download(String(REPO_DL) + tag + "/" + f, String(DIR) + "/" + f, id, false);
    if (!rl.length()) langs[code] = f;
  }
  Lock l;
  Job& j = jobs[id];
  j.bin = bin;
  j.web = rw.length() ? "" : web;   // no page in the release: the node keeps its page
  j.lang = langs;
  j.fromSd = onSd;
  j.st = "ready";
  j.err = "";
  j.at = millis();
  evlog::add("Update %s %s geladen (%u kB)", id.c_str(), ver.c_str(), (unsigned)j.kb);
}

String sdCopy(const String& name, const String& path, const String& id, bool progress) {
  if (!sdMount()) return "SD-Karte nicht lesbar";
  String err;
  File in = SD.open(String(SD_DIR) + "/" + name, FILE_READ);
  if (!in) { sdUnmount(); return "404"; }
  size_t total = in.size();
  if (progress) { Lock l; jobs[id].tkb = (uint32_t)total / 1024; }
  err = noRoom(total);
  String tmp = path + ".tmp";
  File out = err.length() ? File() : FFat.open(tmp, FILE_WRITE);
  if (!err.length() && !out) err = "Datei im Display nicht anlegbar";
  uint8_t* buf = err.length() ? nullptr : (uint8_t*)malloc(4096);
  size_t got = 0;
  while (buf && !err.length() && got < total) {
    int n = in.read(buf, 4096);
    if (n <= 0) { err = "SD-Karte: Lesefehler"; break; }
    if (out.write(buf, n) != (size_t)n) { err = "Speicher im Display voll"; break; }
    got += n;
    if (progress) { Lock l; jobs[id].kb = got / 1024; }
  }
  free(buf);
  in.close();
  if (out) out.close();
  sdUnmount();
  if (err.length()) { FFat.remove(tmp); return err; }
  FFat.remove(path);
  if (!FFat.rename(tmp, path)) { FFat.remove(tmp); return "Datei im Display nicht speicherbar"; }
  return "";
}

// Own update: the .bin in the FAT partition goes into the OTA partition, checked by fwcheck
// like an upload in the browser; restart afterwards (safeguard rolls a crash loop back)
void doSelf(const String& id) {
  String bin;
  { Lock l; bin = jobs[id].bin; }
  File f = FFat.open(String(DIR) + "/" + bin, FILE_READ);
  if (!f) { setJob(id, "error", "Datei fehlt im Display"); return; }
  size_t total = f.size();
  { Lock l; jobs[id].tkb = (uint32_t)total / 1024; }
  otaprog::set(0);   // update screen, the main loop pauses the rest
  delay(1500);       // time to draw it and to finish running requests
  fwcheck::begin(total, false);
  uint8_t* buf = (uint8_t*)malloc(4096);
  size_t got = 0;
  while (buf && got < total) {
    int n = f.read(buf, 4096);
    if (n <= 0) break;
    got += n;
    fwcheck::chunk(buf, n, got >= total);
    { Lock l; jobs[id].kb = got / 1024; }
    otaprog::set(min(99, (int)((uint64_t)got * 100 / total)));
  }
  free(buf);
  f.close();
  if (got < total || !fwcheck::ok()) {
    String e = got < total ? String("Lesefehler") : fwcheck::error();
    otaprog::set(-1);
    setJob(id, "error", "Update abgelehnt: " + e);
    evlog::add("Eigenes Update abgelehnt: %s", e.c_str());
    return;
  }
  otaprog::set(100);
  guard::otaDone();
  evlog::add("Eigenes Update %s ok, Neustart", bin.c_str());
  setJob(id, "ok");
  web::restartSoon();   // restart from the main loop like after an upload, not from this task
}

void run(void*) {
  rutos::hold(true, 20000);   // the router polling and GitHub do not fit into the RAM together
  for (;;) {
    Act a = act;
    String id = actId;
    act = A_NONE;
    if (a == A_CHECK) { doCheck(); pruneJobs(); }
    else if (a == A_FETCH) doFetch(id);
    else if (a == A_SELF) doSelf(id);
    else break;
  }
  rutos::hold(false);
  task = nullptr;
  vTaskDelete(nullptr);
}

String kick(Act a, const String& id) {
  if (act != A_NONE || task) return "Display ist noch beschäftigt";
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
    if (kv.second.st == "loading" || kv.second.st == "sent" || kv.second.st == "flashing" || kv.second.st == "self") return true;
  return false;
}

}  // namespace

namespace fwhub {

const char* fsRoot() { return DIR; }
bool ready() { return fsOk; }

String fwName(const String& id) { return id == "roadbuddy" ? String("pocket") : id; }

bool sdAppend(const char* name, const char* header, const String& line) {
  if (!sdMount()) return false;
  if (!SD.exists(SD_DIR)) SD.mkdir(SD_DIR);
  String path = String(SD_DIR) + "/" + name;
  bool fresh = !SD.exists(path);
  File f = SD.open(path, FILE_APPEND);
  bool ok = (bool)f;
  if (ok && fresh) ok = f.println(header) > 0;
  if (ok) ok = f.println(line) >= line.length();
  if (f) f.close();
  sdUnmount();
  return ok;
}

bool sdRead(const char* name, String& out, size_t maxLen) {
  out = "";
  if (!sdMount()) return false;
  File f = SD.open(String(SD_DIR) + "/" + name, FILE_READ);
  bool ok = f && !f.isDirectory();
  if (ok) {
    if (f.size() > maxLen) { f.seek(f.size() - maxLen); f.readStringUntil('\n'); }   // start with a whole line
    out.reserve(std::min((size_t)f.size(), maxLen) + 1);
    char buf[513];
    for (int n; (n = f.read((uint8_t*)buf, 512)) > 0;) { buf[n] = 0; out += buf; }
  }
  if (f) f.close();
  sdUnmount();
  return ok;
}

void begin() {
  sdMtx = xSemaphoreCreateMutex();
  fsOk = FFat.begin(true);   // formats an empty partition on the first start (takes a few s)
  if (!fsOk) { Serial.println("[fwhub] FAT partition not available"); return; }
  if (!FFat.exists(DIR)) FFat.mkdir(DIR);
  // left-overs from before the restart are no longer known: start empty
  File d = FFat.open(DIR);
  std::vector<String> old;
  for (File f = d.openNextFile(); f; f = d.openNextFile()) old.push_back(String(DIR) + "/" + f.name());
  d.close();
  for (auto& p : old) FFat.remove(p);
  relLoad();   // newest versions of the last check
  // A restart in the middle of a download leaves clusters marked as used that belong to no file any
  // more; deleting files does not free them. Only the version list is left here: format and write it again.
  size_t used = FFat.usedBytes();
  if (used > 64 * 1024) {
    FFat.end();
    FFat.format();
    fsOk = FFat.begin(true);
    if (!fsOk) { Serial.println("[fwhub] FAT partition not available after formatting"); return; }
    FFat.mkdir(DIR);
    if (rel.size()) relSave();
    evlog::add("Update-Speicher aufgeräumt (%u kB)", (unsigned)(used / 1024));
  }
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
        for (auto& f : j.lang) FFat.remove(String(DIR) + "/" + f.second);
      }
      j.bin = j.web = "";
      j.lang.clear();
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

// A node fetches <file> from /fw/ (web.cpp): count the bytes for the progress bar of its job
void served(const String& file, size_t bytes) {
  Lock l;
  for (auto& kv : jobs) {
    if (kv.second.bin == file) { kv.second.skb = bytes / 1024; return; }
  }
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

String fetch(const String& id, const String& ver) {
  if (!fsOk) return "Speicher im Display nicht verfügbar";
  netdev::Entry e;
  if (!findNode(id, e)) return "Gerät unbekannt";
  if (e.online != 1) return "Gerät ist offline";
  if (!e.hw.length()) return "Gerät meldet sein Board nicht (ältere Firmware)";
  {
    Lock l;
    if (nodeBusy()) return "Es läuft schon ein Update";
    // The page may know a newer version than the last check of the display (it asks GitHub itself):
    // the newer one counts, else the display would fetch the old release again
    auto it = rel.find(fwName(id));
    if (validVer(ver.c_str()) && (it == rel.end() || vcmp(ver, it->second) > 0)) rel[fwName(id)] = ver;
    else if (it == rel.end()) return "Keine Version bekannt – erst „Updates prüfen“";
  }
  setJob(id, "loading");
  String r = kick(A_FETCH, id);
  if (r.length()) { Lock l; jobs.erase(id); }
  return r;
}

// own node id: "display" for "camper/display"
String selfId() {
  int i = settings.prefixSelf.indexOf('/');
  return i > 0 ? settings.prefixSelf.substring(i + 1) : settings.prefixSelf;
}

String start(const String& id) {
  String bin, web, ver;
  std::map<String, String> lang;
  {
    Lock l;
    auto it = jobs.find(id);
    if (it == jobs.end() || it->second.st != "ready") return "Erst „Update holen“";
    for (auto& kv : jobs) if (kv.first != id && (kv.second.st == "sent" || kv.second.st == "flashing")) return "Es läuft schon ein Update";
    bin = it->second.bin; web = it->second.web; lang = it->second.lang; ver = it->second.ver;
  }
  if (id == selfId()) {   // the display itself: no MQTT, flash from the own storage
    setJob(id, "self");
    String r = kick(A_SELF, id);
    if (r.length()) setJob(id, "ready");
    return r;
  }
  netdev::Entry e;
  if (!findNode(id, e) || e.online != 1) return "Gerät ist offline";
  String r = root();
  if (r.isEmpty()) return "Eigenes Topic ohne gemeinsamen Anfang";
  String base = "http://" + wifimgr::ipString() + DIR + "/";
  JsonDocument d;
  d["bin"] = base + bin;
  if (web.length()) d["web"] = base + web;
  for (auto& f : lang) d["lang"][f.first] = base + f.second;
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
    if (it->second.st == "loading" || it->second.st == "sent" || it->second.st == "flashing" || it->second.st == "self") return "Update läuft gerade";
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
  o["self"] = selfId();
  o["sd"] = SD_CS >= 0 ? (sdSeen ? 2 : 1) : 0;   // 0 no slot, 1 no card / unreadable, 2 card ok
  JsonObject r = o["rel"].to<JsonObject>();
  for (auto& kv : rel) r[kv.first] = kv.second;
  JsonObject js = o["jobs"].to<JsonObject>();
  for (auto& kv : jobs) {
    JsonObject j = js[kv.first].to<JsonObject>();
    j["st"] = kv.second.st;
    j["ver"] = kv.second.ver;
    if (kv.second.kb) j["kb"] = kv.second.kb;
    if (kv.second.tkb) j["tkb"] = kv.second.tkb;
    if (kv.second.skb) j["skb"] = kv.second.skb;
    if (kv.second.err.length()) j["err"] = kv.second.err;
    if (kv.second.web.length()) j["web"] = true;
    if (kv.second.fromSd) j["sd"] = true;
  }
}

}  // namespace fwhub
