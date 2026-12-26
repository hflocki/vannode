// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Host test for the common heater topics (heater_topics.h): what is published, what is accepted.
#include "heater_topics.h"
#include <map>
#include <string>

static int fails = 0;
#define CHECK(cond, ...) do { if (!(cond)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

typedef std::map<std::string, std::string> Out;
static Out run(const HeaterState& s) {
    Out o;
    heaterTopicsEach(s, [&](const char* k, const char* v) { o[k] = v; });
    return o;
}

int main() {
    HeaterState s;
    heaterStateClear(s);
    s.source = "alde";
    CHECK(run(s).size() == 1, "nothing known: only the source");
    s.alive = 0;
    s.room = 20;
    Out o = run(s);
    CHECK(o["alive"] == "OFF" && !o.count("current_temp_room"), "no old values while the heater is silent");

    s.alive = 1; s.target = 21.5f; s.on = 1; s.heating = 0; s.waterStep = HW_ECO; s.waterTarget = 50;
    s.gas = 1; s.elWatt = 2000; s.error = 0; s.errorCode = 0;
    o = run(s);
    CHECK(o["current_temp_room"] == "20.0" && o["room_setpoint"] == "21.5" && o["target_temp_room"] == "21.5", "temperatures");
    CHECK(o["hvac_mode"] == "heat" && o["hvac_action"] == "idle", "on but idle");
    CHECK(o["water_mode"] == "eco" && o["target_temp_water"] == "50", "water %s", o["target_temp_water"].c_str());
    CHECK(o["energy_mix"] == "mix" && o["el_power_level"] == "2000" && o["gas_enabled"] == "ON", "energy");
    CHECK(o["heater_error"] == "OFF" && o["error_code"] == "0", "no fault");
    s.on = 0; s.waterStep = HW_OFF; s.gas = 0; s.elWatt = 0;
    o = run(s);
    CHECK(o["hvac_mode"] == "off" && o["target_temp_room"] == "0" && o["room_setpoint"] == "21.5", "off keeps the setpoint");
    CHECK(o["water_mode"] == "off" && o["target_temp_water"] == "0" && !o.count("energy_mix"), "no source allowed");

    HeaterCommand c;
    CHECK(!heaterCommandParse("room_setpoint", "21.3", c) && c.hasTarget && c.target == 21.5f && c.power == -1, "half degrees");
    CHECK(!heaterCommandParse("target_temp_room", "0", c) && c.power == 0 && !c.hasTarget, "0 = off");
    CHECK(!heaterCommandParse("target_temp_room", "20", c) && c.power == 1 && c.target == 20, "switches on");
    CHECK(heaterCommandParse("room_setpoint", "0", c) && heaterCommandParse("room_setpoint", "31", c) &&
          heaterCommandParse("room_setpoint", "", c) && heaterCommandParse("room_setpoint", "20x", c), "bad setpoints refused");
    CHECK(!heaterCommandParse("hvac_mode", "heat", c) && c.power == 1 && heaterCommandParse("hvac_mode", "cool", c), "mode");
    CHECK(!heaterCommandParse("water_mode", "high", c) && c.waterStep == HW_HIGH && heaterCommandParse("water_mode", "1", c), "water text");
    CHECK(!heaterCommandParse("target_temp_water", "0", c) && c.waterStep == HW_OFF && heaterCommandParse("target_temp_water", "50", c), "water degrees");
    CHECK(!heaterCommandParse("gas_enabled", "OFF", c) && c.gas == 0 && heaterCommandParse("gas_enabled", "", c), "gas");
    CHECK(!heaterCommandParse("el_power_level", "1000", c) && c.elWatt == 1000 && heaterCommandParse("el_power_level", "x", c), "element");
    CHECK(heaterCommandParse("decoke", "ON", c) != nullptr, "unknown command refused");

    if (fails) { printf("%d HEATER TOPIC TEST(S) FAILED\n", fails); return 1; }
    printf("ALL HEATER TOPIC TESTS PASSED\n");
    return 0;
}
