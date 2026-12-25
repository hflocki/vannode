// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>
#include <vector>

// Update hub for the other nodes. The display never flashes anything by itself:
//  1. check   newest version of every device from the GitHub tags (<device>-v<x.y.z>),
//             on request or hourly (settings.fwAuto, only with internet)
//  2. fetch   "Update holen": the .bin for device + board (and the web page, if the release
//             has one) into the FAT partition of the display (/fw/...)
//  3. start   "Update starten": <root>/<id>/cmd/update {"bin":"http://<display>/fw/...","web":...};
//             the node downloads it (fwpull in the node), checks it, flashes and restarts.
//             Progress from <root>/<id>/update, success when <root>/<id>/info shows the version.
// One job at a time. Nodes without fwpull do not answer: shown as "unterstützt das nicht".
namespace fwhub {

void begin();                          // mounts the FAT partition (formats it on first use)
void loop();                           // hourly check, timeouts
std::vector<String> topics();          // <root>/+/update
bool onMessage(const char* topic, const char* payload, unsigned int len);
// Web page actions, "" = accepted, else German reason
String check();
String fetch(const String& id, const String& ver = "");   // ver: newest version the page knows (fallback)
String start(const String& id);
String remove(const String& id);
void served(const String& file, size_t bytes);   // /fw/ handler: bytes of <file> sent to a node
void json(JsonObject o);               // {"busy","chk","msg","rel":{id:ver},"jobs":{id:{st,ver,file,kb,err}}}
bool ready();                          // FAT partition mounted
const char* fsRoot();                  // "/fw"
// Text files on the micro SD card in /vannode (also used by rutos.*); false = no card, no slot or an error
bool sdAppend(const char* name, const char* header, const String& line);   // header for a new file
bool sdRead(const char* name, String& out, size_t maxLen);                 // at most the last maxLen bytes
String fwName(const String& id);       // device id of the release: roadbuddy -> pocket

}  // namespace fwhub
