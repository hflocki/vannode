// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Shared source – edit only in firmware/_common, then run tools/common/sync_common.py
//
// Update pulled from a local server (the display): the device gets a command
//   <prefix>/cmd/update   {"bin":"http://192.168.8.20/fw/tanklevel-node-esp32c3-v1.14.2.bin",
//                          "web":"http://192.168.8.20/fw/tanklevel-node-web-v1.14.2.html.gz"}
//                          "lang":{"en":"http://192.168.8.20/fw/tanklevel-node-lang-en-v1.14.2.json.gz"}}
// ("web" and "lang" are optional), downloads the firmware over plain HTTP and checks and writes it with
// fwcheck exactly like an upload in the browser (device id, chip, size). Then the web page
// is replaced, and the language file if the device has one (langfile.h): the code of the stored
// file is in /lang.code (written on upload), "en" if missing. The device restarts; safeguard rolls a crash loop back.
// Only http:// to a private IPv4 address (LAN, Tailscale 100.64/10) is accepted, never a name
// or the internet. One update at a time; a device can refuse while busy (setBlocker()).
// The manual upload in the browser stays unchanged.
#ifndef FWPULL_H
#define FWPULL_H

#include <Arduino.h>

namespace fwpull {

// Reason text (German) while an update is not allowed, nullptr if it is
typedef const char* (*BlockFn)();
void setBlocker(BlockFn fn);

// Path of the web page in LittleFS (default "/index.html.gz"); nullptr = device has no page file
// (then the language file is skipped as well)
void setWebFile(const char* path);

// Remember the language of an uploaded language file (call from the upload handler with the
// file name, e.g. "temp-node-lang-en-v1.9.2.json.gz"), so a later update brings the same language
void noteLangUpload(const String& fileName);

// Command payload (JSON). Returns "" if accepted, otherwise the reason (German).
String request(const char* payload, unsigned len);

// Call from loop(). Does the download when one is pending (blocks while it runs) and
// restarts the device a moment after a successful firmware update.
void loop();

bool busy();

// State for MQTT: true once per change; json() = {"state":"idle|loading|done|error",
// "error":"...","bin":"<file>","kb":123}. Publish it to <prefix>/update (not retained).
bool changed();
String json();

} // namespace fwpull

#endif // FWPULL_H
