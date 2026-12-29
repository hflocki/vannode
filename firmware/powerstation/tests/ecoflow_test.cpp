// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Host test of the EcoFlow protocol (ecoflow_proto.*) against reference vectors
#include "../powerstation_node/src/plugins/ecoflow_proto.h"
#include "../../battery/tests/aes128_ref.h"
#include "ef_vectors.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define CHECK_EQ(a, b) do { long _a = (long)(a), _b = (long)(b); \
    if (_a != _b) { printf("FAIL %s:%d: %s = %ld, expected %ld\n", __FILE__, __LINE__, #a, _a, _b); fails++; } } while (0)
#define CHECK_NEAR(a, b) do { double _a = (a), _b = (b); \
    if (fabs(_a - _b) > 0.001) { printf("FAIL %s:%d: %s = %f, expected %f\n", __FILE__, __LINE__, #a, _a, _b); fails++; } } while (0)

static bool same(const uint8_t* a, size_t na, const uint8_t* b, size_t nb) { return na == nb && !memcmp(a, b, na); }

static void testPackets() {
    uint8_t out[EF_PACKET_MAX];
    size_t n = efPacketBuild(2, 0x21, 0x35, 0x35, 0x89, nullptr, 0, out, sizeof(out));
    CHECK(same(out, n, PKT_AUTH_STATUS, sizeof(PKT_AUTH_STATUS)));
    const char* tok = "98E65E12DEAB6E2FF7127AA534180954";
    n = efPacketBuild(2, 0x21, 0x35, 0x35, 0x86, (const uint8_t*)tok, 32, out, sizeof(out));
    CHECK(same(out, n, PKT_AUTH, sizeof(PKT_AUTH)));
    n = efPacketBuild(3, 0x21, 0x35, 0x35, 0x89, nullptr, 0, out, sizeof(out));
    CHECK(same(out, n, PKT_V3, sizeof(PKT_V3)));

    EfCommand c;
    CHECK(efCmdAcChargeWatts(EF_DELTA2_MAX, 800, c));
    n = efPacketBuild(2, c.src, c.dst, c.cmdSet, c.cmdId, c.payload, c.len, out, sizeof(out));
    CHECK(same(out, n, PKT_ACW, sizeof(PKT_ACW)));
    CHECK(!efCmdAcChargeWatts(EF_DELTA2, 800, c));
    CHECK(!efCmdMaxCharge(40, c));
    CHECK(!efCmdMinDischarge(31, c));

    EfPacket p;
    CHECK(efPacketParse(PKT_AUTH, sizeof(PKT_AUTH), p));
    CHECK_EQ(p.src, 0x21);
    CHECK_EQ(p.dst, 0x35);
    CHECK_EQ(p.cmdSet, 0x35);
    CHECK_EQ(p.cmdId, 0x86);
    CHECK_EQ(p.len, 32);
    CHECK(!memcmp(p.payload, tok, 32));
    CHECK(efPacketParse(PKT_V3, sizeof(PKT_V3), p));
    CHECK_EQ(p.cmdId, 0x89);
    uint8_t bad[sizeof(PKT_AUTH)];
    memcpy(bad, PKT_AUTH, sizeof(bad));
    bad[20] ^= 1;
    CHECK(!efPacketParse(bad, sizeof(bad), p));
    CHECK(!efPacketParse(PKT_AUTH, sizeof(PKT_AUTH) - 1, p));
}

static void testFrames() {
    uint8_t pl[42] = {0x01, 0x00};
    memcpy(pl + 2, PUBKEY, 40);
    uint8_t out[600];
    size_t n = efFrameBuild(EF_FRAME_COMMAND, pl, sizeof(pl), out, sizeof(out));
    CHECK(same(out, n, FRAME_PUB, sizeof(FRAME_PUB)));

    // Encrypted frame: PKCS#7 + AES-128-CBC with the reference implementation
    uint8_t buf[128];
    memcpy(buf, PKT_AUTH, sizeof(PKT_AUTH));
    size_t m = efPad(buf, sizeof(PKT_AUTH), sizeof(buf));
    CHECK_EQ(m % 16, 0);
    uint8_t iv[16];
    memcpy(iv, AES_IV, 16);
    for (size_t i = 0; i < m; i += 16) {
        uint8_t blk[16];
        for (int k = 0; k < 16; k++) blk[k] = buf[i + k] ^ iv[k];
        aes128EncryptBlock(AES_KEY, blk, buf + i);
        memcpy(iv, buf + i, 16);
    }
    n = efFrameBuild(EF_FRAME_PROTOCOL, buf, m, out, sizeof(out));
    CHECK(same(out, n, FRAME_ENC, sizeof(FRAME_ENC)));
    CHECK_EQ(efUnpad((const uint8_t*)"\x01\x02\x03\x04\x05\x06\x07\x08\x09\x0a\x0b\x0c\x0d\x03\x03\x03", 16), 13);

    // Receiver: garbage, two frames, split at odd places
    uint8_t stream[600];
    size_t s = 0;
    stream[s++] = 0x12;
    stream[s++] = 0x5A;   // lone prefix byte
    memcpy(stream + s, FRAME_PUB, sizeof(FRAME_PUB)); s += sizeof(FRAME_PUB);
    memcpy(stream + s, FRAME_ENC, sizeof(FRAME_ENC)); s += sizeof(FRAME_ENC);
    EfFrameRx rx;
    uint8_t got[600], type = 0xFF;
    int frames = 0;
    for (size_t i = 0; i < s; i += 7) {
        rx.feed(stream + i, (s - i) < 7 ? s - i : 7);
        int k;
        while ((k = rx.next(got, sizeof(got), type)) >= 0) {
            if (frames == 0) {
                CHECK_EQ(k, 42);
                CHECK_EQ(type, EF_FRAME_COMMAND);
                CHECK(!memcmp(got + 2, PUBKEY, 40));
            } else {
                CHECK_EQ(k, (long)m);
                CHECK_EQ(type, EF_FRAME_PROTOCOL);
            }
            frames++;
        }
    }
    CHECK_EQ(frames, 2);
    CHECK_EQ(rx.len, 0);

    // A frame with a broken CRC is skipped, the next one still arrives
    memcpy(stream, FRAME_PUB, sizeof(FRAME_PUB));
    stream[10] ^= 0xFF;
    memcpy(stream + sizeof(FRAME_PUB), FRAME_PUB, sizeof(FRAME_PUB));
    rx.clear();
    rx.feed(stream, 2 * sizeof(FRAME_PUB));
    frames = 0;
    while (rx.next(got, sizeof(got), type) >= 0) frames++;
    CHECK_EQ(frames, 1);
}

static void testSessionKey() {
    uint8_t mat[32];
    CHECK(efSessionKeyMaterial(SEED, SRAND, mat));
    CHECK(!memcmp(mat, KEY_MATERIAL, 32));
    const uint8_t far[2] = {0xFF, 0x00};   // (0 - 1) & 0xFF = 255 -> beyond the table
    CHECK(!efSessionKeyMaterial(far, SRAND, mat));
    char hex[33];
    efHexUpper(SESSION_KEY, hex);
    CHECK_EQ(strlen(hex), 32);
    CHECK_EQ(efPubKeySize(0), 40);
    CHECK_EQ(efModelFromSerial("R351ZEB4ZE123456"), EF_DELTA2_MAX);
    CHECK_EQ(efModelFromSerial("R331ZEB4ZE123456"), EF_DELTA2);
    CHECK_EQ(efModelFromSerial("P231"), EF_UNKNOWN);
    uint8_t man[23] = {0};
    man[22] = 0x38;
    CHECK_EQ(efEncryptType(man, sizeof(man)), 7);
    man[22] = 0x08;
    CHECK_EQ(efEncryptType(man, sizeof(man)), 1);
}

static void testDecode() {
    EfValues v;
    EfPacket p;
    CHECK(efPacketParse(HB_PD, sizeof(HB_PD), p));
    CHECK(efDecode(p, v, EF_DELTA2_MAX));
    CHECK_EQ(v.soc, 87);
    CHECK_EQ(v.wattsOut, 123);
    CHECK_EQ(v.wattsIn, 456);
    CHECK_EQ(v.remainMin, -75);
    CHECK_EQ(v.usbOn, 1);
    CHECK_EQ(v.usbW, 21);
    CHECK_EQ(v.carOn, 1);
    CHECK_EQ(v.carW, 42);
    CHECK_EQ(v.pv1W, 300);
    CHECK_EQ(v.pv2W, 250);
    CHECK_EQ(v.backupOn, 1);
    CHECK_EQ(v.backupSoc, 35);

    CHECK(efPacketParse(HB_EMS, sizeof(HB_EMS), p));
    CHECK(efDecode(p, v, EF_DELTA2_MAX));
    CHECK_EQ(v.maxChargeSoc, 95);
    CHECK_EQ(v.minDsgSoc, 10);
    CHECK_EQ(v.chgRemainMin, 120);
    CHECK_EQ(v.dsgRemainMin, 600);
    CHECK_NEAR(v.socExact, 86.5);

    CHECK(efPacketParse(HB_BMS, sizeof(HB_BMS), p));
    CHECK(efDecode(p, v, EF_DELTA2_MAX));
    CHECK(!v.bat[0].seen);
    CHECK(v.bat[1].seen);
    CHECK_NEAR(v.bat[1].voltage, 51.234);
    CHECK_NEAR(v.bat[1].soc, 79.25);
    CHECK_EQ(v.bat[1].temp, 24);
    CHECK_EQ(v.bat[1].cycles, 33);
    CHECK_EQ(v.bat[1].soh, 99);
    CHECK_EQ(v.bat[1].cellMax, 3302);
    CHECK_EQ(v.bat[1].cellMin, 3290);
    CHECK_EQ(v.bat[1].inW, 12);
    CHECK_EQ(v.bat[1].outW, 34);

    CHECK(efPacketParse(HB_INV, sizeof(HB_INV), p));
    CHECK(efDecode(p, v, EF_DELTA2_MAX));
    CHECK_EQ(v.acInW, 800);
    CHECK_EQ(v.acOutW, 150);
    CHECK_NEAR(v.acOutV, 230.1);
    CHECK_NEAR(v.acInV, 229.0);
    CHECK_EQ(v.acFreq, 50);
    CHECK_EQ(v.invTemp, 41);
    CHECK_EQ(v.acOn, 1);
    CHECK_EQ(v.xboost, 1);
    CHECK_EQ(v.acChgOn, 0);   // pause flag 1
    CHECK_EQ(v.acChgW, 1200);
    CHECK_EQ(v.acChgRated, 2400);

    CHECK(efPacketParse(HB_MPPT, sizeof(HB_MPPT), p));
    CHECK(efDecode(p, v, EF_DELTA2_MAX));
    CHECK_NEAR(v.dcInV, 18.5);
    CHECK_NEAR(v.dcInA, 4.2);
    CHECK_EQ(v.dcInW, 77);
    CHECK_EQ(v.mpptTemp, -3);
    CHECK_NEAR(v.carV, 12.7);
    CHECK_NEAR(v.pv2V, 36.0);
    CHECK_EQ(v.pv2InW, 180);

    // Temperatures and fan: offsets of the structure definitions, values set here
    uint8_t raw[137] = {0};
    EfPacket q{};
    q.version = 2; q.cmdSet = 0x20; q.cmdId = 0x02; q.payload = raw;
    raw[31] = 29; raw[32] = 33;                 // USB-C 1 / 2
    q.src = 0x02; q.len = 137;
    CHECK(efDecode(q, v, EF_DELTA2_MAX));
    CHECK_EQ(v.usbcTemp, 33);
    memset(raw, 0, sizeof(raw));
    raw[28] = 35; raw[54] = 0xFB; raw[55] = 0xFF; raw[75] = 38;   // charger 1, 12 V (-5), charger 2
    q.src = 0x05; q.len = 93;
    CHECK(efDecode(q, v, EF_DELTA2_MAX));
    CHECK_EQ(v.mpptTemp, 35);
    CHECK_EQ(v.carTemp, -5);
    CHECK_EQ(v.mppt2Temp, 38);
    memset(raw, 0, sizeof(raw));
    raw[44] = 1;
    q.src = 0x04; q.len = 67;
    CHECK(efDecode(q, v, EF_DELTA2_MAX));
    CHECK_EQ(v.fan, 1);

    // Shorter structure (older firmware): only the fields inside are taken
    EfValues w;
    CHECK(efPacketParse(HB_PD_SHORT, sizeof(HB_PD_SHORT), p));
    CHECK(efDecode(p, w, EF_DELTA2_MAX));
    CHECK_EQ(w.soc, 87);
    CHECK_EQ(w.usbW, EF_NAN_I);   // typec2 at offset 30 is outside the 30 bytes
    CHECK_EQ(w.carOn, EF_NAN_I);
    CHECK_EQ(w.pv1W, EF_NAN_I);

    // Other model: no Delta 2 Max fields
    EfValues d2;
    CHECK(efPacketParse(HB_PD, sizeof(HB_PD), p));
    efDecode(p, d2, EF_DELTA2);
    CHECK_EQ(d2.pv1W, EF_NAN_I);
    CHECK_EQ(d2.soc, 87);
}

int main() {
    testPackets();
    testFrames();
    testSessionKey();
    testDecode();
    if (fails) {
        printf("ecoflow: %d check(s) failed\n", fails);
        return 1;
    }
    printf("ecoflow: all checks passed\n");
    return 0;
}
