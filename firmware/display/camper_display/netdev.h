// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>
#include <vector>

// All devices of the camper network, collected from <root>/<id>/status (online/offline,
// last will) and <root>/<id>/info (diagnostics JSON from devinfo.cpp). <root> is the
// first part of the own prefix ("camper" for "camper/display").
namespace netdev {

struct Entry {
  String   id;               // "tanklevel", "heater" ...
  int8_t   online = -1;      // -1 no status seen, 0 offline, 1 online
  bool     hasInfo = false;
  String   version, ip, reset;
  String   hw;               // hardware of the release file: "esp32c3", "atoms3" ... ("" = older firmware)
  bool     sso = false;      // has a shared key: page opens without a second login (sso.h)
  int      rssi = 0;         // dBm, 0 = unknown
  uint32_t uptime = 0;       // s, as reported
  uint32_t infoAt = 0;       // millis() of the last info message
};

std::vector<String> topics();   // subscriptions
bool onMessage(const char* topic, const char* payload, unsigned int len);
std::vector<Entry> list();      // sorted: online first, then by name
String name(const String& id);  // readable name: "Heizung", "Pocket-Node" ... or the id
bool infoStale(const Entry& e); // no info for 3 intervals (older firmware or device gone)
String json();                  // for /api/devices
bool changed();                 // something new since the last call (UI refresh)
bool forget(const String& id);  // delete <root>/<id>/status and /info on the broker (left-over entries)
String label(const String& id, const std::vector<Entry>& all);   // name, plus the id if two share a name
String hwName(const String& hw);   // readable hardware: "ESP32-C3", "AtomS3" ... ("" stays "")

}  // namespace netdev
