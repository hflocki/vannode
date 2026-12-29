// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#ifndef CT_MIJIA_DECODE_H
#define CT_MIJIA_DECODE_H

// Pure decoding of Xiaomi thermo-hygrometer advertisements (no Arduino types, so it can be
// tested on a PC: firmware/ble/tests/mijia_test.cpp).
//
// 1. MiBeacon, service data 0xFE95 (original firmware, also pvvx in "Mi" mode):
//      [frame control 2 LE][product id 2 LE][frame counter 1]
//      [MAC 6, LSB first]   if frame control bit 4
//      [capability 1]       if frame control bit 5
//      objects              if frame control bit 6: [id 2 LE][len 1][data]...
//    Encrypted (bit 3, version >= 4 in bits 12..15): objects are AES-128-CCM ciphertext,
//    followed by [ext. counter 3][MIC 4]. Nonce (12) = MAC LSB first | product id |
//    frame counter | ext. counter, associated data = 0x11, 4-byte MIC. Key = "bindkey".
//    Objects: 0x1004 temp int16/10, 0x1006 hum uint16/10, 0x100A battery %, 0x100D temp+hum,
//    0x4C01 temp float, 0x4C02 hum %, 0x4C03 battery %, 0x4C08 hum float, 0x4803 battery %.
// 2. Service data 0x181A, custom firmware:
//    pvvx (15 bytes): MAC LSB first, temp int16 LE/100, hum uint16 LE/100, mV uint16 LE,
//                     battery %, counter, flags
//    ATC1441 (13 bytes): MAC MSB first, temp int16 BE/10, hum %, battery %, mV uint16 BE, counter
// Formats as in the MIT licensed xiaomi-ble library used by Home Assistant
// (https://github.com/Bluetooth-Devices/xiaomi-ble) and the pvvx firmware docs; own implementation.

#include <stddef.h>
#include <stdint.h>
#include <string.h>

typedef void (*MiAesFn)(void* ctx, const uint8_t in[16], uint8_t out[16]);

enum MiResult : uint8_t {
    MI_OK,
    MI_NO_VALUES,     // valid packet without temperature / humidity / battery (e.g. pairing)
    MI_ENCRYPTED,     // encrypted, but no (valid) bindkey set
    MI_BAD_KEY,       // MIC does not match: wrong bindkey
    MI_OLD_CRYPT,     // encrypted with MiBeacon v2/v3: not supported
    MI_BAD_PACKET,    // too short / unknown layout
};

#define MI_HAS_TEMP 0x01
#define MI_HAS_HUM  0x02
#define MI_HAS_BATT 0x04
#define MI_HAS_MV   0x08

struct MiReading {
    uint8_t has;        // MI_HAS_* bits: which values this packet carried
    float temperature;  // °C
    float humidity;     // %
    int battery;        // %
    int batteryMv;      // mV (custom firmware only)
    uint16_t productId; // MiBeacon product id, 0 for custom firmware
    const char* format; // "MiBeacon v5 (verschlüsselt)", "pvvx", "ATC" ...
    bool encrypted;
    uint32_t counter;   // encrypted MiBeacon: ext. counter << 8 | frame counter
};

static inline const char* miModel(uint16_t pid) {
    switch (pid) {
        case 0x055B: return "LYWSD03MMC";
        case 0x0387: return "MHO-C401";
        case 0x1203: return "XMWSDJ04MMC";
        default: return nullptr;
    }
}

static inline float miF32(const uint8_t* p) {
    uint32_t v = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
    float f;
    memcpy(&f, &v, 4);
    return f;
}

// Object list -> values. Unknown objects are skipped.
static inline void miObjects(const uint8_t* p, size_t n, MiReading& r) {
    size_t i = 0;
    while (i + 3 <= n) {
        uint16_t id = (uint16_t)(p[i] | (p[i + 1] << 8));
        uint8_t len = p[i + 2];
        const uint8_t* v = p + i + 3;
        if (i + 3 + len > n) break;
        if (id == 0x1004 && len == 2) {
            r.temperature = (int16_t)(v[0] | (v[1] << 8)) / 10.0f;
            r.has |= MI_HAS_TEMP;
        } else if (id == 0x1006 && len == 2) {
            r.humidity = (uint16_t)(v[0] | (v[1] << 8)) / 10.0f;
            r.has |= MI_HAS_HUM;
        } else if ((id == 0x100A || id == 0x4C03 || id == 0x4803) && len >= 1) {
            r.battery = v[0] > 100 ? 100 : v[0];
            r.has |= MI_HAS_BATT;
        } else if (id == 0x100D && len == 4) {
            r.temperature = (int16_t)(v[0] | (v[1] << 8)) / 10.0f;
            r.humidity = (uint16_t)(v[2] | (v[3] << 8)) / 10.0f;
            r.has |= MI_HAS_TEMP | MI_HAS_HUM;
        } else if (id == 0x4C01 && len == 4) {
            r.temperature = miF32(v);
            r.has |= MI_HAS_TEMP;
        } else if (id == 0x4C02 && len == 1) {
            r.humidity = v[0];
            r.has |= MI_HAS_HUM;
        } else if (id == 0x4C08 && len == 4) {
            r.humidity = miF32(v);
            r.has |= MI_HAS_HUM;
        }
        i += 3 + len;
    }
}

// AES-128-CCM decryption as used by MiBeacon v4/v5 (12-byte nonce, AAD 0x11, 4-byte MIC).
// out receives m bytes; false if the MIC does not match.
static inline bool miCcmDecrypt(MiAesFn aes, void* ctx, const uint8_t nonce[12], const uint8_t* ct, size_t m,
                                const uint8_t mic[4], uint8_t* out) {
    uint8_t a[16], s[16], s0[16];
    a[0] = 0x02;   // L - 1 = 2 (3-byte counter)
    memcpy(a + 1, nonce, 12);
    a[13] = a[14] = a[15] = 0;
    aes(ctx, a, s0);
    for (size_t off = 0, i = 1; off < m; off += 16, i++) {
        a[13] = (uint8_t)(i >> 16);
        a[14] = (uint8_t)(i >> 8);
        a[15] = (uint8_t)i;
        aes(ctx, a, s);
        for (size_t k = 0; k < 16 && off + k < m; k++) out[off + k] = ct[off + k] ^ s[k];
    }
    // CBC-MAC: B_0 = flags (AAD present 0x40, M = 4: 0x08, L - 1 = 2) | nonce | length (3 bytes BE)
    uint8_t x[16], b[16];
    b[0] = 0x4A;
    memcpy(b + 1, nonce, 12);
    b[13] = (uint8_t)(m >> 16);
    b[14] = (uint8_t)(m >> 8);
    b[15] = (uint8_t)m;
    aes(ctx, b, x);
    // Associated data block: length 0x0001, 0x11, zero padding
    memset(b, 0, 16);
    b[0] = 0x00;
    b[1] = 0x01;
    b[2] = 0x11;
    for (int k = 0; k < 16; k++) b[k] ^= x[k];
    aes(ctx, b, x);
    for (size_t off = 0; off < m; off += 16) {
        for (size_t k = 0; k < 16; k++) b[k] = x[k] ^ (off + k < m ? out[off + k] : 0);
        aes(ctx, b, x);
    }
    uint8_t diff = 0;
    for (int k = 0; k < 4; k++) diff |= (uint8_t)((x[k] ^ s0[k]) ^ mic[k]);
    if (diff) {
        memset(out, 0, m);
        return false;
    }
    return true;
}

// MiBeacon (service data 0xFE95). mac = "AA:BB:..." as 6 bytes (AA first); aes may be null
// when no bindkey is set.
static inline MiResult miDecodeFE95(MiAesFn aes, void* ctx, const uint8_t mac[6], const uint8_t* d, size_t n,
                                    MiReading& r) {
    memset(&r, 0, sizeof(r));
    if (n < 5) return MI_BAD_PACKET;
    uint16_t fc = (uint16_t)(d[0] | (d[1] << 8));
    uint8_t version = fc >> 12;
    r.productId = (uint16_t)(d[2] | (d[3] << 8));
    size_t i = 5;
    if (fc & 0x10) i += 6;
    if (fc & 0x20) i += 1;
    if (i > n) return MI_BAD_PACKET;
    if (!(fc & 0x40)) return MI_NO_VALUES;   // no objects (e.g. pairing beacon)

    if (!(fc & 0x08)) {
        r.format = "MiBeacon";
        miObjects(d + i, n - i, r);
        return r.has ? MI_OK : MI_NO_VALUES;
    }
    r.encrypted = true;
    if (version < 4) return MI_OLD_CRYPT;
    if (n < i + 3 + 4 + 3) return MI_BAD_PACKET;   // at least one object header + counter + MIC
    if (!aes) return MI_ENCRYPTED;

    size_t m = n - i - 7;
    uint8_t nonce[12];
    for (int k = 0; k < 6; k++) nonce[k] = mac[5 - k];
    memcpy(nonce + 6, d + 2, 3);         // product id + frame counter
    memcpy(nonce + 9, d + n - 7, 3);     // ext. counter
    uint8_t plain[64];
    if (m > sizeof(plain)) return MI_BAD_PACKET;
    if (!miCcmDecrypt(aes, ctx, nonce, d + i, m, d + n - 4, plain)) return MI_BAD_KEY;
    r.counter = ((uint32_t)d[n - 7] | ((uint32_t)d[n - 6] << 8) | ((uint32_t)d[n - 5] << 16)) << 8 | d[4];
    r.format = version >= 5 ? "MiBeacon v5 (verschlüsselt)" : "MiBeacon v4 (verschlüsselt)";
    miObjects(plain, m, r);
    return r.has ? MI_OK : MI_NO_VALUES;
}

// Custom firmware (service data 0x181A): pvvx or ATC1441 format
static inline MiResult miDecode181A(const uint8_t* d, size_t n, MiReading& r) {
    memset(&r, 0, sizeof(r));
    if (n == 15 || n == 16) {
        r.temperature = (int16_t)(d[6] | (d[7] << 8)) / 100.0f;
        r.humidity = (uint16_t)(d[8] | (d[9] << 8)) / 100.0f;
        r.batteryMv = (uint16_t)(d[10] | (d[11] << 8));
        r.battery = d[12] > 100 ? 100 : d[12];
        r.format = "pvvx";
    } else if (n == 13) {
        r.temperature = (int16_t)((d[6] << 8) | d[7]) / 10.0f;
        r.humidity = d[8];
        r.battery = d[9] > 100 ? 100 : d[9];
        r.batteryMv = (uint16_t)((d[10] << 8) | d[11]);
        r.format = "ATC";
    } else {
        return MI_BAD_PACKET;
    }
    if (r.temperature < -45.0f || r.temperature > 105.0f || r.humidity < 0.0f || r.humidity > 100.0f) return MI_BAD_PACKET;
    r.has = MI_HAS_TEMP | MI_HAS_HUM | MI_HAS_BATT | MI_HAS_MV;
    return MI_OK;
}

#endif // CT_MIJIA_DECODE_H
