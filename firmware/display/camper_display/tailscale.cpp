// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Tailscale on the display - see tailscale.h
#include "tailscale.h"
#include "settings.h"
#include "wifi_manager.h"
#include "evlog.h"
#include <Preferences.h>
#include <HTTPClient.h>
#include <AsyncTCP.h>   // CONFIG_ASYNC_TCP_STACK_SIZE (default 16 kB, the release build sets 8 kB)

#if WITH_TAILSCALE
#include "src/microlink/ml_arduino_config.h"
#include "src/microlink/microlink.h"   // C API with its own extern "C"
extern "C" void vn_ts_nodekey(const microlink_t* ml, char* out, size_t len);   // src/ts_nodekey.c
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#endif

namespace ts {

static const char* NS = "vn_ts";   // own flag: erase the microlink keys on the next start

// Tailnet name: lower case a-z, 0-9 and '-', at most 63 characters
String name() {
  String n = settings.tsName.length() ? settings.tsName : settings.hostname, r;
  n.toLowerCase();
  for (size_t i = 0; i < n.length() && r.length() < 63; i++) {
    char c = n[i];
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') r += c;
    else if (c == ' ' || c == '_' || c == '.') r += '-';
  }
  while (r.startsWith("-")) r.remove(0, 1);
  if (r.isEmpty()) r = "display-node";
  return r;
}

void forget() {
  Preferences p;
  if (!p.begin(NS, false)) return;
  p.putBool("reset", true);
  p.end();
}

#if WITH_TAILSCALE

// Below this much free internal RAM microlink is not started: its tasks and the TLS
// connection to the relay need internal memory, and the panel must keep running.
static const size_t MIN_INTERNAL_HEAP = 60 * 1024;
static const uint32_t RETRY_MS = 60000;

static microlink_t* ml = nullptr;
static SemaphoreHandle_t mx = nullptr;   // guards the strings below (read by the web task)
static String curIp, curUrl, curName, curNodeKey, cfgKey, cfgName;   // cfg*: microlink keeps pointers into these
static volatile int curCode = -1;        // microlink_state_t, -1 = not running
static volatile int curPeers = 0;
static int loggedCode = -2;
static uint32_t lastTry = 0, lastPoll = 0;
static bool gaveUp = false;

// Watchdog: after a forced reconnect of the internet line (new public IP) the
// control and relay connections can hang silently, without an error that would
// make microlink reconnect. So: rebind the sockets when the public IP changes or
// when the link has been down for a while, and restart microlink if that does not help.
static const uint32_t DOWN_REBIND_MS = 3 * 60000;    // not connected this long -> rebind
static const uint32_t DOWN_RESTART_MS = 10 * 60000;  // still not connected -> stop/start
static const uint32_t IP_CHECK_MS = 5 * 60000;       // public IP poll interval
static uint32_t downSince = 0;                       // 0 = connected or not relevant
static bool rebound = false;                         // rebind already tried in this outage
static volatile bool ipChanged = false;              // set by the IP task
static TaskHandle_t ipTask = nullptr;

struct Lock {
  Lock() { if (mx) xSemaphoreTake(mx, portMAX_DELAY); }
  ~Lock() { if (mx) xSemaphoreGive(mx); }
};

static size_t internalFree() { return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT); }

// Stack use of microlink's tasks (sizes in ml_arduino_config.h) and of the display's own
// long-running tasks, to size their stacks
static void stackJson(JsonObject o) {
  static const struct { const char* task; const char* key; uint32_t size; } T[] = {
    {"ml_net_io", "net_io", ML_TASK_NET_IO_STACK}, {"ml_derp_tx", "derp_tx", ML_TASK_DERP_TX_STACK},
    {"ml_coord", "coord", ML_TASK_COORD_STACK}, {"ml_wg_mgr", "wg_mgr", ML_TASK_WG_MGR_STACK},
    {"wx", "wx", WX_TASK_STACK},       // weather.cpp
    {"push", "push", PUSH_TASK_STACK}, // notify.cpp
    {"async_tcp", "web", CONFIG_ASYNC_TCP_STACK_SIZE}};   // AsyncTCP library, build flag (build.yml)
  for (auto& t : T) {
    TaskHandle_t h = xTaskGetHandle(t.task);
    if (!h) continue;
    JsonObject s = o[t.key].to<JsonObject>();
    s["size"] = t.size;
    s["free"] = (unsigned)uxTaskGetStackHighWaterMark(h);   // bytes never used so far (ESP-IDF counts bytes)
  }
}

static void onState(microlink_t*, microlink_state_t st, void*) { curCode = (int)st; }

static void start() {
  if (internalFree() < MIN_INTERNAL_HEAP) {
    evlog::add("Tailscale: zu wenig RAM (%u kB frei), nicht gestartet", (unsigned)(internalFree() / 1024));
    gaveUp = true;   // the free RAM will not grow by itself; next try after a restart
    return;
  }
  cfgKey = settings.tsKey;
  cfgName = name();
  microlink_config_t c = {};
  c.auth_key = cfgKey.length() ? cfgKey.c_str() : nullptr;   // no key: interactive sign-in (link)
  c.device_name = cfgName.c_str();
  c.enable_derp = true;
  c.enable_stun = true;
  c.enable_disco = true;
  c.max_peers = CONFIG_ML_MAX_PEERS;
  microlink_t* h = microlink_init(&c);
  if (!h) {
    evlog::add("Tailscale: Start fehlgeschlagen (Speicher?)");
    return;
  }
  microlink_set_state_callback(h, onState, nullptr);
  if (microlink_start(h) != ESP_OK) {
    evlog::add("Tailscale: Start fehlgeschlagen");
    microlink_destroy(h);
    return;
  }
  ml = h;
  char nk[80];
  vn_ts_nodekey(h, nk, sizeof(nk));   // fixed for this device until sign-out
  {
    Lock l;
    curName = cfgName;
    curNodeKey = nk;
  }
  evlog::add("Tailscale gestartet als %s%s", cfgName.c_str(), cfgKey.length() ? " (Auth-Key)" : "");
}

// Copy what the web page and the panel show, and log the important changes
static void poll() {
  int code = ml ? (int)microlink_get_state(ml) : -1;
  curCode = code;
  String ip, url;
  int peers = 0;
  if (ml && code == ML_STATE_CONNECTED) {
    char b[20];
    microlink_ip_to_str(microlink_get_vpn_ip(ml), b);
    ip = b;
    peers = microlink_get_peer_count(ml);
  }
  if (ml && code == ML_STATE_NEEDS_LOGIN) {
    char b[MICROLINK_AUTH_URL_MAX];
    if (microlink_get_auth_url(ml, b, sizeof(b)) == ESP_OK) url = b;
  }
  {
    Lock l;
    curIp = ip;
    curUrl = url;
  }
  curPeers = peers;
  if (code != loggedCode) {
    if (code == ML_STATE_CONNECTED) evlog::add("Tailscale verbunden: %s", ip.c_str());
    else if (code == ML_STATE_NEEDS_LOGIN) evlog::add("Tailscale wartet auf Anmeldung (Link auf der Webseite)");
    else if (code == ML_STATE_AUTH_FAILED) evlog::add("Tailscale: Anmeldung abgelehnt");
    else if (loggedCode == ML_STATE_CONNECTED) evlog::add("Tailscale getrennt");
    loggedCode = code;
  }
}

// Polls the public IPv4 address (plain HTTP, no TLS: small stack, little RAM)
static void ipRun(void*) {
  String last;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(IP_CHECK_MS));
    if (!ml || !wifimgr::staConnected()) continue;
    HTTPClient http;
    http.setTimeout(8000);
    if (!http.begin("http://api.ipify.org")) continue;
    int rc = http.GET();
    String ip = rc == 200 ? http.getString() : String();
    http.end();
    ip.trim();
    int dots = 0;
    for (size_t i = 0; i < ip.length(); i++) {
      char c = ip[i];
      if (c == '.') dots++;
      else if (c < '0' || c > '9') { dots = -1; break; }
    }
    if (dots != 3 || ip.length() > 15) continue;   // only a plain IPv4 address counts
    if (last.length() && ip != last) ipChanged = true;
    last = ip;
  }
}

static void watchdog(uint32_t now) {
  int code = curCode;
  if (ipChanged) {
    ipChanged = false;
    evlog::add("Tailscale: externe IP geändert, Verbindung wird neu aufgebaut");
    microlink_rebind(ml);
    downSince = now ? now : 1;
    rebound = true;
    return;
  }
  // states that need the user, or a healthy link: nothing to do
  if (code == ML_STATE_CONNECTED || code == ML_STATE_NEEDS_LOGIN || code == ML_STATE_AUTH_FAILED ||
      !wifimgr::staConnected()) {
    downSince = 0;
    rebound = false;
    return;
  }
  if (!downSince) {
    downSince = now ? now : 1;
    return;
  }
  uint32_t down = now - downSince;
  if (!rebound && down >= DOWN_REBIND_MS) {
    evlog::add("Tailscale: seit %u min getrennt, Verbindung wird neu aufgebaut", (unsigned)(down / 60000));
    microlink_rebind(ml);
    rebound = true;
  } else if (down >= DOWN_RESTART_MS) {
    evlog::add("Tailscale: seit %u min getrennt, Neustart", (unsigned)(down / 60000));
    if (microlink_stop(ml) == ESP_OK && microlink_start(ml) == ESP_OK) {
      downSince = now ? now : 1;
      rebound = false;
    } else {
      // a task still hangs: try again with the next cycle
      downSince = now - DOWN_REBIND_MS;
    }
  }
}

void begin() {
  if (!mx) mx = xSemaphoreCreateMutex();
  Preferences p;
  if (p.begin(NS, false)) {
    if (p.getBool("reset", false)) {
      p.remove("reset");
      // must run before microlink_init(): erases the device keys and the cached peers
      if (microlink_factory_reset() == ESP_OK) evlog::add("Tailscale abgemeldet, Schlüssel gelöscht");
    }
    p.end();
  }
}

void loop() {
  if (!settings.tsOn) return;
  uint32_t now = millis();
  if (!ml) {
    // start only with WiFi; after a failed start try again after RETRY_MS
    if (gaveUp || !wifimgr::staConnected()) return;
    if (!wifimgr::timeValid() && now < 120000) return;   // TLS to the relays wants the clock (NTP) first
    if (lastTry && now - lastTry < RETRY_MS) return;
    lastTry = now;
    start();
    return;
  }
  if (now - lastPoll < 1000) return;
  lastPoll = now;
  poll();
  if (!ipTask) xTaskCreate(ipRun, "ts_ip", TS_IP_TASK_STACK, nullptr, 1, &ipTask);
  watchdog(now);
}

void json(JsonObject o) {
  o["built"] = true;
  o["on"] = settings.tsOn;
  o["code"] = ml ? (int)curCode : -1;
  o["peers"] = (int)curPeers;
  o["heap"] = (unsigned)(internalFree() / 1024);
  o["block"] = (unsigned)(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) / 1024);   // TLS needs one piece
  if (ml) stackJson(o["stk"].to<JsonObject>());
  if (settings.tsOn && !ml) o["wait"] = gaveUp ? "ram" : (wifimgr::staConnected() ? "start" : "wifi");
  Lock l;
  o["name"] = curName.length() ? curName : name();
  if (curIp.length()) o["ip"] = curIp;
  if (curUrl.length()) o["url"] = curUrl;
  if (curNodeKey.length()) o["nodekey"] = curNodeKey;   // for Tailnet Lock: tailscale lock sign <nodekey>
}

String ip() {
  Lock l;
  return curIp;
}

bool needsLogin() { return ml && curCode == ML_STATE_NEEDS_LOGIN; }

#else  // !WITH_TAILSCALE

void begin() {}
void loop() {}
void json(JsonObject o) {
  o["built"] = false;
  o["on"] = false;
  o["code"] = -1;
}
String ip() { return String(); }
bool needsLogin() { return false; }

#endif

}  // namespace ts
