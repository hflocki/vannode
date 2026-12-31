// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "netdev.h"
#include "settings.h"
#include "mqtt_client.h"
#include "sso.h"
#include <ArduinoJson.h>
#include <algorithm>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

namespace {

const size_t MAX_ENTRIES = 16;
const uint32_t INFO_STALE_MS = 3UL * 60UL * 1000UL;   // devices send their info every minute

std::vector<netdev::Entry> entries;
bool dirty = false;
SemaphoreHandle_t mtx = nullptr;

struct Lock {
  Lock() {
    if (!mtx) mtx = xSemaphoreCreateMutex();
    xSemaphoreTake(mtx, portMAX_DELAY);
  }
  ~Lock() { xSemaphoreGive(mtx); }
};

// "camper/display" -> "camper"; a prefix without '/' has no common root
String root() {
  int i = settings.prefixSelf.indexOf('/');
  return i > 0 ? settings.prefixSelf.substring(0, i) : String();
}

netdev::Entry& entry(const String& id) {
  for (auto& e : entries) if (e.id == id) return e;
  if (entries.size() >= MAX_ENTRIES) {
    // drop the oldest device that is not online
    auto it = std::find_if(entries.begin(), entries.end(), [](const netdev::Entry& e) { return e.online != 1; });
    entries.erase(it != entries.end() ? it : entries.begin());
  }
  entries.push_back(netdev::Entry());
  entries.back().id = id;
  return entries.back();
}

}  // namespace

namespace netdev {

std::vector<String> topics() {
  String r = root();
  if (r.isEmpty()) return {};
  return {r + "/+/status", r + "/+/info"};
}

bool onMessage(const char* topic, const char* payload, unsigned int len) {
  String r = root();
  if (r.isEmpty()) return false;
  size_t rl = r.length();
  if (strncmp(topic, r.c_str(), rl) != 0 || topic[rl] != '/') return false;
  const char* id = topic + rl + 1;
  const char* slash = strchr(id, '/');
  if (!slash || slash == id) return false;
  const char* leaf = slash + 1;
  bool isStatus = strcmp(leaf, "status") == 0, isInfo = strcmp(leaf, "info") == 0;
  if (!isStatus && !isInfo) return false;
  String devId(id, slash - id);

  Lock lock;
  if (isStatus) {
    if (len == 0) {   // retained status deleted: device removed
      entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const Entry& e) { return e.id == devId; }),
                    entries.end());
      dirty = true;
      return true;
    }
    int8_t on = (len == 6 && strncasecmp(payload, "online", 6) == 0) ? 1 : 0;
    Entry& e = entry(devId);
    if (e.online != on) { e.online = on; dirty = true; }
    return true;
  }
  JsonDocument doc;
  if (deserializeJson(doc, payload, len)) return true;
  Entry& e = entry(devId);
  e.hasInfo = true;
  e.version = doc["version"] | "";
  e.hw = doc["hw"] | "";
  e.ip = doc["ip"] | "";
  e.reset = doc["reset"] | "";
  e.sso = doc["sso"] | false;
  e.rssi = doc["rssi"] | 0;
  e.uptime = doc["uptime"] | 0;
  e.infoAt = millis();
  dirty = true;
  return true;
}

std::vector<Entry> list() {
  std::vector<Entry> out;
  {
    Lock lock;
    out = entries;
  }
  std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
    if ((a.online == 1) != (b.online == 1)) return a.online == 1;
    return name(a.id) < name(b.id);
  });
  return out;
}

String name(const String& id) {
  static const char* const MAP[][2] = {
    {"display", "Display"}, {"pocket", "Pocket-Node"}, {"roadbuddy", "Road Buddy"}, {"tanklevel", "Tanks"}, {"level", "Level"},
    {"heater", "Heizung"}, {"truma", "Heizung"}, {"maxxfan", "Dachl\xC3\xBC" "fter"}, {"temp", "Temperatur"},
    {"battery", "Battery-Node"}, {"toolbox", "BLE-Node"}, {"zigbee", "Zigbee"}, {"ble", "BLE-Node"},
    {"ble2", "BLE-Node 2"}, {"ble3", "BLE-Node 3"}, {"alde", "Alde-Heizung"}, {"inetx", "iNet-X-Panel"}, {"io", "IO-Node"}, {"can", "Fahrzeug (CAN)"}, {"powerstation", "Powerstation"}, {"ecoflow", "Powerstation (alt: ecoflow)"},
    {"tool", "BLE-Node (alt: tool)"}, {"tool2", "BLE-Node 2 (alt: tool2)"}, {"tool3", "BLE-Node 3 (alt: tool3)"}, {"router", "Router"},
  };
  for (auto& m : MAP) if (id == m[0]) return m[1];
  return id;
}

String hwName(const String& hw) {
  static const char* const MAP[][2] = {
    {"esp32", "ESP32"}, {"esp32c3", "ESP32-C3"}, {"esp32s3", "ESP32-S3"}, {"esp32s3-7", "ESP32-S3 7\xE2\x80\xB3"}, {"esp32c6", "ESP32-C6"},
    {"esp8266", "ESP8266"}, {"atoms3", "AtomS3"}, {"core2", "Core2"},
  };
  for (auto& m : MAP) if (hw == m[0]) return m[1];
  return hw;
}

bool infoStale(const Entry& e) {
  return !e.hasInfo || millis() - e.infoAt > INFO_STALE_MS;
}

String json() {
  JsonDocument doc;
  JsonArray a = doc.to<JsonArray>();
  uint32_t now = millis();
  std::vector<Entry> all = list();
  // "Einmal anmelden": needs the key here as well and a login on the display (off = nobody is logged in)
  const bool ssoOn = sso::enabled() && settings.webAuthMode != WA_OFF;
  const String self = settings.prefixSelf.substring(settings.prefixSelf.indexOf('/') + 1);
  for (auto& e : all) {
    JsonObject o = a.add<JsonObject>();
    o["id"] = e.id;
    o["n"] = label(e.id, all);
    o["on"] = e.online;
    if (e.hasInfo) {
      o["v"] = e.version;
      if (e.hw.length()) o["hw"] = e.hw;
      o["ip"] = e.ip;
      if (e.sso && ssoOn && e.id != self) o["sso"] = true;
      o["rssi"] = e.rssi;
      o["up"] = e.uptime + (now - e.infoAt) / 1000;   // estimated current uptime
      o["rst"] = e.reset;
      o["age"] = (now - e.infoAt) / 1000;
    }
  }
  String out;
  serializeJson(doc, out);
  return out;
}

// Removes a left-over entry: an old firmware's retained status / info (e.g. after a device
// moved to another topic) stays on the broker forever otherwise. A live device would
// simply announce itself again, so only offline entries or entries without fresh info.
bool forget(const String& id) {
  String r = root();
  if (r.isEmpty() || id.isEmpty() || id.indexOf('/') >= 0 || id.indexOf('+') >= 0 || id.indexOf('#') >= 0) return false;
  {
    Lock lock;
    auto it = std::find_if(entries.begin(), entries.end(), [&](const Entry& e) { return e.id == id; });
    if (it == entries.end()) return false;
    if (it->online == 1 && !infoStale(*it)) return false;
  }
  String base = r + "/" + id + "/";
  bool ok = mqttc::publishRetained(base + "info", "") && mqttc::publishRetained(base + "status", "");
  if (!ok) return false;
  Lock lock;
  entries.erase(std::remove_if(entries.begin(), entries.end(), [&](const Entry& e) { return e.id == id; }), entries.end());
  dirty = true;
  Serial.printf("[netdev] %s removed from the broker\n", id.c_str());
  return true;
}

String label(const String& id, const std::vector<Entry>& all) {
  String n = name(id);
  int same = 0;
  for (auto& e : all) if (name(e.id) == n) same++;
  return same > 1 && n != id ? n + " (" + id + ")" : n;
}

bool changed() {
  Lock lock;
  bool d = dirty;
  dirty = false;
  return d;
}

}  // namespace netdev
