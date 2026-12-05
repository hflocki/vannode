// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Host test of the Xiaomi thermometer decoding (plugin "mijia", no ESP32 needed): ./run.sh
// MiBeacon vectors from the xiaomi-ble test suite (MIT, https://github.com/Bluetooth-Devices/xiaomi-ble)
#include <cmath>
#include <cstdio>
#include <cstring>
#include "../ble_node/src/plugins/bthome_crypt.h"
#include "../ble_node/src/plugins/mijia_decode.h"

static int fails = 0;
static void check(bool ok, const char* what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}
static bool near(float a, float b) { return std::fabs(a - b) < 0.01f; }


// Small AES-128 (encryption only) for the CCM test; on the ESP32 mbedtls does this
static const uint8_t SBOX[256] = {
  0x63,0x7c,0x77,0x7b,0xf2,0x6b,0x6f,0xc5,0x30,0x01,0x67,0x2b,0xfe,0xd7,0xab,0x76,0xca,0x82,0xc9,0x7d,0xfa,0x59,0x47,0xf0,0xad,0xd4,0xa2,0xaf,0x9c,0xa4,0x72,0xc0,
  0xb7,0xfd,0x93,0x26,0x36,0x3f,0xf7,0xcc,0x34,0xa5,0xe5,0xf1,0x71,0xd8,0x31,0x15,0x04,0xc7,0x23,0xc3,0x18,0x96,0x05,0x9a,0x07,0x12,0x80,0xe2,0xeb,0x27,0xb2,0x75,
  0x09,0x83,0x2c,0x1a,0x1b,0x6e,0x5a,0xa0,0x52,0x3b,0xd6,0xb3,0x29,0xe3,0x2f,0x84,0x53,0xd1,0x00,0xed,0x20,0xfc,0xb1,0x5b,0x6a,0xcb,0xbe,0x39,0x4a,0x4c,0x58,0xcf,
  0xd0,0xef,0xaa,0xfb,0x43,0x4d,0x33,0x85,0x45,0xf9,0x02,0x7f,0x50,0x3c,0x9f,0xa8,0x51,0xa3,0x40,0x8f,0x92,0x9d,0x38,0xf5,0xbc,0xb6,0xda,0x21,0x10,0xff,0xf3,0xd2,
  0xcd,0x0c,0x13,0xec,0x5f,0x97,0x44,0x17,0xc4,0xa7,0x7e,0x3d,0x64,0x5d,0x19,0x73,0x60,0x81,0x4f,0xdc,0x22,0x2a,0x90,0x88,0x46,0xee,0xb8,0x14,0xde,0x5e,0x0b,0xdb,
  0xe0,0x32,0x3a,0x0a,0x49,0x06,0x24,0x5c,0xc2,0xd3,0xac,0x62,0x91,0x95,0xe4,0x79,0xe7,0xc8,0x37,0x6d,0x8d,0xd5,0x4e,0xa9,0x6c,0x56,0xf4,0xea,0x65,0x7a,0xae,0x08,
  0xba,0x78,0x25,0x2e,0x1c,0xa6,0xb4,0xc6,0xe8,0xdd,0x74,0x1f,0x4b,0xbd,0x8b,0x8a,0x70,0x3e,0xb5,0x66,0x48,0x03,0xf6,0x0e,0x61,0x35,0x57,0xb9,0x86,0xc1,0x1d,0x9e,
  0xe1,0xf8,0x98,0x11,0x69,0xd9,0x8e,0x94,0x9b,0x1e,0x87,0xe9,0xce,0x55,0x28,0xdf,0x8c,0xa1,0x89,0x0d,0xbf,0xe6,0x42,0x68,0x41,0x99,0x2d,0x0f,0xb0,0x54,0xbb,0x16};
struct Aes { uint8_t rk[176]; };
static void aesInit(Aes& a, const uint8_t key[16]) {
    static const uint8_t rcon[10] = {1, 2, 4, 8, 16, 32, 64, 128, 0x1b, 0x36};
    memcpy(a.rk, key, 16);
    for (int i = 4; i < 44; i++) {
        uint8_t t[4];
        memcpy(t, a.rk + (i - 1) * 4, 4);
        if (i % 4 == 0) {
            uint8_t x = t[0];
            t[0] = SBOX[t[1]] ^ rcon[i / 4 - 1]; t[1] = SBOX[t[2]]; t[2] = SBOX[t[3]]; t[3] = SBOX[x];
        }
        for (int k = 0; k < 4; k++) a.rk[i * 4 + k] = a.rk[(i - 4) * 4 + k] ^ t[k];
    }
}
static uint8_t xt(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1b : 0)); }
static void aesBlock(void* ctx, const uint8_t in[16], uint8_t out[16]) {
    const Aes& a = *(const Aes*)ctx;
    uint8_t s[16];
    for (int i = 0; i < 16; i++) s[i] = in[i] ^ a.rk[i];
    for (int r = 1; r <= 10; r++) {
        uint8_t t[16];
        for (int i = 0; i < 16; i++) t[i] = SBOX[s[i]];
        for (int c = 0; c < 4; c++)   // shift rows
            for (int row = 0; row < 4; row++) s[c * 4 + row] = t[((c + row) % 4) * 4 + row];
        if (r < 10)
            for (int c = 0; c < 4; c++) {   // mix columns
                uint8_t* p = s + c * 4;
                uint8_t a0 = p[0], a1 = p[1], a2 = p[2], a3 = p[3], all = a0 ^ a1 ^ a2 ^ a3;
                p[0] ^= all ^ xt(a0 ^ a1); p[1] ^= all ^ xt(a1 ^ a2); p[2] ^= all ^ xt(a2 ^ a3); p[3] ^= all ^ xt(a3 ^ a0);
            }
        for (int i = 0; i < 16; i++) s[i] ^= a.rk[r * 16 + i];
    }
    memcpy(out, s, 16);
}

static MiResult fe95(const char* mac, const char* key, const uint8_t* d, size_t n, MiReading& r) {
    uint8_t m[6], k[16];
    bthMacBytes(mac, m);
    static Aes a;
    if (!key) return miDecodeFE95(nullptr, nullptr, m, d, n, r);
    bthKeyBytes(key, k);
    aesInit(a, k);
    return miDecodeFE95(aesBlock, &a, m, d, n, r);
}

int main() {
    MiReading r;

    // LYWSD03MMC, original firmware, MiBeacon v5 encrypted: humidity 46 %
    const uint8_t lyw[] = {0x58, 0x58, 0x5B, 0x05, 0x50, 0xF4, 0x83, 0x02, 0x38, 0xC1, 0xA4, 0x95, 0xEF,
                           0x58, 0x76, 0x3C, 0x26, 0x00, 0x00, 0x97, 0xE2, 0xAB, 0xB5};
    check(fe95("A4:C1:38:02:83:F4", "e9ea895fac7cca6d30532432a516f3a8", lyw, sizeof(lyw), r) == MI_OK,
          "LYWSD03MMC encrypted: decrypted");
    check(r.has == MI_HAS_HUM && r.humidity >= 46.0f && r.humidity < 47.0f, "LYWSD03MMC encrypted: humidity 46 %");
    check(r.encrypted && r.productId == 0x055B && !strcmp(miModel(r.productId), "LYWSD03MMC"), "LYWSD03MMC: model");
    check(r.counter == ((0x000026u << 8) | 0x50), "LYWSD03MMC: counter");
    check(fe95("A4:C1:38:02:83:F4", "00ea895fac7cca6d30532432a516f3a8", lyw, sizeof(lyw), r) == MI_BAD_KEY,
          "LYWSD03MMC: wrong bindkey");
    check(fe95("A4:C1:38:02:83:F5", "e9ea895fac7cca6d30532432a516f3a8", lyw, sizeof(lyw), r) == MI_BAD_KEY,
          "LYWSD03MMC: wrong MAC");
    check(fe95("A4:C1:38:02:83:F4", nullptr, lyw, sizeof(lyw), r) == MI_ENCRYPTED, "LYWSD03MMC: no bindkey");

    // XMWSDJ04MMC, MiBeacon v5 encrypted, no MAC in the packet: humidity 45.0 % (float object)
    const uint8_t xmw[] = {0x48, 0x59, 0x03, 0x12, 0xA4, 0x1B, 0x77, 0x6E, 0x7C, 0x96, 0xAD, 0xD7,
                           0x00, 0x00, 0x00, 0xF2, 0xBF, 0x54, 0x5B};
    check(fe95("2C:11:65:25:70:04", "b2cf9a553d53571b5657defd582d676e", xmw, sizeof(xmw), r) == MI_OK,
          "XMWSDJ04MMC encrypted: decrypted");
    check(r.has == MI_HAS_HUM && near(r.humidity, 45.0f), "XMWSDJ04MMC: humidity 45.0 %");

    // LYWSD03MMC, MiBeacon v3 unencrypted (object 0x100D): 27.2 °C, 49.0 %
    const uint8_t v3[] = {0x50, 0x30, 0x5B, 0x05, 0x03, 0x4C, 0x94, 0xB4, 0x38, 0xC1, 0xA4,
                          0x0D, 0x10, 0x04, 0x10, 0x01, 0xEA, 0x01};
    check(fe95("A4:C1:38:B4:94:4C", nullptr, v3, sizeof(v3), r) == MI_OK, "MiBeacon v3 plain: ok");
    check(near(r.temperature, 27.2f) && near(r.humidity, 49.0f) && !r.encrypted, "MiBeacon v3 plain: 27.2 °C, 49.0 %");

    // Old encryption (v3 with bit 3) is reported, not decoded
    const uint8_t old[] = {0x58, 0x30, 0x5B, 0x05, 0x03, 0x4C, 0x94, 0xB4, 0x38, 0xC1, 0xA4,
                           0x0D, 0x10, 0x04, 0x10, 0x01, 0xEA, 0x01, 0, 0, 0, 0};
    check(fe95("A4:C1:38:B4:94:4C", nullptr, old, sizeof(old), r) == MI_OLD_CRYPT, "MiBeacon v3 encrypted: unsupported");
    check(fe95("A4:C1:38:B4:94:4C", nullptr, v3, 4, r) == MI_BAD_PACKET, "MiBeacon: too short");

    // pvvx custom format: 22.50 °C, 50.55 %, 2950 mV, 85 %
    const uint8_t pv[] = {0xF4, 0x83, 0x02, 0x38, 0xC1, 0xA4, 0xCA, 0x08, 0xBF, 0x13, 0x86, 0x0B, 0x55, 0x07, 0x04};
    check(miDecode181A(pv, sizeof(pv), r) == MI_OK && !strcmp(r.format, "pvvx"), "pvvx: ok");
    check(near(r.temperature, 22.5f) && near(r.humidity, 50.55f) && r.batteryMv == 2950 && r.battery == 85,
          "pvvx: 22.50 °C, 50.55 %, 2950 mV, 85 %");
    // pvvx negative temperature: -5.12 °C
    uint8_t neg[sizeof(pv)];
    memcpy(neg, pv, sizeof(pv));
    neg[6] = 0x00; neg[7] = 0xFE;
    check(miDecode181A(neg, sizeof(neg), r) == MI_OK && near(r.temperature, -5.12f), "pvvx: -5.12 °C");

    // ATC1441 format: -1.5 °C, 63 %, 77 %, 2870 mV
    const uint8_t atc[] = {0xA4, 0xC1, 0x38, 0x02, 0x83, 0xF4, 0xFF, 0xF1, 0x3F, 0x4D, 0x0B, 0x36, 0x12};
    check(miDecode181A(atc, sizeof(atc), r) == MI_OK && !strcmp(r.format, "ATC"), "ATC: ok");
    check(near(r.temperature, -1.5f) && near(r.humidity, 63.0f) && r.battery == 77 && r.batteryMv == 2870,
          "ATC: -1.5 °C, 63 %, 77 %, 2870 mV");
    check(miDecode181A(atc, 12, r) == MI_BAD_PACKET, "181A: unknown length");

    printf(fails ? "\n%d FAILED\n" : "\nall ok\n", fails);
    return fails ? 1 : 0;
}
