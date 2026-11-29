// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "cerbo.h"
#include "settings.h"
#include "weather.h"
#include "depart.h"
#include <ArduinoJson.h>

namespace {

const uint32_t KEEPALIVE_MS = 30UL * 1000UL;
uint32_t lastKeep = 0;
bool     keepNow = true;

float lat = NAN, lon = NAN;
int   fix = -1;   // -1 = unknown

String base() { return "N/" + settings.cerboId + "/gps/0/"; }

// {"value": 48.1} -> 48.1, {"value": null} -> NAN; plain numbers are accepted too
float valueOf(const char* payload, unsigned int len) {
  JsonDocument doc;
  if (deserializeJson(doc, payload, len)) return NAN;
  JsonVariantConst v = doc.is<JsonObject>() ? doc["value"].as<JsonVariantConst>() : doc.as<JsonVariantConst>();
  if (v.isNull()) return NAN;
  if (v.is<const char*>()) return String(v.as<const char*>()).toFloat();
  return v.is<float>() ? v.as<float>() : NAN;
}

}  // namespace

namespace cerbo {

bool active() { return settings.gpsSrc == GPS_SRC_CERBO && settings.cerboId.length(); }

std::vector<String> topics() {
  std::vector<String> t;
  if (!active()) return t;
  String b = base();
  t.push_back(b + "Position/Latitude");
  t.push_back(b + "Position/Longitude");
  t.push_back(b + "Speed");
  t.push_back(b + "Fix");
  return t;
}

String keepaliveTopic() { return active() ? "R/" + settings.cerboId + "/keepalive" : String(""); }

void connected() { keepNow = true; }

bool keepaliveDue() {
  if (!active()) return false;
  uint32_t now = millis();
  if (!keepNow && now - lastKeep < KEEPALIVE_MS) return false;
  keepNow = false;
  lastKeep = now;
  return true;
}

bool onMessage(const char* topic, const char* payload, unsigned int len) {
  if (!active()) return false;
  String b = base();
  if (strncmp(topic, b.c_str(), b.length()) != 0) return false;
  const char* sub = topic + b.length();
  float v = valueOf(payload, len);
  if (!strcmp(sub, "Fix")) {
    fix = isnan(v) ? -1 : (int)v;
    if (fix == 0) depart::feedGps(NAN, 0);   // lost the fix: no speed
  } else if (!strcmp(sub, "Speed")) {
    // m/s -> km/h; without a fix the speed means nothing
    depart::feedGps(fix == 0 || isnan(v) ? NAN : v * 3.6f, fix);
  } else if (!strcmp(sub, "Position/Latitude") || !strcmp(sub, "Position/Longitude")) {
    if (!strcmp(sub, "Position/Latitude")) lat = v; else lon = v;
    if (fix != 0 && !isnan(lat) && !isnan(lon)) wx::setPosition(lat, lon, topic);
  } else {
    return false;
  }
  return true;
}

}  // namespace cerbo
