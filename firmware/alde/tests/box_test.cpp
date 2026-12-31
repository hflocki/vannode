// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
//
// Host test of the iNet box experiment (alde_box.*): a small panel talks to the box over a
// simulated single-wire bus.
#include "alde_box.h"
#include "alde_lin.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef std::vector<uint8_t> Bytes;

struct Bus {
    AldeBox box;
    uint32_t now = 1000;
    bool echo = true, collide = false, late = false;
    int sent = 0;

    // Header, then data of another device (may be empty). Returns what the box answered.
    Bytes frame(uint8_t pid, const Bytes& data = {}) {
        uint8_t tx[ALDE_BOX_TX];
        Bytes got;
        for (uint8_t b : {(uint8_t)0x00, (uint8_t)0x55, pid}) {
            now += 1;
            int n = box.onByte(b, now, !late, tx);
            if (n) {
                CHECK(b == pid);
                got.assign(tx, tx + n);
                sent++;
                if (echo) for (int i = 0; i < n; i++) box.onByte(collide && i == 4 ? 0x00 : tx[i], ++now, true, tx);
            }
        }
        for (uint8_t b : data) CHECK(box.onByte(b, ++now, true, tx) == 0);
        now += 25;
        box.tick(now);
        return got;
    }
    void req(Bytes d) {
        d.resize(8, 0xFF);
        d.push_back(aldeLinChecksum(0x3C, d.data(), 8, true));
        frame(0x3C, d);
    }
    Bytes ans(Bytes other = {}) {
        if (!other.empty()) { other.resize(8, 0xFF); other.push_back(aldeLinChecksum(0x7D, other.data(), 8, true)); }
        return frame(0x7D, other);
    }
    Bytes search(bool realBox = false) {
        req({0x7F, 0x06, 0xB2, 0x00, 0x17, 0x46, 0x00, 0x1F});
        return ans(realBox ? Bytes{0x03, 0x06, 0xF2, 0x17, 0x46, 0x00, 0x1F, 0x00} : Bytes{});
    }
    // Message of the panel to the box
    void send(const Bytes& m) {
        req({0x03, 0x10, (uint8_t)m.size(), m[0], m[1], m[2], m[3], m[4]});
        int k = 1;
        for (size_t p = 5; p < m.size(); p += 6, k++) {
            Bytes f = {0x03, (uint8_t)(0x20 | (k & 15))};
            for (size_t i = p; i < p + 6 && i < m.size(); i++) f.push_back(m[i]);
            req(f);
        }
    }
    void message(uint8_t type, uint8_t counter, const Bytes& p) {
        Bytes m = {0xBB, 0, 0x1F, 0, (uint8_t)(p.size() + 6), 0, 0, 0x22, 0xFF, 0xFF, 0xFF, 0x54, 1, (uint8_t)p.size(), type, counter, 0};
        m.insert(m.end(), p.begin(), p.end());
        m[16] = aldeBoxChecksum(m.data(), (int)m.size());
        send(m);
    }
    Bytes read() {      // the panel fetches a message
        send({0xBA, 0, 0x1F, 0, 0x1A, 0, 0, 0x22, 0xFF, 0xFF, 0xFF});
        Bytes f = ans(), m;
        if (f.size() != 9 || f[1] != 0x10) return m;
        size_t len = f[2];
        m.assign(f.begin() + 3, f.begin() + 8);
        while (m.size() < len) {
            f = ans();
            if (f.size() != 9) return {};
            for (int i = 2; i < 8 && m.size() < len; i++) m.push_back(f[i]);
        }
        return m;
    }
    void makeReady() { for (int i = 0; i < 4; i++) { search(); now += 3000; } }
    AldeBoxInfo info() { AldeBoxInfo i; box.info(&i, now); return i; }
};

static Bytes hex(const char* s) {
    Bytes b;
    unsigned v;
    int n;
    while (sscanf(s, "%2x%n", &v, &n) == 1) { b.push_back((uint8_t)v); s += n; while (*s == ' ') s++; }
    return b;
}

// State of a Compact 3020 HE with an Aventa, light off
static const char* ST_OFF = "01 01 5E 0B FE FF 64 00 37 01 01 64 FF FF FF 0A 68 0B FE FF FF FF 00 1E FF FF FF FF";

int main() {
    {   // The place is free: sending starts after some unanswered searches, not before
        Bus b;
        CHECK(b.search().empty());
        CHECK(b.frame(0xD8).empty());
        b.now += 3000; b.search();
        CHECK(b.info().state == BOX_LISTEN && b.sent == 0);
        b.now += 5000; b.search(); b.search();
        CHECK(b.info().state == BOX_READY);
        CHECK(b.search() == hex("03 06 F2 17 46 00 1F 00 87"));
        // Searches for other devices are not our business
        b.req({0x7F, 0x06, 0xB2, 0x00, 0x17, 0x46, 0x00, 0x0C});
        CHECK(b.ans({0x02, 0x06, 0xF2, 0x17, 0x46, 0x00, 0x0C, 0x00}).empty());
        b.req({0x01, 0x06, 0xB9, 0x30, 0x03, 0x01, 0x00});
        CHECK(b.ans({0x01, 0x02, 0xF9, 0x01}).empty());
        CHECK(b.frame(0x08).empty() && b.frame(0x5B).empty() && b.frame(0x1A).empty());
        CHECK(!b.info().registered);
        b.req({0x03, 0x06, 0xB9, 0x00, 0x1F, 0x00, 0x00});
        CHECK(b.ans() == hex("03 02 F9 00 FF FF FF FF 01"));
        CHECK(b.ans().empty());                                 // only once
        CHECK(b.info().registered);
        CHECK(b.info().badEcho == 0 && b.info().noEcho == 0);
    }
    {   // A real iNet box: never send
        Bus b;
        b.search();
        for (int i = 0; i < 20; i++) { b.search(true); b.now += 3000; }
        CHECK(b.info().state == BOX_OCCUPIED && b.sent == 0);
        b.search(); b.search(); b.search();                     // a few misses do not change that
        CHECK(b.info().state == BOX_OCCUPIED && b.sent == 0);
        b.now += 61000; b.makeReady();                          // taken off the bus
        CHECK(b.info().state == BOX_READY);
    }
    {   // ... also if it is only seen answering the poll
        Bus b;
        b.search();
        b.frame(0xD8, hex("FE FF FF FF FF FF FF FF 28"));
        b.frame(0x03);
        CHECK(b.info().state == BOX_OCCUPIED && b.sent == 0);
    }
    {   // Start, state, light on, light off
        Bus b;
        b.makeReady();
        CHECK(b.frame(0xD8) == hex("FF FF FF FF FF FF FF FF 27"));      // please read
        CHECK(!b.box.requestLight(true, 0, b.now));                     // no state yet
        CHECK(b.read() == hex("FA 00 1F 00 1A 00 00 22 FF FF FF 54 01 00 0A 00 A0"));
        b.message(0x0D, 0x00, {0x00, 0xFF});
        CHECK(b.ans() == hex("03 01 FB FF FF FF FF FF 00"));
        CHECK(b.frame(0xD8) == hex("FE FF FF FF FF FF FF FF 28"));
        b.message(0x51, 0x00, hex(ST_OFF));
        CHECK(b.ans() == hex("03 01 FB FF FF FF FF FF 00"));
        CHECK(b.info().statusSeq == 1 && b.info().status[10] == 0x01);

        // Counter like in the recording, then the command must be the same byte for byte
        for (int i = 1; i < 4; i++) b.read();
        CHECK(b.box.requestLight(true, 0, b.now));
        CHECK(!b.box.requestLight(false, 0, b.now));                    // one at a time
        CHECK(b.frame(0xD8)[0] == 0xFF);
        CHECK(b.read() == hex("FA 00 1F 00 1A 00 00 22 FF FF FF 54 01 10 50 04 CE 01 00 5E 0B FF FF 64 00 37 01 02 64 FF FF FF 0A 00 00 00 00"));
        CHECK(b.frame(0xD8)[0] == 0xFE);
        CHECK(b.info().result == BOX_CMD_SENT);
        b.message(0x0D, 0x03, {0x00, 0xFF});                            // acknowledges something else
        CHECK(b.info().result == BOX_CMD_SENT);
        b.ans();
        b.message(0x0D, 0x04, {0x00, 0xFF});
        CHECK(b.info().result == BOX_CMD_ACCEPTED);
        b.ans();
        b.box.clearResult();
        CHECK(b.box.requestLight(false, 0, b.now));
        Bytes m = b.read();
        CHECK(m.size() == 37 && m[17 + 10] == 0x00 && m[17 + 11] == 0x64);
        b.message(0x0D, 0x05, {0x02, 0xFF});                            // refused
        CHECK(b.info().result == BOX_CMD_REFUSED && b.info().refusedCode == 2);
        b.ans();
        // With a brightness
        CHECK(b.box.requestLight(true, 60, b.now));
        m = b.read();
        CHECK(m[17 + 10] == 0x02 && m[17 + 11] == 60);
        CHECK(aldeBoxChecksum(m.data(), 37) == m[16]);
        // Nobody acknowledges
        b.now += 11000; b.box.tick(b.now);
        CHECK(b.info().result == BOX_CMD_TIMEOUT);
        // An old state is not used
        b.now += 400000;
        CHECK(!b.box.requestLight(true, 0, b.now));
    }
    {   // Too late: silent, and the rest of a message is dropped
        Bus b;
        b.makeReady();
        b.late = true;
        CHECK(b.frame(0xD8).empty());
        b.send({0xBA, 0, 0x1F, 0, 0x1A, 0, 0, 0x22, 0xFF, 0xFF, 0xFF});
        CHECK(b.ans().empty());
        b.late = false;
        CHECK(b.ans().empty());
        CHECK(b.info().late == 2);
    }
    {   // TX not wired: stops after three tries, listens again later
        Bus b;
        b.makeReady();
        b.echo = false;
        for (int i = 0; i < 6; i++) b.frame(0xD8);
        CHECK(b.info().state == BOX_NO_ECHO && b.sent == 3);
        b.now += 61000; b.box.tick(b.now);
        CHECK(b.info().state == BOX_LISTEN);
    }
    {   // Somebody else sends at the same time: stops as well
        Bus b;
        b.makeReady();
        b.collide = true;
        for (int i = 0; i < 6; i++) b.frame(0xD8);
        CHECK(b.info().state == BOX_DISTURBED && b.sent == 3);
    }
    {   // Damaged requests and messages are ignored
        Bus b;
        b.makeReady();
        Bytes d = hex("03 06 B9 00 1F 00 00 FF 00");
        b.frame(0x3C, d);
        CHECK(b.ans().empty());
        Bytes m = {0xBB, 0, 0x1F, 0, 0x22, 0, 0, 0x22, 0xFF, 0xFF, 0xFF, 0x54, 1, 28, 0x51, 0, 0x12};
        Bytes st = hex(ST_OFF);
        m.insert(m.end(), st.begin(), st.end());
        b.send(m);
        CHECK(b.ans().empty() && b.info().statusSeq == 0);
        // 00 55 inside a request is data, not a header
        b.message(0x15, 0, hex("00 55 7D 00 55 D8 00 55 3C 00"));
        CHECK(b.ans() == hex("03 01 FB FF FF FF FF FF 00"));
    }
    {   // Random bytes: no crash, and never more than one answer per header
        Bus b;
        b.makeReady();
        uint32_t r = 1;
        uint8_t tx[ALDE_BOX_TX];
        for (int i = 0; i < 2000000; i++) {
            r = r * 1664525u + 1013904223u;
            const uint8_t pick[] = {0x00, 0x55, 0x3C, 0x7D, 0xD8, 0x03, 0x10, 0x21};
            uint8_t x = (r >> 28) & 1 ? pick[(r >> 24) & 7] : (uint8_t)(r >> 16);
            b.box.onByte(x, b.now += (r >> 30) == 0, true, tx);
        }
    }
    printf(fails ? "box: %d checks failed\n" : "box: all checks passed\n", fails);
    return fails ? 1 : 0;
}
