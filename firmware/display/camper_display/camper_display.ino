// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// =====================================================================
//  Display Node
//  Guition ESP32-4848S040 (4" 480x480 touch, ESP32-S3, 16 MB flash, 8 MB PSRAM)
//
//  - Wall panel with LVGL touch UI
//  - Same pages in the browser (built-in web server + WebSocket)
//  - Values and commands via MQTT (e.g. broker on the LTE router)
//  - Setup access point like the other camper projects
//  - Everything lives in the internal flash / NVS: no SD card, safe on hard power cuts
//
//  Board settings (Arduino IDE): see README.md
// =====================================================================

#include "tls_psram.h"   // HTTPS buffers in PSRAM
#include "config.h"
#include "settings.h"
#include "datastore.h"
#include "gas.h"
#include "wifi_manager.h"
#include "mqtt_client.h"
#include "display_hw.h"
#include "ui.h"
#include "web.h"
#include "notify.h"
#include "history.h"
#include "rules.h"
#include "sensors.h"
#include "weather.h"
#include "depart.h"
#include "rutos.h"
#include "broker.h"
#include "fwhub.h"
#include "otaprog.h"
#include <ArduinoOTA.h>
#include "safeguard.h"
#include "evlog.h"
#include "flashmon.h"

// A changed WiFi (saved in the web UI while connected) that does not connect within
// WIFI_TRIAL_MS: put the previous, working values back and restart (safeguard.h)
static void wifiTrialCheck() {
  if (!guard::wifiTrialPending()) return;
  if (wifimgr::staConnected()) { guard::wifiTrialOk(); return; }
  if (millis() < WIFI_TRIAL_MS) return;
  String ssid, pass, net;
  if (!guard::wifiTrialRestore(ssid, pass, net)) return;
  String f[5];   // "static|ip|gateway|subnet|dns"
  int from = 0;
  for (int i = 0; i < 5; i++) {
    int bar = net.indexOf('|', from);
    f[i] = bar < 0 ? net.substring(from) : net.substring(from, bar);
    from = bar < 0 ? net.length() : bar + 1;
  }
  settings.wifiSsid = ssid;
  settings.wifiPass = pass;
  settings.staticIp = f[0] == "1";
  settings.ip = f[1];
  settings.gateway = f[2];
  settings.subnet = f[3];
  settings.dns = f[4];
  cfg::save();
  Serial.println("[boot] new WiFi failed - previous WiFi restored, restarting");
  delay(200);
  guard::plannedRestart();   // intended, not a crash (update probation)
  ESP.restart();
}

void setup() {
  Serial.begin(115200);
  evlog::begin();
  flashmon::begin();
  evlog::add("Start v%s, Grund: %s", FW_VERSION, evlog::resetReason());
  guard::begin();   // may boot the previous firmware (failed update)
  if (guard::status().length()) evlog::add("%s", guard::status().c_str());
  delay(200);
  Serial.printf("\n[boot] %s %s\n", FW_NAME, FW_VERSION);
  Serial.printf("[boot] PSRAM %u kB free\n", (unsigned)(ESP.getFreePsram() / 1024));
  tlsUsePsram();   // before WiFi and the first HTTPS connection

  cfg::load();
  store::begin();

  bool dispOk = disp::begin();
  if (dispOk) ui::splash("WLAN ...");   // start screen with logo until the UI is ready
  else Serial.println("[boot] display init failed, web page still works");
  wifimgr::begin();
  // emergency broker (off by default): listens on the MQTT port, the own client connects via 127.0.0.1
  if (settings.brkOn) broker::begin(settings.mqttPort, settings.mqttUser, settings.mqttPass);
  wx::begin();      // before the UI: it shows weather data and warnings
  if (dispOk) ui::splash("Oberfl\xC3\xA4" "che ...");
  ui::begin();
  mqttc::begin();
  history::begin();
  rules::begin();
  sensors::begin();
  fwhub::begin();   // FAT partition for node updates, before the web server serves /fw/
  web::begin();
  notify::begin();
  rutos::begin();   // Teltonika router API (off by default)
}

static bool otaStarted = false;

// USB serial: "noauth" puts the web login back to the factory login and switches it on (forgotten password)
static void serialCommands() {
  static String line;
  while (Serial.available()) {
    char c = (char)Serial.read();
    if (c != '\n' && c != '\r') {
      if (line.length() < 32) line += c;
      continue;
    }
    line.trim();
    if (line == "noauth") {
      settings.webUser = DEFAULT_WEB_USER;
      settings.webPass = DEFAULT_WEB_PASSWORD;
      settings.webAuthMode = WA_ALWAYS;
      cfg::save();
      evlog::add("Web-Login über USB auf Werks-Login zurückgesetzt");
      Serial.println("[CMD] Web login reset to " DEFAULT_WEB_USER " / " DEFAULT_WEB_PASSWORD);
    } else if (line.length()) {
      Serial.println("[CMD] Commands: noauth");
    }
    line = "";
  }
}

// Update of the display itself: only WiFi, web server and the update screen keep running, the
// rest pauses until the restart (or goes on if the update fails).
static bool updatePause() {
  static bool paused = false;
  bool run = otaprog::get() >= 0;
  if (run != paused) {
    paused = run;
    rutos::hold(run);
    disp::setUpdating(run);
  }
  if (!run) return false;
  wifimgr::loop();
  web::loop();
  ui::loop();
  disp::loop();
  delay(5);
  return true;
}

void loop() {
  if (updatePause()) return;
  flashmon::loop();
  wifimgr::loop();
  wifiTrialCheck();
  guard::loop(wifimgr::staConnected() || settings.wifiSsid.isEmpty());
  evlog::watch(wifimgr::staConnected(), mqttc::connected());
  mqttc::loop();
  gas::loop();
  web::loop();
  ui::loop();
  notify::loop();
  history::loop();
  rules::loop();
  depart::loop();
  rutos::loop();
  fwhub::loop();
  disp::loop();
  if (!otaStarted && wifimgr::staConnected()) {   // network upload from the Arduino IDE
    ArduinoOTA.setHostname(settings.hostname.c_str());
    ArduinoOTA.setPassword(DEFAULT_OTA_PASSWORD);
    ArduinoOTA.setMdnsEnabled(false);              // mDNS is started by the WiFi manager
    ArduinoOTA.onEnd([]() {
      evlog::add("Update über den IDE-Netzwerkport ok, Neustart");
      if (ArduinoOTA.getCommand() == U_FLASH) guard::otaDone();
    });
    ArduinoOTA.onError([](ota_error_t e) { evlog::add("Update über den IDE-Netzwerkport fehlgeschlagen (Fehler %u)", (unsigned)e); });
    ArduinoOTA.begin();
    otaStarted = true;
  }
  if (otaStarted) ArduinoOTA.handle();
  serialCommands();
  delay(2);
}
