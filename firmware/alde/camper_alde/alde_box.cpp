// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
//
// See alde_box.h.

#include "alde_box.h"
#include "alde_lin.h"
#include <string.h>

static const uint8_t PID_POLL = 0xD8;       // 0x18: "anything new?"
static const uint8_t PID_REQ  = 0x3C;
static const uint8_t PID_ANS  = 0x7D;       // 0x3D
static const uint8_t NAD_BOX = 0x03, NAD_ALL = 0x7F;
static const uint8_t BOX_ID[4] = {0x17, 0x46, 0x00, 0x1F};     // supplier 0x4617, function 0x1F00

// Every message starts with service id, 00 1F 00, length, 00 00 22 FF FF FF, then
// 'T' 01, payload length, type, counter, checksum, payload
static const int MSG_HEAD = 17;
enum : uint8_t { T_INIT = 0x0A, T_ACK = 0x0D, T_COMMAND = 0x50, T_STATUS = 0x51 };

// State 0x51 and command 0x50 share the first 16 bytes
enum { S_HEAT = 0, S_AC = 1, S_TARGET = 2, S_WATER = 6, S_EL = 7, S_GAS = 8, S_PRIO = 9,
       S_LIGHT = 10, S_LEVEL = 11, S_COUNTER = 15, COMMAND_LEN = 16 };

uint8_t aldeBoxChecksum(const uint8_t* m, int n) {
    uint16_t sum = 0;
    for (int i = 10; i < n; i++) {
        if (i == 16) continue;
        sum += m[i];
        if (sum > 0xFF) sum = (sum & 0xFF) + 1;
    }
    return (uint8_t)~sum;
}

AldeBox::AldeBox() { reset(); }

void AldeBox::reset() {
    state_ = BOX_LISTEN;
    stateMs_ = 0;
    searches_ = firstSearchMs_ = foreignMs_ = 0;
    hdr_ = pid_ = 0;
    n_ = 0;
    ours_ = searched_ = false;
    lastByteMs_ = 0;
    echoLen_ = echoPos_ = 0;
    echoMs_ = 0;
    echoBad_ = false;
    badRow_ = missRow_ = 0;
    outN_ = outPos_ = 0;
    msgLen_ = msgPos_ = 0;
    msgSeq_ = 0;
    initDone_ = false;
    initMs_ = 0;
    counter_ = sentCounter_ = 0;
    memset(status_, 0, sizeof(status_));
    statusMs_ = statusSeq_ = addressedMs_ = 0;
    res_ = BOX_CMD_NONE;
    resMs_ = 0;
    refused_ = 0;
    lightOn_ = false;
    lightLevel_ = 0;
    answers_ = late_ = badEcho_ = noEcho_ = 0;
}

void AldeBox::setState(AldeBoxState s, uint32_t now_ms) {
    state_ = s;
    stateMs_ = now_ms;
    searches_ = firstSearchMs_ = 0;
    outN_ = outPos_ = 0;
    msgLen_ = 0;
    badRow_ = missRow_ = 0;
    addressedMs_ = 0;
    initDone_ = false;
    initMs_ = 0;
    statusMs_ = 0;              // a state from before is not used for a command any more
}

void AldeBox::tick(uint32_t now_ms) {
    if (echoLen_ && now_ms - echoMs_ > 40) {        // nine bytes take about 10 ms
        echoLen_ = 0;
        noEcho_++;
        if (++missRow_ >= 3) setState(BOX_NO_ECHO, now_ms);
    }
    if (state_ == BOX_OCCUPIED && now_ms - foreignMs_ > OCCUPIED_MS) setState(BOX_LISTEN, now_ms);
    if ((state_ == BOX_NO_ECHO || state_ == BOX_DISTURBED) && now_ms - stateMs_ > STOP_MS) setState(BOX_LISTEN, now_ms);
    if ((res_ == BOX_CMD_WAITING && (state_ != BOX_READY || now_ms - resMs_ > FETCH_MS)) ||
        (res_ == BOX_CMD_SENT && now_ms - resMs_ > ACK_MS))
        res_ = BOX_CMD_TIMEOUT;
}

// Frame of the previous header is complete: only used to see who else is on the bus
void AldeBox::finishFrame(uint32_t now_ms) {
    if (ours_ || state_ == BOX_READY) return;       // while sending, a second box shows up as a changed echo
    const bool answered = n_ > 0;
    bool box = false;
    if (pid_ == PID_POLL) box = answered;
    if (pid_ == PID_ANS) {
        box = answered && buf_[0] == NAD_BOX;
        if (searched_ && !answered && state_ == BOX_LISTEN) {
            if (!searches_) firstSearchMs_ = now_ms;
            searches_++;
        }
    }
    if (box) {
        foreignMs_ = now_ms;
        if (state_ != BOX_OCCUPIED) setState(BOX_OCCUPIED, now_ms);
    }
    if (state_ == BOX_LISTEN && searches_ >= SEARCH_MIN && now_ms - firstSearchMs_ >= LISTEN_MS)
        setState(BOX_READY, now_ms);
}

int AldeBox::onByte(uint8_t b, uint32_t now_ms, bool canAnswer, uint8_t* tx) {
    tick(now_ms);
    const bool gap = now_ms - lastByteMs_ > 25;
    lastByteMs_ = now_ms;

    if (echoLen_) {                                 // our own bytes come back
        if (b != echo_[echoPos_]) echoBad_ = true;
        if (++echoPos_ < echoLen_) return 0;
        echoLen_ = 0;
        missRow_ = 0;
        if (echoBad_) {
            badEcho_++;
            if (++badRow_ >= 3) setState(BOX_DISTURBED, now_ms);
        } else {
            badRow_ = 0;
        }
        return 0;
    }

    // A request always has eight data bytes: read them by count, 00 55 may be part of them
    if (pid_ == PID_REQ && n_ < 9 && !gap) {
        buf_[n_++] = b;
        if (n_ == 9) {
            hdr_ = 0;
            if (aldeLinChecksum(PID_REQ, buf_, 8, true) == buf_[8]) request(buf_, now_ms);
            else searched_ = false;
        }
        return 0;
    }

    if (hdr_ == 2) {
        hdr_ = 0;
        n_ = n_ >= 2 ? n_ - 2 : 0;                  // the 00 55 just seen is not data
        finishFrame(now_ms);
        return startHeader(b, now_ms, canAnswer, tx);
    }
    hdr_ = b == 0x55 && hdr_ == 1 ? 2 : b == 0x00 ? 1 : 0;
    if (n_ < 9) buf_[n_] = b;
    if (n_ < 1000) n_++;
    return 0;
}

int AldeBox::startHeader(uint8_t pid, uint32_t now_ms, bool canAnswer, uint8_t* tx) {
    pid_ = pid;
    n_ = 0;
    ours_ = false;
    if (state_ != BOX_READY) return 0;
    if (pid == PID_POLL) {
        if (!canAnswer) { late_++; return 0; }
        uint8_t d[8];
        memset(d, 0xFF, sizeof(d));
        if (!wantsRead(now_ms)) d[0] = 0xFE;        // FE = nothing new, FF = please read
        return answer(d, false, now_ms, tx);
    }
    if (pid == PID_ANS && outPos_ < outN_) {
        if (!canAnswer) {                           // one part missing: the rest makes no sense
            late_++;
            outN_ = outPos_ = 0;
            return 0;
        }
        return answer(out_[outPos_++], true, now_ms, tx);
    }
    return 0;
}

int AldeBox::answer(const uint8_t* d, bool classic, uint32_t now_ms, uint8_t* tx) {
    memcpy(tx, d, 8);
    tx[8] = aldeLinChecksum(pid_, d, 8, classic);
    memcpy(echo_, tx, ALDE_BOX_TX);
    echoLen_ = ALDE_BOX_TX;
    echoPos_ = 0;
    echoBad_ = false;
    echoMs_ = now_ms;
    ours_ = true;
    answers_++;
    return ALDE_BOX_TX;
}

bool AldeBox::wantsRead(uint32_t now_ms) const {
    if (res_ == BOX_CMD_WAITING) return true;
    return !initDone_ && (!initMs_ || now_ms - initMs_ > 5000);
}

void AldeBox::queueSingle(const uint8_t* d, int n) {
    memset(out_[0], 0xFF, 8);
    memcpy(out_[0], d, n);
    outN_ = 1;
    outPos_ = 0;
}

void AldeBox::queueMessage(const uint8_t* d, int n) {
    uint8_t* f = out_[0];
    f[0] = NAD_BOX;
    f[1] = 0x10;
    f[2] = (uint8_t)n;
    memcpy(f + 3, d, 5);
    int k = 1;
    for (int pos = 5; pos < n && k < 8; k++) {
        f = out_[k];
        memset(f, 0xFF, 8);
        f[0] = NAD_BOX;
        f[1] = (uint8_t)(0x20 | (k & 0x0F));
        for (int i = 2; i < 8 && pos < n; i++) f[i] = d[pos++];
    }
    outN_ = k;
    outPos_ = 0;
}

// A request of the panel (0x3C)
void AldeBox::request(const uint8_t* d, uint32_t now_ms) {
    outN_ = outPos_ = 0;        // a new request ends whatever was open, also if it is for another device
    searched_ = d[0] == NAD_ALL && d[1] == 0x06 && d[2] == 0xB2 && !memcmp(d + 4, BOX_ID, 4);
    if (state_ != BOX_READY) return;
    if (d[0] != NAD_BOX && d[0] != NAD_ALL) return;
    if (d[0] == NAD_BOX) addressedMs_ = now_ms ? now_ms : 1;

    const uint8_t kind = d[1] & 0xF0;
    if (kind == 0x00) {
        msgLen_ = 0;
        single(d);
    } else if (d[0] != NAD_BOX) {
        return;
    } else if (kind == 0x10) {
        msgLen_ = ((d[1] & 0x0F) << 8) | d[2];
        if (msgLen_ < 7 || msgLen_ > (int)sizeof(msg_)) { msgLen_ = 0; return; }
        memcpy(msg_, d + 3, 5);
        msgPos_ = 5;
        msgSeq_ = 1;
    } else if (kind == 0x20 && msgLen_) {
        if ((d[1] & 0x0F) != msgSeq_) { msgLen_ = 0; return; }
        msgSeq_ = (msgSeq_ + 1) & 0x0F;
        for (int i = 2; i < 8 && msgPos_ < msgLen_; i++) msg_[msgPos_++] = d[i];
        if (msgPos_ == msgLen_) {
            message(now_ms);
            msgLen_ = 0;
        }
    }
}

void AldeBox::single(const uint8_t* d) {
    if (d[2] == 0xB2 && d[1] == 0x06) {             // read by identifier
        if (memcmp(d + 4, BOX_ID, 4)) return;       // meant for another device
        if (d[3] == 0x00) {
            const uint8_t a[] = {NAD_BOX, 0x06, 0xF2, BOX_ID[0], BOX_ID[1], BOX_ID[2], BOX_ID[3], 0x00};
            queueSingle(a, sizeof(a));
        } else if (d[3] == 0x20) {                  // version
            const uint8_t a[] = {NAD_BOX, 0x04, 0xF2, 0x02, 0x0E, 0x00};
            queueSingle(a, sizeof(a));
        } else if (d[3] == 0x22) {
            const uint8_t a[] = {NAD_BOX, 0x06, 0xF2, 0, 0, 0, 0, 0};
            queueSingle(a, sizeof(a));
        } else {                                    // not supported
            const uint8_t a[] = {NAD_BOX, 0x03, 0x7F, 0xB2, 0x12};
            queueSingle(a, sizeof(a));
        }
    } else if (d[0] == NAD_BOX && d[2] == 0xB9) {   // still there?
        const uint8_t a[] = {NAD_BOX, 0x02, 0xF9, 0x00};
        queueSingle(a, sizeof(a));
    }
}

int AldeBox::buildMessage(uint8_t type, const uint8_t* payload, int len, int total, uint8_t reqLen, uint8_t* m) {
    const uint8_t head[] = {0xFA, 0x00, 0x1F, 0x00, reqLen, 0x00, 0x00, 0x22, 0xFF, 0xFF, 0xFF,
                            'T', 0x01, (uint8_t)len, type, counter_, 0x00};
    memset(m, 0, total);
    memcpy(m, head, sizeof(head));
    if (len) memcpy(m + MSG_HEAD, payload, len);
    m[16] = aldeBoxChecksum(m, total);
    return total;
}

// A complete message of the panel to the box
void AldeBox::message(uint32_t now_ms) {
    if (msgLen_ < 11 || msg_[1] != 0x00 || msg_[2] != 0x1F || msg_[3] != 0x00) return;
    uint8_t m[37];

    if (msg_[0] == 0xBA) {                          // the panel reads: command, or "just started"
        if (res_ == BOX_CMD_WAITING && initDone_) {
            uint8_t c[COMMAND_LEN];
            memset(c, 0xFF, sizeof(c));
            c[S_HEAT] = status_[S_HEAT];
            c[S_AC] = status_[S_AC] & 0x02;         // bit 0 is only used in the state
            memcpy(c + S_TARGET, status_ + S_TARGET, 2);
            c[S_WATER] = status_[S_WATER];
            c[S_EL] = status_[S_EL];
            c[S_GAS] = status_[S_GAS];
            c[S_PRIO] = status_[S_PRIO];
            c[S_LIGHT] = lightOn_ ? 0x02 : 0x00;
            c[S_LEVEL] = lightOn_ && lightLevel_ ? lightLevel_ : status_[S_LEVEL];
            c[S_COUNTER] = status_[S_COUNTER];      // state this command is based on
            queueMessage(m, buildMessage(T_COMMAND, c, COMMAND_LEN, 37, msg_[4], m));
            sentCounter_ = counter_++;
            res_ = BOX_CMD_SENT;
            resMs_ = now_ms;
        } else {
            queueMessage(m, buildMessage(T_INIT, nullptr, 0, MSG_HEAD, msg_[4], m));
            sentCounter_ = counter_++;
            initMs_ = now_ms ? now_ms : 1;
        }
        return;
    }

    if (msg_[0] != 0xBB || msgLen_ < MSG_HEAD || msg_[11] != 'T' || msg_[12] != 0x01) return;
    if (msg_[13] != msgLen_ - MSG_HEAD || msg_[16] != aldeBoxChecksum(msg_, msgLen_)) return;
    const uint8_t type = msg_[14];
    const uint8_t* p = msg_ + MSG_HEAD;
    if (type == T_STATUS && msg_[13] == ALDE_BOX_STATUS_LEN) {
        memcpy(status_, p, ALDE_BOX_STATUS_LEN);
        statusMs_ = now_ms ? now_ms : 1;
        statusSeq_++;
        initDone_ = true;
    } else if (type == T_ACK && msg_[13] >= 1) {
        if (res_ == BOX_CMD_SENT && msg_[15] == sentCounter_) {
            refused_ = p[0];
            res_ = p[0] == 0x00 ? BOX_CMD_ACCEPTED : BOX_CMD_REFUSED;
            resMs_ = now_ms;
        } else if (p[0] == 0x00) {
            initDone_ = true;
        }
    }
    const uint8_t a[] = {NAD_BOX, 0x01, 0xFB};      // received
    queueSingle(a, sizeof(a));
}

bool AldeBox::requestLight(bool on, uint8_t level, uint32_t now_ms) {
    if (state_ != BOX_READY || res_ == BOX_CMD_WAITING || res_ == BOX_CMD_SENT) return false;
    if (!statusMs_ || now_ms - statusMs_ > STATUS_MAX_MS) return false;
    lightOn_ = on;
    lightLevel_ = level > 100 ? 100 : level;
    refused_ = 0;
    res_ = BOX_CMD_WAITING;
    resMs_ = now_ms;
    return true;
}

void AldeBox::info(AldeBoxInfo* o, uint32_t now_ms) const {
    o->state = state_;
    o->registered = state_ == BOX_READY && addressedMs_ && now_ms - addressedMs_ < REGISTERED_MS;
    memcpy(o->status, status_, sizeof(o->status));
    o->statusMs = statusMs_;
    o->statusSeq = statusSeq_;
    o->result = res_;
    o->refusedCode = refused_;
    o->answers = answers_;
    o->late = late_;
    o->badEcho = badEcho_;
    o->noEcho = noEcho_;
    o->searches = searches_;
}
