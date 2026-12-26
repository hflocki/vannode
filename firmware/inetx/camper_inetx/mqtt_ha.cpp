// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "mqtt_ha.h"
#include "mqttfb.h"
#include "devinfo.h"
#include "fwpull.h"
#include "wifi_manager.h"
#include "sensor.h"

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// Topic layout, two prefixes:
//   config.mqtt_prefix, default "camper/inetx" = this node
//     <prefix>/status          online / offline (last will, retained)
//     <prefix>/info, /rssi     diagnostics
//     <prefix>/cmd/update      {"bin":"http://…","web":"http://…"}: update from the display (fwpull.h)
//     <prefix>/update          state of that update (not retained)
//   config.heater_prefix, default "camper/heater" = the heater, same keys for every heater node
//     <heater>/control_status/<key>   KEYS[] in sensor.cpp, retained, sent on change and once a minute
//     <heater>/set/<key>              commands: this version only shows values, every command is refused
//     <heater>/cmd_result             {"cmd","result","msg"} for those, not retained
//
// Home Assistant: one device DEVICE_NAME, one entity per value the heater reports.

#define HA_NODE_ID  "camper_inetx"

static WiFiClient espClient;
static PubSubClient mqtt(espClient);

static unsigned long lastPublish = 0;
static unsigned long lastReconnect = 0;
static bool discoveryPublished = false;
static bool announced[32];        // discovery sent since the last (re)connect, per entry of KEYS[]
static String sent[32];            // last text per key, only changes go out in between

static String topic(const String& sub) {
    return String(config.mqtt_prefix) + "/" + sub;
}

static String heaterTopic(const String& sub) {
    return String(config.heater_prefix) + "/" + sub;
}

static void publishStates(bool all);

// Command for the heater: refused with a reason, so nobody waits for an answer
static void refuseCommand(const String& key, const String& value) {
    JsonDocument doc;
    doc["cmd"] = key + "=" + value;
    doc["result"] = "rejected";
    doc["msg"] = "Der inetx-node zeigt in dieser Version nur an";
    String out;
    serializeJson(doc, out);
    mqtt.publish(heaterTopic("cmd_result").c_str(), out.c_str(), false);
}

// Commands from MQTT (runs in loop(), so it may call everything)
static void onMessage(char* t, byte* payload, unsigned int len) {
    String tp(t);
    String setBase = heaterTopic("set/");
    if (tp.startsWith(setBase)) {
        String v;
        for (unsigned int i = 0; i < len && i < 32; i++) v += (char)payload[i];
        refuseCommand(tp.substring(setBase.length()), v);
        return;
    }
    String cmdBase = topic("cmd/");
    if (!tp.startsWith(cmdBase)) return;
    String cmd = tp.substring(cmdBase.length());
    String msg;
    for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
    Serial.printf("[MQTT] Command %s = %s\n", cmd.c_str(), msg.c_str());

    if (cmd == "update") {
        fwpull::request((const char*)payload, len);   // result follows on <prefix>/update
    }
}

void mqttInit() {
    if (strlen(config.mqtt_server) == 0) {
        Serial.println("[MQTT] No server configured");
        return;
    }
    mqttfb::begin(config.mqtt_server, config.mqtt_port, config.mqtt_fb);
    mqtt.setServer(mqttfb::host(), mqttfb::port());
    mqtt.setBufferSize(1024);
    mqtt.setKeepAlive(30);
    mqtt.setSocketTimeout(5);
    mqtt.setCallback(onMessage);
    Serial.printf("[MQTT] Configured: %s:%d\n", config.mqtt_server, config.mqtt_port);
}

void mqttLoop() {
    if (!isConnected()) return;
    if (strlen(config.mqtt_server) == 0) return;

    if (!mqtt.connected()) {
        // connect() blocks while the broker is unreachable, so retry only every 5 s
        if (millis() - lastReconnect > 5000) {
            lastReconnect = millis();
            mqtt.setServer(mqttfb::host(), mqttfb::port());   // main or fallback broker (mqttfb.h)
            Serial.println("[MQTT] Connection attempt...");
            String clientId = String(OTA_HOSTNAME) + "-" + WiFi.macAddress();
            clientId.replace(":", "");
            String willTopic = topic("status");
            bool connected;
            if (strlen(config.mqtt_user) > 0) {
                connected = mqtt.connect(clientId.c_str(), config.mqtt_user, config.mqtt_pass,
                                         willTopic.c_str(), 1, true, "offline");
            } else {
                connected = mqtt.connect(clientId.c_str(), NULL, NULL, willTopic.c_str(), 1, true, "offline");
            }
            mqttfb::result(connected);
            if (connected) {
                Serial.println("[MQTT] Connected!");
                mqtt.publish(willTopic.c_str(), "online", true);
                mqtt.subscribe(topic("cmd/#").c_str());
                mqtt.subscribe(heaterTopic("set/#").c_str());
                memset(announced, 0, sizeof(announced));
                discoveryPublished = false;   // Always re-announce after (re)connect
                lastPublish = 0;              // Publish all states right away
            } else {
                Serial.printf("[MQTT] Failed, rc=%d\n", mqtt.state());
            }
        }
        return;
    }

    mqtt.loop();
    if (mqttfb::backDue()) { mqtt.disconnect(); return; }   // main broker is back
    if (devinfoDue(mqtt.connected())) mqtt.publish(topic("info").c_str(), devinfoJson(FW_VERSION).c_str(), true);
    if (fwpull::changed()) mqtt.publish(topic("update").c_str(), fwpull::json().c_str());

    if (!discoveryPublished) {
        mqttPublishDiscovery();
        discoveryPublished = true;
        lastPublish = 0;
    }

    const bool all = lastPublish == 0 || millis() - lastPublish > MQTT_REPUBLISH_MS;
    if (sensorTakeChanged() || all) {
        if (all) lastPublish = millis();
        publishStates(all);
    }
}

bool mqttIsConnected() { return mqtt.connected(); }
void mqttRequestDiscovery() {
    discoveryPublished = false;
    memset(announced, 0, sizeof(announced));
}

// ============================================================
// States
// ============================================================

static_assert(sizeof(announced) >= 21, "announced[] too small");

static void announce(uint8_t i);

static void publishStates(bool all) {
    for (uint8_t i = 0; i < KEY_COUNT; i++) {
        const String& v = sensorValue(i);
        if (!v.length()) continue;                 // not reported by this heater: no topic, no entity
        if (!announced[i]) { announce(i); announced[i] = true; }
        if (!all && v == sent[i]) continue;
        if (mqtt.publish(heaterTopic(String("control_status/") + KEYS[i].key).c_str(), v.c_str(), true)) sent[i] = v;
    }
    if (!all) return;
    mqtt.publish(topic("rssi").c_str(), String(sensorData.rssi).c_str(), true);
    mqtt.publish(topic("status").c_str(), "online", true);
}

// ============================================================
// Home Assistant discovery
// ============================================================

static void addDevice(JsonDocument& doc) {
    JsonObject device = doc["device"].to<JsonObject>();
    device["identifiers"][0] = HA_NODE_ID;
    device["name"] = DEVICE_NAME;
    device["model"] = "ESP32";
    device["manufacturer"] = "DIY";
    device["sw_version"] = FW_VERSION;
    device["configuration_url"] = String("http://") + WiFi.localIP().toString() + "/";
}

static void publishJson(const String& configTopic, JsonDocument& doc) {
    static char buffer[768];
    size_t len = serializeJson(doc, buffer, sizeof(buffer));
    if (len == 0 || len >= sizeof(buffer)) {
        Serial.printf("[MQTT] Discovery payload too large: %s\n", configTopic.c_str());
        return;
    }
    mqtt.publish(configTopic.c_str(), buffer, true);
}

static void publishSensor(const char* name, const char* id, const String& stateTopic, const char* unit,
                          const char* devClass, const char* icon, int precision, bool withAvailability) {
    JsonDocument doc;
    doc["name"] = name;
    doc["unique_id"] = String(HA_NODE_ID "_") + id;
    doc["state_topic"] = stateTopic;
    doc["icon"] = icon;
    if (unit && unit[0]) doc["unit_of_measurement"] = unit;
    if (devClass) { doc["device_class"] = devClass; doc["state_class"] = "measurement"; }
    if (precision >= 0) doc["suggested_display_precision"] = precision;
    // The status sensor skips availability on purpose, so HA shows "offline" instead of "unavailable"
    if (withAvailability) doc["availability_topic"] = topic("status");
    addDevice(doc);
    publishJson(String("homeassistant/sensor/" HA_NODE_ID "/") + id + "/config", doc);
}

static void publishBinary(const KeyDef& k) {
    JsonDocument doc;
    doc["name"] = k.name;
    doc["unique_id"] = String(HA_NODE_ID "_") + k.key;
    doc["state_topic"] = heaterTopic(String("control_status/") + k.key);
    doc["payload_on"] = "ON";
    doc["payload_off"] = "OFF";
    doc["icon"] = k.icon;
    if (k.devClass) doc["device_class"] = k.devClass;
    doc["availability_topic"] = topic("status");
    addDevice(doc);
    publishJson(String("homeassistant/binary_sensor/" HA_NODE_ID "/") + k.key + "/config", doc);
}

// Entity of one value, sent as soon as the heater reports it for the first time
static void announce(uint8_t i) {
    const KeyDef& k = KEYS[i];
    if (k.kind == 'b') { publishBinary(k); return; }
    publishSensor(k.name, k.key, heaterTopic(String("control_status/") + k.key), k.unit, k.devClass, k.icon, -1, true);
}

void mqttPublishDiscovery() {
    Serial.println("[MQTT] Publishing HA Discovery...");
    publishSensor("WLAN Signal", "rssi", topic("rssi"), "dBm", "signal_strength", "mdi:wifi", 0, true);
    publishSensor("Status", "status", topic("status"), "", nullptr, "mdi:check-circle", -1, false);
    Serial.println("[MQTT] Discovery complete");
}
