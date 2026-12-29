// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Host test: a Truma Combi behind the iNet X panel, from the message to the common heater topics.
// The values are the ones a real Combi 4 reported (heating idle at 17 degrees, water boost), as
// published in the diagnostics of github.com/darenshaw/Truma-INET-X-HA (GPL-3.0, see NOTICE.md).
#include "heater_topics.h"
#include "inetx_proto.h"
#include <map>
#include <string>

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static InetxModel m;

template <typename F>
static void info(uint16_t src, const char* tn, const char* pn, F val) {
    uint8_t body[256], f[300];
    CborOut o;
    cborBegin(o, body, sizeof(body));
    cborMap(o, 3);
    cborTextOut(o, "tn"); cborTextOut(o, tn);
    cborTextOut(o, "pn"); cborTextOut(o, pn);
    cborTextOut(o, "v"); val(o);
    size_t n = inetxFrame(f, sizeof(f), 0x0502, src, INETX_CTRL_MBP, INETX_MBP_INFO, 0, body, o.len);
    CHECK(n > 0, "frame built");
    inetxModelFeed(m, f, n);
}
static void num(uint16_t src, const char* tn, const char* pn, int64_t v) { info(src, tn, pn, [=](CborOut& o) { cborInt(o, v); }); }
static void text(uint16_t src, const char* tn, const char* pn, const char* v) { info(src, tn, pn, [=](CborOut& o) { cborTextOut(o, v); }); }
static void fault(uint16_t src, int code) {
    info(src, "ErrorReset", "ErrCode", [=](CborOut& o) {
        if (!code) { cborArray(o, 0); return; }
        cborArray(o, 1);
        cborMap(o, 3);
        cborTextOut(o, "sev"); cborInt(o, 2);
        cborTextOut(o, "code"); cborInt(o, code);
        cborTextOut(o, "resettable"); cborInt(o, 1);
    });
}

typedef std::map<std::string, std::string> Out;
static Out topics(bool ready = true) {
    HeaterState s;
    inetxToHeater(m, ready, s);
    Out o;
    heaterTopicsEach(s, [&](const char* k, const char* v) { o[k] = v; });
    return o;
}

int main() {
    const uint16_t P = 0x0101, H = 0x0201, B = 0x0405;   // panel, Combi, electrical block
    inetxModelClear(m);
    CHECK(topics()["alive"] == "OFF", "no heater seen yet");

    // 1. Combi 4 heating, warm enough: 22.4 degrees with a setpoint of 17
    text(H, "Identify", "Name", "Combi 4");              // before the setpoint: the heater is not known yet
    text(H, "Identify", "Supplier", "Truma");
    text(B, "Identify", "Supplier", "Schaudt");
    num(P, "RoomClimate", "Mode", 3);
    num(P, "RoomClimate", "TgtTemp", 220);                // the panel's own copy, not what the heater regulates to
    num(H, "AirHeating", "Temp", 224);
    num(H, "AirHeating", "TgtTemp", 170);
    num(H, "AirHeating", "Active", 2);
    num(H, "AirHeating", "Mode", 1);
    num(H, "WaterHeating", "Temp", 265);
    num(H, "WaterHeating", "Active", 0);
    num(H, "WaterHeating", "Mode", 0);
    num(H, "EnergySrc", "GasLevel", 1);
    num(H, "AirCirculation", "FanLevel", 0);
    num(P, "Temperature", "ExternalRaw", -299);           // no outdoor sensor
    num(P, "System", "Plugged", 0);
    num(B, "LinePower", "Plugged", 0);
    fault(H, 0);
    Out o = topics();
    CHECK(o["alive"] == "ON" && !strcmp(m.name, "Combi 4") && !strcmp(m.supplier, "Truma"), "heater %s / %s", m.supplier, m.name);
    CHECK(!inetxIsAlde(m), "a Combi is not an Alde");
    CHECK(o["current_temp_room"] == "22.4" && o["room_setpoint"] == "17.0" && o["target_temp_room"] == "17", "room %s / %s",
          o["current_temp_room"].c_str(), o["room_setpoint"].c_str());
    CHECK(o["hvac_mode"] == "heat" && o["hvac_action"] == "idle" && o["fan_mode"] == "eco", "on, idle, comfort");
    CHECK(o["current_temp_water"] == "26.5" && o["water_mode"] == "off" && o["target_temp_water"] == "0", "water off in spite of the selected step");
    CHECK(o["energy_mix"] == "gas" && o["gas_enabled"] == "ON" && !o.count("el_power_level"), "gas only, no element fitted");
    CHECK(!o.count("outdoor_temp") && o["mains"] == "OFF" && o["heater_error"] == "OFF" && o["error_code"] == "0", "no outdoor sensor, no fault");
    num(H, "AirHeating", "Mode", 0);
    CHECK(topics()["fan_mode"] == "high", "fast heating");

    // 2. Room heating off, water at 60 degrees with the fast mode
    num(P, "RoomClimate", "Mode", 0);
    num(H, "AirHeating", "Active", 0);
    num(H, "WaterHeating", "Active", 1);
    num(H, "WaterHeating", "Mode", 1);
    num(H, "WaterHeating", "FasterHeatingMode", 1);
    num(H, "WaterHeating", "Temp", 396);
    o = topics();
    CHECK(o["hvac_mode"] == "off" && o["hvac_action"] == "off" && o["target_temp_room"] == "0" && o["room_setpoint"] == "17.0", "room off");
    CHECK(o["water_mode"] == "high" && o["target_temp_water"] == "60" && o["current_temp_water"] == "39.6", "water 60");
    CHECK(m.water_fast == 1, "fast water");
    num(H, "WaterHeating", "Mode", 2);
    CHECK(topics()["target_temp_water"] == "70", "hottest step");

    // 3. Fan only, electric element, fault with a code; a roof unit's fan does not count
    num(P, "RoomClimate", "Mode", 5);
    num(H, "AirCirculation", "FanLevel", 4);
    num(0x0402, "AirCirculation", "FanLevel", 9);
    num(H, "EnergySrc", "ElectricLevel", 2);
    fault(H, 517);
    o = topics();
    CHECK(o["hvac_mode"] == "off" && o["hvac_action"] == "fan" && m.fan_level == 4, "venting, level %.0f", m.fan_level);
    CHECK(o["el_power_level"] == "1800" && o["energy_mix"] == "mix", "900 W steps");
    CHECK(o["heater_error"] == "ON" && o["error_code"] == "517", "fault %s", o["error_code"].c_str());
    fault(P, 0);
    CHECK(topics()["heater_error"] == "ON", "the panel's empty list does not clear it");
    CHECK(topics(false)["alive"] == "OFF" && topics(false).size() == 2, "disconnected: no old values");

    // 4. Diesel instead of gas
    inetxModelClear(m);
    num(H, "AirHeating", "TgtTemp", 200);
    num(H, "EnergySrc", "DieselLevel", 1);
    CHECK(topics()["energy_mix"] == "gas", "diesel counts as gas, like the heater-node");

    // 5. An Alde behind the same panel: other electric steps, water without degrees
    inetxModelClear(m);
    num(0x0404, "AirHeating", "TgtTemp", 205);
    text(0x0404, "Identify", "Supplier", "Alde");
    num(0x0404, "EnergySrc", "ElectricLevel", 2);
    num(0x0404, "WaterHeating", "Active", 1);
    num(0x0404, "WaterHeating", "BoostMode", 1);
    o = topics();
    CHECK(inetxIsAlde(m) && o["el_power_level"] == "2000" && o["water_mode"] == "boost" && !o.count("target_temp_water"), "Alde");

    // 6. Heat asked for with every source off
    inetxModelClear(m);
    num(0x0404, "AirHeating", "TgtTemp", 205);
    num(P, "RoomClimate", "Mode", 3);
    CHECK(!topics().count("no_heat_source"), "sources not reported yet");
    num(0x0404, "EnergySrc", "GasLevel", 0);
    num(0x0404, "EnergySrc", "ElectricLevel", 0);
    CHECK(topics()["no_heat_source"] == "ON", "heating without a source");
    num(0x0404, "EnergySrc", "ElectricLevel", 7);
    CHECK(topics()["no_heat_source"] == "OFF", "an unknown electric step is not off");
    num(0x0404, "EnergySrc", "ElectricLevel", 0);
    num(P, "RoomClimate", "Mode", 2);
    CHECK(topics()["no_heat_source"] == "OFF", "cooling needs no heat source");
    num(P, "RoomClimate", "Mode", 0);
    num(0x0404, "WaterHeating", "Active", 1);
    CHECK(topics()["no_heat_source"] == "ON", "water only");
    num(0x0404, "EnergySrc", "DieselLevel", 1);
    CHECK(topics()["no_heat_source"] == "OFF" && topics()["gas_enabled"] == "ON", "diesel next to a gas level of 0");

    if (fails) { printf("%d COMBI TEST(S) FAILED\n", fails); return 1; }
    printf("ALL COMBI TESTS PASSED\n");
    return 0;
}
