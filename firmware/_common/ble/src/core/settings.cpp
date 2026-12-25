// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Shared source of the BLE nodes – edit only in firmware/_common/ble, then run
// tools/common/sync_common.py (copies it into firmware/ble, firmware/battery and firmware/powerstation).

#include "settings.h"
#include "registry.h"
#include "util.h"
#include "wifi_manager.h"

#include <LittleFS.h>

static bool fsReady = false;

// ============================================================
// Core defaults / JSON
// ============================================================

static void setCoreDefaults() {
    memset(&config, 0, sizeof(config));
    strlcpy(config.ap_ssid, defaultApSsid(), sizeof(config.ap_ssid));
    strlcpy(config.ap_pass, DEFAULT_AP_PASSWORD, sizeof(config.ap_pass));
    config.wifi_tx_power = DEFAULT_TX_POWER;
    config.ap_always = DEFAULT_AP_ALWAYS;
    strlcpy(config.wifi_ssid, DEFAULT_WIFI_SSID, sizeof(config.wifi_ssid));
    strlcpy(config.wifi_pass, DEFAULT_WIFI_PASSWORD, sizeof(config.wifi_pass));
    strlcpy(config.mqtt_server, DEFAULT_MQTT_SERVER, sizeof(config.mqtt_server));
    config.mqtt_port = DEFAULT_MQTT_PORT;
    config.mqtt_fb[0] = 0;
    strlcpy(config.mqtt_user, DEFAULT_MQTT_USER, sizeof(config.mqtt_user));
    strlcpy(config.mqtt_pass, DEFAULT_MQTT_PASSWORD, sizeof(config.mqtt_pass));
    strlcpy(config.mqtt_prefix, DEFAULT_MQTT_PREFIX, sizeof(config.mqtt_prefix));
    strlcpy(config.web_user, DEFAULT_WEB_USER, sizeof(config.web_user));
    strlcpy(config.web_pass, DEFAULT_WEB_PASSWORD, sizeof(config.web_pass));
    strlcpy(config.node_name, DEFAULT_NODE_NAME, sizeof(config.node_name));
    config.led_brightness = STATUS_LED_BRIGHTNESS;
}

// Node name = host name: 1-23 characters a-z, 0-9 and "-", not starting / ending with "-"
static bool isValidNodeName(const char* s) {
    size_t n = strlen(s);
    if (n == 0 || n >= sizeof(config.node_name) || s[0] == '-' || s[n - 1] == '-') return false;
    for (size_t i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
    }
    return true;
}

#ifdef NODE_RENAMED_FROM
// <head>NODE_RENAMED_FROM[digits]<tail> -> <head>NODE_RENAMED_TO[digits]<tail>, anything else stays
static void renameOld(char* s, size_t size, const char* head, const char* tail) {
    const size_t hl = strlen(head), fl = strlen(NODE_RENAMED_FROM);
    if (strncmp(s, head, hl) != 0 || strncmp(s + hl, NODE_RENAMED_FROM, fl) != 0) return;
    const char* digits = s + hl + fl;
    size_t dl = 0;
    while (digits[dl] >= '0' && digits[dl] <= '9') dl++;
    if (strcmp(digits + dl, tail) != 0) return;
    char out[64];
    snprintf(out, sizeof(out), "%s%s%.*s%s", head, NODE_RENAMED_TO, (int)dl, digits, tail);
    if (strlen(out) < size) strlcpy(s, out, size);
}
#endif

static void coreFromFile(JsonDocument& doc) {
    strlcpy(config.wifi_ssid,   doc["wifi_ssid"]   | DEFAULT_WIFI_SSID,     sizeof(config.wifi_ssid));
    strlcpy(config.wifi_pass,   doc["wifi_pass"]   | DEFAULT_WIFI_PASSWORD, sizeof(config.wifi_pass));
    strlcpy(config.ap_ssid,     doc["ap_ssid"]     | defaultApSsid(),       sizeof(config.ap_ssid));
    strlcpy(config.ap_pass,     doc["ap_pass"]     | DEFAULT_AP_PASSWORD,   sizeof(config.ap_pass));
    int tx = doc["wifi_tx_power"] | DEFAULT_TX_POWER;
    config.wifi_tx_power = isValidTxPower(tx) ? (int8_t)tx : DEFAULT_TX_POWER;
    config.ap_always = doc["ap_always"] | DEFAULT_AP_ALWAYS;
    config.debug = doc["debug"] | false;
    int lb = doc["led_brightness"] | STATUS_LED_BRIGHTNESS;
    config.led_brightness = (uint8_t)constrain(lb, 0, 255);
    strlcpy(config.mqtt_server, doc["mqtt_server"] | DEFAULT_MQTT_SERVER,   sizeof(config.mqtt_server));
    config.mqtt_port = doc["mqtt_port"] | DEFAULT_MQTT_PORT;
    strlcpy(config.mqtt_fb, doc["mqtt_fb"] | "", sizeof(config.mqtt_fb));
    strlcpy(config.mqtt_user,   doc["mqtt_user"]   | DEFAULT_MQTT_USER,     sizeof(config.mqtt_user));
    strlcpy(config.mqtt_pass,   doc["mqtt_pass"]   | DEFAULT_MQTT_PASSWORD, sizeof(config.mqtt_pass));
    strlcpy(config.mqtt_prefix, doc["mqtt_prefix"] | DEFAULT_MQTT_PREFIX,   sizeof(config.mqtt_prefix));
    strlcpy(config.web_user,    doc["web_user"]    | DEFAULT_WEB_USER,      sizeof(config.web_user));
    strlcpy(config.web_pass,    doc["web_pass"]    | DEFAULT_WEB_PASSWORD,  sizeof(config.web_pass));
    // Factory login if none is stored (up to 2026-11 empty = open) or if it is still the factory
    // login of the first 2026-11 releases (password vannode2026). A login set by the user stays.
    if (config.web_user[0] == '\0' || config.web_pass[0] == '\0' || strcmp(config.web_pass, "vannode2026") == 0) {
        strlcpy(config.web_user, DEFAULT_WEB_USER, sizeof(config.web_user));
        strlcpy(config.web_pass, DEFAULT_WEB_PASSWORD, sizeof(config.web_pass));
    }
    strlcpy(config.node_name,   doc["node_name"]   | DEFAULT_NODE_NAME,     sizeof(config.node_name));
    if (!isValidNodeName(config.node_name)) strlcpy(config.node_name, DEFAULT_NODE_NAME, sizeof(config.node_name));
    if (config.mqtt_prefix[0] == '\0') strlcpy(config.mqtt_prefix, DEFAULT_MQTT_PREFIX, sizeof(config.mqtt_prefix));
#ifdef NODE_RENAMED_FROM
    // Former default names of this node (config.h): the ble-node was "tool" from 2.0.1 to 2.5.0 and is
    // "ble" again since 2.5.1 (the display 2.21.5 does the same). Numbered nodes move along:
    // camper/tool -> camper/ble, camper/tool2 -> camper/ble2, tool-node -> ble-node, tool2-node -> ble2-node.
    // The Toolbox topic camper/toolbox (up to 1.2.x) becomes the default.
    if (!strcmp(config.mqtt_prefix, "camper/toolbox"))
        strlcpy(config.mqtt_prefix, DEFAULT_MQTT_PREFIX, sizeof(config.mqtt_prefix));
    renameOld(config.mqtt_prefix, sizeof(config.mqtt_prefix), "camper/", "");
    renameOld(config.node_name, sizeof(config.node_name), "", "-node");
#endif
    if (!strncmp(config.ap_ssid, "Toolbox-Node", 12) || !strncmp(config.ap_ssid, "EcoFlow-Node", 12)) strlcpy(config.ap_ssid, defaultApSsid(), sizeof(config.ap_ssid));
}

static void coreToFile(JsonDocument& doc) {
    doc["wifi_ssid"] = (const char*)config.wifi_ssid;
    doc["wifi_pass"] = (const char*)config.wifi_pass;
    doc["ap_ssid"] = (const char*)config.ap_ssid;
    doc["ap_pass"] = (const char*)config.ap_pass;
    doc["wifi_tx_power"] = config.wifi_tx_power;
    doc["ap_always"] = config.ap_always;
    doc["debug"] = config.debug;
    doc["led_brightness"] = config.led_brightness;
    doc["mqtt_server"] = (const char*)config.mqtt_server;
    doc["mqtt_port"] = config.mqtt_port;
    doc["mqtt_fb"] = (const char*)config.mqtt_fb;
    doc["mqtt_user"] = (const char*)config.mqtt_user;
    doc["mqtt_pass"] = (const char*)config.mqtt_pass;
    doc["mqtt_prefix"] = (const char*)config.mqtt_prefix;
    doc["web_user"] = (const char*)config.web_user;
    doc["web_pass"] = (const char*)config.web_pass;
    doc["node_name"] = (const char*)config.node_name;
}

void coreConfigToJson(JsonObject o) {
    // Passwords are never sent back to the browser
    o["wifi_ssid"] = (const char*)config.wifi_ssid;
    o["wifi_pass_set"] = config.wifi_pass[0] != '\0';
    o["ap_ssid"] = (const char*)config.ap_ssid;
    o["wifi_tx_power"] = config.wifi_tx_power;
    o["ap_always"] = config.ap_always;
    o["debug"] = config.debug;
#if STATUS_LED_PIN >= 0
    o["led_brightness"] = config.led_brightness;   // only sent when the board has a status LED
#endif
    o["mqtt_server"] = (const char*)config.mqtt_server;
    o["mqtt_port"] = config.mqtt_port;
    o["mqtt_fb"] = (const char*)config.mqtt_fb;
    o["mqtt_user"] = (const char*)config.mqtt_user;
    o["mqtt_pass_set"] = config.mqtt_pass[0] != '\0';
    o["mqtt_prefix"] = (const char*)config.mqtt_prefix;
    o["web_user"] = (const char*)config.web_user;
    o["web_pass_set"] = config.web_pass[0] != '\0';
    o["node_name"] = (const char*)config.node_name;
}

// Strings: max length check. Passwords: empty input keeps the stored one.
static const char* checkStr(JsonObjectConst in, const char* key, size_t size, const char* cur, bool& changed) {
    JsonVariantConst v = in[key];
    if (v.isNull()) return nullptr;
    if (!v.is<const char*>()) return "Ungültiger Text";
    const char* s = v.as<const char*>();
    if (strlen(s) >= size) return "Text zu lang";
    if (strcmp(s, cur) != 0) changed = true;
    return nullptr;
}

const char* coreConfigCheck(JsonObjectConst in, bool& restart) {
    bool ch = false;
    const char* e = nullptr;
    if ((e = checkStr(in, "wifi_ssid", sizeof(config.wifi_ssid), config.wifi_ssid, ch))) return e;
    if ((e = checkStr(in, "ap_ssid", sizeof(config.ap_ssid), config.ap_ssid, ch))) return e;
    if ((e = checkStr(in, "mqtt_server", sizeof(config.mqtt_server), config.mqtt_server, ch))) return e;
    if ((e = checkStr(in, "mqtt_fb", sizeof(config.mqtt_fb), config.mqtt_fb, ch))) return e;
    if ((e = checkStr(in, "mqtt_user", sizeof(config.mqtt_user), config.mqtt_user, ch))) return e;
    if ((e = checkStr(in, "mqtt_prefix", sizeof(config.mqtt_prefix), config.mqtt_prefix, ch))) return e;
    bool dummy = false;
    if ((e = checkStr(in, "web_user", sizeof(config.web_user), config.web_user, dummy))) return e;
    if ((e = checkStr(in, "web_pass", sizeof(config.web_pass), "", dummy))) return e;
    if ((e = checkStr(in, "wifi_pass", sizeof(config.wifi_pass), "", ch))) return e;
    if ((e = checkStr(in, "mqtt_pass", sizeof(config.mqtt_pass), "", ch))) return e;
    JsonVariantConst ap = in["ap_pass"];
    if (ap.is<const char*>()) {
        size_t n = strlen(ap.as<const char*>());
        if (n > 0 && (n < 8 || n >= sizeof(config.ap_pass))) return "AP-Passwort: 8 bis 31 Zeichen";
        if (n > 0) ch = true;
    }
    if (in["mqtt_prefix"].is<const char*>() && in["mqtt_prefix"].as<const char*>()[0] == '\0') return "MQTT-Präfix fehlt";
    if (in["node_name"].is<const char*>()) {
        const char* nn = in["node_name"].as<const char*>();
        if (!isValidNodeName(nn)) return "Gerätename: 1-23 Zeichen a-z, 0-9 und -";
        if (strcmp(nn, config.node_name) != 0) ch = true;   // host name: restart
    }
    if (!in["mqtt_port"].isNull()) {
        int port = in["mqtt_port"] | -1;
        if (port < 1 || port > 65535) return "MQTT-Port 1-65535";
        if (port != config.mqtt_port) ch = true;
    }
    if (!in["wifi_tx_power"].isNull()) {
        int tx = in["wifi_tx_power"] | -1;
        if (!isValidTxPower(tx)) return "Ungültige Sendeleistung";
        if (tx != config.wifi_tx_power) ch = true;
    }
    if (in["ap_always"].is<bool>() && in["ap_always"].as<bool>() != config.ap_always) ch = true;
    if (!in["led_brightness"].isNull()) {   // applied at once, no restart
        int lb = in["led_brightness"] | -1;
        if (lb < 0 || lb > 255) return "LED-Helligkeit 0-255";
    }
    restart = ch;
    return nullptr;
}

static void applyStr(JsonObjectConst in, const char* key, char* dst, size_t size, bool keepIfEmpty) {
    JsonVariantConst v = in[key];
    if (!v.is<const char*>()) return;
    const char* s = v.as<const char*>();
    if (keepIfEmpty && s[0] == '\0') return;
    strlcpy(dst, s, size);
}

void coreConfigApply(JsonObjectConst in) {
    applyStr(in, "wifi_ssid", config.wifi_ssid, sizeof(config.wifi_ssid), false);
    applyStr(in, "wifi_pass", config.wifi_pass, sizeof(config.wifi_pass), true);
    applyStr(in, "ap_ssid", config.ap_ssid, sizeof(config.ap_ssid), true);
    applyStr(in, "ap_pass", config.ap_pass, sizeof(config.ap_pass), true);
    applyStr(in, "mqtt_server", config.mqtt_server, sizeof(config.mqtt_server), false);
    applyStr(in, "mqtt_fb", config.mqtt_fb, sizeof(config.mqtt_fb), false);
    applyStr(in, "mqtt_user", config.mqtt_user, sizeof(config.mqtt_user), false);
    applyStr(in, "mqtt_pass", config.mqtt_pass, sizeof(config.mqtt_pass), true);
    applyStr(in, "mqtt_prefix", config.mqtt_prefix, sizeof(config.mqtt_prefix), true);
    applyStr(in, "node_name", config.node_name, sizeof(config.node_name), true);
    if (!in["mqtt_port"].isNull()) config.mqtt_port = in["mqtt_port"] | DEFAULT_MQTT_PORT;
    if (!in["wifi_tx_power"].isNull()) config.wifi_tx_power = (int8_t)(in["wifi_tx_power"] | DEFAULT_TX_POWER);
    if (in["ap_always"].is<bool>()) config.ap_always = in["ap_always"].as<bool>();
    if (in["debug"].is<bool>()) config.debug = in["debug"].as<bool>();   // web UI only, no restart
    if (!in["led_brightness"].isNull()) config.led_brightness = (uint8_t)constrain((int)(in["led_brightness"] | 0), 0, 255);
    // Web login: always on, empty user or password keeps the stored one
    applyStr(in, "web_user", config.web_user, sizeof(config.web_user), true);
    applyStr(in, "web_pass", config.web_pass, sizeof(config.web_pass), true);
    if (in["wifi_ssid"].is<const char*>() && config.wifi_ssid[0] == '\0') config.wifi_pass[0] = '\0';
}

// ============================================================
// Plugin fields
// ============================================================

static const char* const FIELD_TYPES[] = {"text", "mac", "float", "int", "bool", "select"};

// Field tables are constant: their texts go into the JSON documents as pointers, not as copies
// (JsonString(…, true)), which keeps /api/config, /api/schema and saving small.
static inline JsonString fixed(const char* s) { return JsonString(s, true); }

void pluginSchemaToJson(Plugin* p, JsonArray arr) {
    const Field* f = nullptr;
    size_t n = p->fields(f);
    for (size_t i = 0; i < n; i++) {
        JsonObject o = arr.add<JsonObject>();
        o["k"] = fixed(f[i].key);
        o["l"] = fixed(f[i].label);
        o["t"] = fixed(FIELD_TYPES[f[i].type]);
        if (f[i].type == F_FLOAT || f[i].type == F_INT) {
            o["min"] = f[i].min;
            o["max"] = f[i].max;
            o["step"] = f[i].step;
        }
        if (f[i].type == F_TEXT) o["max"] = f[i].max > 0 ? (int)f[i].max : (int)f[i].size - 1;
        if (f[i].unit) o["u"] = fixed(f[i].unit);
        if (f[i].options) o["o"] = fixed(f[i].options);
        if (f[i].help) o["h"] = fixed(f[i].help);
        if (f[i].flags & FF_EXPERT) o["x"] = true;
    }
    // core field of every device: warning "does not report" (Plugin::missMin)
    JsonObject m = arr.add<JsonObject>();
    m["k"] = fixed("miss");
    m["l"] = fixed("Warnung, wenn es sich nicht meldet, nach");
    m["t"] = fixed("int");
    m["min"] = 0;
    m["max"] = 1440;
    m["step"] = 1;
    m["u"] = fixed("min");
    m["h"] = fixed("0 = keine Warnung. Die Warnung erscheint am Display und unter …/alarm_text.");
}

void pluginConfigToJson(Plugin* p, JsonObject o) {
    o["type"] = fixed(p->type);
    o["enabled"] = p->enabledNext;
    o["name"] = (const char*)p->name;
    o["miss"] = p->missMin;
    const Field* f = nullptr;
    size_t n = p->fields(f);
    uint8_t* base = (uint8_t*)p->cfg();
    if (!base) return;
    for (size_t i = 0; i < n; i++) {
        void* m = base + f[i].offset;
        JsonString k = fixed(f[i].key);
        switch (f[i].type) {
            case F_TEXT:
            case F_MAC:    o[k] = (const char*)m; break;   // device values: copied
            case F_FLOAT:  o[k] = *(float*)m; break;
            case F_INT:    o[k] = *(int32_t*)m; break;
            case F_BOOL:   o[k] = *(bool*)m; break;
            case F_SELECT: o[k] = *(uint8_t*)m; break;
        }
    }
}

static uint8_t optionCount(const char* opts) {
    if (!opts || !opts[0]) return 0;
    uint8_t n = 1;
    for (const char* c = opts; *c; c++) if (*c == '|') n++;
    return n;
}

const char* pluginConfigFromJson(Plugin* p, JsonObjectConst in, bool write, bool& restart) {
    static char err[64];
    restart = false;

    JsonVariantConst en = in["enabled"];
    if (en.is<bool>()) {
        if (en.as<bool>() != p->enabledNext) restart = true;
        if (write) p->enabledNext = en.as<bool>();   // runs from the next restart on
    }
    JsonVariantConst nm = in["name"];
    if (nm.is<const char*>()) {
        const char* s = nm.as<const char*>();
        if (strlen(s) >= sizeof(p->name)) return "Name zu lang";
        if (write && s[0]) strlcpy(p->name, s, sizeof(p->name));
    }
    JsonVariantConst ms = in["miss"];
    if (!ms.isNull()) {
        if (!ms.is<int>() && !ms.is<float>()) return "Ungültiger Wert: Warnung nach";
        long x = lroundf(ms.as<float>());
        if (x < 0 || x > 1440) return "Warnung nach: 0-1440 min";
        if (write) p->missMin = (uint16_t)x;
    }

    const Field* f = nullptr;
    size_t n = p->fields(f);
    uint8_t* base = (uint8_t*)p->cfg();
    if (!base) return nullptr;

    for (size_t i = 0; i < n; i++) {
        JsonVariantConst v = in[f[i].key];
        if (v.isNull()) continue;
        void* m = base + f[i].offset;
        switch (f[i].type) {
            case F_TEXT: {
                if (!v.is<const char*>()) goto bad;
                const char* s = v.as<const char*>();
                size_t maxLen = f[i].max > 0 ? (size_t)f[i].max : (size_t)f[i].size - 1;
                if (strlen(s) > maxLen) goto bad;
                if (write) strlcpy((char*)m, s, f[i].size);
                break;
            }
            case F_MAC: {
                char mac[18];
                if (!v.is<const char*>() || !normalizeMac(v.as<const char*>(), mac, sizeof(mac))) goto bad;
                if (write) strlcpy((char*)m, mac, f[i].size);
                break;
            }
            case F_FLOAT: {
                if (!v.is<float>() && !v.is<int>()) goto bad;
                float x = v.as<float>();
                if (isnan(x) || x < f[i].min || x > f[i].max) goto bad;
                if (write) *(float*)m = x;
                break;
            }
            case F_INT: {
                if (!v.is<int>() && !v.is<float>()) goto bad;
                long x = lroundf(v.as<float>());
                if (x < f[i].min || x > f[i].max) goto bad;
                if (write) *(int32_t*)m = (int32_t)x;
                break;
            }
            case F_BOOL:
                if (!v.is<bool>()) goto bad;
                if (write) *(bool*)m = v.as<bool>();
                break;
            case F_SELECT: {
                if (!v.is<int>()) goto bad;
                int x = v.as<int>();
                if (x < 0 || x >= optionCount(f[i].options)) goto bad;
                if (write) *(uint8_t*)m = (uint8_t)x;
                break;
            }
        }
        continue;
    bad:
        snprintf(err, sizeof(err), "Ungültiger Wert: %s", f[i].label);
        return err;
    }
    return nullptr;
}

// ============================================================
// Persistence
// ============================================================

#if CT_BMS
// battery-node 1.x stored {"interval": 10, "batteries": [{"mac", "type" 1/2/3, "name", "key"}]}.
// Every battery becomes a device of the matching type (daly, ective, bm2) with name, MAC and
// interval. The old id ("key") is not kept: topics are now <prefix>/<device id>/...
static bool migrateBatteries(JsonDocument& doc) {
    static const char* const TYPES_BY_NUMBER[] = {nullptr, "daly", "ective", "bm2"};
    int interval = doc["interval"] | BMS_DEFAULT_INTERVAL_S;
    bool any = false;
    for (JsonObjectConst b : doc["batteries"].as<JsonArrayConst>()) {
        int num = b["type"] | 0;
        const PluginType* t = (num >= 1 && num <= 3) ? pluginType(TYPES_BY_NUMBER[num]) : nullptr;
        if (!t) continue;
        int8_t index = registryFreeIndex(t);
        Plugin* p = index >= 0 ? registryNew(t, (uint8_t)index) : nullptr;
        if (!p || !registryAdd(p)) {
            delete p;
            continue;
        }
        JsonDocument one;
        one["enabled"] = true;
        one["name"] = b["name"] | t->name;
        one["mac"] = b["mac"] | "";
        one["interval"] = interval;
        bool restart;
        // field by field: an invalid value keeps its factory value
        for (JsonPairConst kv : one.as<JsonObjectConst>()) {
            JsonDocument f;
            f[kv.key()] = kv.value();
            pluginConfigFromJson(p, f.as<JsonObjectConst>(), true, restart);
        }
        p->enabled = p->enabledNext;
        Serial.printf("[Config] Battery %s (%s) taken over as %s\n", p->name, t->name, p->id);
        any = true;
    }
    return any;
}
#endif

static void loadConfig() {
    setCoreDefaults();
    if (!fsReady || !LittleFS.exists(CONFIG_FILE)) return;

    File file = LittleFS.open(CONFIG_FILE, "r");
    if (!file) return;
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, file);
    file.close();
    if (err) {
        Serial.printf("[Config] Parse error (%s) - using defaults\n", err.c_str());
        return;
    }
    coreFromFile(doc);

    // Devices: one entry per device, created in this order. Anything missing or invalid in an
    // entry keeps its factory value. Entries without "type" come from 1.3 / 1.4 (fixed slots):
    // only the switched-on ones become devices, the empty slots are dropped.
    JsonObjectConst all = doc["plugins"].as<JsonObjectConst>();
    bool migrated = false;
    for (JsonPairConst kv : all) {
        JsonObjectConst pc = kv.value().as<JsonObjectConst>();
        const char* id = kv.key().c_str();
        uint8_t index = 0;
        const PluginType* t = pluginTypeOfId(id, index);
        bool legacy = !pc["type"].is<const char*>();
        if (!t || (!legacy && strcmp(t->type, pc["type"].as<const char*>()) != 0)) {
            Serial.printf("[Config] Unknown device %s skipped\n", id);
            continue;
        }
        if (legacy) migrated = true;
        if (legacy && !(pc["enabled"] | false)) continue;
        Plugin* p = registryNew(t, index);
        if (!p || strcmp(p->id, id) != 0 || !registryAdd(p)) {
            Serial.printf("[Config] Device %s not created (limit %d)\n", id, MAX_PLUGINS);
            delete p;
            continue;
        }
        bool restart;
        const Field* f = nullptr;
        size_t n = p->fields(f);
        // Apply field by field so one invalid stored value does not discard the others
        if (pluginConfigFromJson(p, pc, false, restart) == nullptr) {
            pluginConfigFromJson(p, pc, true, restart);
        } else {
            JsonDocument one;
            for (size_t i = 0; i < n; i++) {
                one.clear();
                one[f[i].key] = pc[f[i].key];
                pluginConfigFromJson(p, one.as<JsonObjectConst>(), true, restart);
            }
            one.clear();
            one["enabled"] = pc["enabled"];
            one["name"] = pc["name"];
            one["miss"] = pc["miss"];
            pluginConfigFromJson(p, one.as<JsonObjectConst>(), true, restart);
        }
        p->enabled = p->enabledNext;   // boot: the saved switch is the running state
    }
#if CT_BMS
    // Former battery-node firmware (firmware/battery): its list "batteries" becomes devices
    if (!doc["plugins"].is<JsonObjectConst>() && doc["batteries"].is<JsonArrayConst>()) {
        migrated = migrateBatteries(doc);
        if (!doc["node_name"].is<const char*>()) strlcpy(config.node_name, "battery-node", sizeof(config.node_name));
    }
#endif
    // Old format (1.3 / 1.4, battery-node): store the devices with their type right away
    if (migrated) {
        Serial.println("[Config] Plugins of an older version taken over as devices");
        saveConfig();
    }
}

void saveConfig() {
    if (!fsReady) return;
    JsonDocument doc;
    coreToFile(doc);
    JsonObject all = doc["plugins"].to<JsonObject>();
    FOR_EACH_PLUGIN(p) {
        if (!p->removed) pluginConfigToJson(p, all[p->id].to<JsonObject>());
    }
    for (uint8_t i = 0; i < pendingCount(); i++) {
        Plugin* p = pendingAt(i);
        pluginConfigToJson(p, all[p->id].to<JsonObject>());
    }
    File file = LittleFS.open(CONFIG_FILE ".tmp", "w");
    if (!file) {
        Serial.println("[Config] Save failed");
        return;
    }
    serializeJson(doc, file);
    file.close();
    LittleFS.remove(CONFIG_FILE);
    LittleFS.rename(CONFIG_FILE ".tmp", CONFIG_FILE);
    Serial.println("[Config] Saved");
}

bool settingsInit() {
    fsReady = LittleFS.begin(true);
    if (!fsReady) Serial.println("[Config] LittleFS mount failed - running with defaults");
    loadConfig();
    if (fsReady && !LittleFS.exists(CONFIG_FILE)) saveConfig();
    FOR_EACH_PLUGIN(p) p->onConfigChanged();
    return fsReady;
}

bool settingsFsReady() {
    return fsReady;
}

void settingsFactoryReset() {
    if (fsReady) LittleFS.remove(CONFIG_FILE);
}
