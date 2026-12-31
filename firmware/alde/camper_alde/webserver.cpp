// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "fwpull.h"
#include "webserver.h"
#include "wifi_manager.h"
#include "sensor.h"
#include "mqtt_ha.h"
#include "safeguard.h"
#include "fwcheck.h"
#include "evlog.h"
#include "mqttfb.h"
#include "alde_ci_sniff.h"
#include "dbglog.h"
#include "inetx.h"
#include "wsauth.h"
#include "langfile.h"
#include "ssoweb.h"
#include "timerplan.h"
#include "clockset.h"

#include <WiFi.h>
#include <driver/gpio.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <Update.h>

// Routes:
//   GET  /               web UI (LittleFS /index.html.gz), upload form if missing
//   GET  /api/config     all settings (passwords never)
//   POST /api/config     partial settings as JSON, validated first, saved in loop()
//   POST /api/update     file upload: .bin = firmware (restart), .gz = web page (no restart)
//   POST /api/measure    publish the current readings right away
//   POST /api/control    command for the Alde panel (query: target, gas, el_level, water, power), only with ci_mode 2
//   GET  /api/sniff      ci_mode 3: frames seen on the external panel bus, per LIN id
//   POST /api/sniff_reset clear those statistics
//   GET  /api/linframes  heater bus: last frame per LIN id with change mask, POST /api/linframes_reset
//   GET  /api/log        debug log as text, POST /api/log_clear empties it
//   GET  /api/debug      bus statistics for the debug tab, POST /api/debug_dump writes the
//                        state of all values into the debug log
//   GET  /api/inetx      Truma iNet X connection: state, bond, counters
//   POST /api/inetx_pair allow bonding for 3 minutes, POST /api/inetx_forget deletes the bond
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

static void pinsDefault();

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

    // Device settings
    config.interval_s = DEFAULT_INTERVAL_S;
    config.ci_mode = DEFAULT_CI_MODE;
    config.ci_function = DEFAULT_CI_FUNCTION;
    config.lin_enabled = DEFAULT_LIN_ENABLED;
    config.el_max = DEFAULT_EL_MAX;
    config.debug = false;
    config.lin_box = false;
    config.link = DEFAULT_LINK;
    strlcpy(config.heater_prefix, DEFAULT_HEATER_PREFIX, sizeof(config.heater_prefix));
    pinsDefault();
}

static bool isNumber(JsonVariantConst v) {
    return v.is<float>() || v.is<int>();
}

// ---- Bus pins ----
// Order in the JSON object "bus_pins" ("pins" is skipped by the backup card) and in the web UI
struct PinDef { const char* key; int8_t AppConfig::*field; int8_t def; bool out; bool optional; };
static const PinDef PINS[] = {
    {"lin_rx",  &AppConfig::lin_rx,  LIN_RX_PIN,  false, false},
    {"lin_slp", &AppConfig::lin_slp, LIN_SLP_PIN, true,  true},
    {"ci_rx",   &AppConfig::ci_rx,   CI_RX_PIN,   false, false},
    {"ci_tx",   &AppConfig::ci_tx,   CI_TX_PIN,   true,  false},
    {"ci_slp",  &AppConfig::ci_slp,  CI_SLP_PIN,  true,  true},
    {"lin_tx",  &AppConfig::lin_tx,  LIN_TX_PIN,  true,  true},
};
static const size_t PIN_COUNT = sizeof(PINS) / sizeof(PINS[0]);

static void pinsDefault() {
    for (size_t i = 0; i < PIN_COUNT; i++) config.*PINS[i].field = PINS[i].def;
}

static bool pinOk(const PinDef& d, int p) {
    if (p < 0) return d.optional && p == -1;
    if (p >= GPIO_NUM_MAX) return false;
    return d.out ? GPIO_IS_VALID_OUTPUT_GPIO((gpio_num_t)p) : GPIO_IS_VALID_GPIO((gpio_num_t)p);
}

// Reads "bus_pins" into out[]; missing keys keep cur. Returns an error text or nullptr.
static const char* pinsParse(JsonVariantConst v, const int8_t* cur, int8_t* out) {
    for (size_t i = 0; i < PIN_COUNT; i++) {
        out[i] = cur[i];
        JsonVariantConst p = v[PINS[i].key];
        if (p.isNull()) continue;
        if (!p.is<int>() || !pinOk(PINS[i], p.as<int>())) return "Invalid GPIO";
        out[i] = (int8_t)p.as<int>();
    }
    for (size_t i = 0; i < PIN_COUNT; i++)
        for (size_t j = i + 1; j < PIN_COUNT; j++)
            if (out[i] >= 0 && out[i] == out[j]) return "GPIO used twice";
    return nullptr;
}

static void pinsGet(int8_t* out) {
    for (size_t i = 0; i < PIN_COUNT; i++) out[i] = config.*PINS[i].field;
}

static void pinsToJson(JsonObject o, bool defaults) {
    for (size_t i = 0; i < PIN_COUNT; i++) o[PINS[i].key] = defaults ? PINS[i].def : config.*PINS[i].field;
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

    // Own actions: keep the handler short, real work in loop()
    server.on("/api/measure", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        sensorRequestMeasure();
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });

    // Command for the Alde panel. Only queued here, sent in loop() (sensor.cpp)
    server.on("/api/control", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        AldeCiCommand cmd;
        aldeCiCommandClear(cmd);
        // One digit each; anything else becomes 9 and is rejected (junk must never turn into 0 = off)
        auto digit = [request](const char* name) -> int8_t {
            const String& v = request->getParam(name)->value();
            return (v.length() == 1 && isDigit(v[0])) ? (int8_t)(v[0] - '0') : 9;
        };
        if (request->hasParam("target")) {
            const String& v = request->getParam("target")->value();
            cmd.hasTarget = true;
            cmd.target = (v.length() > 0 && isDigit(v[0])) ? v.toFloat() : -1;
        }
        if (request->hasParam("gas")) cmd.gas = digit("gas");
        if (request->hasParam("el_level")) cmd.el_level = digit("el_level");
        if (request->hasParam("water")) cmd.water = digit("water");
        if (request->hasParam("power")) cmd.power = digit("power");
        if (request->hasParam("ac")) cmd.ac = digit("ac");
        const char* err;
        if (request->hasParam("light")) err = digit("light") <= 1 ? sensorLight(digit("light")) : "Licht: 0 = aus, 1 = an";
        else err = sensorControl(cmd);
        if (err) { sendError(request, err); return; }
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });

    // Firmware info for the update check in the browser, and the event log

    // Set the clock without internet: /api/time?t=<unix seconds>[&m=1] (clockset.h)
    server.on("/api/time", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        if (!request->hasParam("t")) { request->send(400, "application/json", "{\"error\":\"t fehlt\"}"); return; }
        bool manual = request->hasParam("m") && request->getParam("m")->value() == "1";
        if (!clockset::set(atoll(request->getParam("t")->value().c_str()), manual)) {
            request->send(400, "application/json", "{\"error\":\"Ungültige Zeit\"}");
            return;
        }
        request->send(200, "application/json", "{\"ok\":true}");
    });
    // Weekly timer (timerplan.h): GET plan + state, POST a plan as JSON body
    server.on("/api/timer", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        JsonDocument d;
        timerplan::planJson(d["plan"].to<JsonObject>());
        timerplan::stateJson(d["state"].to<JsonObject>());
        String out;
        serializeJson(d, out);
        request->send(200, "application/json", out);
    });
    server.on("/api/timer", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        const char* body = (const char*)request->_tempObject;   // freed by the request (free())
        String err = body ? timerplan::set(body, strlen(body)) : String("Kein Zeitplan");
        if (err.length()) {
            JsonDocument d;
            d["error"] = err;
            String out;
            serializeJson(d, out);
            request->send(400, "application/json", out);
        } else {
            request->send(200, "application/json", "{\"ok\":true}");
        }
    }, nullptr, [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
        if (total > 4096) return;
        if (index == 0 && !request->_tempObject) request->_tempObject = calloc(total + 1, 1);
        char* buf = (char*)request->_tempObject;
        if (buf && index + len <= total) memcpy(buf + index, data, len);
    });
    server.on("/api/system", HTTP_GET, [](AsyncWebServerRequest* request) {

        if (!auth(request)) return;

        JsonDocument d;

        fwcheck::info(d["fw"].to<JsonObject>());
        mqttfb::json(d["mqttfb"].to<JsonObject>());
        clockset::json(d["clock"].to<JsonObject>());   // clock card (vannode-system.js)

        evlog::json(d["log"].to<JsonArray>());

        d["up"] = millis() / 1000;

        String out;

        serializeJson(d, out);

        request->send(200, "application/json", out);

    });


    // ci_mode 3: frames other devices put on the external panel bus
    server.on("/api/sniff", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        JsonDocument d;
        d["active"] = sensorSniffActive();
        const AldeSniffer& s = sensorSniffer();
        d["bytes"] = s.bytes;
        d["frames"] = s.frames;
        d["junk"] = s.junk;
        unsigned long now = millis();
        JsonArray ids = d["ids"].to<JsonArray>();
        for (uint8_t id = 0; id < 64; id++) {
            const AldeSniffId& e = s.ids[id];
            if (!e.headers) continue;
            JsonObject o = ids.add<JsonObject>();
            o["id"] = id;
            o["pid"] = aldeLinPid(id);
            o["headers"] = e.headers;
            o["answers"] = e.responses;
            o["bad"] = e.bad;
            o["len"] = e.len;
            if (e.len) {
                char hex[3 * 8 + 1];
                int p = 0;
                for (int k = 0; k < e.len; k++) p += snprintf(hex + p, sizeof(hex) - p, "%02X ", e.data[k]);
                if (p > 0) hex[p - 1] = 0;
                o["data"] = hex;
                o["lin2"] = e.enhanced;
            }
            o["age"] = (now - e.last_ms) / 1000;
        }
        String out;
        serializeJson(d, out);
        request->send(200, "application/json", out);
    });
    server.on("/api/sniff_reset", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        sensorSniffReset();
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });

    // Heater bus: raw frames per LIN id (debug tab, decoding unknown heater models)
    server.on("/api/linframes", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        JsonDocument d;
        sensorLinFramesJson(d.to<JsonObject>());
        String out;
        serializeJson(d, out);
        request->send(200, "application/json", out);
    });
    server.on("/api/linframes_reset", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        sensorLinFramesReset();
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });

    // Debug tab
    server.on("/api/log", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        String out;
        if (!dbglogGet(out)) out = "";
        request->send(200, "text/plain; charset=utf-8", out);
    });
    server.on("/api/log_clear", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        dbglogClear();
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    server.on("/api/debug", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        JsonDocument d;
        sensorDebugJson(d.to<JsonObject>());
        d["uptime"] = millis() / 1000;
        d["heap"] = ESP.getFreeHeap();
        String out;
        serializeJson(d, out);
        request->send(200, "application/json", out);
    });
    server.on("/api/debug_dump", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        sensorRequestDump();
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });

    server.on("/api/inetx", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        JsonDocument d;
        d["active"] = sensorInetx();
        if (sensorInetx()) inetxStatusJson(d["inetx"].to<JsonObject>());
        String out;
        serializeJson(d, out);
        request->send(200, "application/json", out);
    });
    server.on("/api/inetx_pair", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        if (!sensorInetx()) { sendError(request, "iNet X is not the active connection"); return; }
        inetxPairArm();
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
    server.on("/api/inetx_forget", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        if (!sensorInetx()) { sendError(request, "iNet X is not the active connection"); return; }
        inetxForget();
        request->send(200, "application/json", "{\"status\":\"ok\"}");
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

// Live data for the web UI: the value list (with names and units) plus device status
void wsSendLiveData() {
    if (!ws.availableForWriteAll()) return;   // Slow client: skip this update instead of queueing

    JsonDocument doc;
    unsigned long now = millis();
    JsonArray arr = doc["values"].to<JsonArray>();
    for (uint8_t i = 0; i < VALUE_COUNT; i++) {
        JsonObject o = arr.add<JsonObject>();
        o["key"] = VALUES[i].key;
        o["name"] = VALUES[i].name;
        o["unit"] = VALUES[i].unit;
        o["dec"] = VALUES[i].decimals;
        float v = sensorData.values[i];
        if (isnan(v)) o["v"] = nullptr; else o["v"] = v;
    }
    doc["ok"] = sensorData.ok;
    doc["ac"] = sensorAcState();
    doc["light"] = sensorLightState();
    doc["light_pct"] = sensorLightMeasured();
    doc["ac_sw"] = sensorAcSwitch();
    doc["age"] = sensorData.last_ok ? (long)((now - sensorData.last_ok) / 1000) : -1;
    doc["errors"] = sensorData.errors;
    doc["reads"] = sensorData.readCount;
    doc["rssi"] = sensorData.rssi;
    doc["uptime"] = now / 1000;
    doc["heap"] = (uint32_t)ESP.getFreeHeap();
    doc["wifi_drops"] = sensorData.wifi_drops;
    doc["wifi_reason"] = (const char*)sensorData.wifi_reason;
    doc["wifi"] = getWiFiStateString();
    doc["mqtt"] = mqttIsConnected();

    static char buffer[4096];   // static: keeps it off the stack
    size_t len = serializeJson(doc, buffer, sizeof(buffer));
    if (len == 0 || len >= sizeof(buffer)) return;
    ws.textAll(buffer, len);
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

    // Device settings
    doc["interval"] = config.interval_s;
    doc["heater_prefix"] = (const char*)config.heater_prefix;
    doc["ci_mode"] = config.ci_mode;
    doc["ci_function"] = config.ci_function;
    doc["ci_ok"] = sensorCiOk();
    doc["lin_enabled"] = config.lin_enabled;
    doc["lin_active"] = sensorLinActive();      // differs from lin_enabled until the restart
    doc["el_max"] = config.el_max;
    doc["debug"] = config.debug;
    doc["lin_box"] = config.lin_box;
    doc["box_active"] = sensorBoxActive();      // differs from lin_box until the restart, or without TX pin
    doc["ci_possible"] = sensorCiPossible();
    doc["link"] = config.link;
    doc["link_active"] = sensorInetx() ? LINK_INETX : LINK_LIN;   // differs from link until the restart
    doc["ci_eff"] = sensorCiMode();
    doc["one_uart"] = SOC_UART_NUM <= 2;        // ESP32-C3: heater bus OR panel bus
    pinsToJson(doc["bus_pins"].to<JsonObject>(), false);
    pinsToJson(doc["bus_pins_def"].to<JsonObject>(), true);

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

    if (doc["heater_prefix"].is<const char*>()) {
        const char* p = doc["heater_prefix"].as<const char*>();     // empty = common heater topics off
        if (p[0] && (strlen(p) >= sizeof(config.heater_prefix) || strchr(p, '#') || strchr(p, '+') || p[strlen(p) - 1] == '/')) {
            sendError(request, "Invalid heater topic"); return;
        }
    }

    // Device settings
    bool hasInterval = isNumber(doc["interval"]);
    int newInterval = hasInterval ? doc["interval"].as<int>() : 0;
    if (hasInterval && (newInterval < 1 || newInterval > 600)) { sendError(request, "Interval must be 1-600 s"); return; }
    bool hasCiMode = isNumber(doc["ci_mode"]);
    int newCiMode = hasCiMode ? doc["ci_mode"].as<int>() : 0;
    if (hasCiMode && (newCiMode < 0 || newCiMode > 3)) { sendError(request, "ci_mode must be 0-3"); return; }
    bool hasCiFn = isNumber(doc["ci_function"]);
    int newCiFn = hasCiFn ? doc["ci_function"].as<int>() : 0;
    if (hasCiFn && (newCiFn < 1 || newCiFn > 3)) { sendError(request, "ci_function must be 1-3"); return; }
    bool hasElMax = isNumber(doc["el_max"]);
    int newElMax = hasElMax ? doc["el_max"].as<int>() : 0;
    if (hasElMax && (newElMax < 0 || newElMax > 3)) { sendError(request, "el_max must be 0-3"); return; }
    bool hasLin = doc["lin_enabled"].is<bool>();
    bool hasDebug = doc["debug"].is<bool>();
    bool hasLink = isNumber(doc["link"]);
    int newLink = hasLink ? doc["link"].as<int>() : 0;
    if (hasLink && newLink != LINK_LIN && newLink != LINK_INETX) { sendError(request, "link must be 0 or 1"); return; }
    int8_t curPins[PIN_COUNT], newPins[PIN_COUNT];
    pinsGet(curPins);
    bool hasPins = doc["bus_pins"].is<JsonObjectConst>();
    if (hasPins) {
        const char* pErr = pinsParse(doc["bus_pins"], curPins, newPins);
        if (pErr) { sendError(request, pErr); return; }
    }

    // iNet box experiment (alde_box.h): only with the debug setting and a TX pin on the heater bus
    bool hasBox = doc["lin_box"].is<bool>();
    if (hasBox && doc["lin_box"].as<bool>()) {
        if (!(hasDebug ? doc["debug"].as<bool>() : config.debug)) { sendError(request, "Debug ist aus"); return; }
        if ((hasPins ? newPins[PIN_COUNT - 1] : config.lin_tx) < 0) { sendError(request, "Heizbus TX fehlt (Pins)"); return; }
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
    copyIfPresent(doc, "heater_prefix", config.heater_prefix, sizeof(config.heater_prefix), false);
    copyIfPresent(doc, "web_user",    config.web_user,    sizeof(config.web_user),    true);
    copyIfPresent(doc, "web_pass",    config.web_pass,    sizeof(config.web_pass),    true);

    // WiFi TX power and AP mode take effect after the restart triggered by the web UI
    if (hasTx) config.wifi_tx_power = (int8_t)doc["wifi_tx_power"].as<int>();
    if (doc["ap_always"].is<bool>()) config.ap_always = doc["ap_always"].as<bool>();
    if (doc["mqtt_port"].is<int>()) {
        int port = doc["mqtt_port"].as<int>();
        config.mqtt_port = (port > 0 && port <= 65535) ? (uint16_t)port : DEFAULT_MQTT_PORT;
    }

    // Device settings
    if (hasInterval) config.interval_s = (uint16_t)newInterval;
    if (hasInterval) sensorRequestMeasure();   // publish right away
    if (hasCiFn && newCiFn != config.ci_function) {
        config.ci_function = (uint8_t)newCiFn;
        mqttRequestDiscovery();                   // model name in HA
    }
    if (hasElMax && newElMax != config.el_max) {
        evlog::add("Heizstab höchstens %d kW", newElMax);
        config.el_max = (uint8_t)newElMax;
        mqttRequestDiscovery();                   // options of the HA select
    }
    if (hasDebug && doc["debug"].as<bool>() != config.debug) {
        config.debug = doc["debug"].as<bool>();
        evlog::add("Debug %s", config.debug ? "an" : "aus");
        dbglogf("[DBG] Detailed log %s", config.debug ? "on" : "off");
    }
    bool linRestart = hasDebug && sensorBoxActive() && !config.debug;   // the experiment ends together with debug
    if (hasBox && doc["lin_box"].as<bool>() != config.lin_box) {
        config.lin_box = doc["lin_box"].as<bool>();
        evlog::add("iNet-Versuch %s", config.lin_box ? "an" : "aus");
        linRestart = true;
    }
    if (hasLin && doc["lin_enabled"].as<bool>() != config.lin_enabled) {
        config.lin_enabled = doc["lin_enabled"].as<bool>();
        evlog::add("Heizbus %s", config.lin_enabled ? "an" : "aus");
        linRestart = true;                        // UARTs are assigned at boot
    }
    if (hasLink && newLink != config.link) {
        config.link = (uint8_t)newLink;
        evlog::add("Anschluss: %s", newLink == LINK_INETX ? "BLE (Truma iNet X)" : "LIN-Bus");
        linRestart = true;                        // LIN UARTs or BLE are set up at boot
        mqttRequestDiscovery();
    }
    if (hasPins && memcmp(curPins, newPins, sizeof(curPins)) != 0) {
        for (size_t i = 0; i < PIN_COUNT; i++) config.*PINS[i].field = newPins[i];
        evlog::add("Bus-Pins geändert (nach Neustart)");
        linRestart = true;                        // UARTs are set up at boot
    }
    if (hasCiMode && newCiMode != config.ci_mode) {
        evlog::add("Bedienteil-Bus: Modus %d", newCiMode);
        config.ci_mode = (uint8_t)newCiMode;      // picked up by sensorLoop(), no restart needed
        mqttRequestDiscovery();                   // control entities appear / disappear in HA
        sensorRequestMeasure();
    }

    configDirty = true;   // Flash write in loop(), not in the web task
    if (linRestart) {
        request->send(200, "application/json", "{\"status\":\"ok\",\"restart\":true}");
        restartPending = true;                    // after the flash write in loop()
        restartAt = millis() + 1500;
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

    strlcpy(config.heater_prefix, doc["heater_prefix"] | DEFAULT_HEATER_PREFIX, sizeof(config.heater_prefix));
    // Device settings (always with a range check, the file could be old or edited)
    int iv = doc["interval"] | DEFAULT_INTERVAL_S;
    config.interval_s = (iv >= 1 && iv <= 600) ? (uint16_t)iv : DEFAULT_INTERVAL_S;
    int cm = doc["ci_mode"] | DEFAULT_CI_MODE;
    config.ci_mode = (cm >= 0 && cm <= 3) ? (uint8_t)cm : DEFAULT_CI_MODE;
    int cf = doc["ci_function"] | DEFAULT_CI_FUNCTION;
    config.ci_function = (cf >= 1 && cf <= 3) ? (uint8_t)cf : DEFAULT_CI_FUNCTION;
    config.lin_enabled = doc["lin_enabled"] | DEFAULT_LIN_ENABLED;
    int em = doc["el_max"] | DEFAULT_EL_MAX;
    config.el_max = (em >= 0 && em <= 3) ? (uint8_t)em : DEFAULT_EL_MAX;
    config.debug = doc["debug"] | false;
    config.lin_box = doc["lin_box"] | false;
    int lk = doc["link"] | DEFAULT_LINK;
    config.link = (lk == LINK_INETX) ? LINK_INETX : LINK_LIN;
    int8_t def[PIN_COUNT], got[PIN_COUNT];
    for (size_t i = 0; i < PIN_COUNT; i++) def[i] = PINS[i].def;
    if (doc["bus_pins"].is<JsonObjectConst>() && !pinsParse(doc["bus_pins"], def, got))
        for (size_t i = 0; i < PIN_COUNT; i++) config.*PINS[i].field = got[i];
    else
        pinsDefault();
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

    // Device settings
    doc["interval"] = config.interval_s;
    doc["heater_prefix"] = (const char*)config.heater_prefix;
    doc["ci_mode"] = config.ci_mode;
    doc["ci_function"] = config.ci_function;
    doc["lin_enabled"] = config.lin_enabled;
    doc["el_max"] = config.el_max;
    doc["debug"] = config.debug;
    doc["lin_box"] = config.lin_box;
    pinsToJson(doc["bus_pins"].to<JsonObject>(), false);
    doc["link"] = config.link;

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
