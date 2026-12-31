// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
//
// EXPERIMENT (off by default): the node answers on the heater bus in the place of a Truma iNet box.
//
// The Alde panel is the LIN master there and keeps asking for such a box. Once one answers, the
// panel polls it (0x18), sends it its state (type 0x51) and accepts commands (type 0x50). The only
// thing used here is the light of the air conditioning, everything else in a command is a copy of
// the state the panel sent last.
//
// Rules, so that the heater bus is not disturbed:
//  - Sending starts only after the panel asked several times and nobody answered. A real iNet box
//    on the bus means: never send.
//  - Only headers meant for the box are answered: 0x18, and 0x3D right after a request to it.
//  - Every sent byte is read back. No echo (TX not wired) or a different one (collision) stops it.
//  - An answer that would come too late is left out (canAnswer).
//
// Own code. Plain C++ without Arduino dependencies, host test: tests/box_test.cpp
#ifndef ALDE_BOX_H
#define ALDE_BOX_H

#include <stdint.h>
#include <stddef.h>

enum AldeBoxState : uint8_t {
    BOX_LISTEN = 0,     // listening whether the place is free
    BOX_READY,          // answering
    BOX_OCCUPIED,       // a real iNet box answers: nothing is sent
    BOX_NO_ECHO,        // own bytes do not come back: TX not wired or wrong pin
    BOX_DISTURBED,      // own bytes come back changed: somebody else sends as well
};

enum AldeBoxResult : uint8_t {
    BOX_CMD_NONE = 0,
    BOX_CMD_WAITING,    // offered to the panel, not fetched yet
    BOX_CMD_SENT,       // fetched, waiting for the acknowledgement
    BOX_CMD_ACCEPTED,
    BOX_CMD_REFUSED,    // the panel answered with an error
    BOX_CMD_TIMEOUT,
};

static const int ALDE_BOX_TX = 9;               // data plus checksum of an answer
static const int ALDE_BOX_STATUS_LEN = 28;      // payload of the state message 0x51

struct AldeBoxInfo {
    AldeBoxState state;
    bool registered;            // the panel talks to us as an iNet box
    uint8_t status[ALDE_BOX_STATUS_LEN];
    uint32_t statusMs;          // time of the last state message, 0 = none
    uint32_t statusSeq;         // counts them
    AldeBoxResult result;
    uint8_t refusedCode;
    uint32_t answers, late, badEcho, noEcho, searches;
};

class AldeBox {
public:
    AldeBox();
    void reset();

    // One received byte (including our own echo). Returns the number of bytes to send right now
    // (0 or ALDE_BOX_TX). canAnswer = false: too late for an answer, the header is left alone.
    int onByte(uint8_t b, uint32_t now_ms, bool canAnswer, uint8_t* tx);
    void tick(uint32_t now_ms);

    // Light of the air conditioning. level 1-100 or 0 = leave the brightness alone.
    // false = not possible now (not ready, no fresh state, or a command is running)
    bool requestLight(bool on, uint8_t level, uint32_t now_ms);
    void clearResult() { if (res_ >= BOX_CMD_ACCEPTED) res_ = BOX_CMD_NONE; }
    void info(AldeBoxInfo* out, uint32_t now_ms) const;

    static const uint32_t SEARCH_MIN = 3;           // unanswered searches before sending ...
    static const uint32_t LISTEN_MS = 8000;         // ... and at least this long since the first one
    static const uint32_t OCCUPIED_MS = 60000;      // a real box counts as gone after this silence
    static const uint32_t STOP_MS = 60000;          // pause after missing or changed echoes
    static const uint32_t STATUS_MAX_MS = 300000;   // the panel repeats its state about every 2 min
    static const uint32_t REGISTERED_MS = 15000;    // the panel addresses a known box every second
    static const uint32_t FETCH_MS = 15000;         // the panel must fetch a command within this time
    static const uint32_t ACK_MS = 10000;

private:
    AldeBoxState state_;
    uint32_t stateMs_;
    uint32_t searches_, firstSearchMs_, foreignMs_;

    // Receiver: 0x00 0x55 PID, then data
    uint8_t hdr_, pid_;
    uint8_t buf_[9];
    int n_;                     // bytes after the header, may exceed buf_
    bool ours_;                 // this header was answered by us
    bool searched_;             // the last request was the search for an iNet box
    uint32_t lastByteMs_;

    uint8_t echo_[ALDE_BOX_TX];
    int echoLen_, echoPos_;
    uint32_t echoMs_;
    bool echoBad_;
    uint8_t badRow_, missRow_;

    // Pending answers for 0x3D, one frame per header
    uint8_t out_[8][8];
    int outN_, outPos_;

    // Transport layer: message to us in several frames
    uint8_t msg_[72];
    int msgLen_, msgPos_;
    uint8_t msgSeq_;

    bool initDone_;
    uint32_t initMs_;
    uint8_t counter_, sentCounter_;
    uint8_t status_[ALDE_BOX_STATUS_LEN];
    uint32_t statusMs_, statusSeq_, addressedMs_;
    AldeBoxResult res_;
    uint32_t resMs_;
    uint8_t refused_;
    bool lightOn_;
    uint8_t lightLevel_;
    uint32_t answers_, late_, badEcho_, noEcho_;

    void setState(AldeBoxState s, uint32_t now_ms);
    void finishFrame(uint32_t now_ms);
    int startHeader(uint8_t pid, uint32_t now_ms, bool canAnswer, uint8_t* tx);
    int answer(const uint8_t* d, bool classic, uint32_t now_ms, uint8_t* tx);
    void request(const uint8_t* d, uint32_t now_ms);
    void single(const uint8_t* d);
    void message(uint32_t now_ms);
    void queueSingle(const uint8_t* d, int n);
    void queueMessage(const uint8_t* d, int n);
    int buildMessage(uint8_t type, const uint8_t* payload, int len, int total, uint8_t reqLen, uint8_t* out);
    bool wantsRead(uint32_t now_ms) const;
};

// Checksum inside a message: bytes from index 10 on, without the checksum itself (index 16)
uint8_t aldeBoxChecksum(const uint8_t* m, int n);

#endif // ALDE_BOX_H
