// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Weekly timer for the Alde heater. The node is the brain: the plan lives here (LittleFS
// /timer.json) and runs without display or Home Assistant. Up to 3 switching times per weekday;
// each sets any of heating on/off, setpoint and hot water (a missing field = keep as it is).
// It sends through sensorControl(), so only with "read and control" (ci_mode 2) and the same checks
// as a command from the web page. Needs the time of day: NTP (router or internet) or the clock card.
// A switching time missed while the node was off or without clock is not caught up.
//
// JSON (web API, MQTT, file):  {"on":true,"d":[[{"m":390,"p":1,"t":21.5,"w":1}, ...], ... 7 days]}
//   d[0] = Monday ... d[6] = Sunday, m = minutes after midnight, p = heating 0/1,
//   t = setpoint 5-30 °C (0.5 steps), w = hot water 0 off, 1 on, 2 boost
// MQTT: <prefix>/timer (retained) {"on","clock","next":"Mo 06:30"}, <prefix>/timer_plan (retained) the plan,
//       <prefix>/cmd/timer 1/0 (ON/OFF) switches the plan on/off, <prefix>/cmd/timer_plan JSON replaces it.
#ifndef TIMERPLAN_H
#define TIMERPLAN_H

#include <Arduino.h>
#include <ArduinoJson.h>

namespace timerplan {

const uint8_t SLOTS = 3;

void begin();                              // after LittleFS is mounted (webserverInit)
void loop();                               // starts NTP once WiFi is up, fires switching times
// Takes a plan (and "on" if present). Returns "" or a German reason. Safe from the web task:
// applied and saved in loop().
String set(const char* json, size_t len);
String setOn(bool on);
void planJson(JsonObject o);               // {"on","d":[...]}
void stateJson(JsonObject o);              // {"on","clock","next","last"}
bool changed();                            // state or plan changed since the last call (MQTT)

}  // namespace timerplan

#endif // TIMERPLAN_H
