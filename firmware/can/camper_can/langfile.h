// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Shared source – edit only in firmware/_common, then run tools/common/sync_common.py
//
// Language file of the device page. The page in LittleFS is German; a language file
// (<device>-node-lang-<xx>-v<version>.json.gz from the release, built by tools/web/pack_lang.py)
// can be uploaded next to it on the update card. The page (vannode-i18n.js) loads it from
// GET /lang.json and translates in the browser. The upload handler of the device stores
// every "*.json.gz" as /lang.json.gz instead of replacing the page (langfile::is / PATH / TMP).
//   GET  /lang.json        the stored file (gzip), 404 if there is none
//   POST /api/lang_clear   delete it (page is German again)
// Only this one file is served: the rest of LittleFS (config.json) stays private.
#ifndef LANGFILE_H
#define LANGFILE_H

#include <Arduino.h>
#include <ESPAsyncWebServer.h>
#include <LittleFS.h>

namespace langfile {

static const char* const PATH = "/lang.json.gz";
static const char* const TMP = "/lang.json.gz.tmp";

// File name (lower case) of an upload: language file instead of the web page
inline bool is(const String& lowerName) {
    return lowerName.endsWith(".json.gz");
}

// Registers GET /lang.json and POST /api/lang_clear; auth(request) checks the web login
// (and asks for it) like the other routes of the device.
inline void routes(AsyncWebServer& server, bool (*auth)(AsyncWebServerRequest*)) {
    server.on("/lang.json", HTTP_GET, [auth](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        if (!LittleFS.exists(PATH)) { request->send(404, "text/plain", "no language file"); return; }
        AsyncWebServerResponse* r = request->beginResponse(LittleFS, PATH, "application/json");
        r->addHeader("Content-Encoding", "gzip");
        r->addHeader("Cache-Control", "no-cache");
        request->send(r);
    });
    server.on("/api/lang_clear", HTTP_POST, [auth](AsyncWebServerRequest* request) {
        if (!auth(request)) return;
        LittleFS.remove(PATH);
        request->send(200, "application/json", "{\"status\":\"ok\"}");
    });
}

}  // namespace langfile

#endif  // LANGFILE_H
