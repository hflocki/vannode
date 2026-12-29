// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "fwpull.h"
#include "webserver.h"
#include "wifi_manager.h"
#include "io.h"
#include "mqtt_ha.h"
#include "safeguard.h"
#include "fwcheck.h"
#include "evlog.h"
#include "mqttfb.h"
#include "wsauth.h"
#include "langfile.h"
#include "ssoweb.h"

#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <Update.h>

// Routes:
//   GET  /               web UI (LittleFS /index.html.gz), upload form if missing
//   GET  /api/config     all settings (passwords never)
//   POST /api/config     partial settings as JSON, validated first, saved in loop()
//   POST /api/update     file upload: .bin = firmware (restart), .gz = web page (no restart)
//   GET  /api/io         channels and bus hardware (io.h)
//   POST /api/io         new channel set as JSON, validated and stored; the web UI restarts the device
//   POST /api/io/set     ?id=<channel>&v=on|off|toggle  switch a relay
//   POST /api/io/scan    search the 1-Wire and I2C bus (in loop()), GET /api/io/scan = result
//   POST /api/restart
//   WS   /ws             live values every WS_UPDATE_MS

static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");
static unsigned long lastWsUpdate = 0;

static bool fsReady = false;
static bool restartPending = false;
static unsigned long restartAt = 0;
static volatile bool configDirty = false;   // Save request from the async web task, handled in loop()

// ---- Upload (web UI): firmware .bin or the web page index.html.gz --------------
// A complete LittleFS image is NOT accepted here: it would also replace /config.json.
static bool upAuthorized = false;
static bool upWebPage = false;
static bool upLang = false;    // *.json.gz: language file (langfile.h) instead of the page
static bool upFailed = false;
static File upFile;
static const char* WEB_FILE = "/index.html.gz";
static const char* WEB_TMP = "/index.html.gz.tmp";

static const size_t MAX_BODY_SIZE = 4096;

static void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
                      AwsEventType type, void* arg, uint8_t* data, size_t len);
static void handleApiGetConfig(AsyncWebServerRequest* request);
static void handleApiSaveConfig(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total);
static void handleApiSaveIo(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total);

// Web UI login (HTTP basic auth), always on. Factory login: DEFAULT_WEB_USER / DEFAULT_WEB_PASSWORD
// (admin / admin); devices without a stored login get it at the start (loadConfig).
static bool authOk(AsyncWebServerRequest* request) {
    return request->authenticate(config.web_user, config.web_pass) || ssoweb::ok(request, config.web_user, config.web_pass);
}

static bool auth(AsyncWebServerRequest* request) {
    if (authOk(request)) return true;
    request->requestAuthentication();
    return false;
}

// ============================================================
// Helpers
// ============================================================

static void setDefaults() {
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
}

static void copyIfPresent(JsonDocument& doc, const char* key, char* dest, size_t size, bool skipEmpty) {
    if (doc[key].isNull()) return;
    const char* v = doc[key].as<const char*>();
    if (!v) return;
    if (skipEmpty && v[0] == '\0') return;
    strlcpy(dest, v, size);
}

static void sendError(AsyncWebServerRequest* request, const char* msg) {
    request->send(400, "application/json", String("{\"error\":\"") + msg + "\"}");
}

// ============================================================
// Setup / loop
// ============================================================

void webserverInit() {
    fsReady = LittleFS.begin(true);
    if (!fsReady) Serial.println("[Web] LittleFS mount failed - running with defaults");

    // Always load the config (falls back to defaults if the filesystem is unavailable)
    loadConfig();
    if (fsReady) ioLoad();

    ws.onEvent(onWsEvent);
    // Most browsers send the page's basic auth along with the WebSocket upgrade, Safari does not:
    // the page then opens /ws?t=<token from /api/wstoken> (wsauth.h)
    ws.handleHandshake([](AsyncWebServerRequest* request) { return authOk(request) || wsauth::tokenOk(request); });
    server.addHandler(&ws);
    server.on("/api/wstoken", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        wsauth::send(request);
    });

    // Language file next to the German page (GET /lang.json, POST /api/lang_clear)
    langfile::routes(server, auth);

    // Opened from the display without a second login (sso.h)
    ssoweb::nodeRoutes(server, auth);

    // Serve ONLY index.html. Serving the whole filesystem would expose /config.json
    // (WiFi and MQTT credentials) to everybody in the network.
    server.on("/", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        if (fsReady && LittleFS.exists(WEB_FILE)) {
            AsyncWebServerResponse* response = request->beginResponse(LittleFS, WEB_FILE, "text/html");
            response->addHeader("Content-Encoding", "gzip");
            response->addHeader("Cache-Control", "no-cache");
            request->send(response);
        } else {
            request->send(200, "text/html",
                "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'>"
                "<h2>" DEVICE_NAME "</h2><p>Web page missing. Upload <code>data/index.html.gz</code> "
                "or a firmware (.bin):</p><form method=POST action=/api/update enctype=multipart/form-data>"
                "<input type=file name=f accept='.bin,.gz'> <button>Upload</button></form>");
        }
    });

    server.on("/api/config", HTTP_GET, handleApiGetConfig);
    server.on("/api/config", HTTP_POST, [](AsyncWebServerRequest* request) {}, NULL,
              [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
                  // Checked per chunk: the body handler runs before the request handler
                  if (!authOk(request)) {
                      if (index + len == total) request->requestAuthentication();
                      return;
                  }
                  handleApiSaveConfig(request, data, len, index, total);
              });

    // Firmware (.bin) or web page (.gz) upload; the file name decides
    server.on("/api/update", HTTP_POST,
        [](AsyncWebServerRequest* request) {
            if (!auth(request)) return;
            if (!upAuthorized) { request->send(401, "text/plain", "Login fehlt"); return; }
            if (upWebPage) {
                if (upFailed) request->send(500, "text/plain", "Web-Oberfläche nicht gespeichert (LittleFS voll oder nicht bereit)");
                else request->send(200, "text/plain", "OK web");
                return;
            }
            // firmware: checked and written by fwcheck
            if (!fwcheck::ok()) { request->send(400, "text/plain", "Update abgelehnt: " + fwcheck::error()); return; }
            guard::otaDone();
            request->send(200, "text/plain", "OK");
            restartPending = true;
            restartAt = millis() + 1000;
        },
        [](AsyncWebServerRequest* request, const String& filename, size_t index, uint8_t* data, size_t len, bool final) {
            if (index == 0) {
                upAuthorized = authOk(request);
                if (!upAuthorized) return;
                String n = filename;
                n.toLowerCase();
                upWebPage = n.endsWith(".gz");
                upLang = upWebPage && langfile::is(n);
                if (upLang) fwpull::noteLangUpload(n);   // remember the language for updates from the display
                upFailed = false;
                Serial.printf("[OTA] Web upload (%s): %s\n", upWebPage ? "web page" : "firmware", filename.c_str());
                if (upWebPage) {
                    upFile = fsReady ? LittleFS.open(upLang ? langfile::TMP : WEB_TMP, "w") : File();
                    if (!upFile) upFailed = true;
                } else {
                    fwcheck::begin(request->contentLength(), request->hasParam("force"));
                }
            }
            if (!upAuthorized) return;
            if (upWebPage) {
                if (upFailed) return;
                if (len && upFile.write(data, len) != len) upFailed = true;
                if (final) {
                    upFile.close();
                    const char* dst = upLang ? langfile::PATH : WEB_FILE;
                    const char* tmp = upLang ? langfile::TMP : WEB_TMP;
                    if (!upFailed) { LittleFS.remove(dst); upFailed = !LittleFS.rename(tmp, dst); }
                    else LittleFS.remove(tmp);
                    if (upFailed) evlog::add(upLang ? "Sprachdatei nicht gespeichert" : "Web-Oberfläche nicht gespeichert");
                    else evlog::add(upLang ? "Sprachdatei gespeichert (%u kB)" : "Web-Oberfläche ersetzt (%u kB)", (unsigned)((index + len) / 1024));
                }
                return;
            }
            fwcheck::chunk(data, len, final);
        });

    // Channels (io.h)
    server.on("/api/io", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        JsonDocument d;
        ioJson(d.to<JsonObject>());
        String out;
        serializeJson(d, out);
        request->send(200, "application/json", out);
    });
    server.on("/api/io", HTTP_POST, [](AsyncWebServerRequest* request) {}, NULL,
              [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
                  if (!authOk(request)) {
                      if (index + len == total) request->requestAuthentication();
                      return;
                  }
                  handleApiSaveIo(request, data, len, index, total);
              });
    server.on("/api/io/set", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        if (!request->hasParam("id") || !request->hasParam("v")) { sendError(request, "id und v fehlen"); return; }
        if (!ioCommand(request->getParam("id")->value().c_str(), request->getParam("v")->value().c_str())) {
            sendError(request, "Unbekanntes Relais oder Befehl");
            return;
        }
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    server.on("/api/io/scan", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        ioRequestScan();
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    server.on("/api/io/scan", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        JsonDocument d;
        ioScanJson(d.to<JsonObject>());
        String out;
        serializeJson(d, out);
        request->send(200, "application/json", out);
    });

    // Firmware info for the update check in the browser, and the event log

    server.on("/api/system", HTTP_GET, [](AsyncWebServerRequest* request) {

        if (!auth(request)) return;

        JsonDocument d;

        JsonObject fw = d["fw"].to<JsonObject>();
        fwcheck::info(fw);
        fw["name"] = "IO-Node";   // about card: name and repo folder of this node
        fw["dir"] = "io";
        mqttfb::json(d["mqttfb"].to<JsonObject>());

        evlog::json(d["log"].to<JsonArray>());

        d["up"] = millis() / 1000;

        String out;

        serializeJson(d, out);

        request->send(200, "application/json", out);

    });


    server.on("/api/restart", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        evlog::add("Neustart über die Web-Oberfläche");
        request->send(200, "application/json", "{\"status\":\"restarting\"}");
        restartPending = true;   // do not block the async web task
        restartAt = millis() + 500;
    });
}

void webserverStart() {
    server.begin();
    Serial.println("[Web] Server started on port 80");
}

void webserverLoop() {
    ws.cleanupClients(2);

    if (configDirty) {
        configDirty = false;
        saveConfig();
    }

    // Deferred restart: the HTTP response can be sent before the chip resets
    if (restartPending && millis() >= restartAt) { guard::plannedRestart(); ESP.restart(); }

    if (millis() - lastWsUpdate > WS_UPDATE_MS) {
        lastWsUpdate = millis();
        if (ws.count() > 0) wsSendLiveData();
    }
}

// Live data for the web UI: all channels plus device status
void wsSendLiveData() {
    if (!ws.availableForWriteAll()) return;   // Slow client: skip this update instead of queueing

    JsonDocument doc;
    unsigned long now = millis();
    ioLiveJson(doc["ch"].to<JsonArray>());
    doc["rssi"] = sensorData.rssi;
    doc["uptime"] = now / 1000;
    doc["heap"] = (uint32_t)ESP.getFreeHeap();
    doc["wifi_drops"] = sensorData.wifi_drops;
    doc["wifi_reason"] = (const char*)sensorData.wifi_reason;
    doc["wifi"] = getWiFiStateString();
    doc["mqtt"] = mqttIsConnected();

    String out;
    out.reserve(256 + ioCount * 80);
    serializeJson(doc, out);
    ws.textAll(out);
}

static void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
                      AwsEventType type, void* arg, uint8_t* data, size_t len) {
    if (type == WS_EVT_CONNECT) lastWsUpdate = 0;   // Send the current values with the next loop
}

// ============================================================
// REST API
// ============================================================

static void handleApiGetConfig(AsyncWebServerRequest* request) {
    if (!auth(request)) return;
    JsonDocument doc;

    // Passwords are never sent back to the browser
    doc["wifi_ssid"] = (const char*)config.wifi_ssid;
    doc["ap_ssid"] = (const char*)config.ap_ssid;
    doc["wifi_pass_set"] = strlen(config.wifi_pass) > 0;
    doc["wifi_tx_power"] = config.wifi_tx_power;
    doc["ap_always"] = config.ap_always;
    doc["reset_reason"] = resetReasonString();
    doc["mqtt_server"] = (const char*)config.mqtt_server;
    doc["mqtt_port"] = config.mqtt_port;
    doc["mqtt_fb"] = (const char*)config.mqtt_fb;
    doc["mqtt_user"] = (const char*)config.mqtt_user;
    doc["mqtt_pass_set"] = strlen(config.mqtt_pass) > 0;
    doc["mqtt_prefix"] = (const char*)config.mqtt_prefix;
    doc["web_user"] = (const char*)config.web_user;
    doc["web_pass_set"] = strlen(config.web_pass) > 0;
    doc["version"] = FW_VERSION;
    doc["name"] = DEVICE_NAME;
    doc["hostname"] = OTA_HOSTNAME;

    String response;
    serializeJson(doc, response);
    request->send(200, "application/json", response);
}

static void handleApiSaveConfig(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
    static String body;
    static bool rejected = false;

    if (index == 0) {
        body = "";
        rejected = (total > MAX_BODY_SIZE);
    }
    if (rejected) {
        if (index + len == total) request->send(413, "application/json", "{\"error\":\"Body too large\"}");
        return;
    }
    body.concat((const char*)data, len);   // Body is not 0-terminated
    if (index + len != total) return;

    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, body);
    body = "";
    if (err) { sendError(request, "Invalid JSON"); return; }

    // ---- Validate everything first, before anything is changed ----
    if (doc["ap_pass"].is<const char*>()) {
        size_t apLen = strlen(doc["ap_pass"].as<const char*>());
        if (apLen > 0 && apLen < 8) { sendError(request, "AP password needs at least 8 characters"); return; }
    }
    bool hasTx = doc["wifi_tx_power"].is<int>();
    if (hasTx && !isValidTxPower(doc["wifi_tx_power"].as<int>())) { sendError(request, "Invalid TX power"); return; }

    // The login stays on: an empty user or password keeps the stored one (see apply below)
    if (doc["mqtt_prefix"].is<const char*>()) {
        const char* p = doc["mqtt_prefix"].as<const char*>();
        if (p[0] && (strchr(p, '#') || strchr(p, '+') || p[strlen(p) - 1] == '/')) {
            sendError(request, "Invalid topic prefix"); return;
        }
    }

    // ---- Apply ----
    // Empty values clear SSID/server/user; empty passwords are ignored (= keep the stored one)
    // WiFi change while connected: keep the working values as fallback (safeguard.h)
    if (isConnected()) {
        const char* newSsid = doc["wifi_ssid"].is<const char*>() ? doc["wifi_ssid"].as<const char*>() : config.wifi_ssid;
        const char* newPass = config.wifi_pass;
        if (doc["wifi_pass"].is<const char*>() && doc["wifi_pass"].as<const char*>()[0]) newPass = doc["wifi_pass"].as<const char*>();
        if (strcmp(newSsid, config.wifi_ssid) != 0 || strcmp(newPass, config.wifi_pass) != 0) {
            guard::wifiTrialStart(config.wifi_ssid, config.wifi_pass);
        }
    }
    evlog::add("Einstellungen gespeichert");
    copyIfPresent(doc, "wifi_ssid",   config.wifi_ssid,   sizeof(config.wifi_ssid),   false);
    copyIfPresent(doc, "wifi_pass",   config.wifi_pass,   sizeof(config.wifi_pass),   true);
    copyIfPresent(doc, "ap_ssid",     config.ap_ssid,     sizeof(config.ap_ssid),     true);
    copyIfPresent(doc, "ap_pass",     config.ap_pass,     sizeof(config.ap_pass),     true);
    copyIfPresent(doc, "mqtt_server", config.mqtt_server, sizeof(config.mqtt_server), false);
    copyIfPresent(doc, "mqtt_fb",     config.mqtt_fb,     sizeof(config.mqtt_fb),     false);
    copyIfPresent(doc, "mqtt_user",   config.mqtt_user,   sizeof(config.mqtt_user),   false);
    copyIfPresent(doc, "mqtt_pass",   config.mqtt_pass,   sizeof(config.mqtt_pass),   true);
    copyIfPresent(doc, "mqtt_prefix", config.mqtt_prefix, sizeof(config.mqtt_prefix), true);
    copyIfPresent(doc, "web_user",    config.web_user,    sizeof(config.web_user),    true);
    copyIfPresent(doc, "web_pass",    config.web_pass,    sizeof(config.web_pass),    true);

    // WiFi TX power and AP mode take effect after the restart triggered by the web UI
    if (hasTx) config.wifi_tx_power = (int8_t)doc["wifi_tx_power"].as<int>();
    if (doc["ap_always"].is<bool>()) config.ap_always = doc["ap_always"].as<bool>();
    if (doc["mqtt_port"].is<int>()) {
        int port = doc["mqtt_port"].as<int>();
        config.mqtt_port = (port > 0 && port <= 65535) ? (uint16_t)port : DEFAULT_MQTT_PORT;
    }

    configDirty = true;   // Flash write in loop(), not in the web task
    request->send(200, "application/json", "{\"status\":\"ok\"}");
}

// New channel set from the web UI. Stored only; the page restarts the device afterwards.
static void handleApiSaveIo(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
    static String body;
    static bool rejected = false;
    if (index == 0) {
        body = "";
        rejected = (total > 16384);
        if (!rejected) body.reserve(total);
    }
    if (rejected) {
        if (index + len == total) request->send(413, "application/json", "{\"error\":\"Zu viele Daten\"}");
        return;
    }
    body.concat((const char*)data, len);
    if (index + len != total) return;
    if (!fsReady) { body = ""; sendError(request, "Dateisystem nicht bereit"); return; }
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, body);
    body = "";
    if (err) { sendError(request, "Invalid JSON"); return; }
    String removed;
    const char* e = ioApply(doc.as<JsonObjectConst>(), removed);
    if (e) {
        JsonDocument r;
        r["error"] = e;
        String out;
        serializeJson(r, out);
        request->send(400, "application/json", out);
        return;
    }
    request->send(200, "application/json", "{\"status\":\"ok\"}");
}

// ============================================================
// Persistence (/config.json in LittleFS)
// ============================================================

void loadConfig() {
    setDefaults();
    if (!fsReady) return;
    if (!LittleFS.exists(CONFIG_FILE)) {
        saveConfig();
        return;
    }
    File file = LittleFS.open(CONFIG_FILE, "r");
    if (!file) return;
    JsonDocument doc;
    DeserializationError err = deserializeJson(doc, file);
    file.close();
    if (err) {
        Serial.printf("[Config] Parse error (%s) - using defaults\n", err.c_str());
        return;
    }

    strlcpy(config.wifi_ssid,   doc["wifi_ssid"]   | DEFAULT_WIFI_SSID,     sizeof(config.wifi_ssid));
    strlcpy(config.wifi_pass,   doc["wifi_pass"]   | DEFAULT_WIFI_PASSWORD, sizeof(config.wifi_pass));
    strlcpy(config.ap_ssid,     doc["ap_ssid"]     | defaultApSsid(),       sizeof(config.ap_ssid));
    strlcpy(config.ap_pass,     doc["ap_pass"]     | DEFAULT_AP_PASSWORD,   sizeof(config.ap_pass));
    int tx = doc["wifi_tx_power"] | DEFAULT_TX_POWER;
    config.wifi_tx_power = isValidTxPower(tx) ? (int8_t)tx : DEFAULT_TX_POWER;
    config.ap_always = doc["ap_always"] | DEFAULT_AP_ALWAYS;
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
}

void saveConfig() {
    if (!fsReady) return;
    JsonDocument doc;
    doc["wifi_ssid"] = (const char*)config.wifi_ssid;
    doc["wifi_pass"] = (const char*)config.wifi_pass;
    doc["ap_ssid"] = (const char*)config.ap_ssid;
    doc["ap_pass"] = (const char*)config.ap_pass;
    doc["wifi_tx_power"] = config.wifi_tx_power;
    doc["ap_always"] = config.ap_always;
    doc["mqtt_server"] = (const char*)config.mqtt_server;
    doc["mqtt_port"] = config.mqtt_port;
    doc["mqtt_fb"] = (const char*)config.mqtt_fb;
    doc["mqtt_user"] = (const char*)config.mqtt_user;
    doc["mqtt_pass"] = (const char*)config.mqtt_pass;
    doc["mqtt_prefix"] = (const char*)config.mqtt_prefix;
    doc["web_user"] = (const char*)config.web_user;
    doc["web_pass"] = (const char*)config.web_pass;

    // Write to a temp file first so a power loss cannot leave a half-written config
    const char* tmpPath = "/config.tmp";
    File file = LittleFS.open(tmpPath, "w");
    if (!file) { Serial.println("[Config] Cannot open temp file for writing"); return; }
    size_t written = serializeJsonPretty(doc, file);
    file.close();
    if (written == 0) {
        LittleFS.remove(tmpPath);
        Serial.println("[Config] Write failed");
        return;
    }
    LittleFS.remove(CONFIG_FILE);
    if (!LittleFS.rename(tmpPath, CONFIG_FILE)) Serial.println("[Config] Rename failed");
}
