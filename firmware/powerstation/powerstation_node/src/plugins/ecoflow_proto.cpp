// SPDX-License-Identifier: GPL-3.0-only AND Apache-2.0
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// Portions from rabits/ha-ef-ble (Apache-2.0) - see firmware/powerstation/LICENSE-Apache-2.0.
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// EcoFlow protocol without crypto, see ecoflow_proto.h
#include "ecoflow_proto.h"
#include "ecoflow_keydata.h"
#include <string.h>
#include <stdio.h>

// ---- CRC ---------------------------------------------------------------------
uint8_t efCrc8(const uint8_t* d, size_t n) {
    uint8_t crc = 0;
    for (size_t i = 0; i < n; i++) {
        crc ^= d[i];
        for (uint8_t b = 0; b < 8; b++) crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
    return crc;
}

uint16_t efCrc16(const uint8_t* d, size_t n) {
    uint16_t crc = 0;
    for (size_t i = 0; i < n; i++) {
        crc ^= d[i];
        for (uint8_t b = 0; b < 8; b++) crc = (crc & 1) ? (uint16_t)((crc >> 1) ^ 0xA001) : (uint16_t)(crc >> 1);
    }
    return crc;
}

static inline uint16_t le16(const uint8_t* p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t le32(const uint8_t* p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// ---- Outer frame ---------------------------------------------------------------
size_t efFrameBuild(uint8_t frameType, const uint8_t* payload, size_t n, uint8_t* out, size_t max) {
    if (n + EF_FRAME_OVERHEAD > max || n + 2 > 0xFFFF) return 0;
    out[0] = 0x5A;
    out[1] = 0x5A;
    out[2] = (uint8_t)(frameType << 4);
    out[3] = 0x01;
    out[4] = (uint8_t)((n + 2) & 0xFF);
    out[5] = (uint8_t)((n + 2) >> 8);
    memcpy(out + 6, payload, n);
    uint16_t crc = efCrc16(out, 6 + n);
    out[6 + n] = (uint8_t)(crc & 0xFF);
    out[7 + n] = (uint8_t)(crc >> 8);
    return n + EF_FRAME_OVERHEAD;
}

void EfFrameRx::feed(const uint8_t* d, size_t n) {
    if (n > EF_RX_BUF) {   // cannot happen with BLE notifications; keep the newest bytes
        d += n - EF_RX_BUF;
        n = EF_RX_BUF;
    }
    if (len + n > EF_RX_BUF) {   // overflow: drop the oldest bytes
        size_t drop = len + n - EF_RX_BUF;
        memmove(buf, buf + drop, len - drop);
        len -= drop;
    }
    memcpy(buf + len, d, n);
    len += n;
}

static void rxDrop(EfFrameRx& r, size_t k) {
    if (k >= r.len) { r.len = 0; return; }
    memmove(r.buf, r.buf + k, r.len - k);
    r.len -= k;
}

static long findPrefix(const uint8_t* b, size_t n, size_t from) {
    for (size_t i = from; i + 1 < n; i++)
        if (b[i] == 0x5A && b[i + 1] == 0x5A) return (long)i;
    return -1;
}

// Complete frame with a valid CRC at position i? Returns its total length, 0 if not.
static size_t frameAt(const uint8_t* b, size_t n, size_t i) {
    if (i + EF_FRAME_OVERHEAD > n || b[i] != 0x5A || b[i + 1] != 0x5A) return 0;
    size_t plen = le16(b + i + 4);
    if (plen < 2 || i + 6 + plen > n) return 0;
    return efCrc16(b + i, 4 + plen) == le16(b + i + 4 + plen) ? 6 + plen : 0;
}

int EfFrameRx::next(uint8_t* out, size_t max, uint8_t& frameType) {
    while (len > 0) {
        long s = findPrefix(buf, len, 0);
        if (s < 0) {   // keep a trailing 5A, it may be the start of the next prefix
            if (buf[len - 1] == 0x5A) rxDrop(*this, len - 1);
            else len = 0;
            return -1;
        }
        if (s > 0) rxDrop(*this, (size_t)s);
        if (len < EF_FRAME_OVERHEAD) return -1;
        size_t plen = le16(buf + 4);
        if (plen < 2 || plen > EF_RX_BUF - 6) {   // nonsense length: not a real prefix
            rxDrop(*this, 1);
            continue;
        }
        size_t end = 6 + plen;
        if (end > len) {
            // Incomplete. A complete, valid frame further on means this prefix was garbage
            // (or a lost fragment): continue there, else wait for more data.
            bool later = false;
            for (long t = findPrefix(buf, len, 1); t > 0; t = findPrefix(buf, len, (size_t)t + 1)) {
                if (frameAt(buf, len, (size_t)t)) {
                    rxDrop(*this, (size_t)t);
                    later = true;
                    break;
                }
            }
            if (later) continue;
            return -1;
        }
        if (!frameAt(buf, len, 0)) {
            rxDrop(*this, 1);
            continue;
        }
        size_t n = plen - 2;
        frameType = buf[2] >> 4;
        int ret = -1;
        if (n <= max) {
            memcpy(out, buf + 6, n);
            ret = (int)n;
        }
        rxDrop(*this, end);
        if (ret >= 0) return ret;
    }
    return -1;
}

// ---- Inner packet ---------------------------------------------------------------
size_t efPacketBuild(uint8_t version, uint8_t src, uint8_t dst, uint8_t cmdSet, uint8_t cmdId,
                     const uint8_t* payload, size_t n, uint8_t* out, size_t max) {
    size_t head = version >= 3 ? 18 : 16;
    if (head + n + 2 > max || n > 0xFFFF) return 0;
    out[0] = 0xAA;
    out[1] = version;
    out[2] = (uint8_t)(n & 0xFF);
    out[3] = (uint8_t)(n >> 8);
    out[4] = efCrc8(out, 4);
    out[5] = 0x0D;                       // product byte
    memset(out + 6, 0, 4);               // seq
    out[10] = 0;
    out[11] = 0;
    out[12] = src;
    out[13] = dst;
    size_t i = 14;
    if (version >= 3) {
        out[i++] = 1;   // dsrc
        out[i++] = 1;   // ddst
    }
    out[i++] = cmdSet;
    out[i++] = cmdId;
    if (n) memcpy(out + i, payload, n);
    i += n;
    uint16_t crc = efCrc16(out, i);
    out[i++] = (uint8_t)(crc & 0xFF);
    out[i++] = (uint8_t)(crc >> 8);
    return i;
}

bool efPacketParse(const uint8_t* d, size_t n, EfPacket& p) {
    if (n < 18 || d[0] != 0xAA) return false;
    uint8_t version = d[1] & 0x0F;
    if (version != 2 && version != 3) return false;
    if (d[1] & 0x10) return false;       // sentinel format (other devices), not used here
    if (efCrc8(d, 4) != d[4]) return false;
    size_t plen = le16(d + 2);
    size_t head = version == 3 ? 18 : 16;
    size_t total = head + plen + 2;
    if (total > n) return false;
    if (efCrc16(d, total - 2) != le16(d + total - 2)) return false;
    p.version = d[1];
    p.src = d[12];
    p.dst = d[13];
    p.cmdSet = d[head - 2];
    p.cmdId = d[head - 1];
    p.payload = d + head;
    p.len = (uint16_t)plen;
    return true;
}

// ---- Handshake helpers -------------------------------------------------------------
size_t efPubKeySize(uint8_t curve) {
    switch (curve) {
        case 1: return 52;
        case 2: return 56;
        case 3:
        case 4: return 64;
        default: return 40;
    }
}

bool efSessionKeyMaterial(const uint8_t seed[2], const uint8_t srand[16], uint8_t out[32]) {
    size_t pos = (size_t)seed[0] * 0x10 + (size_t)((seed[1] - 1) & 0xFF) * 0x100;
    if (pos + 16 > EF_KEYDATA_SIZE) return false;
    memcpy(out, EF_KEYDATA + pos, 16);
    memcpy(out + 16, srand, 16);
    return true;
}

size_t efUnpad(const uint8_t* d, size_t n) {
    if (n == 0 || n % 16) return n;
    uint8_t k = d[n - 1];
    if (k == 0 || k > 16) return n;
    for (size_t i = n - k; i < n; i++)
        if (d[i] != k) return n;
    return n - k;
}

size_t efPad(uint8_t* d, size_t n, size_t max) {
    size_t k = 16 - (n % 16);
    if (n + k > max) return 0;
    memset(d + n, (int)k, k);
    return n + k;
}

void efHexUpper(const uint8_t md5[16], char out[33]) {
    static const char HEX[] = "0123456789ABCDEF";
    for (int i = 0; i < 16; i++) {
        out[i * 2] = HEX[md5[i] >> 4];
        out[i * 2 + 1] = HEX[md5[i] & 0x0F];
    }
    out[32] = '\0';
}

const char* efAuthText(uint8_t code) {
    switch (code) {
        case 0x00: return "OK";
        case 0x01: return "Anmeldung abgelaufen";
        case 0x02: return "Interner Fehler der Powerstation";
        case 0x03: return "An ein anderes Konto gebunden";
        case 0x04: return "Nicht gebunden: lokal binden oder Konto-ID eintragen";
        case 0x05: return "Daten fehlerhaft";
        case 0x06: return "Falscher Schlüssel (Benutzer-ID)";
        case 0x07: return "Zu viele gebundene Geräte";
        default:   return "Anmeldung abgelehnt";
    }
}

EfModel efModelFromSerial(const char* sn) {
    if (!sn || strlen(sn) < 4) return EF_UNKNOWN;
    if (!strncmp(sn, "R351", 4) || !strncmp(sn, "R354", 4)) return EF_DELTA2_MAX;
    if (!strncmp(sn, "R331", 4) || !strncmp(sn, "R335", 4)) return EF_DELTA2;
    if (!strncmp(sn, "D361", 4) || !strncmp(sn, "D365", 4)) return EF_DELTA2_PLUS;
    if (!strncmp(sn, "R701", 4)) return EF_DELTA2_BLACK;
    return EF_UNKNOWN;
}

const char* efModelName(EfModel m) {
    switch (m) {
        case EF_DELTA2:       return "Delta 2";
        case EF_DELTA2_MAX:   return "Delta 2 Max";
        case EF_DELTA2_PLUS:  return "Delta 3 1500";
        case EF_DELTA2_BLACK: return "Delta 2 Black";
        default:              return "EcoFlow";
    }
}

uint8_t efEncryptType(const uint8_t* man, size_t n) {
    // byte 0 protocol version, 1..16 serial, 17 status, 18 product type, 22 capability flags
    uint8_t flags = n > 22 ? man[22] : 0x38;
    return (uint8_t)((flags & 0x38) >> 3);
}

// ---- Values --------------------------------------------------------------------------
void EfValues::clearBattery(EfBattery& b) {
    b.soc = -1;
    b.voltage = -1;
    b.temp = b.cellMax = b.cellMin = b.cycles = b.soh = b.inW = b.outW = EF_NAN_I;
    b.seen = false;
}

// Field offsets (generated from the ha-ef-ble structure definitions)
enum EfType : uint8_t { EF_U8, EF_I8, EF_U16, EF_I16, EF_U32, EF_I32, EF_F32 };
// Mr350PdHeartbeatDelta2Max: 137 bytes
#define EF_PD_SOC                     14, EF_U8
#define EF_PD_WATTS_OUT_SUM           15, EF_U16
#define EF_PD_WATTS_IN_SUM            17, EF_U16
#define EF_PD_REMAIN_TIME             19, EF_I32
#define EF_PD_DC_OUT_STATE            24, EF_U8
#define EF_PD_USB1_WATT               25, EF_U8
#define EF_PD_USB2_WATT               26, EF_U8
#define EF_PD_QC_USB1_WATT            27, EF_U8
#define EF_PD_QC_USB2_WATT            28, EF_U8
#define EF_PD_TYPEC1_WATTS            29, EF_U8
#define EF_PD_TYPEC2_WATTS            30, EF_U8
#define EF_PD_TYPEC1_TEMP             31, EF_U8
#define EF_PD_TYPEC2_TEMP             32, EF_U8
#define EF_PD_CAR_STATE               33, EF_U8
#define EF_PD_CAR_WATTS               34, EF_U8
#define EF_PD_PV1_CHARGE_WATTS       120, EF_U16
#define EF_PD_PV2_CHARGE_WATTS       123, EF_U16
#define EF_PD_WATTHISCONFIG          130, EF_U8
#define EF_PD_BP_POWER_SOC           131, EF_U8
// DirectEmsDeltaHeartbeatPack: 46 bytes
#define EF_EMS_CHG_STATE                0, EF_U8
#define EF_EMS_MAX_CHARGE_SOC          12, EF_U8
#define EF_EMS_LCD_SHOW_SOC            14, EF_U8
#define EF_EMS_CHG_REMAIN_TIME         17, EF_U32
#define EF_EMS_DSG_REMAIN_TIME         21, EF_U32
#define EF_EMS_F32_LCD_SHOW_SOC        26, EF_F32
#define EF_EMS_MIN_DSG_SOC             43, EF_U8
// DirectBmsMDeltaHeartbeatPack: 69 bytes
#define EF_BMS_NUM                      0, EF_U8
#define EF_BMS_SOC                     11, EF_U8
#define EF_BMS_VOL                     12, EF_U32
#define EF_BMS_AMP                     16, EF_U32
#define EF_BMS_TEMP                    20, EF_U8
#define EF_BMS_REMAIN_CAP              26, EF_U32
#define EF_BMS_FULL_CAP                30, EF_U32
#define EF_BMS_CYCLES                  34, EF_U32
#define EF_BMS_SOH                     38, EF_U8
#define EF_BMS_MAX_CELL_VOL            39, EF_U16
#define EF_BMS_MIN_CELL_VOL            41, EF_U16
#define EF_BMS_MAX_CELL_TEMP           43, EF_U8
#define EF_BMS_MIN_CELL_TEMP           44, EF_U8
#define EF_BMS_F32_SHOW_SOC            53, EF_F32
#define EF_BMS_INPUT_WATTS             57, EF_U32
#define EF_BMS_OUTPUT_WATTS            61, EF_U32
// DirectInvDeltaHeartbeatPack: 67 bytes
#define EF_INV_INPUT_WATTS              9, EF_U16
#define EF_INV_OUTPUT_WATTS            11, EF_U16
#define EF_INV_INV_OUT_VOL             14, EF_U32
#define EF_INV_INV_OUT_FREQ            22, EF_U8
#define EF_INV_AC_IN_VOL               23, EF_U32
#define EF_INV_OUT_TEMP                32, EF_U16
#define EF_INV_FAN_STATE               44, EF_U8
#define EF_INV_CFG_AC_ENABLED          45, EF_U8
#define EF_INV_CFG_AC_XBOOST           46, EF_U8
#define EF_INV_CFG_PAUSE_FLAG          53, EF_U8
#define EF_INV_CFG_SLOW_CHG_WATTS      57, EF_U16
#define EF_INV_AC_CHG_RATED_POWER      64, EF_U16
// Mr350MpptHeart: 93 bytes
#define EF_MPPT_IN_VOL                   8, EF_U32
#define EF_MPPT_IN_AMP                  12, EF_U32
#define EF_MPPT_IN_WATTS                16, EF_U16
#define EF_MPPT_MPPT_TEMP               28, EF_I16
#define EF_MPPT_CAR_OUT_VOL             44, EF_U32
#define EF_MPPT_CAR_OUT_AMP             48, EF_U32
#define EF_MPPT_CAR_OUT_WATTS           52, EF_U16
#define EF_MPPT_CAR_TEMP                54, EF_I16
#define EF_MPPT_CAR_STATE               56, EF_U8
#define EF_MPPT_PV2_IN_VOL              65, EF_U32
#define EF_MPPT_PV2_IN_AMP              69, EF_U32
#define EF_MPPT_PV2_IN_WATTS            73, EF_U16
#define EF_MPPT_PV2_MPPT_TEMP           75, EF_I16

static uint8_t typeSize(EfType t) {
    switch (t) {
        case EF_U8: case EF_I8: return 1;
        case EF_U16: case EF_I16: return 2;
        default: return 4;
    }
}

// Reads one field if the packet is long enough (older firmware sends shorter structures)
static bool rdI(const EfPacket& p, uint16_t off, EfType t, int32_t& out) {
    if ((size_t)off + typeSize(t) > p.len) return false;
    const uint8_t* q = p.payload + off;
    switch (t) {
        case EF_U8:  out = q[0]; break;
        case EF_I8:  out = (int8_t)q[0]; break;
        case EF_U16: out = le16(q); break;
        case EF_I16: out = (int16_t)le16(q); break;
        case EF_U32: out = (int32_t)le32(q); break;
        case EF_I32: out = (int32_t)le32(q); break;
        case EF_F32: {
            uint32_t u = le32(q);
            float f;
            memcpy(&f, &u, 4);
            out = (int32_t)f;
            break;
        }
    }
    return true;
}
static bool rdF(const EfPacket& p, uint16_t off, EfType t, float& out) {
    if (t != EF_F32) {
        int32_t i;
        if (!rdI(p, off, t, i)) return false;
        out = (float)i;
        return true;
    }
    if ((size_t)off + 4 > p.len) return false;
    uint32_t u = le32(p.payload + off);
    memcpy(&out, &u, 4);
    return true;
}
#define RD(field, dst)  rdI(p, field, dst)
#define RDF(field, dst) rdF(p, field, dst)

static void decodePd(const EfPacket& p, EfValues& v, EfModel m) {
    RD(EF_PD_SOC, v.soc);
    RD(EF_PD_WATTS_OUT_SUM, v.wattsOut);
    RD(EF_PD_WATTS_IN_SUM, v.wattsIn);
    RD(EF_PD_REMAIN_TIME, v.remainMin);
    RD(EF_PD_DC_OUT_STATE, v.usbOn);
    int32_t a = 0, b = 0, c = 0, d = 0, e = 0, f = 0;
    if (RD(EF_PD_USB1_WATT, a) && RD(EF_PD_USB2_WATT, b) && RD(EF_PD_QC_USB1_WATT, c) &&
        RD(EF_PD_QC_USB2_WATT, d) && RD(EF_PD_TYPEC1_WATTS, e) && RD(EF_PD_TYPEC2_WATTS, f))
        v.usbW = a + b + c + d + e + f;
    if (RD(EF_PD_TYPEC1_TEMP, a) && RD(EF_PD_TYPEC2_TEMP, b)) v.usbcTemp = a > b ? a : b;
    RD(EF_PD_CAR_STATE, v.carOn);
    RD(EF_PD_CAR_WATTS, v.carW);
    if (m == EF_DELTA2_MAX) {   // the structure continues differently on the other models
        RD(EF_PD_PV1_CHARGE_WATTS, v.pv1W);
        RD(EF_PD_PV2_CHARGE_WATTS, v.pv2W);
        RD(EF_PD_WATTHISCONFIG, v.backupOn);
        RD(EF_PD_BP_POWER_SOC, v.backupSoc);
    }
}

static void decodeEms(const EfPacket& p, EfValues& v) {
    RD(EF_EMS_CHG_STATE, v.chgState);
    RD(EF_EMS_MAX_CHARGE_SOC, v.maxChargeSoc);
    RD(EF_EMS_CHG_REMAIN_TIME, v.chgRemainMin);
    RD(EF_EMS_DSG_REMAIN_TIME, v.dsgRemainMin);
    RDF(EF_EMS_F32_LCD_SHOW_SOC, v.socExact);
    RD(EF_EMS_MIN_DSG_SOC, v.minDsgSoc);
}

static bool decodeBms(const EfPacket& p, EfValues& v) {
    if (p.len < 1 || p.payload[0] > 2) return false;
    EfBattery& b = v.bat[p.payload[0]];
    int32_t mv;
    if (RD(EF_BMS_VOL, mv)) b.voltage = mv / 1000.0f;
    if (!RDF(EF_BMS_F32_SHOW_SOC, b.soc)) {
        int32_t s;
        if (RD(EF_BMS_SOC, s)) b.soc = (float)s;
    }
    RD(EF_BMS_TEMP, b.temp);
    RD(EF_BMS_CYCLES, b.cycles);
    RD(EF_BMS_SOH, b.soh);
    RD(EF_BMS_MAX_CELL_VOL, b.cellMax);
    RD(EF_BMS_MIN_CELL_VOL, b.cellMin);
    RD(EF_BMS_INPUT_WATTS, b.inW);
    RD(EF_BMS_OUTPUT_WATTS, b.outW);
    b.seen = true;
    return true;
}

static void decodeInv(const EfPacket& p, EfValues& v) {
    RD(EF_INV_INPUT_WATTS, v.acInW);
    RD(EF_INV_OUTPUT_WATTS, v.acOutW);
    int32_t mv;
    if (RD(EF_INV_INV_OUT_VOL, mv)) v.acOutV = mv / 1000.0f;
    if (RD(EF_INV_AC_IN_VOL, mv)) v.acInV = mv / 1000.0f;
    RD(EF_INV_INV_OUT_FREQ, v.acFreq);
    RD(EF_INV_OUT_TEMP, v.invTemp);
    RD(EF_INV_FAN_STATE, v.fan);
    RD(EF_INV_CFG_AC_ENABLED, v.acOn);
    RD(EF_INV_CFG_AC_XBOOST, v.xboost);
    int32_t pause;
    if (RD(EF_INV_CFG_PAUSE_FLAG, pause)) v.acChgOn = pause == 0 ? 1 : 0;
    RD(EF_INV_CFG_SLOW_CHG_WATTS, v.acChgW);
    RD(EF_INV_AC_CHG_RATED_POWER, v.acChgRated);
}

static void decodeMppt(const EfPacket& p, EfValues& v, EfModel m) {
    int32_t x;
    if (RD(EF_MPPT_IN_VOL, x)) v.dcInV = x / 1000.0f;
    if (RD(EF_MPPT_IN_AMP, x)) v.dcInA = x / 1000.0f;
    RD(EF_MPPT_IN_WATTS, v.dcInW);
    RD(EF_MPPT_MPPT_TEMP, v.mpptTemp);
    RD(EF_MPPT_CAR_TEMP, v.carTemp);
    if (RD(EF_MPPT_CAR_OUT_VOL, x)) v.carV = x / 1000.0f;
    if (m == EF_DELTA2_MAX) {
        if (RD(EF_MPPT_PV2_IN_VOL, x)) v.pv2V = x / 1000.0f;
        RD(EF_MPPT_PV2_IN_WATTS, v.pv2InW);
        RD(EF_MPPT_PV2_MPPT_TEMP, v.mppt2Temp);
    }
}

bool efDecode(const EfPacket& p, EfValues& v, EfModel m) {
    if (p.cmdSet == 0x20 && p.cmdId == 0x02) {
        switch (p.src) {
            case 0x02: decodePd(p, v, m); return true;
            case 0x03: decodeEms(p, v); return true;
            case 0x04: decodeInv(p, v); return true;
            case 0x05: decodeMppt(p, v, m); return true;
        }
    }
    if (p.src == 0x04 && p.cmdId == 0x02) {   // inverter heartbeat with another command set
        decodeInv(p, v);
        return true;
    }
    if (p.cmdSet == 0x20 && p.cmdId == 0x32) return decodeBms(p, v);
    return false;
}

// ---- Commands ------------------------------------------------------------------------
uint8_t efAcDst(EfModel m) { return m == EF_DELTA2_MAX ? 0x04 : 0x05; }

static bool cmd(EfCommand& c, uint8_t src, uint8_t dst, uint8_t id, const uint8_t* pl, uint8_t n) {
    c.src = src;
    c.dst = dst;
    c.cmdSet = 0x20;
    c.cmdId = id;
    memcpy(c.payload, pl, n);
    c.len = n;
    return true;
}

bool efCmdAc(EfModel m, bool on, EfCommand& c) {
    const uint8_t pl[7] = {(uint8_t)(on ? 1 : 0), 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    return cmd(c, 0x21, efAcDst(m), 0x42, pl, 7);
}
bool efCmdUsb(bool on, EfCommand& c) {
    const uint8_t pl[1] = {(uint8_t)(on ? 1 : 0)};
    return cmd(c, 0x21, 0x02, 0x22, pl, 1);
}
bool efCmdCar(bool on, EfCommand& c) {
    const uint8_t pl[1] = {(uint8_t)(on ? 1 : 0)};
    return cmd(c, 0x21, 0x05, 0x51, pl, 1);
}
bool efCmdMaxCharge(int soc, EfCommand& c) {
    if (soc < 50 || soc > 100) return false;
    const uint8_t pl[1] = {(uint8_t)soc};
    return cmd(c, 0x21, 0x03, 0x31, pl, 1);
}
bool efCmdMinDischarge(int soc, EfCommand& c) {
    if (soc < 0 || soc > 30) return false;
    const uint8_t pl[1] = {(uint8_t)soc};
    return cmd(c, 0x21, 0x03, 0x33, pl, 1);
}
bool efCmdAcChargeWatts(EfModel m, int watts, EfCommand& c) {
    if (m != EF_DELTA2_MAX || watts < 200 || watts > 2400) return false;
    const uint8_t pl[5] = {0xFF, 0xFF, (uint8_t)(watts & 0xFF), (uint8_t)(watts >> 8), 0xFF};
    return cmd(c, 0x20, 0x04, 0x45, pl, 5);
}
bool efCmdAcCharging(EfModel m, bool on, EfCommand& c) {
    if (m != EF_DELTA2_MAX) return false;
    const uint8_t pl[5] = {0xFF, 0xFF, 0xFF, 0xFF, (uint8_t)(on ? 0 : 1)};
    return cmd(c, 0x20, 0x04, 0x45, pl, 5);
}
bool efCmdBackup(EfModel m, bool on, int soc, EfCommand& c) {
    if (m != EF_DELTA2_MAX || soc < 0 || soc > 100) return false;
    const uint8_t pl[4] = {(uint8_t)(on ? 1 : 0), (uint8_t)soc, 0, 0};
    return cmd(c, 0x21, 0x02, 0x5E, pl, 4);
}
