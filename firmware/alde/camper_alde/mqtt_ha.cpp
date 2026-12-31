// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "mqtt_ha.h"
#include "fwpull.h"
#include "mqttfb.h"
#include "devinfo.h"
#include "wifi_manager.h"
#include "sensor.h"
#include "timerplan.h"

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// Topic layout (prefix = config.mqtt_prefix, default "camper/alde"):
//   <prefix>/status          online / offline (last will, retained)
//   <prefix>/rssi            WiFi signal
//   <prefix>/<key>           one topic per entry of VALUES[] (sensor.cpp), retained
//   <prefix>/cmd/measure     any payload: publish the current readings right away
//   <prefix>/cmd/target      setpoint 5-30 (0.5 steps)          \
//   <prefix>/cmd/gas         1 / 0 (also ON / OFF)               | only with ci_mode 2,
//   <prefix>/cmd/el_level    0-el_max (kW, setting, max 3)       | sent to the Alde panel
//   <prefix>/cmd/water       0 = off, 1 = on, 2 = boost          |  over the external bus
//   <prefix>/cmd/power       1 / 0 (also ON / OFF): heater on / off /
//   <prefix>/cmd/ac          1 / 0 (also ON / OFF): air conditioning on / off, Compact 3020 only, experimental
//   <prefix>/cmd/light       light of the air conditioning, experimental: 0 (also OFF) = off; 1 (also ON) and
//                            2-100 (percent) only with the iNet box experiment (alde_box.h)
//   <prefix>/cmd/timer       1 / 0 (also ON / OFF): weekly timer on / off (timerplan.h)
//   <prefix>/cmd/timer_plan  JSON plan, replaces the stored one; state on <prefix>/timer, plan on <prefix>/timer_plan
//   <prefix>/cmd_result      JSON {"cmd","result","msg"}, not retained: "accepted" / "rejected"
//                            right after a command, later "applied" / "not_applied" / "dropped"
//
// The same values once more in the common format of all heaters (heater_topics.h), as long as
// config.heater_prefix (default "camper/heater") is set:
//   <heater>/control_status/<key>, commands <heater>/set/<key>, answers <heater>/cmd_result
//
// Home Assistant: one device DEVICE_NAME, one sensor entity per value (keys in
// BINARY_KEYS become binary sensors), plus WiFi signal, status and a "send now" button.
// Values of the heater bus only with lin_enabled, values of the external panel bus only
// with ci_mode 1 or 2, control entities (number, switch, selects) only with ci_mode 2.
// With the Truma iNet X connection (config.link) the panel bus entities are always on.

#define HA_NODE_ID  "camper_alde"

static WiFiClient espClient;
static PubSubClient mqtt(espClient);

static unsigned long lastPublish = 0;
static unsigned long lastReconnect = 0;
static bool discoveryPublished = false;
static uint32_t lastPublishedRead = 0;

static String topic(const String& sub) {
    return String(config.mqtt_prefix) + "/" + sub;
}

static void publishStates();

// Common heater topics: on, unless empty or the same as our own prefix
static bool heaterTopicsOn() {
    return config.heater_prefix[0] && strcmp(config.heater_prefix, config.mqtt_prefix) != 0;
}

static String heaterTopic(const String& sub) {
    return String(config.heater_prefix) + "/" + sub;
}

static bool cmdFromHeater = false;   // the last command came over the common topics: answer there as well

// Result of a command: {"cmd":"target=21.5","result":"accepted","msg":""}, not retained
static void publishResult(const char* cmd, const char* result, const char* msg) {
    if (!mqtt.connected()) return;
    JsonDocument doc;
    doc["cmd"] = cmd;
    doc["result"] = result;
    doc["msg"] = msg ? msg : "";
    String out;
    serializeJson(doc, out);
    mqtt.publish(topic("cmd_result").c_str(), out.c_str(), false);
    if (cmdFromHeater && heaterTopicsOn()) mqtt.publish(heaterTopic("cmd_result").c_str(), out.c_str(), false);
}

// Commands from MQTT (runs in loop(), so it may call everything)
static void onMessage(char* t, byte* payload, unsigned int len) {
    String tp(t);
    if (tp == topic("cmd/update")) { fwpull::request((const char*)payload, len); return; }   // update from the display
    if (heaterTopicsOn() && tp.startsWith(heaterTopic("set/"))) {
        String key = tp.substring(heaterTopic("set/").length()), v;
        for (unsigned int i = 0; i < len && i < 32; i++) v += (char)payload[i];
        v.trim();
        const char* err = sensorHeaterCommand(key.c_str(), v.c_str());
        cmdFromHeater = true;
        publishResult((key + "=" + v).c_str(), err ? "rejected" : "accepted", err);
        return;
    }
    String cmdBase = topic("cmd/");
    if (!tp.startsWith(cmdBase)) return;
    String cmd = tp.substring(cmdBase.length());
    String msg;
    for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
    Serial.printf("[MQTT] Command %s = %s\n", cmd.c_str(), msg.c_str());

    if (cmd == "measure") {
        sensorRequestMeasure();
        return;
    }
    if (cmd == "timer" || cmd == "timer_plan") {
        String up = msg;
        up.trim();
        up.toUpperCase();
        String err = cmd == "timer_plan" ? timerplan::set(msg.c_str(), msg.length())
                   : (up == "ON" || up == "AN" || up == "1") ? timerplan::setOn(true)
                   : (up == "OFF" || up == "AUS" || up == "0") ? timerplan::setOn(false) : String("1 oder 0");
        String what = cmd + (cmd == "timer" ? "=" + msg : String(""));
        publishResult(what.c_str(), err.length() ? "rejected" : "accepted", err.length() ? err.c_str() : nullptr);
        return;
    }

    // Commands for the Alde panel
    AldeCiCommand c;
    aldeCiCommandClear(c);
    msg.trim();
    String up = msg;
    up.toUpperCase();
    if (cmd == "light") {   // experimental
        int v = (up == "OFF" || up == "AUS") ? 0 : (up == "ON" || up == "AN") ? 1 : -1;
        if (v < 0 && msg.length() >= 1 && msg.length() <= 3) {
            v = 0;
            for (unsigned int k = 0; k < msg.length(); k++) v = (v >= 0 && isDigit(msg[k])) ? v * 10 + (msg[k] - '0') : -1;
        }
        const char* e = sensorLight(v);
        cmdFromHeater = false;
        publishResult(("light=" + msg).c_str(), e ? "rejected" : "accepted", e);
        return;
    }
    if (cmd == "target") {
        c.hasTarget = true;
        c.target = (msg.length() > 0 && (isDigit(msg[0]))) ? msg.toFloat() : -1;   // -1 is rejected
    } else if (cmd == "gas") {
        c.gas = (up == "ON" || up == "1") ? 1 : (up == "OFF" || up == "0") ? 0 : 9;
    } else if (cmd == "el_level") {
        // Junk must not become 0 (= heating element off): unknown text -> invalid value 9
        c.el_level = (msg.length() == 1 && isDigit(msg[0])) ? (int8_t)(msg[0] - '0') : 9;
    } else if (cmd == "water") {
        c.water = (up == "OFF" || up == "AUS" || up == "0") ? 0 : (up == "ON" || up == "AN" || up == "1") ? 1
                : (up == "BOOST" || up == "2") ? 2 : 9;
    } else if (cmd == "power") {
        c.power = (up == "ON" || up == "AN" || up == "1") ? 1 : (up == "OFF" || up == "AUS" || up == "0") ? 0 : 9;
    } else if (cmd == "ac") {
        c.ac = (up == "ON" || up == "AN" || up == "1") ? 1 : (up == "OFF" || up == "AUS" || up == "0") ? 0 : 9;
    } else {
        return;
    }
    const char* err = sensorControl(c);
    cmdFromHeater = false;
    String what = cmd + "=" + msg;
    if (err) Serial.printf("[MQTT] Command rejected: %s\n", err);
    publishResult(what.c_str(), err ? "rejected" : "accepted", err);
}

void mqttInit() {
    if (strlen(config.mqtt_server) == 0) {
        Serial.println("[MQTT] No server configured");
        return;
    }
    mqttfb::begin(config.mqtt_server, config.mqtt_port, config.mqtt_fb);
    mqtt.setServer(mqttfb::host(), mqttfb::port());
    mqtt.setBufferSize(2048);   // timer plan JSON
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
                if (heaterTopicsOn()) mqtt.subscribe(heaterTopic("set/#").c_str());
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

    // Outcome on the panel bus (applied / not applied / dropped)
    char res[12], rcmd[48], rmsg[48];
    if (sensorTakeCmdResult(res, sizeof(res), rcmd, sizeof(rcmd), rmsg, sizeof(rmsg))) publishResult(rcmd, res, rmsg);

    // Weekly timer: state and plan, retained, whenever something changed (and after a reconnect)
    if (timerplan::changed() || lastPublish == 0) {
        JsonDocument d;
        String out;
        timerplan::stateJson(d.to<JsonObject>());
        serializeJson(d, out);
        mqtt.publish(topic("timer").c_str(), out.c_str(), true);
        d.clear();
        out = "";
        timerplan::planJson(d.to<JsonObject>());
        serializeJson(d, out);
        mqtt.publish(topic("timer_plan").c_str(), out.c_str(), true);
    }

    if (!discoveryPublished) {
        mqttPublishDiscovery();
        discoveryPublished = true;
        lastPublish = 0;
    }

    // After every measurement cycle, and at least every MQTT_REPUBLISH_MS
    bool newData = (sensorData.readCount != lastPublishedRead);
    if (newData || lastPublish == 0 || millis() - lastPublish > MQTT_REPUBLISH_MS) {
        lastPublish = millis();
        lastPublishedRead = sensorData.readCount;
        publishStates();
    }
}

bool mqttIsConnected() { return mqtt.connected(); }
void mqttRequestDiscovery() { discoveryPublished = false; }

// ============================================================
// States
// ============================================================

static void publishStates() {
    for (uint8_t i = 0; i < VALUE_COUNT; i++) {
        float v = sensorData.values[i];
        if (isnan(v)) {
            // HA keeps the last value. Only the light can become unknown again: remove its topic
            if (!strcmp(VALUES[i].key, "ac_light")) mqtt.publish(topic(VALUES[i].key).c_str(), "", true);
            continue;
        }
        char buf[24];
        dtostrf(v, 1, VALUES[i].decimals, buf);
        mqtt.publish(topic(VALUES[i].key).c_str(), buf, true);
    }
    if (heaterTopicsOn()) {
        HeaterState s;
        sensorHeaterState(s);
        heaterTopicsEach(s, [](const char* key, const char* value) {
            mqtt.publish(heaterTopic(String("control_status/") + key).c_str(), value, true);
        });
    }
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
    static const char* const MODELS[] = {"Alde Compact 3020", "Alde 3030", "Alde 3030 Plus"};
    device["model"] = (config.ci_function >= 1 && config.ci_function <= 3) ? MODELS[config.ci_function - 1] : "Alde";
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

// Values published as 1/0 that are binary sensors in Home Assistant
static const char* const BINARY_KEYS[][2] = {
    // key          device_class
    {"gas",         nullptr},
    {"ac_active",   "running"},
    {"bus_ok",      "connectivity"},
    {"gas_enabled", nullptr},
    {"pump",        "running"},
    {"panel_on",    "power"},
    {"error",       "problem"},
    {"no_heat_source", "problem"},
    {"ac_input",    "plug"},
    {"ci_ok",       "connectivity"},
};

static const char* binaryClass(const char* key, bool* isBinary) {
    for (auto& b : BINARY_KEYS) {
        if (strcmp(b[0], key) == 0) { *isBinary = true; return b[1]; }
    }
    *isBinary = false;
    return nullptr;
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

static void publishButton(const char* name, const char* id, const char* cmd, const char* icon) {
    JsonDocument doc;
    doc["name"] = name;
    doc["unique_id"] = String(HA_NODE_ID "_") + id;
    doc["command_topic"] = topic(String("cmd/") + cmd);
    doc["payload_press"] = "1";
    doc["icon"] = icon;
    doc["availability_topic"] = topic("status");
    addDevice(doc);
    publishJson(String("homeassistant/button/" HA_NODE_ID "/") + id + "/config", doc);
}

// Empty retained config = entity removed in Home Assistant
static void removeEntity(const char* component, const char* id) {
    mqtt.publish((String("homeassistant/") + component + "/" HA_NODE_ID "/" + id + "/config").c_str(), "", true);
}

static void publishControl(const char* component, const char* id, JsonDocument& doc) {
    doc["unique_id"] = String(HA_NODE_ID "_") + id;
    doc["availability_topic"] = topic("status");
    addDevice(doc);
    publishJson(String("homeassistant/") + component + "/" HA_NODE_ID "/" + id + "/config", doc);
}

// Control entities for the Alde panel (ci_mode 2). The state comes from the info frame.
static void publishControls(bool on) {
    if (!on) {
        removeEntity("number", "set_target");
        removeEntity("switch", "set_gas");
        removeEntity("select", "set_el_level");
        removeEntity("select", "set_water");
        removeEntity("switch", "set_power");
        return;
    }
    {
        JsonDocument d;
        d["name"] = "Heizung schalten";
        d["command_topic"] = topic("cmd/power");
        d["state_topic"] = topic("panel_on");
        d["payload_on"] = "1"; d["payload_off"] = "0";
        d["icon"] = "mdi:power";
        publishControl("switch", "set_power", d);
    }
    {
        JsonDocument d;
        d["name"] = "Sollwert einstellen";
        d["command_topic"] = topic("cmd/target");
        d["state_topic"] = topic("target");
        d["min"] = 5; d["max"] = 30; d["step"] = 0.5;
        d["unit_of_measurement"] = "°C";
        d["mode"] = "box";
        d["icon"] = "mdi:thermostat";
        publishControl("number", "set_target", d);
    }
    {
        JsonDocument d;
        d["name"] = "Gasbetrieb schalten";
        d["command_topic"] = topic("cmd/gas");
        d["state_topic"] = topic("gas_enabled");
        d["payload_on"] = "1"; d["payload_off"] = "0";
        d["icon"] = "mdi:fire";
        publishControl("switch", "set_gas", d);
    }
    {
        JsonDocument d;
        d["name"] = "Heizstab Stufe einstellen";
        d["command_topic"] = topic("cmd/el_level");
        d["state_topic"] = topic("el_level");
        // Only the steps allowed in the settings (el_max), so a too high step cannot be picked
        JsonArray o = d["options"].to<JsonArray>();
        for (uint8_t i = 0; i <= config.el_max && i <= 3; i++) o.add(String(i));
        d["icon"] = "mdi:flash";
        publishControl("select", "set_el_level", d);
    }
    {
        JsonDocument d;
        d["name"] = "Warmwasser einstellen";
        d["command_topic"] = topic("cmd/water");
        d["state_topic"] = topic("water_mode");
        d["value_template"] = "{{ ['aus','an','boost'][value|int(0)] }}";
        JsonArray o = d["options"].to<JsonArray>();
        o.add("aus"); o.add("an"); o.add("boost");
        d["icon"] = "mdi:water-boiler";
        publishControl("select", "set_water", d);
    }
}

void mqttPublishDiscovery() {
    Serial.println("[MQTT] Publishing HA Discovery...");
    for (uint8_t i = 0; i < VALUE_COUNT; i++) {
        const ValueDef& v = VALUES[i];
        bool isBinary;
        const char* binClass = binaryClass(v.key, &isBinary);
        uint8_t cm = sensorCiMode();
        bool off = v.ci ? (cm == 0 || cm == 3 || !sensorCiPossible()) : !sensorLinActive();
        // Not reported over the iNet X panel
        if (sensorInetx() && (!strcmp(v.key, "pump") || !strcmp(v.key, "ac_input"))) off = true;
        if (off) {
            removeEntity(isBinary ? "binary_sensor" : "sensor", v.key);
            continue;
        }
        if (isBinary) publishBinary(v.name, v.key, binClass, v.icon);
        else publishSensor(v.name, v.key, topic(v.key), v.unit, v.devClass, v.icon, v.decimals, true);
    }
    // Up to 0.19.0: replaced by ac_mode
    removeEntity("binary_sensor", "ac_compressor");
    mqtt.publish(topic("ac_compressor").c_str(), "", true);
    publishControls(sensorCiMode() == 2 && sensorCiPossible());
    publishSensor("WLAN Signal", "rssi", topic("rssi"), "dBm", "signal_strength", "mdi:wifi", 0, true);
    publishSensor("Status", "status", topic("status"), "", nullptr, "mdi:check-circle", -1, false);
    publishButton("Jetzt senden", "measure", "measure", "mdi:refresh");
    Serial.println("[MQTT] Discovery complete");
}
