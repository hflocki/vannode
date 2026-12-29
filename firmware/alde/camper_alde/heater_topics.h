// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Common heater topics: every node that reads a heater publishes the same keys below
// <heater prefix>/control_status/ (factory default camper/heater), in the format of the
// heater-node (docs/TOPICS.md). Displays, rules and automations then do not have to know
// which heater is fitted. The node itself (status, info, update) keeps its own prefix.
//
// Used by the alde-node and the inetx-node; the heater-node is the reference and has its own code.
// No Arduino code here, so the host tests can run it.
#ifndef HEATER_TOPICS_H
#define HEATER_TOPICS_H

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

// Water steps, as the text of "water_mode"
enum HeaterWater : int8_t { HW_UNKNOWN = -1, HW_OFF = 0, HW_ECO = 1, HW_HIGH = 2, HW_BOOST = 3 };

// What a node knows about its heater. NAN, -1 and nullptr = unknown, that key is not published.
struct HeaterState {
    const char* source;     // which node reads the heater: "alde", "inetx"
    int8_t alive;           // 1 = the heater (its panel) answers
    float room;             // room temperature
    float target;           // room setpoint, also while the heating is off
    int8_t on;              // room heating switched on
    int8_t heating;         // 1 = heating the room right now, 0 = idle
    int8_t venting;         // 1 = fan only
    const char* fan;        // "eco" / "high"
    float water;            // water temperature
    int8_t waterStep;       // HeaterWater
    float waterTarget;      // water target of the current step, 0 while off
    int8_t gas;             // gas (or diesel) allowed
    int32_t elWatt;         // electric power allowed, 0 = off
    int8_t error;           // 1 = the heater reports a fault
    int32_t errorCode;      // number of the fault, 0 = none
    float outdoor;          // outdoor sensor of the heater
    float glycol;           // glycol circuit (Alde)
    int8_t mains;           // 230 V present
    int8_t noSource;        // 1 = heat is asked for, but gas / diesel and electric are all off
};

inline void heaterStateClear(HeaterState& s) {
    s.source = nullptr;
    s.fan = nullptr;
    s.alive = s.on = s.heating = s.venting = s.gas = s.error = s.mains = s.noSource = -1;
    s.waterStep = HW_UNKNOWN;
    s.elWatt = s.errorCode = -1;
    s.room = s.target = s.water = s.waterTarget = s.outdoor = s.glycol = NAN;
}

inline const char* heaterWaterText(int8_t step) {
    return step == HW_OFF ? "off" : step == HW_ECO ? "eco" : step == HW_HIGH ? "high" : step == HW_BOOST ? "boost" : nullptr;
}

// Heat is asked for, but nothing is allowed to make it: 1 / 0, -1 unknown. gas, el = source switched
// on, demand = room heating or hot water switched on (1 / 0, -1 unknown).
inline int8_t heaterNoSource(int8_t gas, int8_t el, int8_t demand) {
    if (gas == 1 || el == 1) return 0;
    if (gas < 0 && el < 0) return -1;      // nothing known about the sources
    return demand;
}

// Calls emit(key, value) for every key with a known value. Without a connection to the heater
// only "alive" and "source" go out: the other keys keep their last value on the broker.
template <typename F>
void heaterTopicsEach(const HeaterState& s, F emit) {
    char b[16];
    auto num = [&](const char* key, float v, const char* fmt) {
        if (isnan(v)) return;
        snprintf(b, sizeof(b), fmt, (double)v);
        emit(key, (const char*)b);
    };
    auto flag = [&](const char* key, int8_t v) {
        if (v >= 0) emit(key, v ? "ON" : "OFF");
    };
    if (s.source) emit("source", s.source);
    flag("alive", s.alive);
    if (s.alive != 1) return;

    num("current_temp_room", s.room, "%.1f");
    num("room_setpoint", s.target, "%.1f");
    if (s.on >= 0) {
        emit("hvac_mode", s.on ? "heat" : "off");
        // 0 = room heating off, like the heater-node
        if (!s.on) num("target_temp_room", 0, "%.0f");
        else num("target_temp_room", s.target, "%g");
        if (s.venting == 1) emit("hvac_action", "fan");
        else if (!s.on) emit("hvac_action", "off");
        else if (s.heating >= 0) emit("hvac_action", s.heating ? "heating" : "idle");
    }
    if (s.fan) emit("fan_mode", s.fan);
    num("current_temp_water", s.water, "%.1f");
    if (const char* w = heaterWaterText(s.waterStep)) emit("water_mode", w);
    if (s.waterStep == HW_OFF) num("target_temp_water", 0, "%.0f");
    else if (s.waterStep > HW_OFF) num("target_temp_water", s.waterTarget, "%.0f");

    if (s.elWatt >= 0) num("el_power_level", (float)s.elWatt, "%.0f");
    flag("gas_enabled", s.gas);
    if (s.gas == 1) emit("energy_mix", s.elWatt > 0 ? "mix" : "gas");
    else if (s.gas == 0 && s.elWatt > 0) emit("energy_mix", "electricity");

    flag("heater_error", s.error);
    if (s.errorCode >= 0) num("error_code", (float)s.errorCode, "%.0f");
    num("outdoor_temp", s.outdoor, "%.1f");
    num("glycol_temp", s.glycol, "%.1f");
    flag("mains", s.mains);
    flag("no_heat_source", s.noSource);
}

// One command from <heater prefix>/set/<key>. Fields left at -1 / hasTarget = false are not touched.
struct HeaterCommand {
    bool hasTarget;
    float target;
    int8_t power;        // 0 / 1 room heating
    int8_t waterStep;    // HeaterWater
    int8_t gas;          // 0 / 1
    int32_t elWatt;      // 0, 1000 ...
};

// Fills c. Returns nullptr if the command is valid, otherwise a German text for the user.
inline const char* heaterCommandParse(const char* key, const char* value, HeaterCommand& c) {
    c.hasTarget = false;
    c.target = NAN;
    c.power = c.waterStep = c.gas = -1;
    c.elWatt = -1;
    char* end = nullptr;
    const double n = strtod(value, &end);
    const bool isNum = end != value && *end == 0;

    if (!strcmp(key, "target_temp_room") || !strcmp(key, "room_setpoint")) {
        const bool zero = isNum && n == 0 && !strcmp(key, "target_temp_room");
        if (zero) { c.power = 0; return nullptr; }
        if (!isNum || n < 5 || n > 30) return "Sollwert 5-30 °C";
        c.hasTarget = true;
        c.target = (float)(floor(n * 2 + 0.5) / 2);           // steps of 0.5 degrees
        if (!strcmp(key, "target_temp_room")) c.power = 1;    // switches on, like the heater-node
        return nullptr;
    }
    if (!strcmp(key, "hvac_mode")) {
        if (!strcasecmp(value, "heat")) c.power = 1;
        else if (!strcasecmp(value, "off")) c.power = 0;
        else return "Heizung: heat oder off";
        return nullptr;
    }
    if (!strcmp(key, "water_mode")) {
        for (int8_t k = HW_OFF; k <= HW_BOOST; k++)
            if (!strcasecmp(value, heaterWaterText(k))) { c.waterStep = k; return nullptr; }
        return "Warmwasser: off, eco, high oder boost";
    }
    if (!strcmp(key, "target_temp_water")) {
        if (!isNum) return "Warmwasser: 0, 40, 60 oder 200";
        c.waterStep = n == 0 ? HW_OFF : n == 40 ? HW_ECO : n == 60 ? HW_HIGH : n == 200 ? HW_BOOST : HW_UNKNOWN;
        return c.waterStep == HW_UNKNOWN ? "Warmwasser: 0, 40, 60 oder 200" : nullptr;
    }
    if (!strcmp(key, "gas_enabled")) {
        if (!strcasecmp(value, "ON") || !strcmp(value, "1")) c.gas = 1;
        else if (!strcasecmp(value, "OFF") || !strcmp(value, "0")) c.gas = 0;
        else return "Gas: ON oder OFF";
        return nullptr;
    }
    if (!strcmp(key, "el_power_level")) {
        if (!isNum || n < 0 || n > 3000) return "Heizstab: 0-3000 W";
        c.elWatt = (int32_t)n;
        return nullptr;
    }
    return "Dieser Befehl geht bei dieser Heizung nicht";
}

#endif // HEATER_TOPICS_H
