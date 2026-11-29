// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "bledev.h"
#include "settings.h"
#include "mqtt_client.h"
#include <map>

namespace {

const size_t MAX_DEVS = 40;
const size_t MAX_ENTS = 40;   // per device

std::vector<bledev::Dev> devs;
std::map<String, std::pair<uint16_t, uint16_t>> byState;   // state topic -> device, entity
std::map<String, String> nodeStatus;                       // prefix -> online / offline
// last values of the BLE node topics: a value may come before the discovery of its entity
std::map<String, String> early;
const size_t MAX_EARLY = 600;
uint32_t ver = 1, metaVer = 1;

const String* const* prefixes() {
  static const String* all[4];
  all[0] = &settings.prefixBle; all[1] = &settings.prefixBle2; all[2] = &settings.prefixBle3; all[3] = nullptr;
  return all;
}

// "<prefix>/..." of a configured BLE node -> its prefix, else ""
String nodeOf(const String& topic) {
  for (const String* const* p = prefixes(); *p; p++) {
    const String& pre = **p;
    if (pre.length() && topic.length() > pre.length() && topic.startsWith(pre) && topic[pre.length()] == '/') return pre;
  }
  return "";
}

void reindex() {
  byState.clear();
  for (size_t d = 0; d < devs.size(); d++)
    for (size_t e = 0; e < devs[d].ents.size(); e++)
      if (devs[d].ents[e].stateTopic.length()) byState[devs[d].ents[e].stateTopic] = {(uint16_t)d, (uint16_t)e};
}

bledev::Kind kindOf(const char* comp) {
  if (!strcmp(comp, "binary_sensor")) return bledev::K_BINARY;
  if (!strcmp(comp, "switch")) return bledev::K_SWITCH;
  if (!strcmp(comp, "select")) return bledev::K_SELECT;
  if (!strcmp(comp, "button")) return bledev::K_BUTTON;
  if (!strcmp(comp, "cover")) return bledev::K_COVER;
  return bledev::K_SENSOR;
}

// "homeassistant/<comp>/<node>/<object>/config"
bool onDiscovery(const char* topic, const char* payload, unsigned int len) {
  static const char PRE[] = "homeassistant/";
  if (strncmp(topic, PRE, sizeof(PRE) - 1)) return false;
  const char* comp = topic + sizeof(PRE) - 1;
  const char* slash = strchr(comp, '/');
  if (!slash) return false;
  String compS(comp);
  compS = compS.substring(0, slash - comp);
  const char* obj = strrchr(topic, '/');
  if (!obj || strcmp(obj, "/config")) return false;
  String object(topic);
  object = object.substring(0, obj - topic);
  object = object.substring(object.lastIndexOf('/') + 1);   // <plugin>_<key>

  if (len == 0) {   // entity removed: drop it wherever it is
    for (auto& d : devs)
      for (size_t i = 0; i < d.ents.size(); i++)
        if (d.plugin + "_" + d.ents[i].key == object) {
          d.ents.erase(d.ents.begin() + i);
          reindex();
          ver++; metaVer++;
          return true;
        }
    return true;
  }

  // cheap filter before parsing: only discovery that points to one of our BLE nodes
  bool ours = false;
  String body;
  for (const String* const* p = prefixes(); *p && !ours; p++) {
    if (!(*p)->length()) continue;
    String needle = "\"" + **p + "/";
    if (!body.length()) body.concat(payload, len);
    ours = body.indexOf(needle) >= 0;
  }
  if (!ours) return true;

  JsonDocument doc;
  if (deserializeJson(doc, payload, len)) return true;
  String st = doc["state_topic"] | "", ct = doc["command_topic"] | "";
  String node = nodeOf(st.length() ? st : ct);
  if (node.isEmpty()) return true;
  // plugin and key from the topics: <prefix>/<plugin>/<key> or <prefix>/cmd/<plugin>/<key>/set
  String plugin, key;
  if (st.length()) {
    String rest = st.substring(node.length() + 1);
    int s = rest.indexOf('/');
    if (s <= 0) return true;
    plugin = rest.substring(0, s);
    key = rest.substring(s + 1);
  } else {
    String rest = ct.substring(node.length() + 1);
    if (!rest.startsWith("cmd/")) return true;
    rest = rest.substring(4);
    int s = rest.indexOf('/');
    if (s <= 0) return true;
    plugin = rest.substring(0, s);
    key = rest.substring(s + 1);
    if (key.endsWith("/set")) key = key.substring(0, key.length() - 4);
  }
  if (plugin.isEmpty() || key.isEmpty() || key.indexOf('/') >= 0) return true;

  String id = node + "/" + plugin;
  bledev::Dev* dev = nullptr;
  for (auto& d : devs) if (d.id == id) { dev = &d; break; }
  if (!dev) {
    if (devs.size() >= MAX_DEVS) return true;
    devs.push_back(bledev::Dev());
    dev = &devs.back();
    dev->id = id;
    dev->plugin = plugin;
    metaVer++;
  }
  String model = doc["device"]["name"] | "";
  if (model.length() && model != dev->model) { dev->model = model; metaVer++; }

  bledev::Ent* e = nullptr;
  for (auto& x : dev->ents) if (x.key == key) { e = &x; break; }
  if (!e) {
    if (dev->ents.size() >= MAX_ENTS) return true;
    dev->ents.push_back(bledev::Ent());
    e = &dev->ents.back();
    e->key = key;
  }
  e->kind = kindOf(compS.c_str());
  e->name = doc["name"] | key.c_str();
  e->unit = doc["unit_of_measurement"] | "";
  e->devClass = doc["device_class"] | "";
  e->stateTopic = st;
  if (e->value.isEmpty()) {
    auto ev = early.find(st);
    if (ev != early.end()) e->value = ev->second;
  }
  e->cmdTopic = ct;
  String cat = doc["entity_category"] | "";
  e->diag = cat == "diagnostic";
  e->config = cat == "config";
  e->hidden = doc["enabled_by_default"].is<bool>() && !doc["enabled_by_default"].as<bool>();
  e->measure = String(doc["state_class"] | "") == "measurement";
  e->options = "";
  for (JsonVariant o : doc["options"].as<JsonArray>()) {
    if (e->options.length()) e->options += '|';
    e->options += o.as<const char*>();
  }
  reindex();
  ver++; metaVer++;
  return true;
}

}  // namespace

namespace bledev {

const char* discoveryFilter() { return "homeassistant/+/+/+/config"; }

bool onMessage(const char* topic, const char* payload, unsigned int len) {
  // discovery: learned here, but still passed on (topic finder)
  if (!strncmp(topic, "homeassistant/", 14)) { onDiscovery(topic, payload, len); return false; }
  // node status (online / offline)
  size_t tl = strlen(topic);
  if (tl > 7 && !strcmp(topic + tl - 7, "/status")) {
    String pre(topic);
    pre = pre.substring(0, tl - 7);
    for (const String* const* p = prefixes(); *p; p++)
      if (**p == pre) {
        String v; v.concat(payload, len);
        if (nodeStatus[pre] != v) { nodeStatus[pre] = v; ver++; }
      }
    return false;   // others read it too
  }
  String t(topic);
  auto it = byState.find(t);
  String v; v.concat(payload, len);
  if (it == byState.end()) {
    if (len < 200 && nodeOf(t).length() && (early.size() < MAX_EARLY || early.count(t))) early[t] = v;
    return false;
  }
  Ent& e = devs[it->second.first].ents[it->second.second];
  if (v != e.value) { e.value = v; ver++; }
  return false;   // the data store keeps reading its own BLE topics
}

void reset() {
  devs.clear();
  byState.clear();
  nodeStatus.clear();
  early.clear();
  ver++; metaVer++;
}

uint32_t version() { return ver; }
uint32_t metaVersion() { return metaVer; }
const std::vector<Dev>& devices() { return devs; }

const Dev* find(const String& id) {
  for (auto& d : devs) if (d.id == id) return &d;
  return nullptr;
}

const Dev* firstOf(const char* plugin) {
  for (const String* const* p = prefixes(); *p; p++)
    for (auto& d : devs) if (d.plugin == plugin && d.id.startsWith(**p + "/")) return &d;
  return nullptr;
}

String name(const String& id, const String& fallback) {
  auto it = settings.devNames.find(id);
  if (it != settings.devNames.end() && it->second.length()) return it->second;
  return fallback;
}

String name(const Dev& d) { return name(d.id, d.model.length() ? d.model : d.plugin); }

bool online(const Dev& d) {
  String node = d.id.substring(0, d.id.lastIndexOf('/'));
  auto it = nodeStatus.find(node);
  if (it != nodeStatus.end() && it->second != "online") return false;
  for (auto& e : d.ents) if (e.key == "connected" && e.value == "OFF") return false;
  return true;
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
      bool ok = false;
      int s = 0;
      while (s <= (int)e.options.length()) {
        int b = e.options.indexOf('|', s);
        if (b < 0) b = e.options.length();
        if (e.options.substring(s, b) == v) { ok = true; break; }
        s = b + 1;
      }
      if (!ok) return false;
    } else if (e.kind == K_COVER) {
      if (v != "OPEN" && v != "CLOSE" && v != "STOP") return false;
    } else return false;
    return mqttc::publishTo(e.cmdTopic, v);
  }
  return false;
}

void fillJson(JsonArray out, bool withMeta) {
  for (auto& d : devs) {
    JsonObject o = out.add<JsonObject>();
    o["id"] = d.id;
    o["on"] = online(d);
    if (withMeta) {
      o["p"] = d.plugin;
      o["n"] = name(d);
      o["m"] = d.model;
    }
    JsonArray ea = o["e"].to<JsonArray>();
    for (auto& e : d.ents) {
      JsonArray x = ea.add<JsonArray>();
      x.add(e.key);
      x.add(e.value);
      if (withMeta) {
        x.add((int)e.kind);
        x.add(e.name);
        x.add(e.unit);
        x.add(e.options);
        x.add((e.diag ? 1 : 0) | (e.config ? 2 : 0) | (e.hidden ? 4 : 0) | (e.measure ? 8 : 0));
      }
    }
  }
}

}  // namespace bledev
