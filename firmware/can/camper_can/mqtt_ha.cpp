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

// Topic layout (prefix = config.mqtt_prefix, default "camper/can"):
//   <prefix>/status          online / offline (last will, retained)
//   <prefix>/rssi            WiFi signal
//   <prefix>/<key>           one topic per entry of VALUES[] (sensor.cpp), retained; empty = not known any more
//   <prefix>/cmd/update      {"bin":"http://…","web":"http://…"}: update from the display (fwpull.h)
//   <prefix>/update          state of that update (not retained)
//
// Home Assistant: one device DEVICE_NAME, one sensor entity per value,
// plus WiFi signal and status. The node only reads, there are no commands for the vehicle.

#define HA_NODE_ID  "camper_can"

static WiFiClient espClient;
static PubSubClient mqtt(espClient);

static unsigned long lastPublish = 0;
static unsigned long lastReconnect = 0;
static bool discoveryPublished = false;

// What was sent last, per value. On/off values go out at once, numbers at most every config.interval_s.
static float sentValue[MAX_VALUES];
static unsigned long sentAt[MAX_VALUES];
static bool sentAny[MAX_VALUES];

static String topic(const String& sub) {
    return String(config.mqtt_prefix) + "/" + sub;
}

static void publishStates();
static void publishChanges();

// Commands from MQTT (runs in loop(), so it may call everything)
static void onMessage(char* t, byte* payload, unsigned int len) {
    String tp(t);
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

    // Changes as they come, everything at least every MQTT_REPUBLISH_MS
    if (lastPublish == 0 || millis() - lastPublish > MQTT_REPUBLISH_MS) {
        lastPublish = millis();
        publishStates();
    } else {
        publishChanges();
    }
}

bool mqttIsConnected() { return mqtt.connected(); }
void mqttRequestDiscovery() { discoveryPublished = false; }

// ============================================================
// States
// ============================================================

static void publishValue(uint8_t i) {
    const float v = sensorData.values[i];
    char buf[24] = "";
    if (isnan(v)) {
        // Not received since the start: keep what is stored on the broker (odometer of the last drive).
        // Known before and lost now: clear the topic, an old speed would be wrong.
        if (!sentAny[i] || isnan(sentValue[i])) return;
    } else {
        dtostrf(v, 1, VALUES[i].decimals, buf);
    }
    if (!mqtt.publish(topic(VALUES[i].key).c_str(), buf, true)) return;
    sentValue[i] = v;
    sentAt[i] = millis();
    sentAny[i] = true;
}

static bool sameValue(float a, float b, uint8_t decimals) {
    if (isnan(a) || isnan(b)) return isnan(a) && isnan(b);
    const float k = decimals ? 10.0f : 1.0f;
    return lroundf(a * k) == lroundf(b * k);
}

static void publishChanges() {
    for (uint8_t i = 0; i < VALUE_COUNT; i++) {
        const float v = sensorData.values[i];
        if (sentAny[i] ? sameValue(v, sentValue[i], VALUES[i].decimals) : isnan(v)) continue;
        // A stop (speed or rpm 0) does not wait for the interval
        const bool now = VALUES[i].binary || !sentAny[i] || isnan(v) || v == 0;
        if (now || millis() - sentAt[i] >= (unsigned long)config.interval_s * 1000UL) publishValue(i);
    }
}

static void publishStates() {
    for (uint8_t i = 0; i < VALUE_COUNT; i++) publishValue(i);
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
                          const char* devClass, const char* icon, int precision, bool withAvailability, bool total = false) {
    JsonDocument doc;
    doc["name"] = name;
    doc["unique_id"] = String(HA_NODE_ID "_") + id;
    doc["state_topic"] = stateTopic;
    doc["icon"] = icon;
    if (unit && unit[0]) doc["unit_of_measurement"] = unit;
    if (devClass) doc["device_class"] = devClass;
    if (unit && unit[0]) doc["state_class"] = total ? "total_increasing" : "measurement";
    if (precision >= 0) doc["suggested_display_precision"] = precision;
    // The status sensor skips availability on purpose, so HA shows "offline" instead of "unavailable"
    if (withAvailability) doc["availability_topic"] = topic("status");
    addDevice(doc);
    publishJson(String("homeassistant/sensor/" HA_NODE_ID "/") + id + "/config", doc);
}

static void publishBinary(const char* name, const char* id, const char* devClass, const char* icon) {
    JsonDocument doc;
    doc["name"] = name;
    doc["unique_id"] = String(HA_NODE_ID "_") + id;
    doc["state_topic"] = topic(id);
    doc["payload_on"] = "1";
    doc["payload_off"] = "0";
    doc["icon"] = icon;
    if (devClass) doc["device_class"] = devClass;
    doc["availability_topic"] = topic("status");
    addDevice(doc);
    publishJson(String("homeassistant/binary_sensor/" HA_NODE_ID "/") + id + "/config", doc);
}

void mqttPublishDiscovery() {
    Serial.println("[MQTT] Publishing HA Discovery...");
    for (uint8_t i = 0; i < VALUE_COUNT; i++) {
        const ValueDef& v = VALUES[i];
        if (v.binary) publishBinary(v.name, v.key, v.devClass, v.icon);
        else publishSensor(v.name, v.key, topic(v.key), v.unit, v.devClass, v.icon, v.decimals, true, v.total);
    }
    publishSensor("WLAN Signal", "rssi", topic("rssi"), "dBm", "signal_strength", "mdi:wifi", 0, true);
    publishSensor("Status", "status", topic("status"), "", nullptr, "mdi:check-circle", -1, false);
    Serial.println("[MQTT] Discovery complete");
}
