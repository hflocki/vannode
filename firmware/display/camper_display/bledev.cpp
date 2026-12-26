// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "bledev.h"
#include "settings.h"
#include "mqtt_client.h"

// Memory: everything here lives in PSRAM (PsStr / PsVec, JSON with jsonAlloc()). With a few
// BLE nodes and plugins this is some 10-60 kB that would otherwise come out of the internal
// heap, which Tailscale (microlink) and the TLS connections need.

namespace {

const size_t MAX_DEVS = 40;
const size_t MAX_ENTS = 40;    // per device
const size_t MAX_EARLY = 300;  // values that came before the discovery of their entity

struct PsJsonAlloc : ArduinoJson::Allocator {
  void* allocate(size_t n) override {
    void* p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : malloc(n);
  }
  void deallocate(void* p) override { heap_caps_free(p); }
  void* reallocate(void* p, size_t n) override {
    void* r = heap_caps_realloc(p, n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return r ? r : realloc(p, n);
  }
} psJson;

struct Pair { PsStr topic, value; };
struct NodeSt { PsStr prefix, status; };

PsVec<bledev::Dev> devs;
PsVec<Pair> early;       // last values of node topics without a known entity yet
PsVec<NodeSt> nodeStatus;
uint32_t ver = 1, metaVer = 1;

// Plugin nodes first (BLE core: <prefix>/<plugin>/<key>), then the nodes that are one device
const size_t N_PLUGIN = 5;
const String* const* prefixes() {
  static const String* all[14];
  size_t n = 0;
  all[n++] = &settings.prefixBle; all[n++] = &settings.prefixBle2; all[n++] = &settings.prefixBle3;
  all[n++] = &settings.prefixBattery; all[n++] = &settings.prefixEcoflow;
  all[n++] = &settings.prefixTank; all[n++] = &settings.prefixLevel; all[n++] = &settings.prefixHeater;
  all[n++] = &settings.prefixFan; all[n++] = &settings.prefixTemp; all[n++] = &settings.prefixAlde;
  all[n++] = &settings.prefixIo; all[n++] = &settings.prefixInetx;
  all[n] = nullptr;
  return all;
}

bool pluginNode(const String* node) {
  const String* const* all = prefixes();
  for (size_t i = 0; i < N_PLUGIN; i++) if (all[i] == node) return true;
  return false;
}

// "<prefix>/..." of a configured node -> its prefix, else nullptr (longest match: camper/ble2 before camper/ble)
const String* nodeOf(const char* topic) {
  const String* best = nullptr;
  for (const String* const* p = prefixes(); *p; p++) {
    const String& pre = **p;
    size_t n = pre.length();
    if (n && !strncmp(topic, pre.c_str(), n) && topic[n] == '/' && (!best || n > best->length())) best = *p;
  }
  return best;
}

bledev::Ent* entByState(const char* topic) {
  for (auto& d : devs)
    for (auto& e : d.ents)
      if (e.stateTopic.length() && e.stateTopic == topic) return &e;
  return nullptr;
}

bledev::Kind kindOf(const char* comp, size_t n) {
  auto is = [&](const char* k) { return strlen(k) == n && !strncmp(comp, k, n); };
  if (is("binary_sensor")) return bledev::K_BINARY;
  if (is("switch")) return bledev::K_SWITCH;
  if (is("select")) return bledev::K_SELECT;
  if (is("button")) return bledev::K_BUTTON;
  if (is("cover")) return bledev::K_COVER;
  return bledev::K_SENSOR;
}

// "homeassistant/<comp>/<node>/<object>/config"
void onDiscovery(const char* topic, const char* payload, unsigned int len) {
  const char* comp = topic + 14;   // after "homeassistant/"
  const char* slash = strchr(comp, '/');
  size_t tl = strlen(topic);
  if (!slash || tl < 8 || strcmp(topic + tl - 7, "/config")) return;
  // object id <plugin>_<key>: between the last two slashes
  const char* end = topic + tl - 7;
  const char* obj = end;
  while (obj > topic && obj[-1] != '/') obj--;
  size_t objLen = end - obj;

  if (len == 0) {   // entity removed
    for (auto& d : devs)
      for (size_t i = 0; i < d.ents.size(); i++)
        if (d.ents[i].disc == topic) {
          d.ents.erase(d.ents.begin() + i);
          ver++; metaVer++;
          return;
        }
    return;
  }

  // cheap filter before parsing: only discovery that points to one of our nodes
  bool ours = false;
  for (const String* const* p = prefixes(); *p && !ours; p++) {
    const String& pre = **p;
    size_t n = pre.length();
    if (!n || n + 2 > len) continue;
    for (unsigned int i = 0; i + n + 2 <= len && !ours; i++)
      ours = payload[i] == '"' && !strncmp(payload + i + 1, pre.c_str(), n) && payload[i + 1 + n] == '/';
  }
  if (!ours) return;

  JsonDocument doc(&psJson);
  if (deserializeJson(doc, payload, len)) return;
  const char* st = doc["state_topic"] | "";
  const char* ct = doc["command_topic"] | "";
  const String* node = nodeOf(*st ? st : ct);
  if (!node || *node == settings.prefixSelf) return;
  bool whole = !pluginNode(node);
  String plugin, key, id;
  if (whole) {
    // whole node: one device, the object id is the key (unique within the node)
    key = String(obj).substring(0, objLen);
    plugin = node->substring(node->lastIndexOf('/') + 1);
    id = *node;
  } else {
    // plugin and key from the topics: <prefix>/<plugin>/<key> or <prefix>/cmd/<plugin>/<key>/set
    const char* rest = (*st ? st : ct) + node->length() + 1;
    if (!*st) {
      if (strncmp(rest, "cmd/", 4)) return;
      rest += 4;
    }
    const char* s = strchr(rest, '/');
    if (!s || s == rest) return;
    plugin = String(rest);
    key = String(s + 1);
    plugin = plugin.substring(0, s - rest);
    if (!*st && key.endsWith("/set")) key = key.substring(0, key.length() - 4);
    if (key.indexOf('/') >= 0) return;
    id = *node + "/" + plugin;
  }
  if (key.isEmpty()) return;

  bledev::Dev* dev = nullptr;
  for (auto& d : devs) if (d.id == id) { dev = &d; break; }
  if (!dev) {
    if (devs.size() >= MAX_DEVS) return;
    devs.emplace_back();
    dev = &devs.back();
    dev->id = id;
    dev->node = *node;
    dev->plugin = plugin;
    dev->whole = whole;
    metaVer++;
  }
  const char* model = doc["device"]["name"] | "";
  if (*model && dev->model != model) { dev->model = model; metaVer++; }

  bledev::Ent* e = nullptr;
  for (auto& x : dev->ents) if (x.key == key) { e = &x; break; }
  if (!e) {
    if (dev->ents.size() >= MAX_ENTS) return;
    dev->ents.emplace_back();
    e = &dev->ents.back();
    e->key = key;
  }
  e->kind = kindOf(comp, slash - comp);
  e->disc = topic;
  e->name = doc["name"] | key.c_str();
  e->unit = doc["unit_of_measurement"] | "";
  e->devClass = doc["device_class"] | "";
  e->stateTopic = st;
  e->cmdTopic = ct;
  const char* cat = doc["entity_category"] | "";
  e->diag = !strcmp(cat, "diagnostic");
  e->config = !strcmp(cat, "config");
  e->hidden = doc["enabled_by_default"].is<bool>() && !doc["enabled_by_default"].as<bool>();
  e->measure = !strcmp(doc["state_class"] | "", "measurement");
  String opts;
  for (JsonVariant o : doc["options"].as<JsonArray>()) {
    if (opts.length()) opts += '|';
    opts += o.as<const char*>();
  }
  e->options = opts;
  // a value that came before this discovery
  if (e->value.isEmpty() && *st)
    for (size_t i = 0; i < early.size(); i++)
      if (early[i].topic == st) {
        e->value = early[i].value;
        early.erase(early.begin() + i);
        break;
      }
  ver++; metaVer++;
}

}  // namespace

namespace bledev {

const char* discoveryFilter() { return "homeassistant/+/+/+/config"; }
ArduinoJson::Allocator* jsonAlloc() { return &psJson; }

bool onMessage(const char* topic, const char* payload, unsigned int len) {
  // discovery: learned here, but still passed on (topic finder)
  if (!strncmp(topic, "homeassistant/", 14)) { onDiscovery(topic, payload, len); return false; }
  const String* node = nodeOf(topic);
  if (!node) return false;
  const char* rest = topic + node->length() + 1;
  if (!strcmp(rest, "status")) {   // node online / offline
    for (auto& n : nodeStatus)
      if (n.prefix == *node) {
        if (n.status.length() != len || strncmp(n.status.c_str(), payload, len)) { n.status.assign(payload, len); ver++; }
        return false;
      }
    nodeStatus.emplace_back();
    nodeStatus.back().prefix = *node;
    nodeStatus.back().status.assign(payload, len);
    ver++;
    return false;
  }
  Ent* e = entByState(topic);
  if (e) {
    if (e->value.length() != len || strncmp(e->value.c_str(), payload, len)) { e->value.assign(payload, len); ver++; }
    return false;   // the data store keeps reading its own BLE topics
  }
  if (len > 120 || !strncmp(rest, "cmd/", 4)) return false;
  for (auto& p : early)
    if (p.topic == topic) { p.value.assign(payload, len); return false; }
  if (early.size() >= MAX_EARLY) return false;
  early.emplace_back();
  early.back().topic = topic;
  early.back().value.assign(payload, len);
  return false;
}

void reset() {
  PsVec<Dev>().swap(devs);   // free the PSRAM, not only clear
  PsVec<Pair>().swap(early);
  PsVec<NodeSt>().swap(nodeStatus);
  ver++; metaVer++;
}

uint32_t version() { return ver; }
uint32_t metaVersion() { return metaVer; }
const PsVec<Dev>& devices() { return devs; }

const Dev* find(const String& id) {
  for (auto& d : devs) if (d.id == id) return &d;
  return nullptr;
}

const Dev* firstOf(const char* plugin) {
  // in the order of the nodes (ble, ble2, ble3, battery), plugin devices only
  for (const String* const* p = prefixes(); *p; p++)
    for (auto& d : devs)
      if (!d.whole && d.plugin == plugin && (*p)->length() && d.node == **p) return &d;
  return nullptr;
}

String name(const String& id, const String& fallback) {
  auto it = settings.devNames.find(id);
  if (it != settings.devNames.end() && it->second.length()) return it->second;
  return fallback;
}

String name(const Dev& d) { return name(String(d.id), d.model.length() ? String(d.model) : String(d.plugin)); }

bool online(const Dev& d) {
  for (auto& n : nodeStatus)
    if (n.prefix == d.node && n.status != "online") return false;
  for (auto& e : d.ents) if (e.key == "connected" && e.value == "OFF") return false;
  return true;
}

bool pageHidden(const Dev& d, const Ent& e) {
  // fridge: actual and set temperatures are on the tile, the set points are chosen with the selects
  if (d.plugin.startsWith("fridge"))
    return e.key == "temp1" || e.key == "temp2" || e.key == "set1" || e.key == "set2";
  return false;
}

bool command(const String& id, const String& key, const String& value) {
  const Dev* d = find(id);
  if (!d) return false;
  for (auto& e : d->ents) {
    if (e.key != key || e.cmdTopic.isEmpty()) continue;
    String v = value;
    if (e.kind == K_BUTTON) v = "PRESS";
    else if (e.kind == K_SWITCH) { if (v != "ON" && v != "OFF") return false; }
    else if (e.kind == K_SELECT) {
      String all = e.options;
      bool ok = false;
      int s = 0;
      while (s <= (int)all.length()) {
        int b = all.indexOf('|', s);
        if (b < 0) b = all.length();
        if (all.substring(s, b) == v) { ok = true; break; }
        s = b + 1;
      }
      if (!ok) return false;
    } else if (e.kind == K_COVER) {
      if (v != "OPEN" && v != "CLOSE" && v != "STOP") return false;
    } else return false;
    return mqttc::publishTo(String(e.cmdTopic), v);
  }
  return false;
}

void fillJson(JsonArray out, bool withMeta) {
  for (auto& d : devs) {
    JsonObject o = out.add<JsonObject>();
    o["id"] = d.id.c_str();
    o["on"] = online(d);
    if (withMeta) {
      o["p"] = d.plugin.c_str();
      o["n"] = name(d);
      o["m"] = d.model.c_str();
    }
    JsonArray ea = o["e"].to<JsonArray>();
    for (auto& e : d.ents) {
      JsonArray x = ea.add<JsonArray>();
      x.add(e.key.c_str());
      x.add(e.value.c_str());
      if (withMeta) {
        x.add((int)e.kind);
        x.add(e.name.c_str());
        x.add(e.unit.c_str());
        x.add(e.options.c_str());
        x.add((e.diag ? 1 : 0) | (e.config ? 2 : 0) | (e.hidden ? 4 : 0) | (e.measure ? 8 : 0));
      }
    }
  }
}

}  // namespace bledev
