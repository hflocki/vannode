// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#ifndef SIMARINE_DECODE_H
#define SIMARINE_DECODE_H

// Simarine STR1 / STR2 / STR3 radar tank sensors: decoding of the Bluetooth broadcast, own
// implementation of the public specification
// https://github.com/Simarine/strx-ble-broadcast-protocol (MIT, see NOTICE.md).
// No Arduino types: tested on a PC (firmware/tanklevel/tests/simarine_test.cpp).
//
// The sensor sends two packets, each with one 128-bit service data field:
//   advertisement (SIM_ADV_UUID), 10 bytes, new content every second:
//     message counter (3, LE) | level in permille (2, LE) | MIC (4) | config counter (low nibble)
//   scan response (SIM_RSP_UUID), 11 bytes, only sent when a scanner asks for it:
//     product | major | minor | serial (2) | mode (low nibble) | boot counter (2) |
//     tank size in liters (2) | tank type
// The scan response rarely changes, so it is kept: listening passively is enough until the
// config counter changes or a level cannot be verified any more (sensor restarted).
// Security modes: AES-128-CCM, 4-byte MIC, 1 byte associated data (mode), 13-byte nonce:
//   serial (2) | boot counter (2) | message counter (3) | config counter (1) | 5 x 0
// The AES block function is passed in (mbedtls on the ESP32, a small AES in the test).

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SIM_ADV_UUID   "ea4a9703-a497-42a7-a177-f5a0b3214a0e"
#define SIM_RSP_UUID   "ea4a96f3-a497-42a7-a177-f5a0b3214a0e"
#define SIM_ADV_LEN    10
#define SIM_RSP_LEN    11
#define SIM_MAJOR      1           // protocol version this layout belongs to
#define SIM_NONE       0xFFFF      // level / serial / tank size: not available
#define SIM_TYPE_NONE  0xFF
#define SIM_LEVEL_MAX  1000
#define SIM_REFRESH_MS 60000UL     // ask again for the scan response at most this often on trouble

enum SimMode : uint8_t { SIM_OFF = 0, SIM_HIGH = 1, SIM_MEDIUM = 2, SIM_LOW = 3, SIM_OPEN = 4 };

enum SimState : uint8_t {
    SIM_WAIT,            // no scan response yet
    SIM_OK,
    SIM_STATE_OFF,       // Broadcast Mode is off in the app
    SIM_NO_LEVEL,        // sensor has no valid measurement
    SIM_KEY_MISSING,
    SIM_KEY_WRONG,
    SIM_OPEN_WITH_KEY,   // key stored but the sensor sends unprotected: not accepted
    SIM_UNKNOWN          // newer protocol or mode
};

typedef void (*SimAesFn)(void* ctx, const uint8_t in[16], uint8_t out[16]);

struct SimInfo {
    uint8_t product, major, minor, mode, type;
    uint16_t serial, boot, volume;
};

struct SimAdv {
    uint32_t msg;
    uint8_t level[2];
    uint8_t mic[4];
    uint8_t cfg;
};

static inline uint16_t simU16(const uint8_t* d) { return (uint16_t)(d[0] | (d[1] << 8)); }

// Longer packets are valid (fields added by a newer minor version)
static inline bool simParseAdv(const uint8_t* d, size_t n, SimAdv& a) {
    if (!d || n < SIM_ADV_LEN) return false;
    a.msg = (uint32_t)d[0] | ((uint32_t)d[1] << 8) | ((uint32_t)d[2] << 16);
    memcpy(a.level, d + 3, 2);
    memcpy(a.mic, d + 5, 4);
    a.cfg = d[9] & 0x0F;
    return true;
}

static inline bool simParseRsp(const uint8_t* d, size_t n, SimInfo& i) {
    if (!d || n < 2) return false;
    memset(&i, 0, sizeof(i));
    i.product = d[0];
    i.major = d[1];
    i.serial = i.volume = SIM_NONE;
    i.type = SIM_TYPE_NONE;
    if (i.major != SIM_MAJOR) return true;   // unknown layout after this field
    if (n < SIM_RSP_LEN) return false;
    i.minor = d[2];
    i.serial = simU16(d + 3);
    i.mode = d[5] & 0x0F;
    i.boot = simU16(d + 6);
    i.volume = simU16(d + 8);
    i.type = d[10];
    return true;
}

// Name as printed on the sensor, e.g. "STR1-0042"
static inline void simName(const SimInfo& i, char* out, size_t size) {
    const char* p = i.product == 1 ? "STR1" : i.product == 2 ? "STR2" : i.product == 3 ? "STR3" : "STRx";
    if (i.serial == SIM_NONE) snprintf(out, size, "%s", p);
    else snprintf(out, size, "%s-%04u", p, (unsigned)i.serial);
}

// Key as shown in the app, 32 hex digits (spaces and colons allowed) -> 16 bytes
static inline bool simKeyBytes(const char* s, uint8_t key[16]) {
    int n = 0;
    memset(key, 0, 16);
    for (; *s; s++) {
        char c = *s;
        uint8_t v;
        if (c == ' ' || c == ':' || c == '-') continue;
        if (c >= '0' && c <= '9') v = c - '0';
        else if (c >= 'a' && c <= 'f') v = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F') v = c - 'A' + 10;
        else return false;
        if (n >= 32) return false;
        key[n / 2] = (uint8_t)((key[n / 2] << 4) | v);
        n++;
    }
    return n == 32;
}

// Verifies and decrypts the level (RFC 3610). false = wrong key or stale scan response.
static inline bool simDecrypt(SimAesFn aes, void* ctx, const SimInfo& i, const SimAdv& a, uint16_t& level) {
    uint8_t b[16], x[16], s[16];
    // Counter block A_i = flags (L - 1 = 1) | nonce | i
    memset(b, 0, sizeof(b));
    b[0] = 0x01;
    b[1] = (uint8_t)i.serial;
    b[2] = (uint8_t)(i.serial >> 8);
    b[3] = (uint8_t)i.boot;
    b[4] = (uint8_t)(i.boot >> 8);
    b[5] = (uint8_t)a.msg;
    b[6] = (uint8_t)(a.msg >> 8);
    b[7] = (uint8_t)(a.msg >> 16);
    b[8] = a.cfg;
    b[15] = 1;
    aes(ctx, b, s);
    const uint8_t plain[2] = {(uint8_t)(a.level[0] ^ s[0]), (uint8_t)(a.level[1] ^ s[1])};
    b[15] = 0;
    aes(ctx, b, s);   // S_0 encrypts the MIC

    // CBC-MAC: B_0 = flags (associated data, M = 4, L = 2) | nonce | length
    b[0] = 0x40 | 0x08 | 0x01;
    b[15] = 2;
    aes(ctx, b, x);
    x[1] ^= 1;        // associated data: length (2 bytes BE) | mode, zero padded
    x[2] ^= i.mode;
    aes(ctx, x, b);
    b[0] ^= plain[0];
    b[1] ^= plain[1];
    aes(ctx, b, x);
    uint8_t diff = 0;
    for (int k = 0; k < 4; k++) diff |= (uint8_t)(x[k] ^ s[k] ^ a.mic[k]);
    if (diff) return false;
    level = simU16(plain);
    return true;
}

// State of one sensor. now = millis().
class SimReader {
public:
    bool hasInfo = false;
    SimInfo info = {};
    SimState state = SIM_WAIT;

    void reset() { *this = SimReader(); }

    // Scan response, cfg = config counter of the advertisement it came with
    void onResponse(const uint8_t* d, size_t n, uint8_t cfg, uint32_t now) {
        SimInfo i;
        if (!simParseRsp(d, n, i)) return;
        // Medium Security only tells size and type for a minute after a change: keep them
        if (hasInfo && i.mode == SIM_MEDIUM && info.serial == i.serial) {
            if (i.volume == SIM_NONE) i.volume = info.volume;
            if (i.type == SIM_TYPE_NONE) i.type = info.type;
        }
        info = i;
        infoCfg = cfg & 0x0F;
        infoAt = now;
        hasInfo = true;
        stale = false;
    }

    // Advertisement; true = valid level in permille. aes = nullptr: no key stored
    bool onAdvert(const uint8_t* d, size_t n, SimAesFn aes, void* ctx, uint32_t now, uint16_t& level) {
        SimAdv a;
        if (!hasInfo || !simParseAdv(d, n, a)) return false;
        if (info.major != SIM_MAJOR || info.mode > SIM_OPEN) return trouble(SIM_UNKNOWN, now);
        if (a.cfg != infoCfg) {           // settings changed: the mode may be another one
            stale = true;
            return false;
        }
        if (info.mode == SIM_OFF) return trouble(SIM_STATE_OFF, now);
        uint16_t v = simU16(a.level);
        if (info.mode == SIM_OPEN) {
            if (aes) return trouble(SIM_OPEN_WITH_KEY, now);
        } else {
            if (v == SIM_NONE && !(a.mic[0] | a.mic[1] | a.mic[2] | a.mic[3])) return trouble(SIM_NO_LEVEL, now);
            if (!aes) return trouble(SIM_KEY_MISSING, now);
            if (!simDecrypt(aes, ctx, info, a, v)) {
                // Most likely restarted (new boot counter): only blame the key with a fresh response
                if (now - infoAt >= SIM_REFRESH_MS) {
                    stale = true;
                    return false;
                }
                return trouble(SIM_KEY_WRONG, now);
            }
            uint64_t c = ((uint64_t)info.boot << 24) | a.msg;
            if (hasCounter && c < counter) return false;   // replayed
            counter = c;
            hasCounter = true;
        }
        if (v > SIM_LEVEL_MAX) return trouble(SIM_NO_LEVEL, now);
        state = SIM_OK;
        level = v;
        return true;
    }

    // The scan response is missing or outdated: the scanner has to ask for it
    bool wantsResponse() const { return !hasInfo || stale; }

private:
    bool stale = false;
    uint8_t infoCfg = 0;
    uint32_t infoAt = 0;
    bool hasCounter = false;
    uint64_t counter = 0;

    bool trouble(SimState s, uint32_t now) {
        state = s;
        if (now - infoAt >= SIM_REFRESH_MS) stale = true;
        return false;
    }
};

#endif // SIMARINE_DECODE_H
