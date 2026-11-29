// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>
#include <vector>

// GPS of a Victron GX device (Cerbo GX) as the position source for the weather page and the
// driving detection of the departure check (settings.gpsSrc = GPS_SRC_CERBO).
//  - topics N/<portal id>/gps/0/Position/Latitude, .../Longitude, .../Speed (m/s), .../Fix,
//    payload {"value": ...}, "value": null = no data
//  - the GX device only publishes while someone sends R/<portal id>/keepalive regularly:
//    the MQTT client calls keepaliveDue() and publishes it
//  - strictly this source: the router topics (wxTopic / dpTopic for GPS) are not read then
namespace cerbo {

bool active();                      // GPS source is the GX device and a portal id is set
std::vector<String> topics();       // subscriptions
String keepaliveTopic();            // R/<id>/keepalive
bool keepaliveDue();                // true about every 30 s (and right after a (re)connect)
void connected();                   // MQTT (re)connected: send the keepalive at once
bool onMessage(const char* topic, const char* payload, unsigned int len);   // true = GX GPS topic

}  // namespace cerbo
