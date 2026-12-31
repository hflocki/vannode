// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Shared source – edit only in firmware/_common, then run tools/common/sync_common.py
#include "fw_config.h"   // FW_DEVICE, FW_VERSION
#include "fwcheck.h"
#include "evlog.h"
#include <algorithm>
#include <string>

// Read every flash sector back while an upload is written and program wrong bits again
// (opt-in in config.h, costs about 4 kB of heap during the update). ESP32 only.
#ifndef FW_VERIFY_FLASH
#define FW_VERIFY_FLASH 0
#endif
#if !defined(ESP32)
#undef FW_VERIFY_FLASH
#define FW_VERIFY_FLASH 0
#endif

#ifndef FW_DEVICE
#error "fwcheck needs FW_DEVICE in config.h (short device id, e.g. \"maxxfan\")"
#endif

#if defined(ESP32)
#include <Update.h>
#include <esp_ota_ops.h>
#include <sdkconfig.h>
#define FW_TARGET CONFIG_IDF_TARGET
#define FW_CHIP_ID ((int)CONFIG_IDF_FIRMWARE_CHIP_ID)
#define FW_UPDATE_ERROR() String(Update.errorString())
#elif defined(ESP8266)
#include <Updater.h>
#define FW_TARGET "esp8266"
#define FW_CHIP_ID (-1)   // ESP8266 images have no chip id in the header
#define FW_UPDATE_ERROR() Update.getErrorString()
#endif

#if defined(FW_TARGET)

// Added to "wrong chip" errors: which release file fits this device
#define HW_HINT " \xE2\x80\x93 passende Datei: \xE2\x80\xA6-node-" FW_HW "-v\xE2\x80\xA6.bin"

// The marker. Referenced by id(), so the linker keeps it in the image.
static const char FW_ID[] = "CAMPER-FW:" FW_DEVICE ":" FW_VERSION ":" FW_TARGET ";";

namespace {

const char PREFIX[] = {'C', 'A', 'M', 'P', 'E', 'R', '-', 'F', 'W', ':'};   // no string literal: not a second marker
const size_t TAIL = 96;                        // longer than any marker, kept across chunks
const size_t MERGED_PT = 0x8000;               // partition table offset inside a .merged.bin (C3 / S3)

bool active = false, failed = false, done = false, force = false, found = false;
size_t seen = 0;
uint8_t hdr[16];
uint8_t pt[2];
std::string tail;
String err, fileDev, fileVer, fileChip;

#if defined(ESP32)
const char* chipName(int id) {
    switch (id) {
        case 0x0000: return "ESP32";
        case 0x0002: return "ESP32-S2";
        case 0x0005: return "ESP32-C3";
        case 0x0009: return "ESP32-S3";
        case 0x000C: return "ESP32-C2";
        case 0x000D: return "ESP32-C6";
        case 0x0010: return "ESP32-H2";
        default:     return "unbekannter Chip";
    }
}

size_t maxSize() {
    const esp_partition_t* p = esp_ota_get_next_update_partition(nullptr);
    return p ? p->size : 0;
}

bool updateBegin() { return Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH); }
void updateAbort() { Update.abort(); }
#else
size_t maxSize() { return (ESP.getFreeSketchSpace() - 0x1000) & 0xFFFFF000; }

bool updateBegin() {
    Update.runAsync(true);   // called from the async web server
    return Update.begin(maxSize(), U_FLASH);
}
void updateAbort() { Update.end(false); }   // not finished: resets the updater
#endif

#if FW_VERIFY_FLASH
// The Update library does not read back what it wrote, wrong bits only show up in the final
// image check. Here each sector is compared with the data and repaired right away.
const size_t SECTOR = 4096;
const size_t HEAD = 16;            // the Update library writes the first 16 bytes only at the end
const int REPAIR_TRIES = 5;
const esp_partition_t* vPart = nullptr;
uint8_t* vBuf = nullptr;           // data of the sector that is written last
unsigned vFixed = 0;               // repaired sectors
size_t vBad = 0;                   // first address that could not be repaired

void verifyFree() { free(vBuf); vBuf = nullptr; }

void verifyBegin() {
    verifyFree();
    vFixed = 0;
    vBad = 0;
    vPart = esp_ota_get_next_update_partition(nullptr);
    if (vPart && !vPart->encrypted) vBuf = (uint8_t*)malloc(SECTOR);   // no memory: update without this check
}

// 0 = equal, 1 = only bits that are still 1 (programming again is enough), 2 = needs an erase, -1 = read error
int compare(size_t at, const uint8_t* want, size_t len, size_t& bad) {
    uint8_t b[256];
    int res = 0;
    for (size_t i = 0; i < len; i += sizeof(b)) {
        size_t n = std::min(sizeof(b), len - i);
        if (esp_partition_read(vPart, at + i, b, n) != ESP_OK) { bad = at + i; return -1; }
        for (size_t k = 0; k < n; k++) {
            if (b[k] == want[i + k]) continue;
            if (!res) { bad = at + i + k; res = 1; }
            if (want[i + k] & ~b[k]) res = 2;
        }
    }
    return res;
}

// Sector starting at <start>, <len> bytes in vBuf. False = still wrong after all tries.
bool verifySector(size_t start, size_t len) {
    size_t skip = start == 0 ? HEAD : 0;
    if (!vBuf || len <= skip) return true;
    size_t bad = 0;
    for (int t = 0; t <= REPAIR_TRIES; t++) {
        int c = compare(start + skip, vBuf + skip, len - skip, bad);
        if (c == 0) {
            if (t) vFixed++;
            return true;
        }
        if (t == REPAIR_TRIES) break;
        delay(5);
        if (c == 2) esp_partition_erase_range(vPart, start, SECTOR);
        if (c > 0) esp_partition_write(vPart, start + skip, vBuf + skip, len - skip);
    }
    vBad = vPart->address + bad;
    return false;
}

String verifyError() { return "Flash-Speicher nimmt die Daten nicht an (Adresse 0x" + String((unsigned)vBad, HEX) + ")"; }

// Writes in pieces that end at a sector border. The Update library writes a full sector when the
// next data arrives, so the sector before this piece is in the flash after the call.
// 1 = ok, 0 = the Update library failed, -1 = flash contents wrong
int writeData(const uint8_t* data, size_t len, size_t at) {
    if (!vBuf) return Update.write((uint8_t*)data, len) == len ? 1 : 0;
    while (len) {
        size_t off = at % SECTOR, n = std::min(SECTOR - off, len);
        if (Update.write((uint8_t*)data, n) != n) return 0;
        if (off == 0 && at >= SECTOR && !verifySector(at - SECTOR, SECTOR)) return -1;
        memcpy(vBuf + off, data, n);
        data += n;
        at += n;
        len -= n;
    }
    return 1;
}

// Update.end() writes the last sector and checks the image in one go. If the check fails:
// repair the last sector and the first 16 bytes, then activate once more.
bool finishRepair() {
    uint8_t e = Update.getError();
    if (!vBuf || (e != UPDATE_ERROR_ACTIVATE && e != UPDATE_ERROR_READ)) return false;
    size_t start = (seen - 1) / SECTOR * SECTOR, bad = 0;
    if (!verifySector(start, seen - start)) return false;
    for (int t = 0; t < REPAIR_TRIES && compare(0, hdr, HEAD, bad) == 1; t++) {
        esp_partition_write(vPart, 0, hdr, HEAD);
        vFixed++;
    }
    return esp_ota_set_boot_partition(vPart) == ESP_OK;
}
#endif

void fail(const String& why) {
    if (failed) return;
    failed = true;
    err = why;
    if (active) updateAbort();
    active = false;
#if FW_VERIFY_FLASH
    verifyFree();
#endif
    evlog::add("Update abgelehnt: %s", err.c_str());
}

bool validPart(const std::string& s) {
    if (s.empty() || s.size() > 24) return false;
    for (char c : s)
        if (!(isalnum((unsigned char)c) || c == '-' || c == '_' || c == '.')) return false;
    return true;
}

// Looks for a valid marker in the data seen so far (tail + this chunk)
void scan(const uint8_t* data, size_t len) {
    std::string buf = tail;
    buf.append((const char*)data, len);
    size_t from = 0;
    while (!found) {
        auto it = std::search(buf.begin() + from, buf.end(), PREFIX, PREFIX + sizeof(PREFIX));
        if (it == buf.end()) break;
        size_t at = it - buf.begin();
        size_t end = buf.find(';', at);
        if (end == std::string::npos) break;   // marker cut off: complete with the next chunk
        std::string body = buf.substr(at + sizeof(PREFIX), end - at - sizeof(PREFIX));
        size_t c1 = body.find(':'), c2 = body.find(':', c1 == std::string::npos ? 0 : c1 + 1);
        if (c1 != std::string::npos && c2 != std::string::npos && end - at < 80) {
            std::string d = body.substr(0, c1), v = body.substr(c1 + 1, c2 - c1 - 1), c = body.substr(c2 + 1);
            if (validPart(d) && validPart(v) && validPart(c)) {
                found = true;
                fileDev = d.c_str();
                fileVer = v.c_str();
                fileChip = c.c_str();
                break;
            }
        }
        from = at + 1;
    }
    tail = buf.size() > TAIL ? buf.substr(buf.size() - TAIL) : buf;
}

} // namespace

namespace fwcheck {

const char* id() { return FW_ID; }

void info(JsonObject o) {
    o["dev"] = FW_DEVICE;
    o["ver"] = FW_VERSION;
    o["chip"] = FW_TARGET;
    o["chip_id"] = FW_CHIP_ID;
    o["hw"] = FW_HW;
    o["max"] = (uint32_t)maxSize();
    o["id"] = id();
    o["lang"] = UI_LANG;   // language of the web page (vannode-i18n.js)
}

void begin(size_t total, bool forceIt) {
    if (active) updateAbort();
    active = failed = done = found = false;
    force = forceIt;
    seen = 0;
    pt[0] = pt[1] = 0;
    tail.clear();
    err = fileDev = fileVer = fileChip = "";
    size_t max = maxSize();
    evlog::add("Firmware-Upload gestartet (%u kB)", (unsigned)(total / 1024));
    if (max == 0) { fail("kein Platz für ein Update im Flash (Partitionsschema?)"); return; }
    if (total > max + 4096) {
        fail(String("Datei zu groß (") + String((unsigned)(total / 1024)) + " kB, Platz " +
             String((unsigned)(max / 1024)) + " kB) – evtl. die -full.bin / .merged.bin statt der .bin?");
        return;
    }
    if (!updateBegin()) { fail(String("Update-Start: ") + FW_UPDATE_ERROR()); return; }
    active = true;
#if FW_VERIFY_FLASH
    verifyBegin();
#endif
}

void chunk(const uint8_t* data, size_t len, bool final) {
    if (failed || done) return;
    // header bytes and the partition table position of a .merged.bin, wherever the chunks end
    for (size_t i = 0; i < len; i++) {
        size_t at = seen + i;
        if (at < sizeof(hdr)) hdr[at] = data[i];
        else if (at == MERGED_PT || at == MERGED_PT + 1) pt[at - MERGED_PT] = data[i];
        else if (at > MERGED_PT + 1) break;
    }
    size_t before = seen;
    seen += len;
    if (before < sizeof(hdr) && seen >= sizeof(hdr)) {
        if (hdr[0] != 0xE9) { fail("keine ESP-Firmware (.bin aus „Kompilierte Binärdatei exportieren“ oder aus dem Release)"); return; }
#if defined(ESP32)
        int chip = hdr[12] | (hdr[13] << 8);
        if (chip != FW_CHIP_ID) {
            fail(String("Firmware für ") + chipName(chip) + ", dieses Gerät ist ein " + chipName(FW_CHIP_ID) + HW_HINT);
            return;
        }
#endif
    }
#if defined(ESP32)
    if (before <= MERGED_PT + 1 && seen > MERGED_PT + 1 && pt[0] == 0xAA && pt[1] == 0x50) {
        fail("komplettes Flash-Abbild für USB (-full.bin / .merged.bin) – bitte die .bin ohne „full“ / „merged“ nehmen");
        return;
    }
#endif
    scan(data, len);
    if (found && fileDev != FW_DEVICE) {
        fail(String("Firmware für „") + fileDev + "“, dieses Gerät ist „" FW_DEVICE "“");
        return;
    }
    if (found && fileChip != FW_TARGET) {
        fail(String("Firmware für ") + fileChip + ", dieses Gerät ist ein " FW_TARGET HW_HINT);
        return;
    }
#if FW_VERIFY_FLASH
    int wr = len ? writeData(data, len, before) : 1;
    if (wr < 0) { fail(verifyError()); return; }
    if (!wr) { fail(String("Schreiben: ") + FW_UPDATE_ERROR()); return; }
#else
    if (len && Update.write((uint8_t*)data, len) != len) { fail(String("Schreiben: ") + FW_UPDATE_ERROR()); return; }
#endif
    if (!final) return;

    if (seen < sizeof(hdr)) { fail("Datei zu klein"); return; }
    if (!found && !force) {
        fail("keine Gerätekennung in der Datei (fremde oder ältere Firmware) – zum Erzwingen „Ohne Kennung hochladen“ wählen");
        return;
    }
#if FW_VERIFY_FLASH
    if (!Update.end(true) && !finishRepair()) {
        fail(vBad ? verifyError() : String("Abschluss: ") + FW_UPDATE_ERROR());
        return;
    }
    if (vFixed) evlog::add("Update: %u Flash-Sektoren nachgeschrieben", vFixed);
    verifyFree();
#else
    if (!Update.end(true)) { fail(String("Abschluss: ") + FW_UPDATE_ERROR()); return; }
#endif
    active = false;
    done = true;
    if (found) evlog::add("Update auf v%s ok (%u kB), Neustart", fileVer.c_str(), (unsigned)(seen / 1024));
    else evlog::add("Update ohne Kennung ok (%u kB), Neustart", (unsigned)(seen / 1024));
}

bool ok() { return done && !failed; }

const String& error() {
    static const String unknown = "Upload unvollständig";
    if (!failed && !done) return unknown;
    return err;
}

} // namespace fwcheck

#else   // other platforms: no checks

namespace fwcheck {
const char* id() { return ""; }
void info(JsonObject) {}
void begin(size_t, bool) {}
void chunk(const uint8_t*, size_t, bool) {}
bool ok() { return false; }
const String& error() { static const String e = "nicht unterstützt"; return e; }
} // namespace fwcheck

#endif
