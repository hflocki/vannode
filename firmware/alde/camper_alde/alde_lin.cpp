// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
//
// Decoding based on Mellowgroup-dk/alde-3020he-lin (MIT), see alde_lin.h.

#include "alde_lin.h"
#include <math.h>
#include <string.h>

// ---- Encodings (docs/PROTOCOL.md of alde-3020he-lin) ----------------------
//
// Temperature: 16-bit LE decikelvin, T = (raw - 2730) / 10.
//   0xFFFF and 0x7FFF are "not available" and are dropped (value stays as it is).
// Current/voltage: 16-bit LE with bit 15 as type marker, x = (raw & 0x7FFF) / 100.
//   NO sentinel filter here - 0x7FFF is a legal reading after masking. 0xFFFF
//   (-> 327.67) is caught by the plausibility gate at the call site.
// The two encodings share a bit pattern and must not share a filter.

static bool u16(const uint8_t* d, int n, int off, uint16_t* out) {
    if (off + 1 >= n) return false;
    *out = (uint16_t)(d[off] | (d[off + 1] << 8));
    return true;
}

static bool dk(const uint8_t* d, int n, int off, float* out) {
    uint16_t raw;
    if (!u16(d, n, off, &raw)) return false;
    if (raw == 0xFFFF || raw == 0x7FFF) return false;
    *out = ((int)raw - 2730) / 10.0f;
    return true;
}

static bool b15(const uint8_t* d, int n, int off, float* out) {
    uint16_t raw;
    if (!u16(d, n, off, &raw)) return false;
    *out = (raw & 0x7FFF) / 100.0f;
    return true;
}

uint8_t aldeLinChecksum(uint8_t pid, const uint8_t* d, int n, bool classic) {
    uint16_t sum = classic ? 0 : pid;
    for (int k = 0; k < n; k++) {
        sum += d[k];
        if (sum > 0xFF) sum = (sum & 0xFF) + 1;
    }
    return (uint8_t)~sum;
}

AldeLin::AldeLin() : onSignalChange(nullptr), onDiagNew(nullptr), len_(0), changed_(false),
                     diagCount_(0), diagNext_(0), lightOffMs_(0), lightIn97_(false),
                     acIdleCount_(0), acIdleLight_(0) {
    float* f = (float*)&r_;
    for (size_t i = 0; i < sizeof(r_) / sizeof(float); i++) f[i] = NAN;
    memset(&s_, 0, sizeof(s_));
    memset(last_, 0, sizeof(last_));
    memset(lastLen_, 0, sizeof(lastLen_));
    memset(f_, 0, sizeof(f_));
}

void AldeLin::resetFrames() {
    memset(f_, 0, sizeof(f_));
    diagCount_ = diagNext_ = 0;
}

// Byte of the heater's status block (0x3D, 97 bytes, read every 10 s) that only counts the seconds
// since power-up: parts 0x23 and 0x24. -1 = none
static int diagCounterByte(uint8_t pid, const uint8_t* d, int n) {
    if ((pid & 0x3F) != 0x3D || n != 8 || d[0] != 0x01) return -1;
    return d[1] == 0x23 ? 7 : d[1] == 0x24 ? 2 : -1;
}

bool AldeLin::diagIsNew(uint8_t pid, const uint8_t* d, int n) {
    int skip = diagCounterByte(pid, d, n);
    for (int i = 0; i < diagCount_; i++) {
        if (diag_[i].pid != pid || diag_[i].len != n) continue;
        bool same = true;
        for (int k = 0; same && k < n; k++) same = k == skip || diag_[i].data[k] == d[k];
        if (same) return false;
    }
    DiagSeen& s = diag_[diagNext_];   // full: the oldest entry is replaced
    s.pid = pid;
    s.len = (uint8_t)n;
    memcpy(s.data, d, n);
    diagNext_ = (diagNext_ + 1) % DIAG_MAX;
    if (diagCount_ < DIAG_MAX) diagCount_++;
    return true;
}

// Bytes that hold a decoded measurement (bit k = byte k), see onSignalChange
static uint8_t measuredBytes(uint8_t pid) {
    switch (pid) {
    case 0x47:                    // room
    case 0x97:                    // sensor of the AC unit
    case 0xD3: return 0x03;       // PCB
    case 0x5B: return 0x43;       // glycol, burner fan
    case 0xD6: return 0xF0;       // water, battery
    default:   return 0;
    }
}

void AldeLin::recordFrame(uint8_t pid, const uint8_t* d, int n, uint32_t now_ms) {
    AldeLinFrame& f = f_[pid & 0x3F];
    if (f.count > 0) {
        bool diff = f.len != n;
        for (int k = 0; k < n; k++)
            if (k >= f.len || f.data[k] != d[k]) { f.mask |= (uint8_t)(1 << k); diff = true; }
        if (diff) f.changes++;
    }
    f.count++;
    f.len = (uint8_t)n;
    memcpy(f.data, d, n);
    f.last_ms = now_ms ? now_ms : 1;
}

void AldeLin::set(float& field, float v) {
    // Exact compare on purpose: the bus repeats identical raw values every 388 ms
    if (isnan(field) || field != v) {
        field = v;
        changed_ = true;
    }
}

bool AldeLin::takeChanged() {
    bool c = changed_;
    changed_ = false;
    return c;
}

bool AldeLin::busOk(uint32_t now_ms) const {
    return s_.last_frame_ms != 0 && now_ms - s_.last_frame_ms < BUS_TIMEOUT_MS;
}

bool AldeLin::acOn(uint32_t now_ms) const {
    return (s_.last_ac_on_ms && now_ms - s_.last_ac_on_ms < AC_TIMEOUT_MS)
        || (s_.last_ac_enabled_ms && now_ms - s_.last_ac_enabled_ms < AC_TIMEOUT_MS);
}

void AldeLin::tick(uint32_t now_ms) {
    if (lightOffMs_ && now_ms - lightOffMs_ >= AC_LIGHT_KNOWN_MS) {
        lightOffMs_ = 0;
        if (!isnan(r_.ac_light)) { r_.ac_light = NAN; changed_ = true; }
    }
    // Two signs of a running AC unit: a mode in 0x97 @5, or repeated commands in 0x08 (on some units
    // every 3-5 s while enabled; one Compact 3020 with an Aventa in auto mode never sends it).
    // Only meaningful while the bus runs at all.
    // Without any AC unit on the bus the value stays unknown instead of claiming "off".
    if (!busOk(now_ms) || s_.last_ac_bus_ms == 0) return;
    set(r_.ac_active, acOn(now_ms) ? 1.0f : 0.0f);
}

AldeAcState AldeLin::acState(uint32_t now_ms) const {
    if (s_.last_ac_bus_ms && now_ms - s_.last_ac_bus_ms < AC_BUS_TIMEOUT_MS) return ALDE_AC_PRESENT;
    if (s_.last_ac_search_ms && now_ms - s_.last_ac_search_ms < AC_BUS_TIMEOUT_MS) return ALDE_AC_MISSING;
    return ALDE_AC_UNKNOWN;
}

void AldeLin::feed(const uint8_t* data, size_t n, uint32_t now_ms) {
    while (n > 0) {
        int room = BUF_MAX - len_;
        if (room == 0) {
            // Emergency brake: keep the newer half. Normally parse() drains the buffer.
            memmove(buf_, buf_ + BUF_MAX / 2, BUF_MAX / 2);
            len_ = BUF_MAX / 2;
            room = BUF_MAX - len_;
        }
        int take = (int)n < room ? (int)n : room;
        memcpy(buf_ + len_, data, take);
        len_ += take;
        data += take;
        n -= take;
        parse(now_ms);
    }
}

// A LIN break plus sync byte arrives at a plain UART as 0x00 0x55, followed by
// the protected ID. A frame is delimited by the FOLLOWING header, so the last frame
// stays in the buffer until the next header arrives.
void AldeLin::parse(uint32_t now_ms) {
    int i = 0;
    while (true) {
        int h = -1;
        for (int k = i; k + 2 < len_; k++)
            if (buf_[k] == 0x00 && buf_[k + 1] == 0x55) { h = k; break; }
        if (h < 0) break;

        int nxt = -1;
        for (int k = h + 3; k + 2 < len_; k++)
            if (buf_[k] == 0x00 && buf_[k + 1] == 0x55) { nxt = k; break; }
        if (nxt < 0) { i = h; break; }

        uint8_t pid = buf_[h + 2];
        int raw = nxt - (h + 3);
        if (raw == 0) {
            s_.headers_empty++;
            f_[pid & 0x3F].empty++;
        } else {
            int dlen = raw - 1;
            const uint8_t* d = &buf_[h + 3];
            uint8_t cs = buf_[nxt - 1];
            uint8_t fid = pid & 0x3F;
            bool classic = (fid == 0x3C || fid == 0x3D);
            // Some heaters (older 3010/3020 generations) send all frames with the classic checksum
            // (data only, LIN 1.x): accepted as well, counted separately
            bool ok = dlen >= 1 && dlen <= 8 && aldeLinChecksum(pid, d, dlen, classic) == cs;
            if (!ok && !classic && dlen >= 1 && dlen <= 8 && aldeLinChecksum(pid, d, dlen, true) == cs) {
                ok = true;
                s_.frames_classic++;
            }
            if (!ok) {
                s_.frames_bad++;
                if (s_.bad_by_id[fid] < 0xFFFF) s_.bad_by_id[fid]++;
                s_.bad_len[fid] = raw > 255 ? 255 : (uint8_t)raw;
                memcpy(s_.bad_raw[fid], d, raw < 11 ? raw : 11);
            } else {
                s_.frames_ok++;
                s_.last_frame_ms = now_ms ? now_ms : 1;
                handleFrame(pid, d, dlen, now_ms);
            }
        }
        i = nxt;
    }
    // Drop everything before the first unfinished header
    if (i > 0) {
        memmove(buf_, buf_ + i, len_ - i);
        len_ -= i;
    } else if (len_ > 2 && !(buf_[0] == 0x00 && buf_[1] == 0x55)) {
        // No header at the start: keep only the last byte (could be a 0x00 of the next header)
        buf_[0] = buf_[len_ - 1];
        len_ = 1;
    }
}

// 0x08: command of the panel to the AC unit, 0x97 follows about 0.1 s later (recorded on a
// Compact 3020). @0-1 target, @2 fan, @3 mode, @6 light level in percent, 0x7B = no light command.
void AldeLin::handleAcCommand(const uint8_t* d, uint32_t now_ms) {
    const uint32_t stamp = now_ms ? now_ms : 1;
    // Switching the light sends two frames as well, also while the AC unit is off. So a frame
    // without a mode counts as "enabled" only with 0x7B or when it keeps being repeated.
    if (d[3] != 0x00 || d[6] == 0x7B) {
        acIdleCount_ = 0;
        s_.last_ac_enabled_ms = stamp;
    } else {
        if (acIdleCount_ == 0 || d[6] != acIdleLight_ || now_ms - s_.last_ac_ms >= AC_TIMEOUT_MS) acIdleCount_ = 0;
        acIdleLight_ = d[6];
        if (acIdleCount_ < 3) acIdleCount_++;
        if (acIdleCount_ >= 3) s_.last_ac_enabled_ms = stamp;
    }
    s_.last_ac_ms = stamp;
    if (d[6] == 0x00) s_.last_light_off_ms = stamp;
    else if (d[6] <= 100) s_.last_light_on_ms = stamp;

    if (lightIn97_) return;
    if (d[6] == 0x00) {
        // Also sent for about 1.5 s after every command over the external panel bus, and the light
        // really goes out then. A target set on the panel itself keeps 0x7B and the light stays on.
        // The IR remote can switch it on again and nothing on the bus tells: after a while the
        // level is unknown, see tick()
        lightOffMs_ = stamp;
        set(r_.ac_light, 0.0f);
    } else if (d[6] <= 100) {
        lightOffMs_ = 0;
        set(r_.ac_light, (float)d[6]);
    }
}

void AldeLin::handleFrame(uint8_t pid, const uint8_t* d, int n, uint32_t now_ms) {
    uint8_t fid = pid & 0x3F;
    recordFrame(pid, d, n, now_ms);
    const uint32_t stamp = now_ms ? now_ms : 1;
    if (fid == 0x3C || fid == 0x3D) {         // diagnostics: not needed for the readings
        // "Read by identifier", supplier 0x4617, function 0x0Cxx = air conditioning unit
        if (n == 8 && fid == 0x3C && d[1] == 0x06 && d[2] == 0xB2 && d[4] == 0x17 && d[5] == 0x46 && d[7] == 0x0C)
            s_.last_ac_search_ms = stamp;
        if (n == 8 && fid == 0x3D && d[1] == 0x06 && d[2] == 0xF2 && d[3] == 0x17 && d[4] == 0x46 && d[6] == 0x0C)
            s_.last_ac_bus_ms = stamp;
        if (onDiagNew && diagIsNew(pid, d, n)) onDiagNew(pid, d, n);
        return;
    }

    // Change log for the serial monitor ("sig") - only on change, the bus repeats every 388 ms
    if (onSignalChange) {
        bool diff = lastLen_[pid] != n;
        uint8_t skip = measuredBytes(pid);
        for (int k = 0; !diff && k < n; k++) diff = !(skip & (1 << k)) && last_[pid][k] != d[k];
        if (diff) {
            onSignalChange(pid, d, n);
            lastLen_[pid] = (uint8_t)n;
            memcpy(last_[pid], d, n);
        }
    }

    // All decoded signal frames have 8 data bytes. A shorter one is a damaged frame whose
    // checksum fits by chance (1 in 256) and must not reach the readings.
    if (n != 8) return;

    float t;
    switch (pid) {
    case 0x03:   // heat command; the setpoint only while the AC unit is dormant (not gated on purpose)
        if (dk(d, n, 0, &t) && t > 4.0f && t < 40.0f) set(r_.setpoint, t);
        break;
    case 0x47:   // room temperature
        if (dk(d, n, 0, &t) && t > -20.0f && t < 60.0f) set(r_.room, t);
        break;
    case 0x5B:   // glycol (decikelvin), mains current (bit 15), burner fan (byte * 32), fault code
        if (dk(d, n, 0, &t) && t > -30.0f && t < 130.0f) set(r_.glycol, t);
        if (b15(d, n, 2, &t) && t >= 0.0f && t < 100.0f) set(r_.mains_current, t);
        if (n > 6) set(r_.burner_fan, d[6] * 32.0f);   // 0 = burner off, a valid reading
        if (d[7] != 0xFF) set(r_.fault, (float)d[7]);
        break;
    case 0xD6:   // 230 V (byte 1 bit 1), water temperature (decikelvin), battery (bit 15)
        // Compact 3020: 0x05/0x0D without, 0x0F with mains; bit 3 follows the circulation pump
        if (d[1] != 0xFF) set(r_.mains, (d[1] & 0x02) ? 1.0f : 0.0f);
        if (dk(d, n, 4, &t) && t > -30.0f && t < 130.0f) set(r_.water, t);
        if (b15(d, n, 6, &t) && t > 0.0f && t < 40.0f) set(r_.battery, t);
        break;
    case 0xD3:   // PCB temperature
        if (dk(d, n, 0, &t) && t > -30.0f && t < 150.0f) set(r_.pcb, t);
        break;
    case 0x55: { // applied electric power (W), raw
        uint16_t w;
        if (u16(d, n, 0, &w) && w <= 5000) set(r_.el_power, (float)w);
        break;
    }
    case 0x06: { // permitted electric power (W), raw - a state, not the user setting
        uint16_t w;
        if (u16(d, n, 0, &w) && w <= 5000) set(r_.el_allowed, (float)w);
        break;
    }
    case 0xC4:   // hot water target; 0.0 = off, so the gate lets zero through
        if (dk(d, n, 0, &t) && t >= 0.0f && t < 100.0f) set(r_.hotwater_target, t);
        break;
    case 0x85:   // gas: only the observed values, an unknown byte must not become "off"
        // newer heaters: 0x04 on / 0x02 off, older ones (3010/3020): 0x01 on / 0x00 off
        if (n >= 1 && d[0] <= 0x04 && d[0] != 0x03) set(r_.gas, (d[0] == 0x04 || d[0] == 0x01) ? 1.0f : 0.0f);
        break;
    case 0x97: { // AC unit: @2-3 target, @4 fan, @5 mode, @6 light level in percent
        s_.last_ac_bus_ms = stamp;
        // Some units always report 0 here although the light is on: then 0x08 has the level
        if (d[6] >= 1 && d[6] <= 100) { lightIn97_ = true; lightOffMs_ = 0; }
        if (lightIn97_ && d[6] <= 100) set(r_.ac_light, (float)d[6]);
        // Mode and fan use the codes the Truma CP Plus uses for the Aventa; unknown ones are ignored
        if (d[5] == 0x00) {
            s_.last_ac_on_ms = 0;
            set(r_.ac_mode, 0.0f);
            set(r_.ac_fan, 0.0f);       // the byte keeps a stale level while off
        } else if (d[5] >= 0x04 && d[5] <= 0x07) {
            s_.last_ac_on_ms = stamp;
            set(r_.ac_mode, (float)d[5]);
            uint8_t fan = d[4] & 0x0F;
            if ((d[4] & 0xF0) == 0x70 && ((fan >= 1 && fan <= 4) || fan == 7)) set(r_.ac_fan, (float)fan);
        }
        // While off the unit reports its default of 22.0, not a target
        if (acOn(now_ms) && dk(d, n, 2, &t) && t > 4.0f && t < 40.0f) set(r_.ac_target, t);
        break;
    }
    case 0x08:   // command of the panel to the AC unit
        s_.last_ac_bus_ms = stamp;
        handleAcCommand(d, now_ms);
        break;
    default:
        break;
    }
}
