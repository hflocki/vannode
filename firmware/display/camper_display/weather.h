// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>

// Weather from Open-Meteo (free, no API key) for a fixed place or the position from an MQTT topic
// (e.g. the GPS of the router). Fetched in a background task so the UI never blocks.
namespace wx {

const int DAYS = 4;            // today + 3

struct Data {
  bool   valid = false;
  time_t at = 0;               // time of the last successful update (0 = never)
  // current
  float  temp = NAN, feels = NAN, hum = NAN, wind = NAN, gust = NAN;
  int    dir = -1, code = -1;
  bool   day = true;
  // next hour
  float  rainNext = NAN, popNext = NAN;
  // daily, [0] = today
  int    dCode[DAYS] = {-1, -1, -1, -1};
  float  tMax[DAYS], tMin[DAYS], rainSum[DAYS], popMax[DAYS], gustMax[DAYS];
  time_t sunrise = 0, sunset = 0;   // today, 0 = unknown
  float  lat = NAN, lon = NAN;  // position the data is for
  bool   gps = false;           // position came from the MQTT GPS topic
};

void begin();
void loop();                    // starts fetches, reads the position topic
Data get();                     // copy of the latest data (thread safe)
bool enabled();
String status();                // "Stand 07:30", "Kein Standort", error text ...
String place();                 // place name of the GPS position (OpenStreetMap), "" = unknown
// Place name of any position (parking place, rutos.*), also with the weather switched off. Looked up
// in the weather task as soon as there is internet; a new call replaces the waiting one.
void lookupPlace(float lat, float lon);
bool placeResult(String& name);   // true once when the name is there
void requestUpdate();           // fetch as soon as possible (settings changed)
// MQTT position topic, called by the MQTT client for every message
bool onMessage(const char* topic, const char* payload, unsigned int len);
// position from another source (GX device, cerbo.*); from = name for the log
void setPosition(float lat, float lon, const char* from);

// helpers for UI and web page
const char* icon(int code, bool day);      // Font Awesome glyph (UTF-8)
const char* text(int code);                // German description
const char* dirText(int deg);              // N, NO, O ...
String warning();                          // "Wind: Böen bis 62 km/h", "Gewitter", "" = none
String json();                             // current data for the web page
// true between sunset and sunrise; without weather data from 18:00 to 07:00 local time
bool isDark();

}  // namespace wx
