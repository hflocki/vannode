// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Shared source – edit only in firmware/_common, then run tools/common/sync_common.py
#include "fwpull.h"
#include "fwcheck.h"
#include "safeguard.h"
#include "evlog.h"
#include <ArduinoJson.h>
#include <LittleFS.h>

#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#else
#include <WiFi.h>
#include <HTTPClient.h>
#endif
#if defined(ESP8266)
#include <Updater.h>
#else
#include <Update.h>
#endif

namespace {

const uint32_t TIMEOUT_MS = 15000;      // no data for this long: give up
const uint32_t RESTART_DELAY_MS = 2500; // time to publish the result before the restart

fwpull::BlockFn blocker = nullptr;
const char* webFile = "/index.html.gz";

enum State { ST_IDLE, ST_PENDING, ST_LOADING, ST_DONE, ST_FAILED };   // prefixed: PENDING etc. clash with the ESP8266 SDK
State state = ST_IDLE;
bool stateChanged = false;
String binUrl, webUrl, err, binName;
String langUrl;                       // language file in the language of the stored one, "" = none
const char* const LANG_PATH = "/lang.json.gz";   // as langfile::PATH
const char* const LANG_CODE = "/lang.code";
uint32_t kb = 0;
uint32_t restartAt = 0;
uint32_t started = 0;   // LOADING announced at this time, the download follows shortly after

void setState(State s, const String& why = "") {
    state = s;
    err = why;
    stateChanged = true;
}

// http://<private IPv4>[:port]/path - nothing else
bool urlOk(const String& u) {
    if (!u.startsWith("http://")) return false;
    if (u.length() > 200) return false;
    int hostEnd = u.indexOf('/', 7);
    if (hostEnd < 0) return false;
    String host = u.substring(7, hostEnd);
    int colon = host.indexOf(':');
    if (colon >= 0) host = host.substring(0, colon);
    IPAddress ip;
    if (!ip.fromString(host)) return false;   // names are not accepted
    uint8_t a = ip[0], b = ip[1];
    return a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168) ||
           (a == 100 && b >= 64 && b <= 127);
}

String fileName(const String& u) {
    int s = u.lastIndexOf('/');
    return s >= 0 ? u.substring(s + 1) : u;
}

// Streams the body of url into sink(data, len, final). Returns "" or the error text.
template <typename Sink>
String download(const String& url, int& total, Sink sink) {
    WiFiClient client;
    HTTPClient http;
    http.setTimeout(TIMEOUT_MS);
    if (!http.begin(client, url)) return "URL ungültig";
    int code = http.GET();
    if (code != HTTP_CODE_OK) {
        http.end();
        return code < 0 ? String("Server nicht erreichbar (") + code + ")" : String("HTTP ") + code;
    }
    total = http.getSize();
    if (total <= 0) { http.end(); return "Größe unbekannt"; }
    auto* s = http.getStreamPtr();
    static uint8_t buf[1024];
    int got = 0;
    uint32_t lastData = millis();
    while (got < total) {
        size_t avail = s->available();
        if (!avail) {
            if (!http.connected() || millis() - lastData > TIMEOUT_MS) { http.end(); return "Verbindung abgebrochen"; }
            delay(2);
            continue;
        }
        int n = s->readBytes(buf, avail < sizeof(buf) ? avail : sizeof(buf));
        if (n <= 0) continue;
        got += n;
        lastData = millis();
        String e = sink(buf, (size_t)n, got >= total);
        if (e.length()) { http.end(); return e; }
        yield();
    }
    http.end();
    return "";
}

void run() {
    evlog::add("Update vom Server: %s", binName.c_str());

    // 1. firmware: checked and written by fwcheck, activated only when complete and valid
    int total = 0;
    bool begun = false;
    String e = download(binUrl, total, [&](const uint8_t* d, size_t n, bool final) -> String {
        if (!begun) { fwcheck::begin((size_t)total, false); begun = true; }
        fwcheck::chunk(d, n, final);
        if (final && !fwcheck::ok()) return fwcheck::error();
        return "";
    });
    if (!e.length() && !(begun && fwcheck::ok())) e = fwcheck::error();
    if (e.length()) {
        // download broken off: never finish (= activate) a partial image, throw it away
#if defined(ESP8266)
        if (begun && !fwcheck::ok()) Update.end(false);
#else
        if (begun && !fwcheck::ok()) Update.abort();
#endif
        evlog::add("Update vom Server fehlgeschlagen: %s", e.c_str());
        setState(ST_FAILED, e);
        return;
    }
    kb = (uint32_t)total / 1024;
    guard::otaDone();

    // 2. web page (optional): a failure keeps the old page, the firmware stays installed
    if (webUrl.length() && webFile) {
        String tmp = String(webFile) + ".tmp";
        File f = LittleFS.open(tmp, "w");
        if (!f) {
            evlog::add("Web-Oberfläche nicht geladen: LittleFS nicht bereit");
        } else {
            int wtotal = 0;
            String we = download(webUrl, wtotal, [&](const uint8_t* d, size_t n, bool) -> String {
                return f.write(d, n) == n ? "" : "LittleFS voll";
            });
            f.close();
            if (we.length()) {
                LittleFS.remove(tmp);
                evlog::add("Web-Oberfläche nicht geladen: %s", we.c_str());
            } else {
                LittleFS.remove(webFile);
                LittleFS.rename(tmp, webFile);
                evlog::add("Web-Oberfläche ersetzt (%u kB)", (unsigned)(wtotal / 1024));
            }
        }
    }
    // 3. language file (optional): only if the device has one, in the same language
    if (langUrl.length() && webFile && LittleFS.exists(LANG_PATH)) {
        String tmp = String(LANG_PATH) + ".tmp";
        File f = LittleFS.open(tmp, "w");
        if (f) {
            int ltotal = 0;
            String le = download(langUrl, ltotal, [&](const uint8_t* d, size_t n, bool) -> String {
                return f.write(d, n) == n ? "" : "LittleFS voll";
            });
            f.close();
            if (le.length()) {
                LittleFS.remove(tmp);
                evlog::add("Sprachdatei nicht geladen: %s", le.c_str());
            } else {
                LittleFS.remove(LANG_PATH);
                LittleFS.rename(tmp, LANG_PATH);
                evlog::add("Sprachdatei ersetzt");
            }
        }
    }
    setState(ST_DONE);
    restartAt = millis() + RESTART_DELAY_MS;
}

// Validates the command and takes over the URLs. Returns "" or the reason.
String check(const char* payload, unsigned len) {
    JsonDocument doc;
    if (deserializeJson(doc, payload, len)) return "kein JSON";
    String b = doc["bin"] | "";
    String w = doc["web"] | "";
    if (!urlOk(b)) return "bin: nur http:// an eine lokale IP-Adresse";
    if (w.length() && !urlOk(w)) return "web: nur http:// an eine lokale IP-Adresse";
    if (!fileName(b).endsWith(".bin")) return "bin: keine .bin-Datei";
    if (blocker) {
        const char* why = blocker();
        if (why) return why;
    }
    // language: the code of the stored language file, "en" for files from before /lang.code
    String code = "en";
    if (webFile) {
        File cf = LittleFS.open(LANG_CODE, "r");
        if (cf) { code = cf.readString(); code.trim(); cf.close(); }
    }
    String l = doc["lang"][code] | "";
    if (l.length() && !urlOk(l)) return "lang: nur http:// an eine lokale IP-Adresse";
    binUrl = b;
    webUrl = w;
    langUrl = l;
    binName = fileName(b);
    return "";
}

} // namespace

namespace fwpull {

void setBlocker(BlockFn fn) { blocker = fn; }
void setWebFile(const char* path) { webFile = path; }

void noteLangUpload(const String& fileName) {
    // <device>-node-lang-<xx>-v<version>.json.gz
    int i = fileName.indexOf("-lang-");
    if (i < 0) return;
    int e = fileName.indexOf('-', i + 6);
    String code = e > i + 6 ? fileName.substring(i + 6, e) : String("");
    if (code.length() < 2 || code.length() > 5) return;
    File f = LittleFS.open(LANG_CODE, "w");
    if (f) { f.print(code); f.close(); }
}

String request(const char* payload, unsigned len) {
    if (state == ST_PENDING || state == ST_LOADING || state == ST_DONE) return "Update läuft schon";
    String why = check(payload, len);
    if (why.length()) { setState(ST_FAILED, why); return why; }
    kb = 0;
    setState(ST_PENDING);
    return "";
}

void loop() {
    if (state == ST_PENDING) {
        // check again right before the start: the device may have become busy
        const char* why = blocker ? blocker() : nullptr;
        if (why) setState(ST_FAILED, why);
        else setState(ST_LOADING);   // published by the next MQTT loop, the download starts after it
    } else if (state == ST_LOADING) {
        if (!started) { started = millis() | 1; return; }
        if (millis() - started < 300) return;
        run();
        started = 0;
    } else if (state == ST_DONE && (long)(millis() - restartAt) >= 0) {
        guard::plannedRestart();
        ESP.restart();
    }
}

bool busy() { return state == ST_PENDING || state == ST_LOADING || state == ST_DONE; }

bool changed() {
    bool c = stateChanged;
    stateChanged = false;
    return c;
}

String json() {
    static const char* NAMES[] = {"idle", "loading", "loading", "done", "error"};
    JsonDocument d;
    d["state"] = NAMES[state];
    if (state == ST_FAILED) d["error"] = err;
    if (binName.length()) d["bin"] = binName;
    if (kb) d["kb"] = kb;
    String out;
    serializeJson(d, out);
    return out;
}

} // namespace fwpull
