// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Host test of the Simarine STRx broadcast (no ESP32 needed): ./run.sh
// The encrypted packets were generated with the maker's reference parser
// (Simarine/strx-ble-broadcast-protocol, examples/python).
#include <cstdio>
#include <cstring>
#include "../../battery/tests/aes128_ref.h"
#include "../camper_tanklevel/simarine_decode.h"

static int fails = 0;
static void check(bool ok, const char* what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) fails++;
}
static void aes(void* ctx, const uint8_t in[16], uint8_t out[16]) {
    uint8_t t[16];
    memcpy(t, in, 16);
    aes128EncryptBlock((const uint8_t*)ctx, t, out);
}

struct Vec { uint8_t rsp[11], adv[10]; uint8_t cfg; uint16_t level; };
static const Vec V[] = {
    {{0x01,0x01,0x09,0x2a,0x00,0x03,0x07,0x00,0xc8,0x00,0x01}, {0xe8,0x03,0x00,0xd7,0x10,0xbd,0xcb,0x33,0x65,0x03}, 3, 512},
    {{0x01,0x01,0x09,0x0f,0x27,0x01,0x01,0x02,0xc8,0x00,0x01}, {0x56,0x34,0x12,0xcf,0xf6,0x5a,0x68,0xc5,0xa2,0x0f}, 15, 1000},
    {{0x01,0x01,0x09,0x01,0x00,0x02,0xff,0xff,0xc8,0x00,0x01}, {0x00,0x00,0x00,0xa8,0xbd,0x48,0xb1,0x33,0xe8,0x00}, 0, 0},
    {{0x01,0x01,0x09,0x2a,0x00,0x03,0x07,0x00,0xc8,0x00,0x01}, {0xe9,0x03,0x00,0x58,0xb1,0x36,0x1c,0x78,0xcd,0x03}, 3, 0xFFFF},
    {{0x01,0x01,0x09,0x2a,0x00,0x03,0x08,0x00,0xc8,0x00,0x01}, {0x05,0x00,0x00,0xc7,0xbd,0x4d,0x09,0x2b,0xea,0x03}, 3, 777},
};

int main() {
    uint8_t key[16], bad[16];
    char name[12];
    check(simKeyBytes("4BD2 2486 0416 8778 2497 4baf 9ed1 e1e4", key) && key[0] == 0x4B && key[15] == 0xE4, "key with spaces");
    check(!simKeyBytes("4BD2", bad) && !simKeyBytes("", bad), "short key rejected");
    check(!simKeyBytes("4BD224860416877824974BAF9ED1E1E4A", bad), "long key rejected");
    check(!simKeyBytes("4BD224860416877824974BAF9ED1E1EX", bad), "no hex digit");
    memcpy(bad, key, 16);
    bad[3] ^= 1;

    for (const Vec& v : V) {
        SimInfo i;
        SimAdv a;
        uint16_t l = 1;
        bool ok = simParseRsp(v.rsp, 11, i) && simParseAdv(v.adv, 10, a);
        check(ok && a.cfg == v.cfg && simDecrypt(aes, key, i, a, l) && l == v.level, "decrypt reference packet");
        check(!simDecrypt(aes, bad, i, a, l), "wrong key");
        i.mode ^= 1;
        check(!simDecrypt(aes, key, i, a, l), "mode is authenticated");
    }

    SimInfo i;
    check(simParseRsp(V[0].rsp, 11, i) && i.volume == 200 && i.type == 1 && i.boot == 7, "scan response fields");
    simName(i, name, sizeof(name));
    check(!strcmp(name, "STR1-0042"), "name with leading zeros");
    i.product = 9;
    i.serial = SIM_NONE;
    simName(i, name, sizeof(name));
    check(!strcmp(name, "STRx"), "unknown product without serial number");
    check(!simParseRsp(V[0].rsp, 10, i), "short scan response");
    SimAdv sa;
    check(!simParseAdv(V[0].adv, 9, sa), "short advertisement");

    uint16_t l = 0;
    SimReader r;
    check(!r.onAdvert(V[0].adv, 10, aes, key, 1000, l) && r.state == SIM_WAIT && r.wantsResponse(), "waits for the scan response");
    r.onResponse(V[0].rsp, 11, 3, 1000);
    check(!r.wantsResponse() && r.onAdvert(V[0].adv, 10, aes, key, 1000, l) && l == 512 && r.state == SIM_OK, "encrypted level");
    check(r.onAdvert(V[0].adv, 10, aes, key, 1100, l), "repeated packet is fine");
    check(!r.onAdvert(V[3].adv, 10, aes, key, 2000, l) && r.state == SIM_NO_LEVEL && l == 512, "no measurement");
    check(!r.onAdvert(V[0].adv, 10, aes, key, 2100, l), "replayed packet ignored");
    // Sensor restarted: boot counter 8 instead of 7
    check(!r.onAdvert(V[4].adv, 10, aes, key, 100000, l) && r.wantsResponse() && r.state != SIM_KEY_WRONG, "restart: asks again");
    r.onResponse(V[4].rsp, 11, 3, 101000);
    check(r.onAdvert(V[4].adv, 10, aes, key, 101000, l) && l == 777 && !r.wantsResponse(), "restart: level again");
    r.reset();
    r.onResponse(V[0].rsp, 11, 3, 1000);
    check(!r.onAdvert(V[0].adv, 10, nullptr, nullptr, 1000, l) && r.state == SIM_KEY_MISSING, "key missing");
    check(!r.onAdvert(V[0].adv, 10, aes, bad, 1000, l) && r.state == SIM_KEY_WRONG && !r.wantsResponse(), "key wrong");

    // Mode Open: level 750, upper bits of mode and config counter are reserved
    uint8_t rsp[12], adv[10] = {3, 0, 0, 0xEE, 0x02, 0, 0, 0, 0, 0xF5};
    memcpy(rsp, V[0].rsp, 11);
    rsp[5] = 0xF4;
    rsp[11] = 0x55;
    r.reset();
    r.onResponse(rsp, 12, 0xF5, 1000);
    check(r.onAdvert(adv, 10, nullptr, nullptr, 1000, l) && l == 750 && r.state == SIM_OK, "open level");
    check(!r.onAdvert(adv, 10, aes, key, 1000, l) && r.state == SIM_OPEN_WITH_KEY, "no downgrade with a stored key");
    adv[9] = 6;
    check(!r.onAdvert(adv, 10, nullptr, nullptr, 2000, l) && r.wantsResponse(), "changed settings: asks again");
    adv[3] = 0xE9;
    adv[4] = 0x03;
    r.onResponse(rsp, 11, 6, 2000);
    check(!r.onAdvert(adv, 10, nullptr, nullptr, 2000, l) && r.state == SIM_NO_LEVEL, "level above 100 %");
    rsp[5] = SIM_OFF;
    r.onResponse(rsp, 11, 6, 3000);
    check(!r.onAdvert(adv, 10, nullptr, nullptr, 3000, l) && r.state == SIM_STATE_OFF && !r.wantsResponse(), "broadcast off");
    check(!r.onAdvert(adv, 10, nullptr, nullptr, 70000, l) && r.wantsResponse(), "off: looks again after a minute");
    rsp[5] = 9;
    r.onResponse(rsp, 11, 6, 71000);
    check(!r.onAdvert(adv, 10, nullptr, nullptr, 71000, l) && r.state == SIM_UNKNOWN, "unknown mode");
    rsp[5] = SIM_OPEN;
    rsp[1] = 2;
    r.onResponse(rsp, 11, 6, 72000);
    check(!r.onAdvert(adv, 10, nullptr, nullptr, 72000, l) && r.state == SIM_UNKNOWN, "unknown protocol version");

    // Medium Security hides size and type after a minute: the known values stay
    memcpy(rsp, V[0].rsp, 11);
    rsp[5] = SIM_MEDIUM;
    r.reset();
    r.onResponse(rsp, 11, 1, 1000);
    rsp[8] = rsp[9] = rsp[10] = 0xFF;
    r.onResponse(rsp, 11, 1, 2000);
    check(r.info.volume == 200 && r.info.type == 1, "medium security keeps tank size and type");
    rsp[5] = SIM_HIGH;
    r.onResponse(rsp, 11, 2, 3000);
    check(r.info.volume == SIM_NONE, "high security hides them");

    printf(fails ? "%d FAILED\n" : "all ok\n", fails);
    return fails ? 1 : 0;
}
