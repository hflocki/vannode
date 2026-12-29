// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Shared source – edit only in firmware/_common, then run tools/common/sync_common.py

#include "sso.h"

#include <Preferences.h>
#include <esp_random.h>
#include <esp_timer.h>
#include <mbedtls/md.h>

// Everything here runs in the web server task, only enabled() and clear() are called from
// other tasks as well: they never touch the strings.
namespace {

const char* const NS = "vnsso";
const uint32_t NONCE_S = 120;            // time for the way through the display (its login included)
const uint32_t SESSION_S = 12 * 3600;    // without any request
const int SLOTS = 4;
const size_t KEY_MIN = 16, KEY_MAX = 64;

struct Slot { char id[33]; uint32_t at; };
Slot nonces[SLOTS], sessions[SLOTS];
String key, login;
volatile bool on = false;

uint32_t nowS() { return (uint32_t)(esp_timer_get_time() / 1000000LL); }

bool loadKey() {
    Preferences p;
    if (p.begin(NS, true)) {
        key = p.getString("key", "");
        p.end();
    }
    on = key.length() >= KEY_MIN;
    return true;
}

void ready() { static const bool loaded = loadKey(); (void)loaded; }   // once, safe with two tasks

// New random id in a free, else in the oldest slot
String issue(Slot* s, uint32_t ttl) {
    int best = 0;
    for (int i = 0; i < SLOTS; i++) {
        if (s[i].id[0] && nowS() - s[i].at > ttl) s[i].id[0] = '\0';
        if (!s[i].id[0]) { best = i; break; }
        if (s[i].at < s[best].at) best = i;
    }
    for (int i = 0; i < 4; i++) snprintf(s[best].id + 8 * i, 9, "%08lx", (unsigned long)esp_random());
    s[best].at = nowS();
    return s[best].id;
}

bool same(const char* a, const char* b, size_t n) {   // constant time
    uint8_t d = 0;
    for (size_t i = 0; i < n; i++) d |= (uint8_t)(a[i] ^ b[i]);
    return d == 0;
}

Slot* find(Slot* s, const String& id, uint32_t ttl) {
    if (id.length() != 32) return nullptr;
    for (int i = 0; i < SLOTS; i++) {
        if (!s[i].id[0]) continue;
        if (nowS() - s[i].at > ttl) { s[i].id[0] = '\0'; continue; }
        if (same(s[i].id, id.c_str(), 32)) return &s[i];
    }
    return nullptr;
}

bool isHex(const String& s, size_t n) {
    if (s.length() != n) return false;
    for (size_t i = 0; i < n; i++) if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    return true;
}

// Only back into the own network: private or Tailscale IPv4 address, or a local name. Optional port.
bool localHost(const String& h) {
    if (h.isEmpty() || h.length() > 80) return false;
    for (size_t i = 0; i < h.length(); i++) {
        char c = h[i];
        if (!isalnum((unsigned char)c) && c != '.' && c != '-' && c != ':') return false;
    }
    int colon = h.indexOf(':');
    String host = colon < 0 ? h : h.substring(0, colon);
    if (colon >= 0) {
        String port = h.substring(colon + 1);
        if (port.isEmpty() || port.length() > 5) return false;
        for (size_t i = 0; i < port.length(); i++) if (!isdigit((unsigned char)port[i])) return false;
    }
    host.toLowerCase();
    IPAddress a;
    if (a.fromString(host)) {
        return a[0] == 10 || (a[0] == 192 && a[1] == 168) || (a[0] == 172 && (a[1] & 0xF0) == 16) ||
               (a[0] == 100 && (a[1] & 0xC0) == 64);
    }
    // Browsers read names like "1.2", "134744072" or "0x8080808" as an address as well
    if (!isalpha((unsigned char)host[host.lastIndexOf('.') + 1])) return false;
    return host.indexOf('.') < 0 || host.endsWith(".local") || host.endsWith(".lan") || host.endsWith(".ts.net");
}

}  // namespace

namespace sso {

bool enabled() { ready(); return on; }

String setKey(const String& k) {
    ready();
    if (k.length() && (k.length() < KEY_MIN || k.length() > KEY_MAX)) return "Der Schlüssel braucht 16 bis 64 Zeichen";
    for (size_t i = 0; i < k.length(); i++)
        if (k[i] <= ' ' || k[i] > '~') return "Nur Buchstaben, Ziffern und Satzzeichen, keine Leerzeichen oder Umlaute";
    Preferences p;
    if (!p.begin(NS, false)) return "Nicht gespeichert";
    bool ok = k.length() ? p.putString("key", k) == k.length() : (!p.isKey("key") || p.remove("key"));
    p.end();
    if (!ok) return "Nicht gespeichert";
    key = k;
    on = k.length() > 0;
    memset(nonces, 0, sizeof(nonces));
    memset(sessions, 0, sizeof(sessions));
    return "";
}

void clear() {
    ready();
    on = false;
    Preferences p;
    if (p.begin(NS, false)) { p.clear(); p.end(); }
}

String sign(const String& ip, const String& nonce) {
    if (!enabled() || !isHex(nonce, 32)) return "";
    String msg = "vannode-sso|" + ip + "|" + nonce;
    uint8_t mac[32];
    if (mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), (const uint8_t*)key.c_str(), key.length(),
                        (const uint8_t*)msg.c_str(), msg.length(), mac) != 0) return "";
    char hex[65];
    for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", mac[i]);
    return hex;
}

String challengeUrl(const String& display, const String& id) {
    if (!enabled() || !localHost(display) || id.isEmpty() || id.length() > 32) return "";
    for (size_t i = 0; i < id.length(); i++)
        if (!isalnum((unsigned char)id[i]) && id[i] != '-' && id[i] != '_') return "";
    return "http://" + display + "/sso?id=" + id + "&n=" + issue(nonces, NONCE_S);
}

String redeem(const String& ip, const String& nonce, const String& sig) {
    if (!enabled() || !isHex(sig, 64)) return "";
    Slot* n = find(nonces, nonce, NONCE_S);
    if (!n) return "";
    n->id[0] = '\0';   // valid once, also after a wrong signature
    String want = sign(ip, nonce);
    if (want.length() != 64 || !same(want.c_str(), sig.c_str(), 64)) return "";
    return issue(sessions, SESSION_S);
}

String cookie(const String& session) { return "vnsid=" + session + "; Path=/; HttpOnly; SameSite=Lax"; }

bool sessionOk(const String& cookies, const String& user, const String& pass) {
    if (!enabled()) return false;
    String l = user + "\n" + pass;
    if (l != login) {
        if (login.length()) memset(sessions, 0, sizeof(sessions));
        login = l;
    }
    int i = cookies.indexOf("vnsid=");
    if (i < 0 || (i > 0 && cookies[i - 1] != ' ' && cookies[i - 1] != ';')) return false;
    Slot* s = find(sessions, cookies.substring(i + 6, i + 38), SESSION_S);
    if (s) s->at = nowS();
    return s != nullptr;
}

}  // namespace sso
