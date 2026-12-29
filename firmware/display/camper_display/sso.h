// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Shared source – edit only in firmware/_common, then run tools/common/sync_common.py
//
// "Einmal anmelden": the display opens the web page of a node without a second login. Display and
// nodes share a key (entered once per device, own NVS area, never sent back, not in MQTT, not in
// the backup). Without a key everything stays as before. The browser carries the messages:
//   1. link on the display page      http://<node>/sso?d=<display>&id=<node id>
//   2. node: one-time number      -> http://<display>/sso?id=<node id>&n=<number>
//   3. display, after its own login: signs number + address of the node (HMAC-SHA256)
//                                 -> http://<node>/sso?n=<number>&s=<signature>
//   4. node checks the signature, sets a session cookie -> /
// A number is valid once and for 2 minutes. The address is part of the signature, so a signature
// for one node is useless at any other address. Any failure ends at the normal login.
// Routes for the async web server: ssoweb.h.
#ifndef SSO_H
#define SSO_H

#include <Arduino.h>

namespace sso {

bool enabled();                        // a key is stored
String setKey(const String& key);      // "" = remove; returns an error text or ""
void clear();                          // factory reset

// Display
String sign(const String& ip, const String& nonce);   // "" = no key or not a number of ours

// Node
String challengeUrl(const String& display, const String& id);   // step 2, "" = refused
String redeem(const String& ip, const String& nonce, const String& sig);   // step 4: session id or ""
String cookie(const String& session);  // value of the Set-Cookie header
bool sessionOk(const String& cookieHeader, const String& user, const String& pass);   // a new login ends all sessions

}  // namespace sso

#endif  // SSO_H
