// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "settings.h"
#include "rules.h"
#include "sensors.h"
#include "config.h"
#include <Preferences.h>
#include <nvs.h>
#include <ArduinoJson.h>

const char* const DEFAULT_PAGE_NAMES[BP_COUNT + 1] = {"Home", "Truma", "MaxxFan", "Level", "Temperatur", "Batterie", "Wetter",
                                                       "Sensoren", "Warnungen", "Licht", "Schalter", "Energie", "Extra", "Dachhaube", "Klima", "Router", "System"};
const char* const PAGE_IDS[BP_COUNT] = {"overview", "heater", "fan", "level", "temp", "bat", "weather", "actors", "warn", "light",
                                        "switch", "extra1", "extra2", "heki", "aircon", "router"};
const char* const WARN_CAT_IDS[WC_COUNT] = {"temp", "heater", "bat", "water", "gas", "frost", "weather",
                                            "depart", "tile", "rule", "contact", "router"};

String pageTitle(int idx) {
  if (idx < 0 || idx > BP_COUNT) return "";
  if (settings.pageName[idx].length()) return settings.pageName[idx];
  return idx == BP_HEATER && settings.heaterSrc == HEAT_SRC_ALDE ? String("Alde") : String(DEFAULT_PAGE_NAMES[idx]);
}

Settings settings;

namespace {
Preferences prefs;
const char* NS = "display";

// Example page shown on first start so the extension mechanism is visible.
const char* DEFAULT_PAGES = "{\"pages\":[],\"tiles\":[]}";
}

namespace cfg {

// "camper/tool" + digits -> "camper/ble" + digits (BLE node renamed in its firmware 2.5.1), anything else stays
static void renameToolPrefix(String& p) {
  if (!p.startsWith("camper/tool")) return;
  String rest = p.substring(11);
  for (size_t i = 0; i < rest.length(); i++) if (!isDigit(rest[i])) return;
  p = "camper/ble" + rest;
}

// Up to 2.51.1 the display could join a tailnet itself (removed in 2.52.0). Its keys and its peer
// list filled up to a third of the NVS: erase them, the settings need the room.
static void dropTailscaleData() {
  prefs.begin(NS, false);
  for (const char* ns : {"microlink", "ml_peers", "ml_wg", "ml_config", "vn_ts"}) {
    nvs_handle_t h;
    size_t used = 0;
    if (nvs_open(ns, NVS_READONLY, &h) != ESP_OK) continue;   // never used
    nvs_get_used_entry_count(h, &used);
    nvs_close(h);
    if (!used || nvs_open(ns, NVS_READWRITE, &h) != ESP_OK) continue;
    if (nvs_erase_all(h) == ESP_OK) nvs_commit(h);
    nvs_close(h);
  }
  for (const char* key : {"tson", "tsname", "tskey"})
    if (prefs.isKey(key)) prefs.remove(key);
  prefs.end();
}

void load() {
  dropTailscaleData();
  prefs.begin(NS, true);
  settings.hostname     = prefs.getString("host",   DEFAULT_HOSTNAME);
  settings.displayName  = prefs.getString("dname",  DEFAULT_DISPLAY_NAME);
  settings.links        = prefs.getString("links",  "[]");
  settings.apPass       = prefs.getString("appass", DEFAULT_AP_PASSWORD);
  settings.webUser      = prefs.getString("wusr",   DEFAULT_WEB_USER);
  settings.webPass      = prefs.getString("wpw",    DEFAULT_WEB_PASSWORD);
  // "wamode" since 2.28.1; before only "wauth" (on / off)
  settings.webAuthMode  = prefs.isKey("wamode") ? prefs.getUChar("wamode", WA_ALWAYS)
                                                : (prefs.getBool("wauth", true) ? WA_ALWAYS : WA_OFF);
  if (settings.webAuthMode != WA_OFF) settings.webAuthMode = WA_ALWAYS;   // 1 = "not over Tailscale" up to 2.51.1
  // Factory login if none is stored (up to 2026-11 empty = open) or if it is still the factory
  // login of the first 2026-11 releases (password vannode2026). A login set by the user stays.
  if (settings.webUser.isEmpty() || settings.webPass.isEmpty() || settings.webPass == "vannode2026") {
    settings.webUser = DEFAULT_WEB_USER;
    settings.webPass = DEFAULT_WEB_PASSWORD;
  }
  settings.wifiSsid     = prefs.getString("ssid",   DEFAULT_WIFI_SSID);
  settings.wifiPass     = prefs.getString("wpass",  DEFAULT_WIFI_PASSWORD);
  settings.ip           = prefs.getString("ip",     DEFAULT_STATIC_IP);
  settings.staticIp     = prefs.getBool  ("sip",    strlen(DEFAULT_STATIC_IP) > 0);
  settings.gateway      = prefs.getString("gw",     DEFAULT_GATEWAY);
  settings.subnet       = prefs.getString("sn",     DEFAULT_SUBNET);
  settings.dns          = prefs.getString("dns",    DEFAULT_DNS);
  settings.mqttHost     = prefs.getString("mhost",  DEFAULT_MQTT_SERVER);
  settings.mqttPort     = prefs.getUShort("mport",  DEFAULT_MQTT_PORT);
  settings.mqttUser     = prefs.getString("muser",  DEFAULT_MQTT_USER);
  settings.mqttPass     = prefs.getString("mpass",  DEFAULT_MQTT_PASSWORD);
  settings.brkOn        = prefs.getBool  ("brkon",  false);
  settings.brkFb        = prefs.getBool  ("brkfb",  false);
  settings.prefixSelf   = prefs.getString("pself",  DEFAULT_PREFIX_SELF);
  settings.prefixTank   = prefs.getString("ptank",  DEFAULT_PREFIX_TANK);
  settings.prefixLevel  = prefs.getString("plvl",   DEFAULT_PREFIX_LEVEL);
  settings.prefixHeater = prefs.getString("pheat",  DEFAULT_PREFIX_HEATER);
  settings.prefixFan    = prefs.getString("pfan",   DEFAULT_PREFIX_FAN);
  settings.prefixTemp   = prefs.getString("ptemp",  DEFAULT_PREFIX_TEMP);
  settings.prefixBattery = prefs.getString("pbat",  DEFAULT_PREFIX_BATTERY);
  settings.prefixBle = prefs.getString("ptbx",  DEFAULT_PREFIX_BLE);
  settings.prefixBle2 = prefs.getString("pbl2", "");
  settings.prefixBle3 = prefs.getString("pbl3", "");
  settings.prefixAlde = prefs.getString("palde", DEFAULT_PREFIX_ALDE);
  settings.prefixInetx = prefs.getString("pinetx", DEFAULT_PREFIX_INETX);
  settings.prefixIo   = prefs.getString("pio",   DEFAULT_PREFIX_IO);
  settings.prefixEcoflow = prefs.getString("peco", DEFAULT_PREFIX_ECOFLOW);
  if (settings.prefixEcoflow == "camper/ecoflow") settings.prefixEcoflow = DEFAULT_PREFIX_ECOFLOW;   // renamed node
  // Old default topics of the BLE node move along with its firmware 2.5.1: Toolbox camper/toolbox and
  // "tool" (2.17.0 - 2.21.4) camper/tool, camper/tool2, camper/tool3 -> camper/ble, camper/ble2, camper/ble3
  if (settings.prefixBle == "camper/toolbox") settings.prefixBle = DEFAULT_PREFIX_BLE;
  renameToolPrefix(settings.prefixBle);
  renameToolPrefix(settings.prefixBle2);
  renameToolPrefix(settings.prefixBle3);
  settings.fanPort      = prefs.getUChar ("fport",  DEFAULT_FAN_PORT);
  settings.ntpServer    = prefs.getString("ntp",    DEFAULT_NTP_SERVER);
  settings.tz           = prefs.getString("tz",     DEFAULT_TZ);
  settings.poOn         = prefs.getBool  ("pon",    false);
  settings.poClear      = prefs.getBool  ("pclr",   true);
  settings.poPrio       = prefs.getChar  ("pprio",  0);
  {
    // priority per warning kind; kinds added later (shorter stored list) start with the default
    for (auto& p : settings.poCat) p = PRIO_DEFAULT;
    size_t n = prefs.getBytesLength("ppcat");
    if (n) prefs.getBytes("ppcat", settings.poCat, min(n, sizeof(settings.poCat)));
  }
  settings.poRetry      = prefs.getUShort("pretry", 300);
  settings.poExpire     = prefs.getUShort("pexp",   3600);
  settings.poToken      = prefs.getString("ptok",   DEFAULT_PUSHOVER_TOKEN);
  settings.poUser       = prefs.getString("pusr",   DEFAULT_PUSHOVER_USER);
  settings.brightness   = prefs.getUChar ("bri",    DEFAULT_BRIGHTNESS);
  settings.dimBrightness= prefs.getUChar ("dim",    DEFAULT_DIM_BRIGHTNESS);
  settings.screenTimeout= prefs.getUShort("sto",    DEFAULT_SCREEN_TIMEOUT);
  settings.warnWake     = prefs.getBool  ("wwake",  false);
  settings.dimLogo      = prefs.getBool  ("dlogo",  true);
  settings.nightOn      = prefs.getBool  ("ngon",   false);
  settings.nightFrom    = prefs.getUChar ("ngfr",   22);
  settings.nightTo      = prefs.getUChar ("ngto",   7);
  settings.nightBri     = prefs.getUChar ("ngbr",   15);
  // 16 bit mask since 9 fixed pages; older versions stored 8 bits in "bpages"
  uint16_t bmask        = prefs.isKey("bpmask") ? prefs.getUShort("bpmask", 0xFFFF) : prefs.getUChar("bpages", 0xFF);
  // Pages added in later versions start switched on (older masks do not have their bit)
  uint8_t bknown        = prefs.getUChar ("bpknown", BP_LEVEL + 1);
  for (int i = bknown; i < BP_COUNT; i++) bmask |= (1u << i);
  for (int i = 0; i < BP_COUNT; i++) settings.builtin[i] = bmask & (1u << i);
  // the spare pages start switched off
  if (bknown <= BP_EXTRA1) settings.builtin[BP_EXTRA1] = settings.builtin[BP_EXTRA2] = false;
  // the roof hatch page (ble-node) too: not every camper has one
  if (bknown <= BP_HEKI) settings.builtin[BP_HEKI] = false;
  // the aircon page (Truma Aventa via the heater-node) too: switched on in the page settings
  if (bknown <= BP_AIRCON) settings.builtin[BP_AIRCON] = false;
  // the router page (RutOS API) too: switched on with the router (web.cpp)
  if (bknown <= BP_ROUTER) settings.builtin[BP_ROUTER] = false;
  // page icons: fixed pages by index, the system page under its own key (does not move when pages are added)
  for (int i = 0; i < BP_COUNT; i++) settings.pageIcon[i] = prefs.getString((String("pgi") + i).c_str(), "");
  settings.pageIcon[BP_COUNT] = prefs.getString("pgisys", "");
  for (int i = 0; i <= BP_COUNT; i++) settings.pageName[i] = prefs.getString((String("pgn") + i).c_str(), "");
  // The system page title is stored after the fixed pages: move it when pages were added
  if (bknown < BP_COUNT) {
    settings.pageName[BP_COUNT] = prefs.getString((String("pgn") + bknown).c_str(), "");
    for (int i = bknown; i < BP_COUNT; i++) settings.pageName[i] = "";
  }
  settings.fwAuto       = prefs.getBool  ("fwauto", false);
  settings.wxOn         = prefs.getBool  ("wxon",   DEFAULT_WX_LAT[0] != 0);
  settings.wxLat        = prefs.getString("wxlat",  DEFAULT_WX_LAT);
  settings.wxLon        = prefs.getString("wxlon",  DEFAULT_WX_LON);
  settings.wxName       = prefs.getString("wxname", DEFAULT_WX_NAME);
  settings.wxTopic      = prefs.getString("wxtop",  DEFAULT_WX_TOPIC);
  settings.rtTopic      = prefs.getString("rttop",  DEFAULT_RT_TOPIC);
  settings.rtOn         = prefs.getBool  ("rton",   false);
  settings.rtHost       = prefs.getString("rthost", "");
  settings.rtUser       = prefs.getString("rtuser", "");
  settings.rtPass       = prefs.getString("rtpass", "");
  settings.rtPoll       = prefs.getUShort("rtpoll", 30);
  settings.rtGps        = prefs.getBool  ("rtgps",  true);
  settings.rtAuto       = prefs.getBool  ("rtauto", false);
  settings.rtSave       = prefs.getBool  ("rtsave", false);
  settings.rtWan        = prefs.getString("rtwan",  "");
  settings.rtAllow1     = prefs.getUChar ("rtal1",  1);
  settings.rtAllow2     = prefs.getUChar ("rtal2",  1);
  settings.rtMcc        = prefs.getString("rtmcc",  "");
  settings.rtWarnPct    = prefs.getUChar ("rtwpct", 80);
  settings.rtStop       = prefs.getBool  ("rtstop", true);
  settings.rtMode       = prefs.getUChar ("rtmode", 0);
  settings.rtLink       = prefs.getString("rtlink", "");
  settings.rtLog        = prefs.getBool  ("rtlog",  false);
  settings.rtSms        = prefs.getBool  ("rtsms",  false);
  settings.rtSmsNo      = prefs.getString("rtsmsno", "");
  settings.gpsSrc       = prefs.getUChar ("gpssrc", GPS_SRC_ROUTER);
  if (settings.gpsSrc > GPS_SRC_CERBO) settings.gpsSrc = GPS_SRC_ROUTER;
  settings.cerboId      = prefs.getString("cerbid", "");
  {
    settings.devNames.clear();
    JsonDocument dn;
    if (!deserializeJson(dn, prefs.getString("devnames", "{}")))
      for (JsonPair kv : dn.as<JsonObject>()) settings.devNames[kv.key().c_str()] = kv.value().as<String>();
  }
  settings.wxGust       = prefs.getUChar ("wxgust", DEFAULT_WX_GUST);
  settings.wxEvery      = prefs.getUChar ("wxevery", 60);
  settings.wxGustHyst   = prefs.getUChar ("wxghys", 10);
  settings.wnWater      = prefs.getUChar ("wnwat",  DEFAULT_WARN_WATER);
  settings.wnGas        = prefs.getUChar ("wngas",  DEFAULT_WARN_GAS);
  settings.wnBat        = prefs.getUChar ("wnbat",  BAT_WARN_SOC);
  settings.wnHystPct    = prefs.getUChar ("wnhysp", 3);
  settings.wnFrostOn    = prefs.getBool  ("wnfron", false);
  settings.wnFrost      = prefs.getChar  ("wnfros", DEFAULT_WARN_FROST);
  settings.wnHystT      = prefs.getUChar ("wnhyst", 10);
  settings.poQuiet      = prefs.getUShort("pquiet", 30);
  settings.outName      = prefs.getString("outnam", "");
  settings.fgName       = prefs.getString("fgnam",  "");
  settings.fgLimit      = prefs.getChar  ("fglim",  7);
  settings.awnSrc       = prefs.getString("awnsrc", "");
  settings.awnGust      = prefs.getUChar ("awngst", DEFAULT_AWNING_GUST);
  settings.awnOut       = prefs.getBool  ("awnout", false);
  settings.dpOn         = prefs.getBool  ("dpon",   true);
  settings.dpTopic      = prefs.getString("dptop",  DEFAULT_DEPART_TOPIC);
  settings.dpDoor       = prefs.getString("dpdoor", DEFAULT_DOOR_TOPIC);
  settings.dpDoorInv    = prefs.getBool  ("dpdinv", false);
  settings.dpSpeed      = prefs.getUChar ("dpspd",  DEFAULT_DEPART_SPEED);
  settings.dpSecs       = prefs.getUChar ("dpsecs", DEFAULT_DEPART_SECS);
  settings.dpCont       = prefs.getBool  ("dpcont", true);
  settings.ovTempSel    = prefs.getString("ovtsel", "");
  settings.ovBatSel     = prefs.getString("ovbsel", "");
  settings.ovBatName    = prefs.getBool  ("ovbname", false);
  settings.ovTiles      = prefs.getString("ovt",    DEFAULT_OV_TILES);
  settings.webTiles     = prefs.getString("wbt",    "");
  settings.navSel       = prefs.getString("navsel", "");
  settings.heaterSrc    = prefs.getUChar ("hsrc",   HEAT_SRC_OWN);

  String pagesJson;
  size_t len = prefs.getBytesLength("pages");
  if (len > 0) {
    std::vector<char> buf(len + 1, 0);
    prefs.getBytes("pages", buf.data(), len);
    pagesJson = buf.data();
  }
  // 2.35.0: an aircon tile could be chosen while its page stayed off (tile did nothing);
  // switch the page on once if the tile is already in use
  if (!prefs.getBool("acpg", false) &&
      ((("," + settings.ovTiles + ",").indexOf(",aircon,") >= 0) || (("," + settings.webTiles + ",").indexOf(",aircon,") >= 0)))
    settings.builtin[BP_AIRCON] = true;
  prefs.end();

  if (settings.apPass.length() < 8) settings.apPass = DEFAULT_AP_PASSWORD;
  if (settings.brightness < 5) settings.brightness = 5;
  if (settings.fanPort > 1) settings.fanPort = 1;
  if (settings.poPrio < -1 || settings.poPrio > 2) settings.poPrio = 0;
  for (auto& p : settings.poCat)
    if (p != PRIO_OFF && p != PRIO_DEFAULT && (p < -1 || p > 2)) p = PRIO_DEFAULT;
  settings.poRetry  = constrain(settings.poRetry, 30, 10800);
  settings.poExpire = constrain(settings.poExpire, 60, 10800);
  if (settings.wxEvery < 10 || settings.wxEvery > 180) settings.wxEvery = 60;
  if (settings.heaterSrc > HEAT_SRC_INETX) settings.heaterSrc = HEAT_SRC_OWN;

  String err;
  if (pagesJson.isEmpty() || !pagesFromJson(pagesJson, err)) {
    if (!pagesJson.isEmpty()) Serial.printf("[cfg] stored pages invalid (%s), using defaults\n", err.c_str());
    pagesFromJson(DEFAULT_PAGES, err);
  }
}

// Only the awning switch: it changes often, the full save writes every key
void saveAwning() {
  prefs.begin(NS, false);
  prefs.putBool("awnout", settings.awnOut);
  prefs.end();
}

void save() {
  prefs.begin(NS, false);
  prefs.putString("host",   settings.hostname);
  prefs.putString("dname",  settings.displayName);
  prefs.putString("links",  settings.links);
  prefs.putString("appass", settings.apPass);
  prefs.putString("wusr",   settings.webUser);
  prefs.putString("wpw",    settings.webPass);
  prefs.putUChar ("wamode", settings.webAuthMode);
  prefs.putBool  ("wauth",  settings.webAuthMode != WA_OFF);   // for a downgrade to 2.28.0
  prefs.putString("ssid",   settings.wifiSsid);
  prefs.putString("wpass",  settings.wifiPass);
  prefs.putBool  ("sip",    settings.staticIp);
  prefs.putString("ip",     settings.ip);
  prefs.putString("gw",     settings.gateway);
  prefs.putString("sn",     settings.subnet);
  prefs.putString("dns",    settings.dns);
  prefs.putString("mhost",  settings.mqttHost);
  prefs.putUShort("mport",  settings.mqttPort);
  prefs.putString("muser",  settings.mqttUser);
  prefs.putString("mpass",  settings.mqttPass);
  prefs.putBool  ("brkon",  settings.brkOn);
  prefs.putBool  ("brkfb",  settings.brkFb);
  prefs.putString("pself",  settings.prefixSelf);
  prefs.putString("ptank",  settings.prefixTank);
  prefs.putString("plvl",   settings.prefixLevel);
  prefs.putString("pheat",  settings.prefixHeater);
  prefs.putString("pfan",   settings.prefixFan);
  prefs.putString("ptemp",  settings.prefixTemp);
  prefs.putString("pbat",   settings.prefixBattery);
  prefs.putString("ptbx",   settings.prefixBle);
  prefs.putString("pbl2",   settings.prefixBle2);
  prefs.putString("pbl3",   settings.prefixBle3);
  prefs.putString("palde",  settings.prefixAlde);
  prefs.putString("pinetx", settings.prefixInetx);
  prefs.putString("pio",    settings.prefixIo);
  prefs.putString("peco",   settings.prefixEcoflow);
  prefs.putUChar ("fport",  settings.fanPort);
  prefs.putString("ntp",    settings.ntpServer);
  prefs.putString("tz",     settings.tz);
  prefs.putBool  ("pon",    settings.poOn);
  prefs.putBool  ("pclr",   settings.poClear);
  prefs.putChar  ("pprio",  settings.poPrio);
  prefs.putBytes ("ppcat",  settings.poCat, sizeof(settings.poCat));
  prefs.putUShort("pretry", settings.poRetry);
  prefs.putUShort("pexp",   settings.poExpire);
  prefs.putString("ptok",   settings.poToken);
  prefs.putString("pusr",   settings.poUser);
  prefs.putUChar ("bri",    settings.brightness);
  prefs.putUChar ("dim",    settings.dimBrightness);
  prefs.putUShort("sto",    settings.screenTimeout);
  prefs.putBool  ("wwake",  settings.warnWake);
  prefs.putBool  ("dlogo",  settings.dimLogo);
  prefs.putBool  ("ngon",   settings.nightOn);
  prefs.putUChar ("ngfr",   settings.nightFrom);
  prefs.putUChar ("ngto",   settings.nightTo);
  prefs.putUChar ("ngbr",   settings.nightBri);
  uint16_t bmask = 0;
  for (int i = 0; i < BP_COUNT; i++) if (settings.builtin[i]) bmask |= (1u << i);
  prefs.putUShort("bpmask", bmask);
  for (int i = 0; i <= BP_COUNT; i++) prefs.putString((String("pgn") + i).c_str(), settings.pageName[i]);
  for (int i = 0; i < BP_COUNT; i++) prefs.putString((String("pgi") + i).c_str(), settings.pageIcon[i]);
  prefs.putString("pgisys", settings.pageIcon[BP_COUNT]);
  prefs.putString("ovt",    settings.ovTiles);
  prefs.putString("wbt",    settings.webTiles);
  prefs.putString("navsel", settings.navSel);
  prefs.putUChar ("hsrc",   settings.heaterSrc);
  prefs.putBool  ("fwauto", settings.fwAuto);
  prefs.putBool  ("wxon",   settings.wxOn);
  prefs.putString("wxlat",  settings.wxLat);
  prefs.putString("wxlon",  settings.wxLon);
  prefs.putString("wxname", settings.wxName);
  prefs.putString("wxtop",  settings.wxTopic);
  prefs.putString("rttop",  settings.rtTopic);
  prefs.putBool  ("rton",   settings.rtOn);
  prefs.putString("rthost", settings.rtHost);
  prefs.putString("rtuser", settings.rtUser);
  prefs.putString("rtpass", settings.rtPass);
  prefs.putUShort("rtpoll", settings.rtPoll);
  prefs.putBool  ("rtgps",  settings.rtGps);
  prefs.putBool  ("rtauto", settings.rtAuto);
  prefs.putBool  ("rtsave", settings.rtSave);
  prefs.putString("rtwan",  settings.rtWan);
  prefs.putUChar ("rtal1",  settings.rtAllow1);
  prefs.putUChar ("rtal2",  settings.rtAllow2);
  prefs.putString("rtmcc",  settings.rtMcc);
  prefs.putUChar ("rtwpct", settings.rtWarnPct);
  prefs.putBool  ("rtstop", settings.rtStop);
  prefs.putUChar ("rtmode", settings.rtMode);
  prefs.putString("rtlink", settings.rtLink);
  prefs.putBool  ("rtlog",  settings.rtLog);
  prefs.putBool  ("rtsms",  settings.rtSms);
  prefs.putString("rtsmsno", settings.rtSmsNo);
  prefs.putUChar ("gpssrc", settings.gpsSrc);
  prefs.putString("cerbid", settings.cerboId);
  {
    JsonDocument dn;
    for (auto& kv : settings.devNames) if (kv.second.length()) dn[kv.first] = kv.second;
    String out;
    serializeJson(dn, out);
    prefs.putString("devnames", out);
  }
  prefs.putUChar ("wxgust", settings.wxGust);
  prefs.putUChar ("wxevery", settings.wxEvery);
  prefs.putUChar ("wxghys", settings.wxGustHyst);
  prefs.putUChar ("wnwat",  settings.wnWater);
  prefs.putUChar ("wngas",  settings.wnGas);
  prefs.putUChar ("wnbat",  settings.wnBat);
  prefs.putUChar ("wnhysp", settings.wnHystPct);
  prefs.putBool  ("wnfron", settings.wnFrostOn);
  prefs.putChar  ("wnfros", settings.wnFrost);
  prefs.putUChar ("wnhyst", settings.wnHystT);
  prefs.putUShort("pquiet", settings.poQuiet);
  prefs.putString("outnam", settings.outName);
  prefs.putString("fgnam",  settings.fgName);
  prefs.putChar  ("fglim",  settings.fgLimit);
  prefs.putString("awnsrc", settings.awnSrc);
  prefs.putUChar ("awngst", settings.awnGust);
  prefs.putBool  ("awnout", settings.awnOut);
  prefs.putBool  ("dpon",   settings.dpOn);
  prefs.putString("dptop",  settings.dpTopic);
  prefs.putString("dpdoor", settings.dpDoor);
  prefs.putBool  ("dpdinv", settings.dpDoorInv);
  prefs.putUChar ("dpspd",  settings.dpSpeed);
  prefs.putUChar ("dpsecs", settings.dpSecs);
  prefs.putBool  ("dpcont", settings.dpCont);
  prefs.putString("ovtsel", settings.ovTempSel);
  prefs.putString("ovbsel", settings.ovBatSel);
  prefs.putBool  ("ovbname", settings.ovBatName);
  prefs.putUChar("bpknown", BP_COUNT);
  prefs.putBool("acpg", true);
  prefs.end();
}

void savePages() {
  String json = pagesToJson();
  prefs.begin(NS, false);
  prefs.putBytes("pages", json.c_str(), json.length());
  prefs.end();
}

void factoryReset() {
  prefs.begin(NS, false);
  prefs.clear();
  prefs.end();
  rules::clear();
  sensors::clear();
}

String pagesToJson() {
  JsonDocument doc;
  JsonArray pa = doc["pages"].to<JsonArray>();
  for (auto& p : settings.pages) pa.add<JsonObject>()["name"] = p.name;
  JsonArray ta = doc["tiles"].to<JsonArray>();
  for (auto& t : settings.tiles) {
    JsonObject o = ta.add<JsonObject>();
    o["name"] = t.name;
    o["page"] = t.page;
    o["type"] = t.type;
    if (t.topic.length())      o["topic"] = t.topic;
    if (t.key.length())        o["key"] = t.key;
    if (t.unit.length())       o["unit"] = t.unit;
    if (t.decimals >= 0)       o["decimals"] = t.decimals;
    if (t.cmdTopic.length())   o["cmdTopic"] = t.cmdTopic;
    if (t.payloadOn.length())  o["payloadOn"] = t.payloadOn;
    if (t.payloadOff.length()) o["payloadOff"] = t.payloadOff;
    if (t.stateOn != "ON")     o["stateOn"] = t.stateOn;
    if (t.type == TILE_SLIDER) { o["min"] = t.min; o["max"] = t.max; o["step"] = t.step; }
    if (t.valMap.length()) o["valMap"] = t.valMap;
    if (t.warnMode) { o["warnMode"] = t.warnMode; o["warnVal"] = t.warnVal; }
    if (t.warnEq.length()) o["warnEq"] = t.warnEq;
    if (t.warnStale) o["warnStale"] = t.warnStale;
    if (t.warnText.length()) o["warnText"] = t.warnText;
  }
  String out;
  serializeJson(doc, out);
  return out;
}

bool pagesFromJson(const String& json, String& err, bool apply) {
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, json);
  if (e) { err = e.c_str(); return false; }

  std::vector<Page> pages;
  for (JsonObject p : doc["pages"].as<JsonArray>()) {
    if (pages.size() >= MAX_PAGES) break;
    Page pg;
    pg.name = p["name"] | "Seite";
    pg.name.trim();
    if (pg.name.isEmpty()) pg.name = "Seite " + String(pages.size() + 1);
    pages.push_back(pg);
  }

  std::vector<Tile> tiles;
  for (JsonObject o : doc["tiles"].as<JsonArray>()) {
    if (tiles.size() >= MAX_TILES) break;
    Tile t;
    t.name       = o["name"] | "";
    t.page       = o["page"] | 0;
    t.type       = o["type"] | 0;
    t.topic      = o["topic"] | "";
    t.key        = o["key"] | "";
    t.unit       = o["unit"] | "";
    t.decimals   = o["decimals"] | -1;
    t.cmdTopic   = o["cmdTopic"] | "";
    t.payloadOn  = o["payloadOn"] | "";
    t.payloadOff = o["payloadOff"] | "";
    t.stateOn    = o["stateOn"] | "ON";
    t.min        = o["min"] | 0.0f;
    t.max        = o["max"] | 100.0f;
    t.step       = o["step"] | 1.0f;
    t.warnMode   = o["warnMode"] | 0;
    t.warnVal    = o["warnVal"] | 0.0f;
    t.warnStale  = o["warnStale"] | 0;
    t.warnText   = o["warnText"] | "";
    t.warnEq     = o["warnEq"] | "";
    t.valMap     = o["valMap"] | "";
    t.warnText.trim(); t.warnEq.trim(); t.valMap.trim();
    if (t.warnMode > WARN_EQUAL) t.warnMode = WARN_NONE;
    if (t.valMap.length() > 120) t.valMap = t.valMap.substring(0, 120);
    if (t.warnEq.length() > 32) t.warnEq = t.warnEq.substring(0, 32);
    if (t.warnStale > 1440) t.warnStale = 1440;
    if (t.warnText.length() > 40) t.warnText = t.warnText.substring(0, 40);
    t.topic.trim(); t.cmdTopic.trim(); t.key.trim();
    if (t.type > TILE_SLIDER) t.type = TILE_VALUE;
    if (t.decimals > 4) t.decimals = 4;
    if (t.max <= t.min) t.max = t.min + 1;
    if (t.step <= 0) t.step = 1;
    if (t.topic.indexOf('#') >= 0 || t.topic.indexOf('+') >= 0) {
      err = "Wildcards sind in Kachel-Topics nicht erlaubt: " + t.topic;
      return false;
    }
    if (t.topic.isEmpty() && t.cmdTopic.isEmpty()) {
      err = "Kachel ohne Topic: " + t.name;
      return false;
    }
    if (pages.empty() || t.page >= pages.size()) {
      err = "Kachel auf nicht vorhandener Seite: " + t.name;
      return false;
    }
    if (t.name.isEmpty()) t.name = t.key.length() ? t.key : t.topic;
    tiles.push_back(t);
  }

  if (apply) {
    settings.pages = pages;
    settings.tiles = tiles;
  }
  return true;
}

} // namespace cfg
