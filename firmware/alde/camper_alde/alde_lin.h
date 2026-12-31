// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
//
// Passive LIN bus decoder for the Alde Compact 3020 HE.
//
// Frame layout, field offsets, encodings and plausibility gates are taken from
// Mellowgroup-dk/alde-3020he-lin (code MIT, Copyright (c) 2026 Mellowgroup-dk,
// documentation CC BY 4.0), see LICENSE-alde-MIT and NOTICE.md.
//
// RECEIVE-ONLY BY CONSTRUCTION: this module never writes to the bus. It only
// consumes bytes that the UART received. Keep it that way - the Alde panel is the
// LIN master. The only thing that may answer on this bus is the experiment in alde_box.*,
// off by default.
//
// Plain C++ without Arduino dependencies, so it can be tested on the host
// (tests/run.sh).
#ifndef ALDE_LIN_H
#define ALDE_LIN_H

#include <stdint.h>
#include <stddef.h>

// Receive baud rate. The bus runs at nominally 9600 baud and the panel keeps to it, but the
// heater answers with its own clock: measured on a Compact 3020 about 10100 baud with one stop
// bit and no gap between the bytes. A receiver at 9600 then reads the next start bit as stop
// bit and loses bytes, so every frame of the heater (D3, 55, D6, 5B, 7D) fails its checksum.
// 9920 reads senders from about 9340 to 10350 baud, i.e. the panel and both kinds of heater.
#define ALDE_LIN_RX_BAUD 9920

struct AldeReadings {
    // NAN = not seen yet. Values keep their last valid reading (sentinels are dropped).
    float setpoint;        // 0x03 @0-1  heat command - only the setpoint while the AC unit is dormant
    float room;            // 0x47 @0-1  room temperature
    float glycol;          // 0x5B @0-1  glycol temperature
    float water;           // 0xD6 @4-5  water temperature
    float pcb;             // 0xD3 @0-1  PCB temperature
    float hotwater_target; // 0xC4 @0-1  0 = off, 50 = flow, 65 = full
    float mains_current;   // 0x5B @2-3  total mains current of the vehicle (A)
    float battery;         // 0xD6 @6-7  12 V battery (V)
    float el_allowed;      // 0x06 @0-1  permitted electric power (W) - a state, drops on load shedding
    float el_power;        // 0x55 @0-1  applied electric power (W)
    float burner_fan;      // 0x5B @6    burner fan (rpm) = byte * 32
    float gas;             // 0x85 @0    1 = on (0x04, older heaters 0x01), 0 = off (0x02 / 0x00), others ignored
    float mains;           // 0xD6 @1 bit 1  1 = 230 V present (seen on a Compact 3020)
    float fault;           // 0x5B @7    fault code of the heater, 0 = none (0x14 recorded during a fault, meaning of the bits open)
    float ac_light;        // 0x08 @6    light level of the AC unit (%), NAN = unknown (IR remote not seen); 0x97 @6 only on units that report it there
    float ac_active;       // 1 = AC unit on (0x97 reports a mode, or the panel keeps sending 0x08), 0 = off, NAN = no AC unit seen on the bus
    float ac_target;       // 0x97 @2-3  target of the AC unit, only taken while it is on
    float ac_mode;         // 0x97 @5    0 off, 4 ventilation, 5 cool, 6 heat, 7 auto (same codes as the Truma Aventa)
    float ac_fan;          // 0x97 @4    low nibble: 1 low, 2 medium, 3 high, 4 night, 7 auto; 0 while the unit is off
};

struct AldeBusStats {
    uint32_t frames_ok;    // frames with a valid checksum
    uint32_t frames_bad;   // rejected (length or checksum)
    uint32_t headers_empty;// headers without a response
    uint32_t frames_classic;// valid only with the classic checksum (older heaters, e.g. 3010/3020)
    uint16_t bad_by_id[64];// rejected frames per frame id (diagnosis)
    uint8_t bad_raw[64][11];// last rejected response per frame id: data plus checksum byte (diagnosis)
    uint8_t bad_len[64];   // its real length in bytes (may exceed the 11 stored)
    uint32_t last_frame_ms;// time of the last valid frame (0 = never)
    uint32_t last_ac_ms;   // time of the last 0x08 frame (0 = never)
    uint32_t last_light_off_ms;// time of the last 0x08 with light level 0 (0 = never)
    uint32_t last_light_on_ms; // time of the last frame with light level 1-100 (0 = never)
    uint32_t last_ac_enabled_ms;// time of the last 0x08 that says the AC unit is enabled, not just a light command (0 = never)
    uint32_t last_ac_on_ms;    // time of the last 0x97 with a mode other than off (0 = never)
    uint32_t last_ac_bus_ms;   // last sign of an AC unit on this bus: 0x08, 0x97 or its identification (0 = never)
    uint32_t last_ac_search_ms;// the panel last asked for an AC unit (0x3C, function 0x0Cxx; 0 = never)
};

// Raw frame table per LIN id (debug tab "heater bus frames"): used to decode unknown
// heater models (e.g. Compact 3030), independent of the decoded readings.
struct AldeLinFrame {
    uint32_t count;        // valid frames
    uint32_t changes;      // frames whose payload differed from the previous one
    uint8_t len;           // data length of the last frame
    uint8_t mask;          // bit k set = byte k has changed at least once
    uint8_t data[8];       // last payload
    uint32_t last_ms;      // time of the last frame
    uint32_t empty;        // headers without a response: the master asks, nobody answers
};

// Is there an air conditioning unit on the heater bus?
enum AldeAcState : uint8_t {
    ALDE_AC_UNKNOWN = 0,   // nothing seen
    ALDE_AC_MISSING = 1,   // the panel looks for one, nobody answers
    ALDE_AC_PRESENT = 2,
};

class AldeLin {
public:
    AldeLin();

    // Feed received bytes. now_ms = millis(). Never blocks, never writes.
    void feed(const uint8_t* data, size_t len, uint32_t now_ms);

    // Re-evaluate time based states (bus timeout, AC awake). Call regularly.
    void tick(uint32_t now_ms);

    const AldeReadings& readings() const { return r_; }
    const AldeBusStats& stats() const { return s_; }
    bool lightMeasured() const { return lightIn97_; }   // false: ac_light is only the on / off command of the panel
    AldeAcState acState(uint32_t now_ms) const;
    const AldeLinFrame& frame(uint8_t fid) const { return f_[fid & 0x3F]; }
    void resetFrames();

    // True if a published reading changed since the last call (clears the flag).
    bool takeChanged();

    // True while valid frames arrive (panel connected and bus running).
    bool busOk(uint32_t now_ms) const;

    // Optional: called for every signal frame whose payload changed
    // (pid, data, len). Used for the "sig" log in the serial monitor.
    // Changes that only touch a decoded measurement (temperature, battery, fan) are not
    // reported: they flicker several times a second and would push status changes out of the log.
    void (*onSignalChange)(uint8_t pid, const uint8_t* d, int n);

    // Optional: called for a diagnostic frame (0x3C request, 0x3D answer) whose payload was not
    // seen since resetFrames(). The panel cycles through a fixed set, so new ones stand out.
    void (*onDiagNew)(uint8_t pid, const uint8_t* d, int n);

    static const uint32_t BUS_TIMEOUT_MS = 5000;   // schedule repeats every 388 ms
    static const uint32_t AC_BUS_TIMEOUT_MS = 60000;   // the panel repeats its search every few seconds
    static const uint32_t AC_TIMEOUT_MS  = 20000;  // 0x08 is sent every 3-5 s while the AC unit is enabled (not on every unit)
    static const uint32_t AC_LIGHT_KNOWN_MS = 60000;   // "light off" of the panel counts this long, then unknown, see handleAcCommand()

private:
    bool acOn(uint32_t now_ms) const;
    void handleAcCommand(const uint8_t* d, uint32_t now_ms);
    static const int BUF_MAX = 512;
    uint8_t buf_[BUF_MAX];
    int len_;

    AldeReadings r_;
    AldeBusStats s_;
    AldeLinFrame f_[64];
    bool changed_;
    uint8_t last_[256][8];
    uint8_t lastLen_[256];

    static const int DIAG_MAX = 64;
    struct DiagSeen { uint8_t pid, len, data[8]; } diag_[DIAG_MAX];
    int diagCount_, diagNext_;

    uint32_t lightOffMs_;  // last light level 0 in 0x08 (0 = light on or level already unknown)
    bool lightIn97_;       // this unit reports its light level in 0x97
    uint8_t acIdleCount_;  // 0x08 frames in a row without a mode and with the same light level
    uint8_t acIdleLight_;

    void parse(uint32_t now_ms);
    void recordFrame(uint8_t pid, const uint8_t* d, int n, uint32_t now_ms);
    bool diagIsNew(uint8_t pid, const uint8_t* d, int n);
    void handleFrame(uint8_t pid, const uint8_t* d, int n, uint32_t now_ms);
    void set(float& field, float v);
};

// LIN checksum: classic (PID excluded) for 0x3C/0x3D, enhanced (PID included) for the rest.
uint8_t aldeLinChecksum(uint8_t pid, const uint8_t* d, int n, bool classic);

#endif // ALDE_LIN_H
