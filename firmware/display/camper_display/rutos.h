// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// Teltonika router with RutOS 7.x (RUT9xx, RUTX, RUTM ...) over its web API (https://<router>/api).
// Tested against the API reference of RutOS 7.24 (API 1.16) and 7.26 (API 1.18).
//  - reads modem (operator, country from the MCC of the serving cell, signal, active SIM),
//    WAN interfaces with their failover state, internet state, data limits and GPS
//  - commands: mobile data per SIM on / off, switch SIM, restart the mobile connection,
//    reboot the modem, clear the data counters
//  - automation (optional): mobile data only while the preferred WAN (e.g. a WiFi uplink like
//    the Alfa Camp Pro) has no internet, and each SIM only in the countries allowed for it
//  - warnings (kind WC_ROUTER): data limit, SIM blocked in this country, stopped without WiFi uplink
//  - parking place: position, time and place name when the driving detection (depart.*) ends
//  - signal history and a fast mode to turn the antenna ("aim"), data used today / this month,
//    hint when the WiFi uplink is connected but has no internet (login page), list of WiFi networks
//  - optional, off by default: overnight stops on the micro SD card (/vannode/stellplaetze.csv, never
//    in the flash), important warnings as SMS while there is no internet
// All HTTP requests run in an own task; the getters return copies and are thread safe.
// Docs: firmware/display/doku/router.md
namespace rutos {

enum Allow : uint8_t { AL_NEVER = 0, AL_EU = 1, AL_EU_PLUS = 2, AL_ALL = 3 };
enum Mode  : uint8_t { MODE_AUTO = 0, MODE_OFF = 1, MODE_ON = 2 };

void begin();
void loop();                 // main loop: GPS to depart / weather, MQTT state, warnings housekeeping

bool   enabled();            // switched on and a router address is set
bool   online();             // last request to the router worked
bool   gpsActive();          // router GPS is used as position / speed source right now
String warnings();           // one line per warning, "" = none

// Commands from the web page and MQTT (<prefixSelf>/cmd/router/<key>):
//   mode auto|off|on, boost <minutes> (0 = end), sim1 / sim2 on|off (manual, automation off only),
//   switch_sim, restart, modem_reboot, clear_data, refresh, aim <minutes> (0 = end), scan, stops, sms_test
bool command(const String& key, const String& value);

void fillJson(JsonObject o, bool history = false);   // state; history = signal values for the chart of the web page

String scanJson();           // WiFi networks of the last "scan": {"st":0 none 1 running 2 done 3 error,"err","l":[..]}
int    stopsCsv(String& out); // file from the SD card after "stops": 1 = there, 0 = still loading, -1 = no card / no file
bool   noInternet();         // the router itself says it has no internet
bool   sms(const String& text);   // send to settings.rtSmsNo, limited per day; false = off or limit reached

// Short texts for the router page of the panel (ui.cpp)
struct Brief {
  bool    on = false, ok = false, autoOn = false;
  uint8_t mode = 0;
  uint16_t boost = 0;   // minutes left, 0 = none
  String  head;         // "Telekom · DE" or the error
  String  sub;          // "LTE B20 · RSRP -95 dBm · SIM 1 · Internet"
  String  wans;         // one line per WAN: "Alfa: online"
  String  info;         // data volume, automation, parking place (lines)
  uint16_t aim = 0;     // seconds left in the fast mode
  int16_t rsrp = 0;     // current and best value of the history (dBm), 0 = none
  int16_t best = 0;
  uint8_t n = 0;        // history, oldest first
  int16_t sig[60];
};
Brief brief();
String mqttJson();           // state for MQTT (<prefixSelf>/router)
// Pause the polling (true) while another task needs the internal RAM for TLS, waits up to waitMs
// for a running poll. Returns true if no request is running any more.
bool hold(bool on, uint32_t waitMs = 0);
void settingsChanged();      // new address / user / password: log in again

// helpers (also used by the web page through fillJson)
const char* countryOf(const String& mcc);   // "DE", "AT" ..., "" = unknown
bool mccAllowed(const String& mcc, uint8_t allow, const String& extra);

}  // namespace rutos
