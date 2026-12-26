// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>
#include <vector>
#include <map>

// Built-in pages. Their order here is the order on the display and web page.
// New pages are appended: the index is also the bit in the stored page mask.
enum BuiltinPage : uint8_t { BP_OVERVIEW, BP_HEATER, BP_FAN, BP_LEVEL, BP_TEMP, BP_BATTERY, BP_WEATHER, BP_ACTORS, BP_WARN, BP_LIGHT,
                            BP_SWITCH, BP_EXTRA1, BP_EXTRA2, BP_HEKI, BP_AIRCON, BP_ROUTER, BP_COUNT };
// Short ids of the fixed pages (web page, nav selection), BP_* order
extern const char* const PAGE_IDS[BP_COUNT];

// Kinds of warnings, each with its own Pushover priority. New kinds are appended:
// the index is the position in the stored priority list (NVS "ppcat").
enum WarnCat : uint8_t { WC_TEMP, WC_HEATER, WC_BATTERY, WC_WATER, WC_GAS, WC_FROST, WC_WEATHER,
                         WC_DEPART, WC_TILE, WC_RULE, WC_CONTACT, WC_ROUTER, WC_COUNT };
// Short ids of the warning kinds (web page, JSON), WC_* order
extern const char* const WARN_CAT_IDS[WC_COUNT];
// Special values of Settings::poCat besides the Pushover priorities -1 .. 2
const int8_t PRIO_DEFAULT = 3;    // use the general priority (poPrio)
const int8_t PRIO_OFF     = -3;   // shown on the display, but no push message

// User tile types
enum TileType : uint8_t { TILE_VALUE = 0, TILE_SWITCH = 1, TILE_BUTTON = 2, TILE_SLIDER = 3 };

// Web UI login (settings.webAuthMode)
enum WebAuthMode : uint8_t {
  WA_ALWAYS = 0,   // always ask for user / password
  WA_LAN    = 1,   // only on the local network; requests over Tailscale (100.64.0.0/10) need none
  WA_OFF    = 2,   // never: the page is open to everyone in the network
};

struct Tile {
  String  name;
  uint8_t page = 0;         // index into Settings::pages
  uint8_t type = TILE_VALUE;
  String  topic;            // state topic (may be empty for pure buttons)
  String  key;              // JSON key, dotted path allowed ("a.b"), empty = raw payload
  String  unit;
  int8_t  decimals = -1;    // -1 = show as received
  String  cmdTopic;         // empty = <topic>/set
  String  payloadOn;        // switch ON / button payload / slider template with {v}
  String  payloadOff;       // switch OFF
  String  stateOn = "ON";   // value that means "on" for switches
  float   min = 0, max = 100, step = 1;
  String   valMap;          // shown text for received values: "close=Zu,open=Offen", "" = as received
  // warning (value and switch tiles): value below/above a limit, equal to a text, or no message for warnStale minutes
  uint8_t  warnMode = 0;    // WARN_NONE, WARN_BELOW, WARN_ABOVE, WARN_EQUAL
  float    warnVal = 0;
  String   warnEq;          // WARN_EQUAL: received or shown value, case ignored ("open")
  uint16_t warnStale = 0;   // minutes, 0 = off
  String   warnText;        // "" = "<name> zu niedrig" ...
};
enum TileWarn : uint8_t { WARN_NONE = 0, WARN_BELOW = 1, WARN_ABOVE = 2, WARN_EQUAL = 3 };

enum HeaterSrc : uint8_t { HEAT_SRC_OWN = 0, HEAT_SRC_CAMPMATIC = 1, HEAT_SRC_ALDE = 2, HEAT_SRC_INETX = 3 };
// ALDE: alde-node (prefixAlde). INETX: inetx-node, heater values below prefixHeater in the format of the
// heater-node, only online / offline comes from prefixInetx
enum GpsSrc : uint8_t { GPS_SRC_ROUTER = 0, GPS_SRC_CERBO = 1 };
const int NAV_FREE = 6;

struct Page {
  String name;
};

struct Settings {
  // device
  String hostname;
  String displayName;
  String links;         // web page "Geräte": JSON [{"n":"Tanklevel","u":"http://..."}], max. MAX_LINKS   // shown centered in the header, e.g. what this panel is ("" = none)
  String apPass;
  String webUser, webPass;
  uint8_t webAuthMode = 0;  // web UI login: WA_ALWAYS, WA_LAN (not over Tailscale), WA_OFF
  // wifi
  String wifiSsid, wifiPass;
  bool   staticIp = false;
  String ip, gateway, subnet, dns;
  // mqtt
  String mqttHost, mqttUser, mqttPass;
  uint16_t mqttPort = 1883;
  bool     brkOn = false;   // emergency broker in the display (broker.h): own client via 127.0.0.1
  bool     brkFb = false;   // with brkOn: standby only, own client uses mqttHost and falls back to 127.0.0.1 (mqttfb.h)
  // tailscale (tailscale.h), applied after a restart
  bool     tsOn = false;
  String   tsName;          // device name in the tailnet, "" = hostname
  String   tsKey;           // auth key (tskey-auth-...), "" = sign in with the link on the web page
  String prefixSelf, prefixTank, prefixLevel, prefixHeater, prefixFan, prefixTemp, prefixBattery, prefixBle;
  String prefixBle2, prefixBle3;   // further BLE nodes (ble2, ble3), "" = none; the roof hatch may be on any of them
  String prefixAlde, prefixIo;     // Alde heater node and IO node, "" = none (kept out of the topic finder discovery)
  String prefixInetx;              // inetx-node (Truma iNet X panel over Bluetooth), "" = none
  String prefixEcoflow;            // powerstation-node (plugin node like battery), "" = none
  uint8_t fanPort = 1;
  // time
  String ntpServer, tz;
  // pushover
  bool   poOn = false;          // send warnings as push messages
  bool   poClear = true;        // also send a message when a warning is gone
  int8_t poPrio = 0;            // Pushover priority: -1 quiet, 0 normal, 1 high (bypasses quiet hours), 2 emergency
  int8_t poCat[WC_COUNT];       // priority per warning kind, PRIO_DEFAULT = poPrio, PRIO_OFF = not sent
  uint16_t poRetry = 300;       // emergency (2): repeat every this many seconds (min. 30) ...
  uint16_t poExpire = 3600;     // ... until confirmed in the app or this many seconds passed (max. 10800)
  String poToken, poUser;
  bool     fwAuto = false;      // fwhub: check GitHub hourly for new node firmware
  // weather (Open-Meteo)
  bool     wxOn = false;
  String   wxLat, wxLon;        // fixed position, decimal degrees
  String   wxName;              // shown on the weather page, e.g. the place
  String   wxTopic;             // MQTT topic with the position (GPS); empty = fixed position
  String   rtTopic;             // MQTT topic with the mobile signal of the router; empty = off
  // Teltonika router over its RutOS web API (rutos.*), doku/router.md
  bool     rtOn = false;
  String   rtHost;              // address, "192.168.1.1" (https) or "http://192.168.1.1"
  String   rtUser, rtPass;      // own router user with API access (stays on the device)
  uint16_t rtPoll = 30;         // seconds between polls (10..300)
  bool     rtGps = true;        // router GPS as position / speed source (not with a GX device)
  bool     rtAuto = false;      // automation: switches mobile data of the SIMs
  bool     rtSave = false;      // automation: mobile data only while the preferred WAN (WiFi uplink) has no internet
  String   rtWan;               // preferred WAN interface id (WiFi uplink), "" = first non-mobile WAN
  uint8_t  rtAllow1 = 1, rtAllow2 = 1;   // countries per SIM: rutos::Allow (0 never, 1 EU/EEA, 2 + CH/UK, 3 all)
  String   rtMcc;               // further allowed countries as MCC list "228,234"
  uint8_t  rtWarnPct = 80;      // warning from this share of a router data limit, 0 = off
  bool     rtStop = true;       // reminder after stopping while the WiFi uplink has no internet
  String   rtLink;              // address of another device behind the router (e.g. Alfa Camp Pro), link on the router page
  bool     rtLog = false;       // write overnight stops to the micro SD card (never to the flash)
  bool     rtSms = false;       // important warnings as SMS while the router has no internet
  String   rtSmsNo;             // phone number "+49..." (stays on the device, masked in the web API)
  uint8_t  rtMode = 0;          // rutos::Mode: auto, mobile off, mobile on (quick switch, stored)
  // GPS source for weather position and driving detection (cerbo.*): GPS_SRC_ROUTER = wxTopic / dpTopic,
  // GPS_SRC_CERBO = Victron GX (Cerbo) topics N/<cerboId>/gps/0/..., no fallback to the other one
  uint8_t  gpsSrc = 0;
  String   cerboId;             // portal id of the GX device (12 hex digits)
  // own names of BLE plugin devices: "<node prefix>/<plugin id>" -> name (bledev.*), e.g.
  // "camper/ble/rvtech2" -> "Heki hinten"; missing / empty = name the BLE node gives
  std::map<String, String> devNames;
  uint8_t  wxGust = 60;         // warn from these gusts in km/h, 0 = off
  uint8_t  wxEvery = 60;        // update interval in minutes
  uint8_t  wxGustHyst = 10;     // gust warning ends below wxGust - this (km/h)
  // limits of the built-in warnings, 0 = off (water, gas, battery in %)
  uint8_t  wnWater = 10, wnGas = 15, wnBat = 20;
  uint8_t  wnHystPct = 3;       // a % warning ends above limit + this
  bool     wnFrostOn = false;   // frost warning from the outside temperature (sensor or weather)
  int8_t   wnFrost = 3;         // warn below this temperature in °C
  uint8_t  wnHystT = 10;        // temperature warnings end this far past the limit, in 0.1 °C
  uint16_t poQuiet = 30;        // minutes: a warning that ended is not sent again within this time
  // outside temperature (weather page, frost): name of an own climate sensor or a temp-node sensor,
  // "" = the first own sensor marked for the weather page
  String   outName;
  // Truma FrostControl: warning when the sensor at the drain valve gets cold (the valve opens at
  // about 3 °C and empties the boiler). Empty sensor name = off.
  String   fgName;              // own climate sensor or temp-node sensor by name
  int8_t   fgLimit = 7;         // warn below this temperature in °C
  // awning: "" = switch on the display / web page / MQTT, otherwise the name of an own contact sensor (open = out)
  String   awnSrc;
  uint8_t  awnGust = 40;        // warn while the awning is out from these gusts in km/h, 0 = off
  bool     awnOut = false;      // state of the switch (stored, survives a restart)
  // departure check (depart.*): warns while driving with the door open, the awning out, a contact open
  bool     dpOn = true;
  String   dpTopic;             // GPS JSON of the router (speed, fix_status), "" = no driving detection
  String   dpDoor;              // door state topic, "" = no door
  bool     dpDoorInv = false;   // the door topic reports open for a closed door
  uint8_t  dpSpeed = 5;         // driving above this speed in km/h ...
  uint8_t  dpSecs = 10;         // ... for this many seconds
  bool     dpCont = true;       // own contact sensors (windows, roof vents) are part of the check
  // overview tiles temperature / battery: "name=icon" lines (see icons.cpp), "" = all / first 3
  String   ovTempSel, ovBatSel;
  bool     ovBatName = false;   // battery tile: name instead of symbol in front of each value
  // heater source: own heater-node firmware or a CampMatic box (topics <prefixHeater>/climate/truma_*/...)
  uint8_t  heaterSrc = 0;       // HEAT_SRC_*
  // display
  uint8_t  brightness, dimBrightness;
  uint16_t screenTimeout;
  bool     warnWake = false;   // a new warning switches the screen on
  bool     dimLogo = true;     // dimmed: idle screen with logo, clock and warnings instead of the page
  // night mode: lower brightness in a time window (local time, hours 0..23, window may pass midnight)
  bool     nightOn = false;
  uint8_t  nightFrom = 22, nightTo = 7, nightBri = 15;
  bool     builtin[BP_COUNT];
  // Titles of the fixed pages (index BP_*) and of the system page (index BP_COUNT), "" = default
  String   pageName[BP_COUNT + 1];
  // Icons of the fixed pages and the system page: key from icons.cpp, "" = default icon
  String   pageIcon[BP_COUNT + 1];
  // Overview tiles in order, comma separated (max. OV_SLOTS): water grey gas heater level fan temp bat
  // status bat1 bat2 bat3 clock none t<n> (custom tile n). "" = default layout
  String   ovTiles;
  String   webTiles;        // home of the web page, WEB_TILE_SLOTS tokens ("" = DEFAULT_WEB_TILES)
  // Icon bar: up to NAV_FREE pages between Home and System, comma separated page ids
  // (PAGE_IDS or p<n> for user page n). "" = the first NAV_FREE pages
  String   navSel;
  // user pages
  std::vector<Page> pages;
  std::vector<Tile> tiles;
};

extern Settings settings;

// Default titles of the fixed pages (BP_* order, last = system page)
extern const char* const DEFAULT_PAGE_NAMES[BP_COUNT + 1];
String pageTitle(int idx);   // configured title or default

namespace cfg {
  void load();
  void save();                 // device / wifi / mqtt / display
  void savePages();            // pages + tiles
  void saveAwning();           // awning switch only
  void factoryReset();
  // pages + tiles <-> JSON (shared by web API and storage)
  String pagesToJson();
  bool   pagesFromJson(const String& json, String& err, bool apply = true);   // apply=false: validate only
}
