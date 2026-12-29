// SPDX-License-Identifier: GPL-3.0-only AND Apache-2.0
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// Portions from rabits/ha-ef-ble (Apache-2.0) - see firmware/powerstation/LICENSE-Apache-2.0.
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// EcoFlow Bluetooth protocol, without crypto and without Arduino (host tests in
// firmware/powerstation/tests). Frame layouts, field offsets and commands follow
// https://github.com/rabits/ha-ef-ble (Apache-2.0); handshake as in
// https://github.com/lollokara/ESP32-Ecoflow-BLE (GPL-3.0).
//
// Wire format
//   Outer frame (handshake and, encrypted, all data):
//     5A 5A | frame type << 4 | 01 | length (payload + 2, LE) | payload | CRC-16/ARC (LE)
//     frame type 0 = command (handshake, plain), 1 = protocol (AES-128-CBC, PKCS#7)
//   Inner packet (after decryption), version 2 (Delta 2 family) or 3:
//     AA | version | payload length (LE) | CRC-8 of the 4 bytes | product 0D | seq (4) | 00 00 |
//     src | dst | [dsrc ddst (v3)] | cmd set | cmd id | payload | CRC-16/ARC (LE)
//
// Values: fixed little endian structures ("heartbeats"), sent by the modules
//   PD   0x02 / 20:02     EMS 0x03 / 20:02     INV 0x04 / xx:02
//   MPPT 0x05 / 20:02     BMS any  / 20:32 (byte 0 = pack slot, 0 = own pack)

#ifndef ECOFLOW_PROTO_H
#define ECOFLOW_PROTO_H

#include <stdint.h>
#include <stddef.h>

// ---- CRC ---------------------------------------------------------------------
uint8_t efCrc8(const uint8_t* d, size_t n);    // poly 0x07, init 0
uint16_t efCrc16(const uint8_t* d, size_t n);  // CRC-16/ARC

// ---- Outer frame ---------------------------------------------------------------
#define EF_FRAME_COMMAND   0x00
#define EF_FRAME_PROTOCOL  0x01
#define EF_FRAME_OVERHEAD  8      // 6 header + 2 CRC

// Builds an outer frame around payload (already encrypted for EF_FRAME_PROTOCOL).
// Returns the frame length, 0 if out is too small.
size_t efFrameBuild(uint8_t frameType, const uint8_t* payload, size_t n, uint8_t* out, size_t max);

// Collects notification bytes and cuts them into outer frames (bytes before a 5A 5A
// prefix and frames with a wrong CRC are dropped)
#define EF_RX_BUF 768
struct EfFrameRx {
    uint8_t buf[EF_RX_BUF];
    size_t len = 0;
    void clear() { len = 0; }
    void feed(const uint8_t* d, size_t n);
    // Next complete frame: copies its payload to out and returns the payload length,
    // -1 if no complete frame is buffered. frameType receives the frame type.
    int next(uint8_t* out, size_t max, uint8_t& frameType);
};

// ---- Inner packet ---------------------------------------------------------------
#define EF_PACKET_MAX 400

struct EfPacket {
    uint8_t version;
    uint8_t src, dst;
    uint8_t cmdSet, cmdId;
    const uint8_t* payload;   // points into the parsed buffer
    uint16_t len;
};

// Builds an inner packet (version 2 or 3, dsrc / ddst = 1, seq = 0). Returns the
// length, 0 if out is too small.
size_t efPacketBuild(uint8_t version, uint8_t src, uint8_t dst, uint8_t cmdSet, uint8_t cmdId,
                     const uint8_t* payload, size_t n, uint8_t* out, size_t max);

// Parses an inner packet (prefix, header CRC-8 and CRC-16 are checked).
// Returns false for anything that is not a valid version 2 / 3 packet.
bool efPacketParse(const uint8_t* d, size_t n, EfPacket& p);

// ---- Handshake helpers -------------------------------------------------------------
// Curve size of the device's public key from byte 2 of its answer (secp160r1 = 40)
size_t efPubKeySize(uint8_t curve);

// Session key material: 16 bytes of the static key table selected by seed + srand.
// The session key is MD5 over these 32 bytes. Returns false if the seed points
// outside the table.
bool efSessionKeyMaterial(const uint8_t seed[2], const uint8_t srand[16], uint8_t out[32]);

// Removes PKCS#7 padding: returns the unpadded length (n if the padding is invalid)
size_t efUnpad(const uint8_t* d, size_t n);
// PKCS#7 padding to a multiple of 16; returns the padded length (0 if max is too small)
size_t efPad(uint8_t* d, size_t n, size_t max);

// MD5 digest as upper case hex text (auth token)
void efHexUpper(const uint8_t md5[16], char out[33]);

// Auth answer codes (payload byte 0 of 35:86 / 35:85)
const char* efAuthText(uint8_t code);

// Model from the serial number (manufacturer data bytes 1..16)
enum EfModel : uint8_t { EF_UNKNOWN = 0, EF_DELTA2, EF_DELTA2_MAX, EF_DELTA2_PLUS, EF_DELTA2_BLACK };
EfModel efModelFromSerial(const char* sn);
const char* efModelName(EfModel m);

// Encryption type from the manufacturer data (company id 0xB5B5, data after the id):
// 7 = ECDH session (Delta 2 family), 1 = key from the serial, 0 = none
uint8_t efEncryptType(const uint8_t* man, size_t n);

// ---- Values --------------------------------------------------------------------------
#define EF_NAN_I (-2147483647 - 1)   // "not received yet" for integer values

struct EfBattery {          // one BMS pack (0 = own pack, 1-2 = extra batteries)
    float soc;              // %
    float voltage;          // V
    int32_t temp;           // °C
    int32_t cellMax, cellMin;   // mV
    int32_t cycles;
    int32_t soh;            // %
    int32_t inW, outW;
    bool seen;
};

struct EfValues {
    // PD
    int32_t soc = EF_NAN_I;           // %
    int32_t wattsIn = EF_NAN_I;       // total input W
    int32_t wattsOut = EF_NAN_I;      // total output W
    int32_t remainMin = EF_NAN_I;     // minutes (> 0 discharging, < 0 charging, as the device reports)
    int32_t usbOn = EF_NAN_I;         // USB outputs switched on (1 / 0)
    int32_t usbW = EF_NAN_I;          // sum of all USB-A / USB-C outputs
    int32_t carOn = EF_NAN_I;         // 12 V car outlet switched on
    int32_t carW = EF_NAN_I;
    int32_t usbcTemp = EF_NAN_I;      // warmer one of both USB-C outputs °C
    int32_t pv1W = EF_NAN_I, pv2W = EF_NAN_I;   // Delta 2 Max: both XT60 inputs
    int32_t backupOn = EF_NAN_I;      // energy backup switched on
    int32_t backupSoc = EF_NAN_I;     // energy backup reserve in %
    // EMS
    float socExact = -1;              // % with decimals (-1 = not received)
    int32_t maxChargeSoc = EF_NAN_I;  // charge limit %
    int32_t minDsgSoc = EF_NAN_I;     // discharge limit %
    int32_t chgRemainMin = EF_NAN_I;
    int32_t dsgRemainMin = EF_NAN_I;
    int32_t chgState = EF_NAN_I;
    // INV
    int32_t acInW = EF_NAN_I;
    int32_t acOutW = EF_NAN_I;
    float acOutV = -1;
    float acInV = -1;
    int32_t acFreq = EF_NAN_I;
    int32_t invTemp = EF_NAN_I;
    int32_t fan = EF_NAN_I;           // 0 = off, else running
    int32_t acOn = EF_NAN_I;          // AC outlets switched on
    int32_t xboost = EF_NAN_I;
    int32_t acChgOn = EF_NAN_I;       // AC charging allowed (not paused)
    int32_t acChgW = EF_NAN_I;        // AC charging power setting
    int32_t acChgRated = EF_NAN_I;    // maximum AC charging power of the device
    // MPPT
    float dcInV = -1;
    float dcInA = -1;
    int32_t dcInW = EF_NAN_I;
    int32_t mpptTemp = EF_NAN_I;      // solar charger °C
    int32_t mppt2Temp = EF_NAN_I;     // Delta 2 Max: second solar charger °C
    int32_t carTemp = EF_NAN_I;       // 12 V outlet °C
    float carV = -1;
    float pv2V = -1;
    int32_t pv2InW = EF_NAN_I;
    // BMS
    EfBattery bat[3];

    EfValues() { for (auto& b : bat) clearBattery(b); }
    static void clearBattery(EfBattery& b);
};

// Takes the values of one packet. Returns true if the packet carried values.
bool efDecode(const EfPacket& p, EfValues& v, EfModel model);

// ---- Commands ------------------------------------------------------------------------
struct EfCommand {
    uint8_t src, dst, cmdSet, cmdId;
    uint8_t payload[8];
    uint8_t len;
};

bool efCmdAc(EfModel m, bool on, EfCommand& c);         // AC outlets
bool efCmdUsb(bool on, EfCommand& c);                   // USB outputs
bool efCmdCar(bool on, EfCommand& c);                   // 12 V car outlet
bool efCmdMaxCharge(int soc, EfCommand& c);             // charge limit 50..100 %
bool efCmdMinDischarge(int soc, EfCommand& c);          // discharge limit 0..30 %
// Delta 2 Max only (other models: false)
bool efCmdAcChargeWatts(EfModel m, int watts, EfCommand& c);   // AC charging power
bool efCmdAcCharging(EfModel m, bool on, EfCommand& c); // AC charging on / paused
bool efCmdBackup(EfModel m, bool on, int soc, EfCommand& c);   // energy backup + reserve

// AC command target of the model (inverter 0x04 on the Delta 2 Max, MPPT 0x05 otherwise)
uint8_t efAcDst(EfModel m);

#endif // ECOFLOW_PROTO_H
