// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Shared source of the BLE nodes – edit only in firmware/_common/ble, then run
// tools/common/sync_common.py (copies it into firmware/ble, firmware/battery and firmware/powerstation).

#include "../../fwpull.h"
#include "webserver.h"
#include "wifi_manager.h"
#include "mqtt_ha.h"
#include "settings.h"
#include "registry.h"
#include "ble.h"
#include "devlog.h"
#include "../../fwcheck.h"
#include "../../evlog.h"
#include "../../mqttfb.h"
#include "../../safeguard.h"
#include "../../clockset.h"
#include "../../wsauth.h"
#include "../../langfile.h"
#include "../../ssoweb.h"

#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>
#include <Update.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>

// All web handlers run in the async web server task. They never change plugin state
// directly: settings and commands are validated there and queued, loop() applies them.

static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");
static unsigned long lastWsUpdate = 0;
static volatile bool wsSendNow = false;

static bool restartPending = false;
static unsigned long restartAt = 0;
static volatile bool restartRequested = false;
static volatile bool factoryRequested = false;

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

// Queued settings (one at a time) and commands
static SemaphoreHandle_t pendingLock = nullptr;
static String pendingConfig;
static bool pendingRestart = false;

struct WebCommand {
    char id[16];
    char key[24];
    char value[48];
};
static QueueHandle_t cmdQueue = nullptr;

// Web UI login (HTTP basic auth), always on. Factory login DEFAULT_WEB_USER / DEFAULT_WEB_PASSWORD
// (admin / admin); a device without a stored login gets it at the start (settings.cpp).
static bool authOk(AsyncWebServerRequest* request) {
    return request->authenticate(config.web_user, config.web_pass) || ssoweb::ok(request, config.web_user, config.web_pass);
}

static bool auth(AsyncWebServerRequest* request) {
    if (authOk(request)) return true;
    request->requestAuthentication();
    return false;
}

static void sendError(AsyncWebServerRequest* request, int code, const char* msg) {
    JsonDocument doc;
    doc["error"] = msg;
    String s;
    serializeJson(doc, s);
    request->send(code, "application/json", s);
}

// JSON answer in one buffer of exactly the needed size. AsyncResponseStream grows its buffer by a
// few bytes per write (thousands of reallocs for /api/config) and silently cuts the answer when
// the heap runs short: the browser got half a JSON with status 200 ("Einstellungen unvollständig
// empfangen") and the fragmented heap could stall the node afterwards.
#define JSON_HEAP_RESERVE 8192   // left free for WiFi, TCP and Bluetooth while answering

static void sendJson(AsyncWebServerRequest* request, JsonDocument& doc) {
    if (doc.overflowed()) {
        sendError(request, 503, "Zu wenig Speicher auf dem Gerät – bitte neu laden");
        return;
    }
    size_t len = measureJson(doc);
    if (len + JSON_HEAP_RESERVE > ESP.getMaxAllocHeap()) {
        Serial.printf("[Web] Answer of %u bytes refused, largest free block %u\n", (unsigned)len, (unsigned)ESP.getMaxAllocHeap());
        sendError(request, 503, "Zu wenig Speicher auf dem Gerät – bitte neu laden");
        return;
    }
    // cbuf keeps one byte free: len + 2 holds the whole answer without growing
    AsyncResponseStream* res = request->beginResponseStream("application/json", len + 2);
    size_t n = res ? serializeJson(doc, *res) : 0;
    if (n != len) {
        delete res;
        sendError(request, 503, "Zu wenig Speicher auf dem Gerät – bitte neu laden");
        return;
    }
    res->addHeader("Cache-Control", "no-store");
    request->send(res);
}

// Collects a request body; returns true once it is complete (body in out)
static bool collectBody(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total,
                        String& body, bool& rejected) {
    if (index == 0) {
        body = "";
        rejected = (total > MAX_BODY_SIZE);
    }
    if (rejected) {
        if (index + len == total) sendError(request, 413, "Body too large");
        return false;
    }
    body += String((const char*)data, len);
    return index + len == total;
}

// ============================================================
// REST API
// ============================================================

static void handleGetConfig(AsyncWebServerRequest* request) {
    if (!auth(request)) return;
    JsonDocument doc;
    doc["version"] = FW_VERSION;
    doc["device"] = (const char*)config.node_name;
    doc["title"] = NODE_TITLE;   // short name in the header of the web page
    doc["reset_reason"] = resetReasonString();
    doc["ha_node"] = mqttNodeId();
    doc["max_links"] = MAX_BLE_LINKS;
    doc["max_devices"] = MAX_PLUGINS;
    JsonArray types = doc["types"].to<JsonArray>();
    for (uint8_t i = 0; i < pluginTypeCount(); i++) {
        const PluginType* t = pluginTypeAt(i);
        JsonObject o = types.add<JsonObject>();
        o["type"] = JsonString(t->type, true);   // constant strings: stored as pointers, not copied
        o["name"] = JsonString(t->name, true);
        o["ble"] = t->ble;
    }
    coreConfigToJson(doc["core"].to<JsonObject>());
    // Device changes are saved right away but only take effect with the next restart
    doc["restart_needed"] = registryRestartNeeded();
    if (registrySafeStart) doc["safe"] = true;

    // The field descriptions are not part of this answer: the web UI fetches them per type from
    // /api/schema when a device page is opened. With them (blesensor, OBD, SuperSense ...)
    // /api/config needed more heap than the node has left while Bluetooth connections run.
    JsonArray arr = doc["plugins"].to<JsonArray>();
    auto addPlugin = [&](Plugin* p, bool isPending) {
        JsonObject o = arr.add<JsonObject>();
        o["id"] = (const char*)p->id;
        o["type"] = JsonString(p->type, true);
        o["type_name"] = JsonString(p->typeName, true);
        o["ble"] = p->bleUse();
        o["running"] = p->enabled && !p->removed;
        if (isPending) o["pending"] = true;
        if (p->removed) o["removed"] = true;
        pluginConfigToJson(p, o["cfg"].to<JsonObject>());
    };
    FOR_EACH_PLUGIN(p) addPlugin(p, false);
    for (uint8_t i = 0; i < pendingCount(); i++) addPlugin(pendingAt(i), true);
    sendJson(request, doc);
}

// Field descriptions of one device type: /api/schema?type=<type>
static void handleGetSchema(AsyncWebServerRequest* request) {
    if (!auth(request)) return;
    if (!request->hasParam("type")) {
        sendError(request, 400, "type fehlt");
        return;
    }
    const String& type = request->getParam("type")->value();
    // fields() is a method: take any device of that type (running, removed or pending)
    Plugin* p = nullptr;
    FOR_EACH_PLUGIN(x) if (!p && type == x->type) p = x;
    for (uint8_t i = 0; !p && i < pendingCount(); i++) if (type == pendingAt(i)->type) p = pendingAt(i);
    if (!p) {
        sendError(request, 404, "Kein Gerät dieses Typs");
        return;
    }
    JsonDocument doc;
    doc["type"] = JsonString(p->type, true);
    pluginSchemaToJson(p, doc["fields"].to<JsonArray>());
    sendJson(request, doc);
}

// Body: {"core": {...}} or {"plugin": "<id>", "cfg": {...}}
static void handleSaveConfig(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
    static String body;
    static bool rejected = false;
    if (!collectBody(request, data, len, index, total, body, rejected)) return;

    JsonDocument doc;
    if (deserializeJson(doc, body)) {
        sendError(request, 400, "Invalid JSON");
        return;
    }
    bool restart = false;
    const char* err = nullptr;
    if (doc["core"].is<JsonObject>()) {
        err = coreConfigCheck(doc["core"].as<JsonObjectConst>(), restart);
    } else if (doc["enabled"].is<JsonObject>()) {
        // System tab, "Plugins": {"enabled": {"<plugin id>": true / false, ...}}
        JsonObjectConst want = doc["enabled"].as<JsonObjectConst>();
        for (JsonPairConst kv : want) {
            Plugin* p = pluginOrPendingById(kv.key().c_str());
            if (!p) { err = "Unbekanntes Plugin"; break; }
            if (!kv.value().is<bool>()) { err = "Ungültiger Wert"; break; }
        }
        // Connections after the change (plugins missing in the request keep their state)
        uint8_t links = 0;
        auto countLink = [&](Plugin* p) {
            bool on = want[p->id].is<bool>() ? want[p->id].as<bool>() : p->enabledNext;
            if (on && !p->removed && p->bleUse() == BLE_LINK) links++;
        };
        FOR_EACH_PLUGIN(p) countLink(p);
        for (uint8_t i = 0; i < pendingCount(); i++) countLink(pendingAt(i));
        if (!err && links > MAX_BLE_LINKS) err = "Höchstens 3 Geräte mit Bluetooth-Verbindung gleichzeitig";
    } else if (doc["add"].is<const char*>()) {
        // System tab, "+ Gerät hinzufügen": {"add": "<type>"}; the device starts switched on
        const PluginType* t = pluginType(doc["add"].as<const char*>());
        if (!t) err = "Unbekannter Gerätetyp";
        else if (registryCountNext() >= MAX_PLUGINS || pendingCount() >= MAX_PLUGINS)
            err = "Keine weiteren Geräte möglich (Höchstzahl erreicht)";
        else if (t->ble == BLE_LINK && registryLinksOn() >= MAX_BLE_LINKS)
            err = "Höchstens 3 Geräte mit Bluetooth-Verbindung gleichzeitig – erst ein anderes ausschalten";
        else if (registryFreeIndex(t) < 0) err = "Keine freie Nummer für diesen Typ";
    } else if (doc["remove"].is<const char*>()) {
        // System tab, "Entfernen": {"remove": "<plugin id>"}
        if (!pluginOrPendingById(doc["remove"].as<const char*>())) err = "Unbekanntes Plugin";
    } else if (doc["restore"].is<const char*>()) {
        // System tab, "Rückgängig" on a removed device (before the restart)
        Plugin* p = pluginById(doc["restore"].as<const char*>());
        if (!p || !p->removed) err = "Unbekanntes Plugin";
        else if (registryCountNext() >= MAX_PLUGINS) err = "Keine weiteren Geräte möglich (Höchstzahl erreicht)";
        else if (p->enabledNext && p->bleUse() == BLE_LINK && registryLinksOn() >= MAX_BLE_LINKS)
            err = "Höchstens 3 Geräte mit Bluetooth-Verbindung gleichzeitig";
    } else if (doc["plugin"].is<const char*>()) {
        Plugin* p = pluginOrPendingById(doc["plugin"].as<const char*>());
        JsonVariantConst en = doc["cfg"]["enabled"];
        if (!p || p->removed) err = "Unbekanntes Plugin";
        else if (en.is<bool>() && en.as<bool>() && !p->enabledNext && p->bleUse() == BLE_LINK &&
                 registryLinksOn(p) >= MAX_BLE_LINKS)
            err = "Höchstens 3 Geräte mit Bluetooth-Verbindung gleichzeitig";
        else {
            bool switched;   // a changed switch takes effect at the next restart (restart_needed)
            err = pluginConfigFromJson(p, doc["cfg"].as<JsonObjectConst>(), false, switched);
        }
    } else {
        err = "Nothing to save";
    }
    if (err) {
        sendError(request, 400, err);
        return;
    }

    bool busy = false;
    xSemaphoreTake(pendingLock, portMAX_DELAY);
    if (pendingConfig.length()) busy = true;
    else { pendingConfig = body; pendingRestart = restart; }
    xSemaphoreGive(pendingLock);
    if (busy) {
        sendError(request, 503, "Busy, try again");
        return;
    }
    // Only core settings restart right away; device changes report restart_needed in /api/config
    request->send(200, "application/json", restart ? "{\"status\":\"ok\",\"restart\":true}" : "{\"status\":\"ok\"}");
}

// Body: {"p": "<plugin id>", "k": "<key>", "v": "<value>"} - same keys / values as MQTT
static void handleCommand(AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
    static String body;
    static bool rejected = false;
    if (!collectBody(request, data, len, index, total, body, rejected)) return;

    JsonDocument doc;
    if (deserializeJson(doc, body) || !doc["p"].is<const char*>() || !doc["k"].is<const char*>()) {
        sendError(request, 400, "Invalid command");
        return;
    }
    WebCommand c;
    strlcpy(c.id, doc["p"].as<const char*>(), sizeof(c.id));
    strlcpy(c.key, doc["k"].as<const char*>(), sizeof(c.key));
    strlcpy(c.value, doc["v"] | "", sizeof(c.value));   // The web UI always sends strings
    if (xQueueSend(cmdQueue, &c, 0) != pdTRUE) {
        sendError(request, 503, "Busy, try again");
        return;
    }
    request->send(200, "application/json", "{\"status\":\"ok\"}");
}

// ============================================================
// Live data
// ============================================================

void buildLiveJson(JsonDocument& doc) {
    doc["rssi"] = coreData.rssi;
    doc["uptime"] = millis() / 1000;
    doc["heap"] = ESP.getFreeHeap();
    doc["heap_min"] = ESP.getMinFreeHeap();
    doc["heap_block"] = ESP.getMaxAllocHeap();
    if (registrySafeStart) doc["safe"] = true;
    doc["wifi_drops"] = coreData.wifi_drops;
    doc["wifi_reason"] = (const char*)coreData.wifi_reason;
    doc["wifi"] = getWiFiStateString();
    doc["mqtt"] = mqttIsConnected();
    if (bleActive()) {
        JsonObject b = doc["ble"].to<JsonObject>();
        b["adv"] = bleAdvCount();
        b["scanning"] = bleScanning();
    }
    JsonArray arr = doc["plugins"].to<JsonArray>();
    FOR_EACH_PLUGIN(p) {
        if (p->removed) continue;
        JsonObject o = arr.add<JsonObject>();
        o["id"] = (const char*)p->id;
        o["name"] = (const char*)p->name;
        o["type"] = p->type;
        o["enabled"] = p->enabled;
        if (p->enabled) p->live(o);
    }
}

static void wsSendLive() {
    JsonDocument doc;
    buildLiveJson(doc);
    String s;
    if (doc.overflowed()) {
        // Out of memory: a short note instead of a page without values
        s = "{\"oom\":true,\"heap\":" + String(ESP.getFreeHeap()) + "}";
    } else {
        serializeJson(doc, s);
    }
    ws.textAll(s);
}

static void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
                      AwsEventType type, void* arg, uint8_t* data, size_t len) {
    if (type == WS_EVT_CONNECT) wsSendNow = true;   // Built in loop(): plugins are not thread safe
}

// ============================================================
// Setup / loop
// ============================================================

void webserverInit() {
    pendingLock = xSemaphoreCreateMutex();
    cmdQueue = xQueueCreate(8, sizeof(WebCommand));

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
        if (settingsFsReady() && LittleFS.exists(WEB_FILE)) {
            AsyncWebServerResponse* response = request->beginResponse(LittleFS, WEB_FILE, "text/html");
            response->addHeader("Content-Encoding", "gzip");
            response->addHeader("Cache-Control", "no-cache");
            request->send(response);
        } else {
            request->send(200, "text/html",
                "<h1>" NODE_TITLE "</h1><p>Web page missing. Upload <code>data/index.html.gz</code> "
                "or a firmware (.bin):</p><form method=POST action=/api/update enctype=multipart/form-data>"
                "<input type=file name=f accept='.bin,.gz'> <button>Upload</button></form>");
        }
    });

    server.on("/api/config", HTTP_GET, handleGetConfig);
    server.on("/api/schema", HTTP_GET, handleGetSchema);
    server.on("/api/config", HTTP_POST, [](AsyncWebServerRequest* request) {}, NULL,
              [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
                  // Checked per chunk: the body handler runs before the request handler
                  if (!authOk(request)) {
                      if (index + len == total) request->requestAuthentication();
                      return;
                  }
                  handleSaveConfig(request, data, len, index, total);
              });
    server.on("/api/cmd", HTTP_POST, [](AsyncWebServerRequest* request) {}, NULL,
              [](AsyncWebServerRequest* request, uint8_t* data, size_t len, size_t index, size_t total) {
                  if (!authOk(request)) {
                      if (index + len == total) request->requestAuthentication();
                      return;
                  }
                  handleCommand(request, data, len, index, total);
              });

    // Firmware info for the update check in the browser, and the event log
    server.on("/api/system", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        JsonDocument d;
        JsonObject fw = d["fw"].to<JsonObject>();
        fwcheck::info(fw);
        fw["name"] = NODE_TITLE;   // about card: name and repo folder of this node
        fw["dir"] = NODE_DIR;
        fw["lang"] = UI_LANG;      // language of the page (vannode-i18n.js)
        mqttfb::json(d["mqttfb"].to<JsonObject>());
        evlog::json(d["log"].to<JsonArray>());
        d["up"] = millis() / 1000;
        clockset::json(d["clock"].to<JsonObject>());   // clock card (vannode-system.js)
        String out;
        serializeJson(d, out);
        request->send(200, "application/json", out);
    });

    // Set the clock without internet: /api/time?t=<unix seconds>[&m=1] (clockset.h)
    server.on("/api/time", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        if (!request->hasParam("t")) {
            sendError(request, 400, "t fehlt");
            return;
        }
        int64_t t = atoll(request->getParam("t")->value().c_str());
        bool manual = request->hasParam("m") && request->getParam("m")->value() == "1";
        if (!clockset::set(t, manual)) {
            sendError(request, 400, "Ungültige Zeit");
            return;
        }
        request->send(200, "application/json", "{\"ok\":true}");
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
            restartRequested = true;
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
                    upFile = settingsFsReady() ? LittleFS.open(upLang ? langfile::TMP : WEB_TMP, "w") : File();
                    if (!upFile) upFailed = true;
                } else {
                    fwcheck::begin(request->contentLength(), request->hasParam("force"));
                }
            }
            if (!upAuthorized) return;
            // No BLE scan while the file comes in: WiFi and BLE share the radio (ble.h)
            bleUploadHold(!final);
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

    server.on("/api/restart", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        evlog::add("Neustart über die Web-Oberfläche");
        request->send(200, "application/json", "{\"status\":\"restarting\"}");
        restartRequested = true;   // Do not block the async web task
    });

    server.on("/api/factory", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        evlog::add("Werkseinstellungen über die Web-Oberfläche");
        request->send(200, "application/json", "{\"status\":\"restarting\"}");
        factoryRequested = true;
    });

    // Nearby BLE devices (for picking device addresses in the web UI)
    // Device log as a text file (device page, "Log herunterladen"). The web UI sets the
    // file name (device name + date) and puts the live values in front.
    server.on("/api/log", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        if (!request->hasParam("id")) {
            sendError(request, 400, "id fehlt");
            return;
        }
        Plugin* p = pluginById(request->getParam("id")->value().c_str());
        if (!p) {
            sendError(request, 404, "Unbekanntes Plugin");
            return;
        }
        unsigned long up = millis() / 1000;
        char head[256];
        snprintf(head, sizeof(head),
                 "# %s (%s, ID %s)\n# Firmware %s, uptime %lu:%02lu:%02lu, free heap %u bytes\n"
                 "# Time stamps below: uptime h:mm:ss.mmm\n\n",
                 p->name, p->typeName, p->id, FW_VERSION, up / 3600, (up / 60) % 60, up % 60,
                 (unsigned)ESP.getFreeHeap());
        String out;
        out.reserve(DEVLOG_SIZE + sizeof(head));
        out += head;
        if (!devlogGet(p->id, out)) out += "(keine Eintr\xC3\xA4ge seit dem letzten Neustart)\n";
        AsyncWebServerResponse* r = request->beginResponse(200, "text/plain; charset=utf-8", out);
        r->addHeader("Cache-Control", "no-store");
        request->send(r);
    });
    server.on("/api/log/clear", HTTP_POST, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        if (!request->hasParam("id")) {
            sendError(request, 400, "id fehlt");
            return;
        }
        devlogClear(request->getParam("id")->value().c_str());
        request->send(200, "application/json", "{\"ok\":true}");
    });

    server.on("/api/scan", HTTP_GET, [](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        JsonDocument doc;
        doc["active"] = bleActive();
        bleFillSeenList(doc["devices"].to<JsonArray>());
        sendJson(request, doc);
    });
}

void webserverStart() {
    server.begin();
    Serial.println("[Web] Server started on port 80");
}

static void applyPendingConfig() {
    String body;
    bool restart = false;
    xSemaphoreTake(pendingLock, portMAX_DELAY);
    body = pendingConfig;
    restart = pendingRestart;
    pendingConfig = "";
    xSemaphoreGive(pendingLock);
    if (!body.length()) return;

    JsonDocument doc;
    if (deserializeJson(doc, body)) return;
    if (doc["core"].is<JsonObject>()) {
        JsonObjectConst core = doc["core"].as<JsonObjectConst>();
        // WiFi change while connected: keep the working values as fallback (safeguard.h)
        if (isConnected()) {
            const char* newSsid = core["wifi_ssid"].is<const char*>() ? core["wifi_ssid"].as<const char*>() : config.wifi_ssid;
            const char* newPass = config.wifi_pass;
            if (core["wifi_pass"].is<const char*>() && core["wifi_pass"].as<const char*>()[0]) newPass = core["wifi_pass"].as<const char*>();
            if (strcmp(newSsid, config.wifi_ssid) != 0 || strcmp(newPass, config.wifi_pass) != 0) {
                guard::wifiTrialStart(config.wifi_ssid, config.wifi_pass);
            }
        }
        coreConfigApply(core);
        evlog::add("Einstellungen gespeichert");
        Serial.println("[Web] Core settings changed");
    } else if (doc["enabled"].is<JsonObject>()) {
        // Saved now, takes effect after the restart (plugins are only started at boot)
        for (JsonPairConst kv : doc["enabled"].as<JsonObjectConst>()) {
            Plugin* p = pluginOrPendingById(kv.key().c_str());
            if (p && kv.value().is<bool>()) p->enabledNext = kv.value().as<bool>();
        }
        evlog::add("Plugin-Auswahl geändert");
        Serial.println("[Web] Plugin selection changed");
    } else if (doc["add"].is<const char*>()) {
        // Saved now, the device starts with the next restart
        const PluginType* t = pluginType(doc["add"].as<const char*>());
        int8_t index = t ? registryFreeIndex(t) : -1;
        Plugin* p = index >= 0 ? registryNew(t, (uint8_t)index) : nullptr;
        if (!p) return;
        p->enabledNext = true;
        if (!registryAddPending(p)) {
            delete p;
            return;
        }
        evlog::add("Gerät %s hinzugefügt", p->id);
        Serial.printf("[Web] Device %s added\n", p->id);
    } else if (doc["remove"].is<const char*>()) {
        const char* id = doc["remove"].as<const char*>();
        if (registryDropPending(id)) {
            Serial.printf("[Web] Pending device %s dropped\n", id);
        } else {
            Plugin* p = pluginById(id);
            if (!p) return;
            p->removed = true;   // stops publishing now, gone after the restart
            mqttForget(p);
            evlog::add("Gerät %s entfernt", p->id);
            Serial.printf("[Web] Device %s removed\n", p->id);
        }
    } else if (doc["restore"].is<const char*>()) {
        Plugin* p = pluginById(doc["restore"].as<const char*>());
        if (!p) return;
        p->removed = false;
        mqttRequestDiscovery();
        Serial.printf("[Web] Device %s kept\n", p->id);
    } else {
        Plugin* p = pluginOrPendingById(doc["plugin"] | "");
        if (!p) return;
        bool r;
        pluginConfigFromJson(p, doc["cfg"].as<JsonObjectConst>(), true, r);
        if (p->enabled && !p->removed) p->onConfigChanged();   // pending ones are not running yet
        evlog::add("Einstellungen von %s gespeichert", p->id);
        Serial.printf("[Web] Settings of %s changed\n", p->id);
        mqttRequestDiscovery();   // Name / entities may have changed
    }
    saveConfig();
    if (restart) {
        Serial.println("[Web] Restart for the new settings");
        restartPending = true;
        restartAt = millis() + 1000;
    }
}

void webserverLoop() {
    ws.cleanupClients(2);

    applyPendingConfig();

    WebCommand c;
    while (cmdQueue && xQueueReceive(cmdQueue, &c, 0) == pdTRUE) {
        Plugin* p = pluginById(c.id);
        if (p && p->enabled && !p->removed) {
            Serial.printf("[Web] Command %s/%s = %s\n", c.id, c.key, c.value);
            p->command(c.key, c.value);
            wsSendNow = true;
        }
    }

    if (factoryRequested) {
        factoryRequested = false;
        settingsFactoryReset();
        sso::clear();
        restartPending = true;
        restartAt = millis() + 500;
    }
    if (restartRequested) {
        restartRequested = false;
        restartPending = true;
        restartAt = millis() + 1000;
    }
    // Deferred restart: the HTTP response can be sent before the chip resets
    if (restartPending && (long)(millis() - restartAt) >= 0) {
        guard::plannedRestart();   // intended: no crash for the update probation
        ESP.restart();
    }

    if (wsSendNow || millis() - lastWsUpdate > WS_UPDATE_MS) {
        wsSendNow = false;
        lastWsUpdate = millis();
        if (ws.count() > 0) wsSendLive();
    }
}
