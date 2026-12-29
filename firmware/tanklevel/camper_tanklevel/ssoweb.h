// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Shared source – edit only in firmware/_common, then run tools/common/sync_common.py
//
// "Einmal anmelden" (sso.h) for the async web server.
//   GET  /api/sso          {"set":true|false}, never the key itself
//   POST /api/sso          key=<16..64 characters>, empty = remove
//   GET  /sso              nodes only: one-time number, then session cookie (see sso.h)
#ifndef SSOWEB_H
#define SSOWEB_H

#include <ESPAsyncWebServer.h>
#include "sso.h"

namespace ssoweb {

inline String arg(AsyncWebServerRequest* r, const char* name, bool post = false) {
    return r->hasParam(name, post) ? r->getParam(name, post)->value() : String();
}

inline void go(AsyncWebServerRequest* r, const String& url, const String& cookie = "") {
    AsyncWebServerResponse* res = r->beginResponse(302, "text/plain", "");
    res->addHeader("Location", url);
    res->addHeader("Cache-Control", "no-store");
    if (cookie.length()) res->addHeader("Set-Cookie", cookie);
    r->send(res);
}

// Session cookie of this request; user and pass: the current web login
inline bool ok(AsyncWebServerRequest* r, const String& user, const String& pass) {
    return sso::enabled() && r->hasHeader("Cookie") && sso::sessionOk(r->header("Cookie"), user, pass);
}

// Key of this device; auth(request) checks the web login like the other routes
inline void keyRoutes(AsyncWebServer& server, bool (*auth)(AsyncWebServerRequest*)) {
    server.on("/api/sso", HTTP_GET, [auth](AsyncWebServerRequest* r) {
        if (!auth(r)) return;
        r->send(200, "application/json", sso::enabled() ? "{\"set\":true}" : "{\"set\":false}");
    });
    server.on("/api/sso", HTTP_POST, [auth](AsyncWebServerRequest* r) {
        if (!auth(r)) return;
        // Only the own page can send this header, a foreign page in the same browser cannot
        String err = !r->hasHeader("X-VanNode") || !r->hasParam("key", true) ? String("Ungültige Anfrage")
                                                                             : sso::setKey(arg(r, "key", true));
        if (err.length()) r->send(400, "application/json", "{\"error\":\"" + err + "\"}");
        else r->send(200, "application/json", "{\"ok\":true}");
    });
}

inline void nodeRoutes(AsyncWebServer& server, bool (*auth)(AsyncWebServerRequest*)) {
    keyRoutes(server, auth);
    server.on("/sso", HTTP_GET, [](AsyncWebServerRequest* r) {
        if (r->hasParam("s")) {
            String sid = sso::redeem(r->client()->localIP().toString(), arg(r, "n"), arg(r, "s"));
            go(r, "/", sid.length() ? sso::cookie(sid) : String());
            return;
        }
        String url = sso::challengeUrl(arg(r, "d"), arg(r, "id"));
        go(r, url.length() ? url : String("/"));
    });
}

}  // namespace ssoweb

#endif  // SSOWEB_H
