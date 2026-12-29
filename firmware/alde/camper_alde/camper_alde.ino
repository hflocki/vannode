// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

/*
 * Alde Node - template for a new VanNode device
 * =======================================================
 * Hardware: ESP32-C3 / ESP32-S3 (Arduino-ESP32 3.3.x)
 *
 * What the template already does (shared by all VanNode devices):
 *   - WiFi with setup access point (first start / WiFi gone for 60 s), reconnect on its own
 *   - Web UI from LittleFS (data/index.html.gz) with live values, settings, WiFi/MQTT, login
 *   - Firmware (.bin) and web page (.gz) upload in the web UI, Arduino OTA
 *   - MQTT with last will and Home Assistant discovery, one entity per value
 *   - Settings in /config.json, factory defaults and passwords in config_local.h
 *
 * Your part: sensor.cpp (values list, hardware, measuring) - see ANLEITUNG.md
 */

#include <Arduino.h>
#include <ArduinoOTA.h>
#include <LittleFS.h>

#include "fwpull.h"
#include "timerplan.h"
#include "config.h"
#include "wifi_manager.h"
#include "safeguard.h"
#include "evlog.h"
#include "sensor.h"
#include "mqtt_ha.h"
#include "webserver.h"

AppConfig config;
SensorData sensorData;

static unsigned long lastStatusPrint = 0;

static void setupOTA() {
    ArduinoOTA.setHostname(OTA_HOSTNAME);
    ArduinoOTA.setPassword(DEFAULT_OTA_PASSWORD);
    ArduinoOTA.onStart([]() {
        // Filesystem upload over the network replaces config.json too; unmount first
        if (ArduinoOTA.getCommand() != U_FLASH) LittleFS.end();
        Serial.printf("[OTA] Start updating %s\n", ArduinoOTA.getCommand() == U_FLASH ? "sketch" : "filesystem");
    });
    ArduinoOTA.onEnd([]() {
        evlog::add("Update über den IDE-Netzwerkport ok, Neustart");
        if (ArduinoOTA.getCommand() == U_FLASH) guard::otaDone();
    });
    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
        Serial.printf("[OTA] Progress: %u%%\r", total ? progress * 100U / total : 0);
    });
    ArduinoOTA.onError([](ota_error_t error) { evlog::add("Update über den IDE-Netzwerkport fehlgeschlagen (Fehler %u)", (unsigned)error); });
    ArduinoOTA.begin();
    Serial.println("[OTA] Ready");
}

// WiFi start. A changed WiFi that does not connect is replaced by the previous, working
// one, followed by a restart so the wifi manager starts clean with it (safeguard.h).
static void startWiFi() {
    wifiManagerInit();
    if (!guard::wifiTrialPending()) return;
    if (isConnected()) { guard::wifiTrialOk(); return; }
    String ssid, pass, extra;
    if (!guard::wifiTrialRestore(ssid, pass, extra)) return;
    strlcpy(config.wifi_ssid, ssid.c_str(), sizeof(config.wifi_ssid));
    strlcpy(config.wifi_pass, pass.c_str(), sizeof(config.wifi_pass));
    saveConfig();
    Serial.println("[MAIN] New WiFi failed - previous WiFi restored, restarting");
    delay(200);
    guard::plannedRestart();   // intended, not a crash (update probation)
    ESP.restart();
}

// No update while the heater runs: panel reports "on", burner fan or heating element active
static const char* updateBlocker() {
    for (uint8_t i = 0; i < VALUE_COUNT; i++) {
        float v = sensorData.values[i];
        if (isnan(v)) continue;
        if ((!strcmp(VALUES[i].key, "panel_on") && v >= 1) || (!strcmp(VALUES[i].key, "burner_fan") && v > 0) ||
            (!strcmp(VALUES[i].key, "el_power") && v > 0))
            return "Heizung läuft – Update erst, wenn sie aus ist";
    }
    return nullptr;
}

void setup() {
    Serial.begin(115200);
    evlog::begin();
    evlog::add("Start v%s, Grund: %s", FW_VERSION, evlog::resetReason());
    guard::begin();   // may boot the previous firmware (failed update)
    if (guard::status().length()) evlog::add("%s", guard::status().c_str());
    Serial.setTimeout(50);  // Do not block the loop while waiting for a line end
    delay(1000);
    Serial.println();
    Serial.println("========================================");
    Serial.println("  " DEVICE_NAME " v" FW_VERSION);
    Serial.println("========================================");

    memset(&sensorData, 0, sizeof(SensorData));

    webserverInit();      // 1. LittleFS + config
    timerplan::begin();   //    weekly timer from LittleFS
    sensorInit();         // 2. hardware
    startWiFi();    // 3. WiFi (or setup AP)
    webserverStart();     // 4. web UI
    fwpull::setBlocker(updateBlocker);
    setupOTA();           // 5. Arduino OTA
    mqttInit();           // 6. MQTT

    Serial.printf("[MAIN] Setup done! Heap: %u\n", (unsigned)ESP.getFreeHeap());
}

void loop() {
    wifiManagerLoop();
    guard::loop(isConnected() || config.wifi_ssid[0] == '\0');
    evlog::watch(isConnected(), mqttIsConnected());
    ArduinoOTA.handle();
    sensorLoop();
    timerplan::loop();
    fwpull::loop();     // update pulled from the display (blocks while it downloads)
    webserverLoop();
    mqttLoop();

    // Serial commands (115200 baud, line end "newline")
    if (Serial.available()) {
        String cmd = Serial.readStringUntil('\n');
        cmd.trim();
        if (cmd == "read") {
            sensorPrint();
        } else if (cmd == "measure") {
            sensorRequestMeasure();
        } else if (cmd == "sig") {
            sensorToggleSigLog();
        } else if (cmd == "noauth") {
            // Forgotten web login: back to the factory login over USB
            strlcpy(config.web_user, DEFAULT_WEB_USER, sizeof(config.web_user));
            strlcpy(config.web_pass, DEFAULT_WEB_PASSWORD, sizeof(config.web_pass));
            saveConfig();
            Serial.println("[CMD] Web login reset to " DEFAULT_WEB_USER " / " DEFAULT_WEB_PASSWORD);
        } else if (cmd == "help") {
            Serial.println("[CMD] Commands: read, measure, sig, noauth, help");
        }
        // Further serial commands for testing go here
    }

    if (millis() - lastStatusPrint > 10000) {
        lastStatusPrint = millis();
        Serial.printf("[STATUS] Sensor:%s Reads:%u WiFi:%s MQTT:%s Heap:%u\n",
            sensorData.ok ? "OK" : "---", (unsigned)sensorData.readCount,
            getWiFiStateString().c_str(), mqttIsConnected() ? "OK" : "---", (unsigned)ESP.getFreeHeap());
    }

    delay(5);
}
