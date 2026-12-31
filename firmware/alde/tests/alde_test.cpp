// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
//
// Host test for alde_lin.cpp: synthetic bus traffic with the raw values that
// alde-3020he-lin verified against the panel's service menu (docs/PROTOCOL.md).
#include "alde_lin.h"
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static bool near(float a, float b) { return !std::isnan(a) && std::fabs(a - b) < 0.011f; }

// One frame as a plain UART sees it: 00 55 PID data... checksum
static void frame(std::vector<uint8_t>& out, uint8_t pid, std::vector<uint8_t> d, bool badCs = false) {
    out.push_back(0x00); out.push_back(0x55); out.push_back(pid);
    bool classic = ((pid & 0x3F) == 0x3C || (pid & 0x3F) == 0x3D);
    for (uint8_t b : d) out.push_back(b);
    uint8_t cs = aldeLinChecksum(pid, d.data(), (int)d.size(), classic);
    out.push_back(badCs ? (uint8_t)(cs ^ 0x01) : cs);
}
static void header(std::vector<uint8_t>& out, uint8_t pid) { out.push_back(0x00); out.push_back(0x55); out.push_back(pid); }

// ---- Line level simulation: senders with their own clock, one receiver ----
// Appends bytes to the line as (level, duration in seconds) steps.
struct Line {
    std::vector<std::pair<int, double>> seg;
    void bit(int level, double s) { seg.push_back({level, s}); }
    void byte(uint8_t b, double baud, int stop) {
        bit(0, 1 / baud);
        for (int i = 0; i < 8; i++) bit((b >> i) & 1, 1 / baud);
        bit(1, stop / baud);
    }
};
// UART receiver 8N1: start on a falling edge, samples in the middle of each bit, bytes with a
// framing error are delivered as well (as the ESP32 driver does)
static std::vector<uint8_t> uartReceive(const Line& l, double baud) {
    std::vector<uint8_t> out;
    std::vector<double> end;
    double total = 0;
    for (auto& s : l.seg) { total += s.second; end.push_back(total); }
    size_t cur = 0;
    auto level = [&](double t) {              // t only moves forward, except for less than a byte
        while (cur > 0 && end[cur - 1] > t) cur--;
        while (cur < end.size() && end[cur] <= t) cur++;
        return cur < end.size() ? l.seg[cur].first : 1;
    };
    const double bt = 1 / baud, step = bt / 16;
    int prev = 1;
    for (double t = 0; t < total;) {
        int v = level(t);
        bool edge = prev == 1 && v == 0;
        prev = v;
        if (!edge || level(t + 0.5 * bt)) { t += step; continue; }
        uint8_t b = 0;
        for (int i = 0; i < 8; i++) b |= (uint8_t)(level(t + (1.5 + i) * bt) << i);
        out.push_back(b);
        prev = level(t + 9.5 * bt);
        t += 9.5 * bt + step;
    }
    return out;
}
// Header from the panel (two stop bits), answer from the panel or from the heater
static void lineFrame(Line& l, uint8_t pid, std::vector<uint8_t> d, double headBaud, double ansBaud, int ansStop) {
    l.bit(1, 0.003);
    l.bit(0, 14 / headBaud);                  // break
    l.bit(1, 2 / headBaud);
    l.byte(0x55, headBaud, 2);
    l.byte(pid, headBaud, 2);
    l.bit(1, 0.001);
    d.push_back(aldeLinChecksum(pid, d.data(), (int)d.size(), false));
    for (uint8_t b : d) l.byte(b, ansBaud, ansStop);
}

// The 11-slot schedule 03 C4 85 06 47 08 D3 55 D6 97 5B with values from the docs
static void cycle(std::vector<uint8_t>& out, bool acAwake) {
    frame(out, 0x03, {0x90, 0x0B, 0, 0, 0, 0, 0, 0});              // 23.0 C
    frame(out, 0xC4, {0x9E, 0x0C, 0, 0, 0, 0, 0, 0});              // hot water 50.0 = flow
    frame(out, 0x85, {0x04, 0, 0, 0, 0, 0, 0, 0});                 // gas on
    frame(out, 0x06, {0xD0, 0x07, 0, 0, 0, 0, 0, 0});              // 2000 W permitted
    frame(out, 0x47, {0x86, 0x0B, 0, 0, 0, 0x04, 0, 0});           // room 22.0 C
    if (acAwake) frame(out, 0x08, {0x8A, 0x0B, 0, 0, 0, 0, 0, 0}); else header(out, 0x08);
    frame(out, 0xD3, {0x30, 0x0C, 0, 0, 0, 0, 0, 0});              // PCB 39.0
    frame(out, 0x55, {0xE8, 0x03, 0, 0, 0, 0, 0, 0});              // 1000 W applied
    frame(out, 0xD6, {0, 0, 0, 0, 0xA8, 0x0C, 0x1D, 0x85});        // water 51.0, battery 13.09
    frame(out, 0x97, {0xFF, 0xFF, 0x8A, 0x0B, 0, 0, 40, 0});       // AC light 40 %
    frame(out, 0x5B, {0xC6, 0x0C, 0xD1, 0x80, 0, 0, 100, 0});      // glycol 54.0, 2.09 A, fan 3200
}

int main() {
    // 1. Full cycle, fed byte by byte (worst case for the framing)
    {
        AldeLin lin;
        std::vector<uint8_t> bus;
        cycle(bus, false);
        cycle(bus, false);   // second cycle: the last frame of the first one is delimited by the next header
        for (size_t i = 0; i < bus.size(); i++) lin.feed(&bus[i], 1, 1000);
        const AldeReadings& r = lin.readings();
        CHECK(near(r.setpoint, 23.0f), "setpoint %.2f", r.setpoint);
        CHECK(near(r.room, 22.0f), "room %.2f", r.room);
        CHECK(near(r.glycol, 54.0f), "glycol %.2f", r.glycol);
        CHECK(near(r.water, 51.0f), "water %.2f", r.water);
        CHECK(near(r.pcb, 39.0f), "pcb %.2f", r.pcb);
        CHECK(near(r.hotwater_target, 50.0f), "hotwater %.2f", r.hotwater_target);
        CHECK(near(r.mains_current, 2.09f), "current %.2f", r.mains_current);
        CHECK(near(r.battery, 13.09f), "battery %.2f", r.battery);
        CHECK(near(r.el_allowed, 2000.0f), "el_allowed %.0f", r.el_allowed);
        CHECK(near(r.el_power, 1000.0f), "el_power %.0f", r.el_power);
        CHECK(near(r.burner_fan, 3200.0f), "fan %.0f", r.burner_fan);
        CHECK(near(r.gas, 1.0f), "gas %.0f", r.gas);
        CHECK(near(r.ac_light, 40.0f), "ac_light %.0f", r.ac_light);
        CHECK(lin.stats().frames_bad == 0, "bad frames %u", lin.stats().frames_bad);
        CHECK(lin.stats().headers_empty == 2, "empty headers %u", lin.stats().headers_empty);
        CHECK(lin.busOk(1000), "bus not ok");
        lin.tick(1000);
        CHECK(near(lin.readings().ac_active, 0.0f), "ac_active %.0f", lin.readings().ac_active);
        CHECK(lin.takeChanged() && !lin.takeChanged(), "changed flag");
    }
    // 2. Sentinels, unknown gas byte, bad checksum, hot water off, AC awake, bus timeout
    {
        AldeLin lin;
        std::vector<uint8_t> bus;
        cycle(bus, true);
        cycle(bus, true);
        cycle(bus, true);                                         // 0x08 keeps coming: AC unit enabled
        frame(bus, 0x47, {0xFF, 0xFF, 0, 0, 0, 0, 0, 0});         // sentinel: room keeps 22.0
        frame(bus, 0x85, {0x07, 0, 0, 0, 0, 0, 0, 0});            // unknown: gas stays on
        frame(bus, 0x03, {0x59, 0x0B, 0, 0, 0, 0, 0, 0}, true);   // 17.5 C but bad checksum: ignored
        frame(bus, 0xC4, {0xAA, 0x0A, 0, 0, 0, 0, 0, 0});         // 0.0 = hot water off, must pass
        frame(bus, 0x5B, {0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0});   // sentinels; fan 0 = burner off
        header(bus, 0x03);                                        // delimiter
        lin.feed(bus.data(), bus.size(), 2000);
        const AldeReadings& r = lin.readings();
        CHECK(near(r.room, 22.0f), "room after sentinel %.2f", r.room);
        CHECK(near(r.gas, 1.0f), "gas after unknown byte %.0f", r.gas);
        CHECK(near(r.setpoint, 23.0f), "setpoint after bad checksum %.2f", r.setpoint);
        CHECK(lin.stats().frames_bad == 1, "bad frames %u", lin.stats().frames_bad);
        CHECK(near(r.hotwater_target, 0.0f), "hot water off %.2f", r.hotwater_target);
        CHECK(near(r.glycol, 54.0f), "glycol after sentinel %.2f", r.glycol);
        CHECK(near(r.mains_current, 2.09f), "current after 0xFFFF %.2f", r.mains_current);
        CHECK(near(r.burner_fan, 0.0f), "fan off %.0f", r.burner_fan);
        lin.tick(2000);
        CHECK(near(lin.readings().ac_active, 1.0f), "ac_active %.0f", lin.readings().ac_active);
        CHECK(!lin.busOk(2000 + AldeLin::BUS_TIMEOUT_MS + 1), "bus still ok after timeout");
    }
    // 2b. AC unit: dormant (0x97 only) = off, awake = target, compressor
    {
        AldeLin lin;
        std::vector<uint8_t> b;
        frame(b, 0x97, {0xFF, 0xFF, 0x8A, 0x0B, 0, 0x00, 0, 0});    // dormant, default 22.0
        header(b, 0x08);
        header(b, 0x03);
        lin.feed(b.data(), b.size(), 1000);
        lin.tick(1000);
        CHECK(near(lin.readings().ac_active, 0.0f), "dormant %.0f", lin.readings().ac_active);
        CHECK(std::isnan(lin.readings().ac_target), "default taken as target");
        CHECK(lin.acState(1000) == ALDE_AC_PRESENT, "present");
        CHECK(lin.frame(0x08).empty == 1 && lin.frame(0x08).count == 0, "empty header counted");
        b.clear();
        frame(b, 0x08, {0xA4, 0x0B, 0, 0, 0, 0, 0, 0});
        frame(b, 0x97, {0xFF, 0xFF, 0xA4, 0x0B, 0, 0x05, 100, 0});  // 25.0, compressor on, light on
        header(b, 0x03);
        lin.feed(b.data(), b.size(), 2000);
        lin.tick(2000);
        CHECK(near(lin.readings().ac_active, 1.0f), "awake %.0f", lin.readings().ac_active);
        CHECK(near(lin.readings().ac_target, 25.0f), "target %.1f", lin.readings().ac_target);
        CHECK(near(lin.readings().ac_mode, 5.0f), "mode %.0f", lin.readings().ac_mode);
        CHECK(near(lin.readings().ac_light, 100.0f), "light %.0f", lin.readings().ac_light);
    }
    // 2b2. Compact 3020 with an Aventa (recorded): 0x08 stays silent, the mode in 0x97 says "on"
    {
        AldeLin lin;
        auto step = [&](std::vector<uint8_t> d, uint32_t ms) {
            std::vector<uint8_t> b;
            frame(b, 0x97, d);
            header(b, 0x08);
            header(b, 0x03);
            lin.feed(b.data(), b.size(), ms);
            lin.tick(ms);
        };
        step({0x48, 0x0B, 0x90, 0x0B, 0x73, 0x00, 0x00, 0x00}, 1000);
        CHECK(near(lin.readings().ac_active, 0.0f) && near(lin.readings().ac_mode, 0.0f), "off before");
        CHECK(near(lin.readings().ac_fan, 0.0f), "fan while off %.0f", lin.readings().ac_fan);
        step({0x79, 0x0B, 0x90, 0x0B, 0x72, 0x07, 0x00, 0x00}, 2000);
        CHECK(near(lin.readings().ac_active, 1.0f), "on %.0f", lin.readings().ac_active);
        CHECK(near(lin.readings().ac_mode, 7.0f), "auto %.0f", lin.readings().ac_mode);
        CHECK(near(lin.readings().ac_fan, 2.0f), "medium %.0f", lin.readings().ac_fan);
        CHECK(near(lin.readings().ac_target, 23.0f), "target %.1f", lin.readings().ac_target);
        step({0x95, 0x0B, 0x90, 0x0B, 0x71, 0x07, 0x00, 0x00}, 3000);
        CHECK(near(lin.readings().ac_fan, 1.0f), "low %.0f", lin.readings().ac_fan);
        step({0x8F, 0x0B, 0x90, 0x0B, 0x73, 0x00, 0x00, 0x00}, 4000);
        CHECK(near(lin.readings().ac_active, 0.0f), "off again %.0f", lin.readings().ac_active);
        CHECK(near(lin.readings().ac_fan, 0.0f), "fan off %.0f", lin.readings().ac_fan);
    }
    // 2b3. Compact 3020 with an AC unit (recorded): 0x97 @6 stays 0, the light level is in 0x08
    {
        AldeLin lin;
        auto step = [&](std::vector<uint8_t> cmd, std::vector<uint8_t> d, uint32_t ms) {
            std::vector<uint8_t> b;
            if (cmd.empty()) header(b, 0x08); else frame(b, 0x08, cmd);
            frame(b, 0x97, d);
            header(b, 0x03);
            lin.feed(b.data(), b.size(), ms);
            lin.tick(ms);
        };
        const AldeReadings& r = lin.readings();
        const std::vector<uint8_t> off = {0x65, 0x0B, 0x86, 0x0B, 0x71, 0x00, 0x00, 0x00};
        const std::vector<uint8_t> on = {0x66, 0x0B, 0x86, 0x0B, 0x73, 0x00, 0x00, 0x00};
        step({}, off, 1000);
        CHECK(std::isnan(r.ac_light), "light known from 0x97 = 0");
        for (uint32_t t : {2000, 2400}) step({0x86, 0x0B, 0x71, 0x00, 0x00, 0x00, 0x64, 0xFF}, off, t);
        CHECK(near(r.ac_light, 100.0f) && near(r.ac_active, 0.0f), "light on %.0f active %.0f", r.ac_light, r.ac_active);
        for (uint32_t t : {4000, 4400}) step({0x86, 0x0B, 0x71, 0x00, 0x00, 0x00, 0x00, 0xFF}, off, t);
        CHECK(near(r.ac_active, 0.0f), "light off switches the AC unit on");
        step({}, off, 7100);
        CHECK(near(r.ac_light, 0.0f), "light off %.0f", r.ac_light);
        step({0x86, 0x0B, 0x71, 0x00, 0x00, 0x00, 0x64, 0xFF}, off, 8000);
        // Switched on, the unit still waits (no mode), then a new target: 0x00 for 1.5 s
        step({0x86, 0x0B, 0x73, 0x00, 0x00, 0x00, 0x7B, 0xFF}, on, 10000);
        CHECK(near(r.ac_active, 1.0f) && near(r.ac_mode, 0.0f), "enabled %.0f", r.ac_active);
        step({0x86, 0x0B, 0x73, 0x00, 0x00, 0x00, 0x00, 0xFF}, on, 12000);
        CHECK(near(r.ac_light, 0.0f), "a target over the external bus switches the light off %.0f", r.ac_light);
        step({0x4A, 0x0B, 0x73, 0x05, 0x00, 0x00, 0x7B, 0xFF}, {0x66, 0x0B, 0x4A, 0x0B, 0x73, 0x05, 0x00, 0x00}, 13500);
        step({}, {0x66, 0x0B, 0x4A, 0x0B, 0x73, 0x05, 0x00, 0x00}, 20000);
        CHECK(near(r.ac_light, 0.0f), "light after a new target %.0f", r.ac_light);
        CHECK(near(r.ac_target, 16.0f) && near(r.ac_mode, 5.0f), "target %.1f", r.ac_target);
        // The remote may switch the light on unseen: "off" becomes unknown, "on" stays
        step({}, off, 73000);
        CHECK(std::isnan(r.ac_light), "light off still claimed %.0f", r.ac_light);
        step({0x86, 0x0B, 0x71, 0x00, 0x00, 0x00, 0x64, 0xFF}, off, 74000);
        step({}, off, 200000);
        CHECK(near(r.ac_light, 100.0f), "light on again %.0f", r.ac_light);
        // Target changed on the panel itself (recorded): no light command, the light stays on
        step({0x63, 0x0B, 0x73, 0x05, 0x00, 0x00, 0x7B, 0xFF}, {0x88, 0x0B, 0x63, 0x0B, 0x73, 0x05, 0x00, 0x00}, 201000);
        step({0x4F, 0x0B, 0x73, 0x05, 0x00, 0x00, 0x7B, 0xFF}, {0x80, 0x0B, 0x4F, 0x0B, 0x73, 0x05, 0x00, 0x00}, 202000);
        step({}, {0x80, 0x0B, 0x4F, 0x0B, 0x73, 0x05, 0x00, 0x00}, 270000);
        CHECK(near(r.ac_light, 100.0f) && near(r.ac_target, 16.5f), "panel target: light %.0f target %.1f", r.ac_light, r.ac_target);
    }
    // 2b4. Fault code in 0x5B @7 (recorded during a fault and after it)
    {
        AldeLin lin;
        for (uint8_t code : {0x14, 0x00}) {
            std::vector<uint8_t> b;
            frame(b, 0x5B, {0x26, 0x0C, 0xFF, 0x7F, 0xFF, 0x7F, 0x00, code});
            header(b, 0x03);
            lin.feed(b.data(), b.size(), 1000);
            CHECK(near(lin.readings().fault, code), "fault %.0f", lin.readings().fault);
        }
    }
    // 2c. The panel looks for an AC unit and nobody answers (recorded on a Compact 3020)
    {
        AldeLin lin;
        std::vector<uint8_t> b;
        frame(b, 0x03, {0x68, 0x0B, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF});
        frame(b, 0x3C, {0x7F, 0x06, 0xB2, 0x00, 0x17, 0x46, 0x00, 0x0C});
        header(b, 0x7D);
        header(b, 0x03);
        lin.feed(b.data(), b.size(), 1000);
        lin.tick(1000);
        CHECK(std::isnan(lin.readings().ac_active), "AC state without an AC unit");
        CHECK(lin.acState(1000) == ALDE_AC_MISSING, "missing %d", lin.acState(1000));
        CHECK(lin.frame(0x3D).empty == 1, "3D without answer");
        b.clear();
        frame(b, 0x7D, {0x02, 0x06, 0xF2, 0x17, 0x46, 0x00, 0x0C, 0x00});   // identification of an AC unit
        header(b, 0x03);
        lin.feed(b.data(), b.size(), 2000);
        CHECK(lin.acState(2000) == ALDE_AC_PRESENT, "identified %d", lin.acState(2000));
        CHECK(lin.acState(2000 + AldeLin::AC_BUS_TIMEOUT_MS) == ALDE_AC_UNKNOWN, "stale");
    }
    // 2d. The seconds counter in the heater's status block is not a new diagnostic frame
    {
        static int seen;
        seen = 0;
        AldeLin lin;
        lin.onDiagNew = [](uint8_t, const uint8_t*, int) { seen++; };
        std::vector<uint8_t> b;
        for (uint8_t k = 0; k < 5; k++) frame(b, 0x7D, {0x01, 0x23, 0x6C, 0x6C, 0x6E, 0x6E, 0x6E, k});
        frame(b, 0x7D, {0x01, 0x23, 0x6C, 0x6D, 0x6E, 0x6E, 0x6E, 9});
        header(b, 0x03);
        lin.feed(b.data(), b.size(), 1000);
        CHECK(seen == 2, "new diagnostic frames %d", seen);
    }
    // 3. Garbage without headers must not grow the buffer or crash
    {
        AldeLin lin;
        std::vector<uint8_t> junk(5000, 0xA5);
        lin.feed(junk.data(), junk.size(), 10);
        CHECK(lin.stats().frames_ok == 0 && !lin.busOk(10), "junk produced frames");
    }
    // 4. Raw frame table: counts, change mask per byte, reset
    {
        AldeLin lin;
        std::vector<uint8_t> b;
        frame(b, 0x55, {0x64, 0x00, 0x64, 0x00, 0x96, 0x00, 0x00, 0xFF});
        frame(b, 0x55, {0x64, 0x00, 0x65, 0x00, 0x96, 0x00, 0x00, 0xFF});
        frame(b, 0x55, {0x64, 0x00, 0x65, 0x00, 0x97, 0x00, 0x00, 0xFF});
        header(b, 0x08);   // closes the last frame
        lin.feed(b.data(), b.size(), 100);
        const AldeLinFrame& f = lin.frame(0x15);
        CHECK(f.count == 3, "frame count %u", (unsigned)f.count);
        CHECK(f.changes == 2, "frame changes %u", (unsigned)f.changes);
        CHECK(f.mask == 0x14, "change mask %02X", f.mask);
        CHECK(f.len == 8 && f.data[4] == 0x97, "last data");
        lin.resetFrames();
        CHECK(lin.frame(0x15).count == 0, "reset");
    }
    // 5. Compact 3020 whose heater answers faster than the panel (about 10100 baud, one stop bit)
    for (double heater : {9600.0, 10106.0, 10250.0}) {
        for (double panel : {9450.0, 9600.0, 9750.0}) {
            Line l;
            for (int i = 0; i < 2; i++) {
                lineFrame(l, 0x47, {0x8F, 0x0B, 0xFF, 0xFF, 0x2A, 0x00, 0x20, 0x44}, panel, panel, 2);
                lineFrame(l, 0xD3, {0xBC, 0x0C, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF}, panel, heater, 1);
                lineFrame(l, 0x55, {0x00, 0x00, 0x2F, 0xF5, 0xFC, 0x08, 0xFF, 0xFF}, panel, heater, 1);
                lineFrame(l, 0xD6, {0xFF, 0x0D, 0xFF, 0xFF, 0xC6, 0x0C, 0xFF, 0x84}, panel, heater, 1);
                lineFrame(l, 0x5B, {0x2A, 0x0D, 0xFF, 0x7F, 0xFF, 0x7F, 0x6D, 0x00}, panel, heater, 1);
            }
            lineFrame(l, 0x47, {0x8F, 0x0B, 0xFF, 0xFF, 0x2A, 0x00, 0x20, 0x44}, panel, panel, 2);
            l.bit(1, 0.01);
            std::vector<uint8_t> rx = uartReceive(l, ALDE_LIN_RX_BAUD);
            AldeLin lin;
            lin.feed(rx.data(), rx.size(), 100);
            const AldeReadings& r = lin.readings();
            CHECK(lin.stats().frames_bad == 0 && lin.stats().frames_ok == 10, "heater %.0f panel %.0f: ok %u bad %u",
                  heater, panel, (unsigned)lin.stats().frames_ok, (unsigned)lin.stats().frames_bad);
            CHECK(near(r.room, 22.9f) && near(r.pcb, 53.0f) && near(r.water, 54.0f) && near(r.battery, 12.79f), "values");
            CHECK(near(r.glycol, 64.0f) && near(r.burner_fan, 3488.0f) && near(r.el_power, 0.0f), "values 5B/55");
            CHECK(std::isnan(r.mains_current), "mains current without a sensor must stay unknown");
        }
    }
    // 6. The same heater received at exactly 9600 baud gives the damaged bytes seen in the field
    {
        Line l;
        std::vector<uint8_t> d = {0x00, 0x00, 0x2F, 0xF5, 0xFC, 0x08, 0xFF, 0xFF};
        l.bit(1, 0.001);
        d.push_back(aldeLinChecksum(0x55, d.data(), 8, false));
        for (uint8_t b : d) l.byte(b, 9600 * 1.055, 1);
        l.bit(1, 0.01);
        CHECK(uartReceive(l, 9600) == (std::vector<uint8_t>{0x00, 0x2F, 0x7D, 0x08, 0xFF}), "field pattern");
    }
    // 7. A shortened frame with a checksum that fits by chance is no reading
    {
        AldeLin lin;
        std::vector<uint8_t> b;
        frame(b, 0x5B, {0xC6, 0x0C, 0x7F, 0x09, 0x2C});
        header(b, 0x03);
        lin.feed(b.data(), b.size(), 100);
        CHECK(std::isnan(lin.readings().glycol) && std::isnan(lin.readings().mains_current), "short frame decoded");
    }
    // 8. 230 V bit (0xD6 byte 1): frames recorded without mains (pump off / on) and with mains
    {
        AldeLin lin;
        CHECK(std::isnan(lin.readings().mains), "mains known without a frame");
        const uint8_t state[] = {0x05, 0x0D, 0x0F};
        for (uint8_t s : state) {
            std::vector<uint8_t> b;
            frame(b, 0xD6, {0xFF, s, 0xFF, 0xFF, 0x86, 0x0B, 0x3B, 0x85});
            header(b, 0x03);
            lin.feed(b.data(), b.size(), 100);
            CHECK(near(lin.readings().mains, s == 0x0F ? 1.0f : 0.0f), "mains for %02X", s);
        }
    }
    // 9. Log callbacks: status changes and new diagnostic frames only
    {
        static int sig, diag;
        sig = diag = 0;
        AldeLin lin;
        lin.onSignalChange = [](uint8_t, const uint8_t*, int) { sig++; };
        lin.onDiagNew = [](uint8_t, const uint8_t*, int) { diag++; };
        std::vector<uint8_t> b;
        frame(b, 0xD6, {0xFF, 0x0D, 0xFF, 0xFF, 0x86, 0x0B, 0x3B, 0x85});   // first one: reported
        frame(b, 0xD6, {0xFF, 0x0D, 0xFF, 0xFF, 0x7C, 0x0B, 0x45, 0x85});   // water / battery only
        frame(b, 0xD6, {0xFF, 0x0F, 0xFF, 0xFF, 0x7C, 0x0B, 0x45, 0x85});   // status: reported
        for (int i = 0; i < 3; i++) {
            frame(b, 0x3C, {0x01, 0x06, 0xB9, 0x30, 0x03, 0x01, 0x00, 0xFF});
            frame(b, 0x7D, {0x01, 0x02, 0xF9, 0x01, 0xFF, 0xFF, 0xFF, 0xFF});
        }
        frame(b, 0x7D, {0x01, 0x02, 0xF9, 0x02, 0xFF, 0xFF, 0xFF, 0xFF});
        header(b, 0x03);
        lin.feed(b.data(), b.size(), 100);
        CHECK(sig == 2, "signal changes %d", sig);
        CHECK(diag == 3 && lin.stats().frames_bad == 0, "new diagnostic frames %d", diag);
        lin.resetFrames();
        lin.feed(b.data(), b.size(), 200);
        CHECK(diag == 6, "after reset %d", diag);
    }
    if (failures) { printf("%d FAILURE(S)\n", failures); return 1; }
    printf("ALL ALDE TESTS PASSED\n");
    return 0;
}
