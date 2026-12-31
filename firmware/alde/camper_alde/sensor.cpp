// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Sensor part of the Alde node, two independent buses (each one optional):
//
// 1. Heater bus (panel <-> heater, nominal 9600 baud, config.lin_enabled): listened to passively. That UART is opened
//    WITHOUT a TX pin, so the firmware cannot write there even by mistake. Only exception: the
//    iNet box experiment (alde_box.*, setting on the debug page, off by default). The Alde panel
//    is the master of that bus. Decoding: alde_lin.cpp (based on alde-3020he-lin, MIT).
// 2. External panel bus ("CI-bus", 19200 8N1, optional, ci_mode > 0): the ESP is the LIN
//    master and polls the panel's info frame. With ci_mode 2 it also sends control frames,
//    with ci_mode 3 it only listens (TX not used) and collects the frames of other devices
//    (alde_ci_sniff.*), to find out who is LIN master on this bus.
//    always built from the panel's current state. Protocol: alde_ci.cpp (based on
//    alde_3030_plus, MIT).
//
// The ESP32-C3 has only one free UART: it runs either the heater bus or the panel bus.
#include "sensor.h"
#include "alde_lin.h"
#include "alde_box.h"
#include <freertos/stream_buffer.h>
#include "evlog.h"
#include "alde_ci_sniff.h"
#include "dbglog.h"
#include "inetx.h"
#include <ArduinoJson.h>

// Order = index into sensorData.values[]. Keys listed in BINARY_KEYS (mqtt_ha.cpp)
// become binary sensors in Home Assistant (payload 1/0).
const ValueDef VALUES[] = {
//   key                name                    unit   device_class   icon                          dec  ci
    // ---- heater bus (passive) ----
    {"room",            "Raumtemperatur",       "°C",  "temperature", "mdi:home-thermometer",       1, false},
    {"setpoint",        "Sollwert (Heizbus)",   "°C",  "temperature", "mdi:thermostat",             1, false},
    {"glycol",          "Glykol",               "°C",  "temperature", "mdi:coolant-temperature",    1, false},
    {"water",           "Warmwasser",           "°C",  "temperature", "mdi:water-thermometer",      1, false},
    {"hotwater_target", "Warmwasser Ziel",      "°C",  "temperature", "mdi:water-boiler",           0, false},
    {"pcb",             "Platine",              "°C",  "temperature", "mdi:chip",                   1, false},
    {"battery",         "Batterie",             "V",   "voltage",     "mdi:car-battery",            2, false},
    {"mains_current",   "Landstrom",            "A",   "current",     "mdi:power-plug",             2, false},
    {"el_power",        "Heizstab",             "W",   "power",       "mdi:flash",                  0, false},
    {"el_allowed",      "Heizstab erlaubt",     "W",   "power",       "mdi:flash-outline",          0, false},
    {"burner_fan",      "Brennergebläse",       "rpm", nullptr,       "mdi:fan",                    0, false},
    {"gas",             "Gas",                  "",    nullptr,       "mdi:fire",                   0, false},
    {"error_code",      "Störungscode",         "",    nullptr,       "mdi:alert-circle-outline",   0, false},
    {"ac_active",       "Klimaanlage aktiv",    "",    nullptr,       "mdi:snowflake",              0, false},
    {"ac_target",       "Klimaanlage Sollwert", "°C",  "temperature", "mdi:thermostat",             1, false},
    {"ac_mode",         "Klimaanlage Betrieb",  "",    nullptr,       "mdi:air-conditioner",        0, false},
    {"ac_fan",          "Klimaanlage Lüfter",   "",    nullptr,       "mdi:fan",                    0, false},
    {"ac_light",        "Klimaanlage Licht",    "%",   nullptr,       "mdi:lightbulb",              0, false},
    {"bus_ok",          "LIN-Bus",              "",    nullptr,       "mdi:lan-connect",            0, false},
    // ---- external panel bus (ci_mode > 0) ----
    {"target",          "Sollwert",             "°C",  "temperature", "mdi:thermostat",             1, true},
    {"panel_room",      "Raum (Bedienteil)",    "°C",  "temperature", "mdi:home-thermometer-outline", 1, true},
    {"outdoor",         "Außentemperatur",      "°C",  "temperature", "mdi:thermometer",            1, true},
    {"gas_enabled",     "Gasbetrieb",           "",    nullptr,       "mdi:fire-circle",            0, true},
    {"el_level",        "Heizstab Stufe",       "kW",  nullptr,       "mdi:flash",                  0, true},
    {"water_mode",      "Warmwasser Modus",     "",    nullptr,       "mdi:water-boiler",           0, true},
    {"pump",            "Umwälzpumpe",          "",    nullptr,       "mdi:pump",                   0, true},
    {"panel_on",        "Heizung an",           "",    nullptr,       "mdi:power",                  0, true},
    {"error",           "Störung",              "",    nullptr,       "mdi:alert-circle",           0, true},
    {"ac_input",        "230 V",                "",    nullptr,       "mdi:power-plug-outline",     0, true},
    {"ci_ok",           "Bedienteil-Bus",       "",    nullptr,       "mdi:lan-connect",            0, true},
    {"no_heat_source",  "Keine Wärmequelle an", "",    nullptr,       "mdi:fire-off",               0, true},
};
const uint8_t VALUE_COUNT = sizeof(VALUES) / sizeof(VALUES[0]);
static_assert(sizeof(VALUES) / sizeof(VALUES[0]) <= MAX_VALUES, "Too many values, raise MAX_VALUES");

// Classic ESP32 / S3: one UART per bus. ESP32-C3: only UART1 is free, so the panel bus
// can only run while the heater bus is switched off.
#if SOC_UART_NUM > 2
static HardwareSerial& linSerial = Serial2;
static HardwareSerial& ciSerial = Serial1;
#define CI_SHARED_UART 0
#else
static HardwareSerial& linSerial = Serial1;
static HardwareSerial& ciSerial = Serial1;
#define CI_SHARED_UART 1
#endif

static bool linActive = false;            // heater bus opened at boot (config.lin_enabled)
static bool inetxMode = false;            // connection is BLE to a Truma iNet X panel (config.link at boot)
static InetxModel ix;                     // last copy of the iNet X values

static AldeLin lin;

// ---- iNet box experiment (alde_box.h) ----
// Answers must start within a few ms after a header, the loop task is too slow for that. While the
// experiment runs, a task of its own reads the heater bus and hands the bytes on to the decoder.
static AldeBox box;
static portMUX_TYPE boxMux = portMUX_INITIALIZER_UNLOCKED;
static StreamBufferHandle_t boxBytes = nullptr;
static bool boxActive = false;
static const uint32_t BOX_LATE_MS = 5;            // longer without a look at the UART: the answer would be late
static bool boxDimSeen = false;                   // the state message follows a brightness set at the panel
static unsigned long lastPublish = 0;
static volatile bool publishRequested = true;
static bool sigLog = false;

// ---- external panel bus state ----
static const unsigned long CI_TIMEOUT_MS = 5000;   // no valid answer for 5 s = connection lost
static AldeCiState ciState = {};
static unsigned long ciLastOk = 0;
static unsigned long ciNextPoll = 0;
static unsigned long ciLastRegister = 0;
static uint8_t ciFails = 0;               // unanswered polls in a row (quick repeats not counted)
static uint8_t ciRetries = 0;             // quick repeats of the current poll
static uint8_t ciFastPolls = 0;
static uint8_t ciActiveMode = 0;          // mode the UART was set up for
static bool ciChanged = false;
static uint32_t ciPollsOk = 0, ciPollsBad = 0, ciCmdsSent = 0;
static portMUX_TYPE cmdMux = portMUX_INITIALIZER_UNLOCKED;
static AldeCiCommand pendingCmd;          // written by the web / MQTT task
static volatile bool cmdPending = false;
static AldeCiCommand activeCmd;           // command being worked on in ciLoop()
static AldeSniffer sniffer;               // ci_mode 3: passive listener
static volatile bool sniffResetReq = false;
static volatile bool dumpReq = false;
static uint8_t cmdTries = 0;
static uint32_t cmdBusySince = 0;          // first poll that found the panel busy (0 = not waiting)
static bool cmdRegistered = false;
// Check after sending: the panel must report the new values, otherwise the frame is sent again
static AldeCiCommand verifyCmd;           // fields sent last; empty = nothing to check
static uint8_t verifyPolls = 0;           // valid polls since the last control frame
static uint8_t cmdSends = 0;              // control frames sent for the current command
// Last outcome for MQTT (written by the loop task, read by the MQTT task)
static portMUX_TYPE resMux = portMUX_INITIALIZER_UNLOCKED;
static char resResult[12] = "";
static char resCmd[48] = "";
static char resMsg[48] = "";
static volatile uint32_t resSeq = 0;
static uint32_t resTaken = 0;

static void cmdResultText(const char* result, const char* txt, const char* msg) {
    portENTER_CRITICAL(&resMux);
    strlcpy(resResult, result, sizeof(resResult));
    strlcpy(resCmd, txt, sizeof(resCmd));
    strlcpy(resMsg, msg ? msg : "", sizeof(resMsg));
    resSeq++;
    portEXIT_CRITICAL(&resMux);
}

static void cmdResult(const char* result, const AldeCiCommand& c, const char* msg) {
    char txt[48];
    aldeCiCommandText(c, txt, sizeof(txt));
    cmdResultText(result, txt, msg);
}

bool sensorTakeCmdResult(char* result, size_t rsize, char* cmd, size_t csize, char* msg, size_t msize) {
    bool fresh = false;
    portENTER_CRITICAL(&resMux);
    if (resSeq != resTaken) {
        resTaken = resSeq;
        strlcpy(result, resResult, rsize);
        strlcpy(cmd, resCmd, csize);
        strlcpy(msg, resMsg, msize);
        fresh = true;
    }
    portEXIT_CRITICAL(&resMux);
    return fresh;
}
// Guard against a second LIN master: before the first frame (and after the link was lost)
// the ESP only listens. The Alde panel never sends on its own on this bus, so traffic here
// means another master is attached (e.g. a Truma CP Plus or a second controller).
static bool ciGuarding = false;           // listen window running, nothing is sent
static unsigned long ciGuardUntil = 0;
static bool ciForeign = false;            // another master was heard in the last window
static uint32_t ciForeignCount = 0;

// Detailed log (signal changes, frames): serial command "sig" or the debug setting
static bool logDetail() {
    return sigLog || config.debug;
}

static void hexLine(char* out, size_t size, const uint8_t* d, int n) {
    int p = 0;
    out[0] = 0;
    for (int k = 0; k < n && p + 4 <= (int)size; k++) p += snprintf(out + p, size - p, "%02X ", d[k]);
    if (p > 0) out[p - 1] = 0;
}

static void logSignal(uint8_t pid, const uint8_t* d, int n) {
    if (!logDetail()) return;
    char hex[3 * 8 + 1];
    int p = 0;
    for (int k = 0; k < n && k < 8; k++) p += snprintf(hex + p, sizeof(hex) - p, "%02X ", d[k]);
    if (p > 0) hex[p - 1] = 0; else hex[0] = 0;
    dbglogf("[SIG] %02X (len=%d): %s\n", pid, n, hex);
}

static void logDiag(uint8_t pid, const uint8_t* d, int n) {
    if (!logDetail()) return;
    char hex[3 * 8 + 1];
    int p = 0;
    for (int k = 0; k < n && k < 8; k++) p += snprintf(hex + p, sizeof(hex) - p, "%02X ", d[k]);
    if (p > 0) hex[p - 1] = 0; else hex[0] = 0;
    dbglogf("[DIAG] %s new: %s\n", (pid & 0x3F) == 0x3C ? "request" : "answer", hex);
}

bool sensorInetx() {
    return inetxMode;
}

uint8_t sensorCiMode() {
    return inetxMode ? 2 : config.ci_mode;
}

bool sensorCiForeign() {
    return !inetxMode && ciActiveMode > 0 && ciActiveMode != 3 && ciForeign;
}

bool sensorCiOk() {
    if (inetxMode) return inetxReady();
    return ciActiveMode > 0 && ciActiveMode != 3 && ciLastOk != 0 && millis() - ciLastOk < CI_TIMEOUT_MS;
}

const AldeSniffer& sensorSniffer() {
    return sniffer;
}

bool sensorSniffActive() {
    return ciActiveMode == 3;
}

void sensorSniffReset() {
    sniffResetReq = true;                 // done in the loop task, which owns the sniffer
}

static void sniffNewId(uint8_t id) {
    evlog::add("Mithören: ID %02X zum ersten Mal", id);
    dbglogf("[CI-SNIFF] New id 0x%02X (PID 0x%02X)\n", id, aldeLinPid(id));
}

static void sniffFrame(uint8_t id, const uint8_t* d, int n, bool ok) {
    if (!logDetail()) return;
    char hex[3 * 12 + 1];
    int p = 0;
    for (int k = 0; k < n && k < 12; k++) p += snprintf(hex + p, sizeof(hex) - p, "%02X ", d[k]);
    if (p > 0) hex[p - 1] = 0; else hex[0] = 0;
    dbglogf("[CI-SNIFF] %02X %s: %s\n", id, ok ? "ok" : (n ? "bad" : "no answer"), hex);
}

bool sensorLinActive() {
    return linActive;
}

bool sensorCiPossible() {
    if (inetxMode) return true;
    return !CI_SHARED_UART || !linActive;
}

// ============================================================
// External panel bus (LIN master, 19200 8N1)
// ============================================================
static void ciDrain() {
    while (ciSerial.available()) ciSerial.read();
}

// LIN break: one 0x00 at 1200 baud keeps the bus dominant for ~7.5 ms (> 13 bits at 19200)
static void ciBreak() {
    ciSerial.flush();
    ciSerial.updateBaudRate(1200);
    ciSerial.write((uint8_t)0x00);
    ciSerial.flush();
    delay(2);
    ciSerial.updateBaudRate(CI_BAUD);
}

// Read until max bytes or no byte for 20 ms. The first minBytes bytes may take timeoutMs in
// total: a poll hears its own header first, so the wait for the answer must not end 20 ms
// after that echo.
static int ciRead(uint8_t* buf, int max, unsigned long timeoutMs, int minBytes = 1) {
    int n = 0;
    unsigned long deadline = millis() + timeoutMs;
    while (n < max && (long)(deadline - millis()) > 0) {
        if (ciSerial.available()) {
            buf[n++] = (uint8_t)ciSerial.read();
            if (n >= minBytes) deadline = millis() + 20;
        } else {
            delay(1);
        }
    }
    return n;
}

// classic: data-only checksum (only for control frames, when the panel answers that way)
static void ciSendFrame(uint8_t id, const uint8_t* d, bool classic = false) {
    ciDrain();
    ciBreak();
    uint8_t frame[11] = {0x55, id};
    memcpy(frame + 2, d, 8);
    frame[10] = classic ? aldeCiChecksumClassic(d, 8) : aldeCiChecksum(id, d, 8);
    ciSerial.write(frame, sizeof(frame));
    ciSerial.flush();
    if (logDetail()) {
        char hex[3 * 11 + 1];
        hexLine(hex, sizeof(hex), frame, sizeof(frame));
        dbglogf("[CI] TX %s", hex);
    }
    uint8_t echo[16];
    ciRead(echo, sizeof(echo), 10);   // single-wire bus: we hear ourselves, throw it away
}

static void ciRegister() {
    uint8_t d[8];
    aldeCiDiagPayload(config.ci_function, d);
    ciSendFrame(ALDE_CI_ID_DIAG, d);
    ciLastRegister = millis();
    dbglogf("[CI] Registration sent (function id 0x%04X)\n", config.ci_function);
}

// One info poll. Returns true and updates ciState on a valid answer.
static bool ciPoll() {
    ciDrain();
    ciBreak();
    const uint8_t hdr[2] = {0x55, ALDE_CI_ID_INFO};
    ciSerial.write(hdr, 2);
    ciSerial.flush();
    uint8_t buf[24];
    // 150 ms for the first byte: some panels (3030 Plus) answer later than 60 ms
    // (4 bytes = our own header 00 55 5B plus the first byte of the answer)
    int n = ciRead(buf, sizeof(buf), 150, 4);
    AldeCiState s;
    if (!aldeCiParseInfo(buf, n, &s)) {
        ciPollsBad++;
        // Single misses are normal on some panels and repeated at once: only log the last one
        if (logDetail() && ciRetries >= CI_POLL_RETRIES) {
            char hex[3 * 24 + 1];
            hexLine(hex, sizeof(hex), buf, n);
            dbglogf("[CI] Poll 0x1B: no valid answer (%d bytes) %s", n, hex);
        }
        return false;
    }
    ciPollsOk++;
    // Only changes, otherwise one line per second would flood the log
    if (logDetail() && (!ciState.valid || memcmp(ciState.raw, s.raw, 8) != 0)) {
        char hex[3 * 8 + 1];
        hexLine(hex, sizeof(hex), s.raw, 8);
        dbglogf("[CI] Info 0x1B changed: %s", hex);
    }
    if (!ciState.valid || memcmp(ciState.raw, s.raw, 8) != 0) ciChanged = true;
    if (s.classic != ciState.classic || !ciState.valid)
        dbglogf("[CI] Panel uses the %s checksum\n", s.classic ? "classic" : "enhanced");
    ciState = s;
    return true;
}

// Start a listen window: nothing is sent until it ends silent
static void ciGuardStart(unsigned long ms) {
    ciDrain();
    ciGuarding = true;
    ciGuardUntil = millis() + ms;
    dbglogf("[CI] Listening %lu ms for another master before sending\n", ms);
}

// Runs while the window is open. Returns true while sending is not allowed.
static bool ciGuardLoop(unsigned long now) {
    if (!ciGuarding) return false;
    int n = ciSerial.available();
    if (n >= CI_GUARD_MIN_BYTES) {
        uint8_t buf[16];
        int got = ciRead(buf, sizeof(buf), 5);
        if (!ciForeign) {
            evlog::add("Bedienteil-Bus: fremder LIN-Master erkannt, sende nichts");
            dbglogf("[CI] Foreign LIN master on the bus (%d bytes heard), not sending\n", got);
        }
        ciForeign = true;
        ciForeignCount++;
        ciState.valid = false;
        ciLastOk = 0;
        ciChanged = true;
        if (!aldeCiCommandEmpty(activeCmd)) {
            aldeCiCommandClear(activeCmd);
            evlog::add("Befehl verworfen: fremder LIN-Master am Bus");
        }
        ciGuardStart(CI_GUARD_RETRY_MS);   // check again later
        return true;
    }
    if ((long)(now - ciGuardUntil) < 0) return true;
    // Window ended silent: the bus is ours
    ciGuarding = false;
    if (ciForeign) {
        ciForeign = false;
        evlog::add("Bedienteil-Bus: kein fremder Master mehr");
    }
    ciDrain();
    ciRegister();
    ciNextPoll = millis() + 200;
    return true;
}

static void ciStart() {
    if (config.ci_slp >= 0) {
        pinMode(config.ci_slp, OUTPUT);
        digitalWrite(config.ci_slp, HIGH);
    }
    ciActiveMode = config.ci_mode;
    ciLastOk = 0;
    ciFails = 0;
    ciRetries = 0;
    if (ciActiveMode == 3) {
        // Listen only: TX pin not attached to the UART at all, held high (= recessive) so the
        // transceiver can never pull the bus dominant
        ciSerial.setRxBufferSize(1024);
        ciSerial.begin(CI_BAUD, SERIAL_8N1, config.ci_rx, -1);
        pinMode(config.ci_tx, OUTPUT);
        digitalWrite(config.ci_tx, HIGH);
        sniffer.onNewId = sniffNewId;
        sniffer.onFrame = sniffFrame;
        aldeSnifferReset(sniffer);
        evlog::add("Bedienteil-Bus an (nur mithören)");
        dbglogf("[CI] Listening only on RX GPIO%d (TX unused)\n", config.ci_rx);
        return;
    }
    ciSerial.begin(CI_BAUD, SERIAL_8N1, config.ci_rx, config.ci_tx);
    ciForeign = false;
    ciGuardStart(CI_GUARD_MS);   // registration follows when the window ends silent
    evlog::add("Bedienteil-Bus an (%s)", config.ci_mode == 2 ? "lesen + steuern" : "nur lesen");
}

// ci_mode 3: collect what others send
static void ciSniffLoop(unsigned long now) {
    if (sniffResetReq) {
        sniffResetReq = false;
        aldeSnifferReset(sniffer);
        while (ciSerial.available()) ciSerial.read();
    }
    uint8_t chunk[64];
    int avail;
    while ((avail = ciSerial.available()) > 0) {
        int n = ciSerial.readBytes(chunk, avail < (int)sizeof(chunk) ? avail : (int)sizeof(chunk));
        if (n <= 0) break;
        aldeSnifferFeed(sniffer, chunk, n, now);
    }
    aldeSnifferTick(sniffer, now);
}

// ---- Light of the air conditioning off (experimental) ----
// The panel has no light command on this bus. But after a control frame it sends "light 0" to the
// AC unit (recorded on a Compact 3020). So a control frame with the values the panel reports itself
// should switch the light off and change nothing else. Whether the panel also reacts to unchanged
// values is not proven: the heater bus tells, see last_light_off_ms.
static const uint32_t LIGHT_ANSWER_MS = 3000;    // "light 0" must follow within this time
static const uint32_t LIGHT_GIVE_UP_MS = 75000;  // the panel stays busy (about 30 s after every change) or silent
static volatile bool lightReq = false;           // set by the web / MQTT task
static volatile uint8_t lightState = 0;          // for the web page: 0 idle, 1 working, 2 done, 3 failed
static uint8_t lightSends = 0;
static bool lightRegistered = false;             // once per frame, not with every poll while waiting
static uint32_t lightStart = 0, lightSent = 0;   // 0 = not started / nothing sent yet

static void lightDone(bool ok, const char* result, const char* msg) {
    cmdResultText(result, "light=0", msg);
    evlog::add(ok ? "Klimaanlage: Licht aus" : "Klimaanlage: Licht aus nicht möglich (%s)", msg);
    dbglogf("[CI] Light off: %s after %u frames %s\n", result, (unsigned)lightSends, msg);
    lightState = ok ? 2 : 3;
    lightSends = 0;
    lightStart = lightSent = 0;
    lightRegistered = false;
    lightReq = false;
}

// true = this turn of the bus was used
static bool ciLightLoop(unsigned long now) {
    if (!lightReq) return false;
    if (!lightStart) lightStart = now ? now : 1;
    if (lightSent) {
        const uint32_t off = lin.stats().last_light_off_ms;
        if (off && (int32_t)(off - lightSent) >= 0) { lightDone(true, "applied", ""); return false; }
        if ((uint32_t)now - lightSent < LIGHT_ANSWER_MS) return false;    // normal polling goes on
        if (lightSends >= CI_CMD_SENDS) { lightDone(false, "not_applied", "Bedienteil reagiert nicht"); return false; }
        lightSent = 0;
    }
    if (config.ci_mode != 2) { lightDone(false, "dropped", "Steuerung aus"); return false; }
    if ((uint32_t)now - lightStart > LIGHT_GIVE_UP_MS) { lightDone(false, "dropped", "Bedienteil beschäftigt"); return false; }
    if ((long)(now - ciNextPoll) < 0) return true;
    if (!lightRegistered) {
        ciRegister();
        delay(50);
        lightRegistered = true;
    }
    const bool ok = ciPoll();
    if (ok) { ciLastOk = millis(); ciFails = 0; }
    ciNextPoll = millis() + 300;
    // Without a valid setpoint the frame would carry a default: do not send it
    if (!ok || aldeCiBlocked(ciState) || isnan(ciState.setpoint)) return true;
    AldeCiCommand same;
    aldeCiCommandClear(same);
    uint8_t d[8];
    aldeCiBuildControl(ciState, same, d);
    lightSent = millis() | 1;
    ciSendFrame(ALDE_CI_ID_CONTROL, d, ciState.classic);
    ciCmdsSent++;
    lightSends++;
    lightRegistered = false;
    dbglogf("[CI] Light off, unchanged values sent (%u/%u): 00 00 00 %02X %02X %02X FF FF\n",
            (unsigned)lightSends, (unsigned)CI_CMD_SENDS, d[3], d[4], d[5]);
    return true;
}

// ---- iNet box experiment: light ----
static const uint32_t BOX_STATE_WAIT_MS = 20000;  // wait for a state of the panel that fits the panel bus
static const uint32_t BOX_LIGHT_WAIT_MS = 5000;   // after the panel accepted: "light" must show up on the bus
static volatile int boxLightReq = -1;             // set by the web / MQTT task: 0 off, 1 on, 2-100 percent
static int boxLight = -1;                         // being worked on
static uint32_t boxLightStart = 0, boxLightAccepted = 0;

static void boxTask(void*) {
    uint32_t last = millis();
    for (;;) {
        uint32_t now = millis();
        const bool inTime = now - last <= BOX_LATE_MS;
        last = now;
        while (linSerial.available() > 0) {
            const uint8_t b = (uint8_t)linSerial.read();
            const bool canAnswer = inTime && linSerial.available() == 0;
            uint8_t tx[ALDE_BOX_TX];
            portENTER_CRITICAL(&boxMux);
            const int n = box.onByte(b, now, canAnswer, tx);
            portEXIT_CRITICAL(&boxMux);
            if (n) linSerial.write(tx, n);
            xStreamBufferSend(boxBytes, &b, 1, 0);
        }
        portENTER_CRITICAL(&boxMux);
        box.tick(now);
        portEXIT_CRITICAL(&boxMux);
        vTaskDelay(1);
    }
}

static void boxInfo(AldeBoxInfo& i) {
    portENTER_CRITICAL(&boxMux);
    box.info(&i, millis());
    portEXIT_CRITICAL(&boxMux);
}

bool sensorBoxActive() { return boxActive; }

static const char* boxStateText(const AldeBoxInfo& i) {
    switch (i.state) {
    case BOX_LISTEN:    return "hört zu, ob der Platz frei ist";
    case BOX_OCCUPIED:  return "echte iNet Box am Bus, sende nichts";
    case BOX_NO_ECHO:   return "TX-Leitung kommt nicht an, sende nicht";
    case BOX_DISTURBED: return "Störung beim Senden, Pause";
    default: break;
    }
    return !i.registered ? "bereit, Bedienteil fragt noch nicht ab"
         : !i.statusMs ? "angemeldet, warte auf den Stand" : "angemeldet";
}

static void boxLightDone(bool ok, const char* result, const char* msg) {
    char cmd[16];
    snprintf(cmd, sizeof(cmd), "light=%d", boxLight);
    cmdResultText(result, cmd, msg);
    if (ok) evlog::add("Klimaanlage: Licht %s", boxLight ? "an" : "aus");
    else evlog::add("Klimaanlage: Licht nicht geschaltet (%s)", msg);
    dbglogf("[INET] Light %d: %s %s\n", boxLight, result, msg);
    lightState = ok ? 2 : 3;
    boxLight = -1;
    boxLightAccepted = 0;
}

// A command always carries the whole state. If the panel bus already reports something else (just
// changed there), the copy is old and would undo that change.
static bool boxStateFits(const AldeBoxInfo& i) {
    if (!sensorCiOk() || !ciState.valid) return true;
    const float target = ((i.status[2] | (i.status[3] << 8)) - 2730) / 10.0f;
    const int water = i.status[6] == 0 ? 0 : i.status[6] == 200 ? 2 : 1;
    return (isnan(ciState.setpoint) || fabsf(target - ciState.setpoint) < 0.3f)
        && ciState.gas == (i.status[8] != 0) && ciState.el_level * 10 == i.status[7]
        && (ciState.water > 2 || ciState.water == water);
}

static void boxLoop(unsigned long now) {
    static AldeBoxState lastState = BOX_LISTEN;
    static bool lastRegistered = false;
    static uint32_t lastSeq = 0;
    static uint8_t lastStatus[ALDE_BOX_STATUS_LEN];
    AldeBoxInfo i;
    boxInfo(i);
    if (i.state != lastState || i.registered != lastRegistered) {
        lastState = i.state;
        lastRegistered = i.registered;
        evlog::add("iNet-Versuch: %s", boxStateText(i));
        dbglogf("[INET] %s\n", boxStateText(i));
    }
    if (i.statusSeq != lastSeq) {
        const bool first = lastSeq == 0;
        lastSeq = i.statusSeq;
        // Byte 15 only counts
        if (first || memcmp(lastStatus, i.status, 15) || memcmp(lastStatus + 16, i.status + 16, ALDE_BOX_STATUS_LEN - 16)) {
            memcpy(lastStatus, i.status, sizeof(lastStatus));
            if (logDetail()) {
                char hex[3 * ALDE_BOX_STATUS_LEN + 1];
                hexLine(hex, sizeof(hex), i.status, ALDE_BOX_STATUS_LEN);
                dbglogf("[INET] State 0x51: %s\n", hex);
            }
        }
        // Byte 11 is 100 in all recordings. Only if it follows a brightness set at the panel it may be used for one
        const float l = lin.readings().ac_light;
        if (!boxDimSeen && i.status[11] >= 1 && i.status[11] < 100 && !isnan(l) && (int)l == i.status[11]) {
            boxDimSeen = true;
            evlog::add("iNet-Versuch: Helligkeit im Stand erkannt, Dimmen möglich");
        }
    }

    if (boxLight < 0) {
        if (boxLightReq < 0) return;
        boxLight = boxLightReq;
        boxLightReq = -1;
        boxLightStart = now;
        boxLightAccepted = 0;
        portENTER_CRITICAL(&boxMux);
        box.clearResult();
        portEXIT_CRITICAL(&boxMux);
        boxInfo(i);
    }
    if (boxLightAccepted) {
        const uint32_t seen = boxLight ? lin.stats().last_light_on_ms : lin.stats().last_light_off_ms;
        if (seen && (int32_t)(seen - boxLightStart) >= 0) boxLightDone(true, "applied", "");
        else if (now - boxLightAccepted > BOX_LIGHT_WAIT_MS) boxLightDone(false, "not_applied", "angenommen, aber kein Licht am Bus");
        return;
    }
    switch (i.result) {
    case BOX_CMD_WAITING:
    case BOX_CMD_SENT:     return;
    case BOX_CMD_ACCEPTED: boxLightAccepted = now ? now : 1; return;
    case BOX_CMD_REFUSED:  boxLightDone(false, "not_applied", "Bedienteil lehnt ab"); return;
    case BOX_CMD_TIMEOUT:  boxLightDone(false, "not_applied", "Bedienteil reagiert nicht"); return;
    default: break;
    }
    bool sent = false;
    if (boxStateFits(i)) {
        portENTER_CRITICAL(&boxMux);
        sent = box.requestLight(boxLight > 0, boxLight > 1 ? boxLight : 0, millis());
        portEXIT_CRITICAL(&boxMux);
    }
    if (sent) { boxLightStart = millis(); dbglogf("[INET] Light %d offered to the panel\n", boxLight); }
    else if (now - boxLightStart > BOX_STATE_WAIT_MS) boxLightDone(false, "dropped", "kein aktueller Stand vom Bedienteil");
}

static void ciStop() {
    if (lightReq) lightDone(false, "dropped", "Bedienteil-Bus aus");
    ciSerial.end();
    ciActiveMode = 0;
    ciGuarding = false;
    ciForeign = false;
    ciState.valid = false;
    ciLastOk = 0;
    ciChanged = true;
    aldeCiCommandClear(activeCmd);
    evlog::add("Bedienteil-Bus aus");
}

static void ciLoop(unsigned long now) {
    if (!sensorCiPossible()) return;      // C3 with heater bus: the only UART is taken
    // Follow changes of the setting at runtime: 0 <-> on and listen-only <-> master restart
    // the UART, 1 <-> 2 does not
    if ((config.ci_mode > 0) != (ciActiveMode > 0) ||
        (config.ci_mode == 3) != (ciActiveMode == 3)) {
        if (ciActiveMode > 0) ciStop();
        if (config.ci_mode > 0) ciStart();
    }
    if (ciActiveMode == 0) return;
    ciActiveMode = config.ci_mode;
    if (ciActiveMode == 3) {
        aldeCiCommandClear(activeCmd);
        ciSniffLoop(now);
        return;
    }

    // Listen window (start, link lost): no frame leaves the ESP while it runs
    if (ciGuardLoop(now)) {
        if (cmdPending && ciForeign) {
            cmdResult("dropped", pendingCmd, "fremder LIN-Master am Bus");
            portENTER_CRITICAL(&cmdMux);
            aldeCiCommandClear(pendingCmd);
            cmdPending = false;
            portEXIT_CRITICAL(&cmdMux);
            evlog::add("Befehl verworfen: fremder LIN-Master am Bus");
        }
        return;
    }

    // A new command from the web / MQTT task: merge it into the one being worked on
    if (cmdPending) {
        // Fields of the previous command that are not confirmed yet go along with the new one
        aldeCiCommandMerge(activeCmd, verifyCmd);
        aldeCiCommandClear(verifyCmd);
        cmdSends = 0;
        portENTER_CRITICAL(&cmdMux);
        aldeCiCommandMerge(activeCmd, pendingCmd);
        aldeCiCommandClear(pendingCmd);
        cmdPending = false;
        portEXIT_CRITICAL(&cmdMux);
        cmdTries = 0;
        cmdBusySince = 0;
        cmdRegistered = false;
        ciNextPoll = now;
    }

    if (!aldeCiCommandEmpty(activeCmd)) {
        if (config.ci_mode != 2) {
            cmdResult("dropped", activeCmd, "Steuerung aus");
            aldeCiCommandClear(activeCmd);
            evlog::add("Befehl verworfen: Steuerung aus");
            return;
        }
        if ((long)(now - ciNextPoll) < 0) return;
        // Register right before the command, so a panel that restarted knows us again
        if (!cmdRegistered) {
            ciRegister();
            delay(50);
            cmdRegistered = true;
        }
        // Read the current state; never send while the panel is busy or reports an error
        bool ok = ciPoll();
        if (ok) { ciLastOk = millis(); ciFails = 0; }
        if (!ok || aldeCiBlocked(ciState)) {
            // The panel sets its busy bit for a few seconds at a time (e.g. while it talks to
            // the heater). Wait for it instead of dropping the command after a few polls.
            bool onlyBusy = ok && ciState.busy && !ciState.error;
            if (onlyBusy) {
                if (aldeCiBusyWait(cmdBusySince, millis(), CI_BUSY_WAIT_MS)) {
                    ciNextPoll = millis() + 300;
                    return;
                }
            }
            if (onlyBusy || ++cmdTries >= CI_CMD_TRIES) {
                cmdBusySince = 0;
                const char* why = !ok ? "Bedienteil antwortet nicht" : ciState.error ? "Bedienteil meldet Störung" : "Bedienteil beschäftigt";
                cmdResult("dropped", activeCmd, why);
                aldeCiCommandClear(activeCmd);
                evlog::add("Befehl verworfen: %s", why);
                dbglogf("[CI] Command dropped: %s\n", why);
            } else {
                ciNextPoll = millis() + 300;
            }
            return;
        }
        cmdBusySince = 0;
        AldeCiCommand cmd = activeCmd;
        const AldeCiCommand asked = activeCmd;   // for the result text, cmd is reduced below
        aldeCiCommandClear(activeCmd);
        // Only send what differs from the panel's state
        if (!aldeCiCommandReduce(ciState, cmd)) {
            if (cmdSends > 0) {
                // A repeat that is no longer needed: the panel took the earlier frame after all
                cmdResult("applied", asked, "");
                evlog::add("Befehl vom Bedienteil übernommen");
                cmdSends = 0;
                ciNextPoll = millis() + CI_POLL_MS;
                return;
            }
            cmdResult("applied", asked, "Wert schon eingestellt");
            evlog::add("Befehl: Wert schon eingestellt");
            dbglogf("[CI] Command skipped: panel already reports the value (%02X)\n", ciState.raw[5]);
            ciNextPoll = millis() + CI_POLL_MS;
            return;
        }
        uint8_t d[8];
        aldeCiBuildControl(ciState, cmd, d);
        ciSendFrame(ALDE_CI_ID_CONTROL, d, ciState.classic);
        ciCmdsSent++;
        cmdSends++;
        verifyCmd = cmd;
        verifyPolls = 0;
        evlog::add("Befehl an Bedienteil (%u/%u): %02X %02X %02X", (unsigned)cmdSends, (unsigned)CI_CMD_SENDS, d[3], d[4], d[5]);
        dbglogf("[CI] Control sent: 00 00 00 %02X %02X %02X FF FF\n", d[3], d[4], d[5]);
        ciFastPolls = CI_VERIFY_POLLS;    // confirm quickly
        ciNextPoll = millis() + 300;
        lastPublish = 0;                  // publish the confirmation right away
        return;
    }

    if (aldeCiCommandEmpty(verifyCmd) && ciLightLoop(now)) return;

    if ((long)(now - ciNextPoll) < 0) return;
    bool ok = ciPoll();
    now = millis();
    if (ok) {
        ciLastOk = now;
        ciFails = 0;
        ciRetries = 0;
        // Did the panel take the last control frame?
        if (!aldeCiCommandEmpty(verifyCmd)) {
            AldeCiCommand rest = verifyCmd;
            if (!aldeCiCommandReduce(ciState, rest)) {
                cmdResult("applied", verifyCmd, "");
                evlog::add("Befehl vom Bedienteil übernommen");
                aldeCiCommandClear(verifyCmd);
                cmdSends = 0;
            } else if (++verifyPolls >= CI_VERIFY_POLLS) {
                if (cmdSends < CI_CMD_SENDS) {
                    // Send the missing fields again (re-register first, the panel may have restarted)
                    activeCmd = rest;
                    cmdTries = 0;
                    cmdRegistered = false;
                    dbglogf("[CI] Not taken yet, sending again (%u/%u)\n", (unsigned)(cmdSends + 1), (unsigned)CI_CMD_SENDS);
                } else {
                    cmdResult("not_applied", rest, "Bedienteil hat den Wert nicht übernommen");
                    evlog::add("Befehl NICHT übernommen nach %u Versuchen", (unsigned)cmdSends);
                    dbglogf("[CI] Command not applied after %u frames\n", (unsigned)cmdSends);
                    cmdSends = 0;
                }
                aldeCiCommandClear(verifyCmd);
            }
        }
    } else {
        if (ciRetries < CI_POLL_RETRIES) {
            // Some panels skip about every fourth header: ask again soon instead of a second later
            ciRetries++;
            ciNextPoll = now + CI_RETRY_MS;
            return;
        }
        ciRetries = 0;
        if (++ciFails >= 5 && now - ciLastRegister > 10000) {
            // Panel restarted or lost us: listen first, then register again
            ciFails = 0;
            ciGuardStart(CI_GUARD_MS);
            return;
        }
    }
    if (ciFastPolls > 0) {
        ciFastPolls--;
        ciNextPoll = now + 300;
    } else {
        ciNextPoll = now + CI_POLL_MS;
    }
}
// nullptr = the panel can be controlled right now
static const char* controlBlocked() {
    if (!sensorCiPossible()) return "ESP32-C3: Steuerung nur mit ausgeschaltetem Heizbus";
    if (sensorCiMode() != 2) return "Steuerung ist aus (Einstellungen → Bedienteil-Bus)";
    if (sensorCiForeign()) return "Fremder LIN-Master am Bedienteil-Bus – sende nichts";
    if (!sensorCiOk()) return inetxMode ? "Keine Verbindung zum iNet-X-Panel" : "Keine Verbindung zum Bedienteil";
    return nullptr;
}

static const char* lightOff() {
    if (inetxMode || !linActive) return "Licht aus: nur mit Heizbus und Bedienteil-Bus";
    if (const char* err = controlBlocked()) return err;
    if (sensorAcState() != ALDE_AC_PRESENT) return "Keine Klimaanlage am Heizbus";
    lightState = 1;
    lightReq = true;
    return nullptr;
}

const char* sensorLight(int value) {
    if (value < 0 || value > 100) return "Licht: 0 = aus, 1 = an, 2-100 = Prozent";
    if (boxActive) {
        AldeBoxInfo i;
        boxInfo(i);
        if (i.state == BOX_READY && i.registered && i.statusMs) {
            if (sensorAcState() != ALDE_AC_PRESENT) return "Keine Klimaanlage am Heizbus";
            if (value > 1 && !boxDimSeen) return "Dimmen noch nicht erkannt: am Bedienteil dimmen";
            if (boxLight >= 0 || boxLightReq >= 0) return "Lichtbefehl läuft noch";
            lightState = 1;
            boxLightReq = value;
            return nullptr;
        }
        if (value) return "iNet-Versuch noch nicht bereit (Debug)";
    }
    return value ? "Licht an: nur mit dem iNet-Versuch (Debug)" : lightOff();
}

uint8_t sensorLightState() { return lightState; }
bool sensorLightMeasured() { return lin.lightMeasured(); }

int sensorAcSwitch() {
    if (inetxMode || !linActive || config.ci_function != 1 || sensorCiMode() != 2) return -1;
    if (!sensorCiOk() || !ciState.valid || sensorAcState() != ALDE_AC_PRESENT) return -1;
    return ciState.ac_on ? 1 : 0;
}

const char* sensorControl(const AldeCiCommand& cmd) {
    static char msg[48];
    if (const char* err = controlBlocked()) return err;
    if (aldeCiCommandEmpty(cmd)) return "Kein Befehl";
    if (cmd.hasTarget && !(cmd.target >= 5.0f && cmd.target <= 30.0f)) return "Sollwert 5-30 °C";
    if (cmd.gas > 1) return "Gas: 0 oder 1";
    if (cmd.el_level > 3) return "Heizstab: 0-3 kW";
    if (cmd.el_level > (int8_t)config.el_max) {
        snprintf(msg, sizeof(msg), "Heizstab höchstens %u kW (Einstellungen)", (unsigned)config.el_max);
        return msg;
    }
    if (cmd.water > 2) return "Warmwasser: 0 = aus, 1 = an, 2 = Boost";
    if (cmd.power > 1) return "Heizung: 0 = aus, 1 = an";
    if (cmd.ac > 1) return "Klimaanlage: 0 = aus, 1 = an";
    if (cmd.ac >= 0) {
        const int sw = sensorAcSwitch();
        if (sw < 0) return "Klimaanlage: nur Compact 3020 mit Heizbus";
        // Started with the IR remote the panel does not know about it and has nothing to switch off
        if (cmd.ac == 0 && sw == 0 && lin.readings().ac_mode > 0) return "Klima läuft per Fernbedienung, dort aus";
    }
    if (inetxMode) {
        InetxCommand c;
        inetxCommandClear(c);
        c.hasTarget = cmd.hasTarget;
        c.target = cmd.target;
        c.gas = cmd.gas;
        c.el_level = cmd.el_level;
        c.water = cmd.water;
        c.power = cmd.power;
        return inetxControl(c);
    }
    portENTER_CRITICAL(&cmdMux);
    aldeCiCommandMerge(pendingCmd, cmd);
    cmdPending = true;
    portEXIT_CRITICAL(&cmdMux);
    return nullptr;
}

// ============================================================
// Common heater format (camper/heater/...)
// ============================================================
static float valueOf(const char* key) {
    for (uint8_t i = 0; i < VALUE_COUNT; i++)
        if (!strcmp(VALUES[i].key, key)) return sensorData.values[i];
    return NAN;
}

static int8_t flagOf(const char* key) {
    float v = valueOf(key);
    return isnan(v) ? -1 : v != 0 ? 1 : 0;
}

void sensorHeaterState(HeaterState& s) {
    heaterStateClear(s);
    s.source = "alde";
    // With the panel bus (or iNet X) its answers count, without it the heater bus
    const uint8_t cm = sensorCiMode();
    const bool panel = (cm == 1 || cm == 2) && sensorCiPossible();
    s.alive = panel ? (sensorCiOk() ? 1 : 0) : (sensorData.ok ? 1 : 0);
    s.room = valueOf("panel_room");
    if (isnan(s.room)) s.room = valueOf("room");
    // Only the setpoint of the panel: the one on the heater bus moves with the air conditioner
    s.target = valueOf("target");
    s.on = flagOf("panel_on");
    s.water = valueOf("water");
    const float wm = valueOf("water_mode");
    if (!isnan(wm)) s.waterStep = wm == 0 ? HW_OFF : wm == 1 ? HW_ECO : HW_BOOST;
    s.waterTarget = valueOf("hotwater_target");
    if (s.waterTarget == 0) s.waterTarget = NAN;
    s.gas = flagOf("gas_enabled");
    const float el = valueOf("el_level");
    if (!isnan(el)) s.elWatt = (int32_t)el * 1000;
    s.error = flagOf("error");
    if (s.error == 0) s.errorCode = 0;                    // the panel bus only has a fault bit, no number
    s.outdoor = valueOf("outdoor");
    s.glycol = valueOf("glycol");
    s.mains = flagOf("ac_input");
    s.noSource = flagOf("no_heat_source");
}

const char* sensorHeaterCommand(const char* key, const char* value) {
    HeaterCommand h;
    if (const char* err = heaterCommandParse(key, value, h)) return err;
    AldeCiCommand c;
    aldeCiCommandClear(c);
    c.hasTarget = h.hasTarget;
    c.target = h.target;
    c.power = h.power;
    c.gas = h.gas;
    // No temperature steps on an Alde: eco = on, high and boost = boost (as on the display)
    if (h.waterStep >= 0) c.water = h.waterStep == HW_OFF ? 0 : h.waterStep == HW_ECO ? 1 : 2;
    if (h.elWatt >= 0) {
        if (h.elWatt % 1000) return "Heizstab: 0, 1000, 2000 oder 3000 W";
        c.el_level = (int8_t)(h.elWatt / 1000);
    }
    return sensorControl(c);
}

// ============================================================
// Setup / loop
// ============================================================
void sensorInit() {
    for (uint8_t i = 0; i < MAX_VALUES; i++) sensorData.values[i] = NAN;
    aldeCiCommandClear(pendingCmd);
    aldeCiCommandClear(activeCmd);
    aldeCiCommandClear(verifyCmd);

    inetxMode = config.link == LINK_INETX;
    inetxModelClear(ix);
    if (inetxMode) {
        // No LIN at all: neither UART is opened, the values come from the iNet X panel
        linActive = false;
        dbglogf("[INETX] Connection: Truma iNet X panel over Bluetooth LE");
        inetxBegin();
        return;
    }
    linActive = config.lin_enabled;
    if (!linActive) {
        dbglogf("[LIN] Heater bus switched off (only the panel bus transceiver fitted)");
    } else {
        if (config.lin_slp >= 0) {
            // TJA1020 and similar: SLP/NSLP high = normal mode (receiver on). TX stays unused.
            pinMode(config.lin_slp, OUTPUT);
            digitalWrite(config.lin_slp, HIGH);
        }
        linSerial.setRxBufferSize(1024);
        boxActive = config.debug && config.lin_box && config.lin_tx >= 0;
        // A wired TX must stay high (= recessive) whenever it is not used
        if (config.lin_tx >= 0) {
            pinMode(config.lin_tx, OUTPUT);
            digitalWrite(config.lin_tx, HIGH);
        }
        // 8N1, RX only (TX pin -1): receive-only by construction, except for the iNet box experiment
        linSerial.begin(LIN_BAUD, SERIAL_8N1, config.lin_rx, boxActive ? config.lin_tx : -1);
        if (boxActive) {
            linSerial.setRxFIFOFull(1);           // every byte at once, the answer cannot wait
            boxBytes = xStreamBufferCreate(1024, 1);
            if (!boxBytes || xTaskCreatePinnedToCore(boxTask, "inetbox", 3072, nullptr, 12, nullptr, ARDUINO_RUNNING_CORE) != pdPASS) {
                boxActive = false;
                linSerial.end();
                linSerial.begin(LIN_BAUD, SERIAL_8N1, config.lin_rx, -1);
                digitalWrite(config.lin_tx, HIGH);
            } else {
                evlog::add("iNet-Versuch an (TX GPIO%d)", config.lin_tx);
            }
        }
        lin.onSignalChange = logSignal;
        lin.onDiagNew = logDiag;
        dbglogf("[LIN] Alde reader on GPIO%d (%s, %d baud 8N1)\n", config.lin_rx, boxActive ? "iNet box experiment" : "RX only", LIN_BAUD);
    }
    if (sensorCiPossible()) {
        dbglogf("[CI] External panel bus on RX GPIO%d / TX GPIO%d, mode %u\n", config.ci_rx, config.ci_tx, config.ci_mode);
    } else {
        dbglogf("[CI] External panel bus not available: the C3's only UART runs the heater bus");
    }
}

// 1 / 0 / -1 (unknown) as a value
static float tri(int v) {
    return v < 0 ? NAN : (float)v;
}

static void copyReadings(unsigned long now) {
    const AldeReadings& r = lin.readings();
    bool ci = sensorCiOk() && ciState.valid;
    const float N = NAN;
    const bool h = linActive;   // heater bus switched off: its values stay unknown
    const AldeCiState& c = ciState;
    if (inetxMode) {
        // Heater bus values do not exist here; the panel bus slots take the iNet X values
        bool v = inetxSnapshot(ix) && inetxReady();   // like the LIN panel bus: no values while disconnected
        int wm = inetxWaterMode(ix);
        const float isrc[] = {
            N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N, N,
            v ? ix.target : N, v ? ix.room : N, v ? ix.outdoor : N,
            v ? ix.gas : N, v ? ix.el_level : N, (v && wm >= 0) ? (float)wm : N,
            N,                                                      // circulation pump: not reported
            (v && !isnan(ix.room_mode)) ? (ix.room_mode != 0 ? 1.0f : 0.0f) : N,
            v ? ix.error : N,
            N,                                                      // 230 V: not reliable on this bus
            inetxReady() ? 1.0f : 0.0f,
            v ? tri(inetxNoSource(ix)) : N,
        };
        static_assert(sizeof(isrc) / sizeof(isrc[0]) == sizeof(VALUES) / sizeof(VALUES[0]), "VALUES[] and isrc[] differ");
        for (uint8_t i = 0; i < VALUE_COUNT; i++) sensorData.values[i] = isrc[i];
        return;
    }
    const bool c3020 = config.ci_function == 1;
    // The panel bus says directly whether the AC unit is switched on, also while it only waits.
    // Bit recorded on a Compact 3020 only, and only used if there is an AC unit on the heater bus.
    float acActive = r.ac_active;
    if (ci && c3020 && !isnan(acActive)) acActive = (c.ac_on || (!isnan(r.ac_mode) && r.ac_mode != 0)) ? 1.0f : 0.0f;
    const float src[] = {
        h ? r.room : N, h ? r.setpoint : N, h ? r.glycol : N, h ? r.water : N,
        h ? r.hotwater_target : N, h ? r.pcb : N, h ? r.battery : N, h ? r.mains_current : N,
        h ? r.el_power : N, h ? r.el_allowed : N, h ? r.burner_fan : N, h ? r.gas : N,
        h ? r.fault : N, h ? acActive : N, h ? r.ac_target : N, h ? r.ac_mode : N, h ? r.ac_fan : N, h ? r.ac_light : N,
        h ? (lin.busOk(now) ? 1.0f : 0.0f) : N,
        ci ? c.setpoint : N, ci ? c.room : N, ci ? c.outdoor : N,
        ci ? (float)c.gas : N, ci ? (float)c.el_level : N,
        (ci && c.water <= 2) ? (float)c.water : N,   // mode 3 is unknown, never published
        ci ? (float)c.pump : N, ci ? (float)c.panel_on : N, ci ? (float)c.error : N,
        ci ? aldeMains(c3020, h, lin.busOk(now) ? r.mains : N, c.ac_input) : N,
        (ciActiveMode > 0 && ciActiveMode != 3) ? (sensorCiOk() ? 1.0f : 0.0f) : N,
        // Water mode 3 is unknown, but not off. While the AC unit runs, "panel on" can mean cooling only.
        ci ? tri(heaterNoSource(c.gas ? 1 : 0, c.el_level ? 1 : 0, c.water || (c.panel_on && acActive != 1) ? 1 : 0)) : N,
    };
    static_assert(sizeof(src) / sizeof(src[0]) == sizeof(VALUES) / sizeof(VALUES[0]), "VALUES[] and src[] differ");
    for (uint8_t i = 0; i < VALUE_COUNT; i++) sensorData.values[i] = src[i];
}

void sensorLoop() {
    unsigned long now = millis();

    if (linActive) {
        uint8_t chunk[128];
        int avail;
        size_t got;
        while (boxActive && (got = xStreamBufferReceive(boxBytes, chunk, sizeof(chunk), 0)) > 0) lin.feed(chunk, got, now);
        while (!boxActive && (avail = linSerial.available()) > 0) {
            int n = linSerial.readBytes(chunk, avail < (int)sizeof(chunk) ? avail : (int)sizeof(chunk));
            if (n <= 0) break;
            lin.feed(chunk, n, now);
        }
        lin.tick(now);
        if (boxActive) boxLoop(now);
    }

    if (dumpReq) {
        dumpReq = false;
        sensorPrint();
    }

    static bool lastCiOk = false;
    if (inetxMode) {
        if (inetxTakeChanged()) ciChanged = true;
        if (inetxReady()) ciLastOk = now;
    } else {
        ciLoop(now);
    }
    now = millis();
    bool ciOk = sensorCiOk();
    if (ciOk != lastCiOk) { lastCiOk = ciOk; ciChanged = true; }

    // "Sensor OK" = heater bus runs; without heater bus the panel bus counts
    bool busOk = linActive ? lin.busOk(now) : ciOk;
    bool busChanged = busOk != sensorData.ok;
    sensorData.ok = busOk;
    if (busOk) sensorData.last_ok = linActive ? lin.stats().last_frame_ms : ciLastOk;
    sensorData.errors = lin.stats().frames_bad;

    // Publish on change, but at most every interval_s; bus up/down right away
    bool changed = lin.takeChanged();
    if (changed || ciChanged) publishRequested = true;
    ciChanged = false;
    if (busChanged || (publishRequested && now - lastPublish >= (unsigned long)config.interval_s * 1000UL)) {
        publishRequested = false;
        lastPublish = now;
        copyReadings(now);
        sensorData.readCount++;   // MQTT publishes after every cycle
    }
}

void sensorRequestMeasure() {
    publishRequested = true;
    lastPublish = 0;
}

void sensorPrint() {
    const AldeBusStats& s = lin.stats();
    if (!linActive) dbglogf("[LIN] heater bus switched off");
    dbglogf("[LIN] ok=%u bad=%u empty=%u bus=%s ac_seen=%lus ago\n", (unsigned)s.frames_ok,
                  (unsigned)s.frames_bad, (unsigned)s.headers_empty, lin.busOk(millis()) ? "OK" : "---",
                  s.last_ac_ms ? (unsigned long)((millis() - s.last_ac_ms) / 1000) : 0UL);
    if (boxActive) {
        AldeBoxInfo i;
        boxInfo(i);
        dbglogf("[INET] %s, answers=%u late=%u changed=%u no_echo=%u states=%u\n", boxStateText(i), (unsigned)i.answers,
                (unsigned)i.late, (unsigned)i.badEcho, (unsigned)i.noEcho, (unsigned)i.statusSeq);
    }
    if (s.frames_classic) dbglogf("[LIN] %u frames with the classic checksum (older heater)\n", (unsigned)s.frames_classic);
    {
        char b[160];
        int o = 0;
        for (int id = 0; id < 64 && o < (int)sizeof(b) - 12; id++)
            if (s.bad_by_id[id]) {
                // protected id (with parity bits) as in the [SIG] lines and the code: 0x5B, 0xD6 ...
                uint8_t p0 = ((id >> 0) ^ (id >> 1) ^ (id >> 2) ^ (id >> 4)) & 1;
                uint8_t p1 = ~((id >> 1) ^ (id >> 3) ^ (id >> 4) ^ (id >> 5)) & 1;
                o += snprintf(b + o, sizeof(b) - o, " %02X:%u", id | (p0 << 6) | (p1 << 7), (unsigned)s.bad_by_id[id]);
            }
        if (o) dbglogf("[LIN] rejected per id:%s\n", b);
        o = 0;
        for (int id = 0; id < 64 && o < (int)sizeof(b) - 16; id++)
            if (lin.frame(id).empty)
                o += snprintf(b + o, sizeof(b) - o, " %02X:%u", aldeLinPid(id), (unsigned)lin.frame(id).empty);
        if (o) dbglogf("[LIN] headers without answer:%s\n", b);
        static const char* const AC_TXT[] = {"nothing seen", "the panel looks for one, no answer", "on the bus"};
        if (linActive) dbglogf("[LIN] air conditioning: %s\n", AC_TXT[lin.acState(millis())]);
    }
    // Last rejected response per id, raw, with both computed checksums: shows whether
    // length or checksum is off (unknown frame layout of a heater generation)
    for (int id = 0; id < 64; id++) {
        if (!s.bad_by_id[id] || !s.bad_len[id]) continue;
        uint8_t p0 = ((id >> 0) ^ (id >> 1) ^ (id >> 2) ^ (id >> 4)) & 1;
        uint8_t p1 = ~((id >> 1) ^ (id >> 3) ^ (id >> 4) ^ (id >> 5)) & 1;
        uint8_t pid = id | (p0 << 6) | (p1 << 7);
        int n = s.bad_len[id] < 11 ? s.bad_len[id] : 11;
        char b[48];
        int o = 0;
        for (int k = 0; k < n; k++) o += snprintf(b + o, sizeof(b) - o, " %02X", s.bad_raw[id][k]);
        int dl = s.bad_len[id] - 1;
        if (dl >= 1 && dl <= 10 && dl < n + 1)
            dbglogf("[LIN] rejected %02X len=%u:%s (expected cs enhanced %02X classic %02X)\n", pid, (unsigned)s.bad_len[id], b,
                    aldeLinChecksum(pid, s.bad_raw[id], dl, false), aldeLinChecksum(pid, s.bad_raw[id], dl, true));
        else
            dbglogf("[LIN] rejected %02X len=%u:%s\n", pid, (unsigned)s.bad_len[id], b);
    }
    if (!sensorCiPossible()) dbglogf("[CI] not available (C3: the only UART runs the heater bus)");
    if (sensorCiForeign()) dbglogf("[CI] foreign LIN master heard (%u times), not sending\n", (unsigned)ciForeignCount);
    dbglogf("[CI] mode=%u el_max=%u polls ok=%u bad=%u commands=%u link=%s raw=%02X %02X %02X %02X %02X %02X\n",
                  config.ci_mode, config.el_max, (unsigned)ciPollsOk, (unsigned)ciPollsBad, (unsigned)ciCmdsSent,
                  sensorCiOk() ? "OK" : "---", ciState.raw[0], ciState.raw[1], ciState.raw[2],
                  ciState.raw[3], ciState.raw[4], ciState.raw[5]);
    if (ciActiveMode == 3) {
        dbglogf("[CI-SNIFF] bytes=%u frames=%u junk=%u\n", (unsigned)sniffer.bytes,
                      (unsigned)sniffer.frames, (unsigned)sniffer.junk);
        for (uint8_t id = 0; id < 64; id++) {
            const AldeSniffId& e = sniffer.ids[id];
            if (!e.headers) continue;
            dbglogf("[CI-SNIFF] id %02X pid %02X headers=%u answers=%u bad=%u len=%u %s\n", id,
                          aldeLinPid(id), (unsigned)e.headers, (unsigned)e.responses, (unsigned)e.bad,
                          e.len, e.len ? (e.enhanced ? "LIN2" : "LIN1") : "");
        }
    }
    for (uint8_t i = 0; i < VALUE_COUNT; i++) {
        dbglogf("[READ] %-20s %10.*f %s -> %s/%s\n", VALUES[i].name, VALUES[i].decimals,
                      sensorData.values[i], VALUES[i].unit, config.mqtt_prefix, VALUES[i].key);
    }
}

void sensorRequestDump() {
    dumpReq = true;
}

void sensorDebugJson(JsonObject o) {
    unsigned long now = millis();
    const AldeBusStats& s = lin.stats();
    JsonObject h = o["lin"].to<JsonObject>();
    h["active"] = linActive;
    h["ok"] = linActive && lin.busOk(now);
    h["frames_ok"] = s.frames_ok;
    h["frames_bad"] = s.frames_bad;
    h["empty"] = s.headers_empty;
    h["classic"] = s.frames_classic;
    h["age"] = (linActive && s.last_frame_ms) ? (long)((now - s.last_frame_ms) / 1000) : -1;
    if (boxActive) {
        AldeBoxInfo i;
        boxInfo(i);
        JsonObject b = o["box"].to<JsonObject>();
        b["state"] = (uint8_t)i.state;
        b["text"] = boxStateText(i);
        b["ready"] = i.state == BOX_READY && i.registered && i.statusMs != 0;
        b["answers"] = i.answers;
        b["late"] = i.late;
        b["bad"] = i.badEcho;
        b["noecho"] = i.noEcho;
        b["states"] = i.statusSeq;
        b["dim"] = boxDimSeen;
        b["light"] = lightState;
        if (i.statusMs) {
            char hex[3 * ALDE_BOX_STATUS_LEN + 1];
            hexLine(hex, sizeof(hex), i.status, ALDE_BOX_STATUS_LEN);
            b["raw"] = hex;
            b["age"] = (long)((now - i.statusMs) / 1000);
        }
    }
    JsonObject c = o["ci"].to<JsonObject>();
    c["mode"] = config.ci_mode;
    c["possible"] = sensorCiPossible();
    c["ok"] = sensorCiOk();
    c["polls_ok"] = ciPollsOk;
    c["polls_bad"] = ciPollsBad;
    c["commands"] = ciCmdsSent;
    c["foreign"] = sensorCiForeign();
    c["foreign_count"] = ciForeignCount;
    c["guard"] = ciGuarding;
    c["registered"] = ciLastRegister ? (long)((now - ciLastRegister) / 1000) : -1;
    if (ciState.valid) {
        char hex[3 * 8 + 1];
        hexLine(hex, sizeof(hex), ciState.raw, 8);
        c["raw"] = hex;
        c["busy"] = ciState.busy;
        c["error"] = ciState.error;
    }
    if (inetxMode) inetxStatusJson(o["inetx"].to<JsonObject>());
    o["detail"] = logDetail();
}

void sensorLinFramesJson(JsonObject o) {
    unsigned long now = millis();
    o["active"] = linActive;
    o["ok"] = linActive && lin.busOk(now);
    JsonArray a = o["ids"].to<JsonArray>();
    for (uint8_t id = 0; id < 64; id++) {
        const AldeLinFrame& f = lin.frame(id);
        if (!f.count && !f.empty) continue;
        JsonObject e = a.add<JsonObject>();
        e["id"] = id;
        e["pid"] = aldeLinPid(id);
        e["n"] = f.count;
        e["ch"] = f.changes;
        e["mask"] = f.mask;
        char hex[3 * 8 + 1];
        hexLine(hex, sizeof(hex), f.data, f.len);
        e["data"] = hex;
        e["age"] = f.count ? (long)((now - f.last_ms) / 1000) : -1;
        e["empty"] = f.empty;
    }
}

int sensorAcState() {
    return linActive ? (int)lin.acState(millis()) : 0;
}

void sensorLinFramesReset() {
    lin.resetFrames();
}

void sensorToggleSigLog() {
    sigLog = !sigLog;
    dbglogf("[SIG] Change log %s\n", sigLog ? "on" : "off");
}
