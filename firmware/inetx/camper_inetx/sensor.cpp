// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Heater values of the iNet X node. inetx.cpp talks to the panel in its own task, this file
// turns its model into the common heater keys (heater_topics.h) plus a few of its own.
#include "sensor.h"
#include "dbglog.h"
#include "evlog.h"

const KeyDef KEYS[] = {
//   key                   name                       unit  device_class   icon                           kind
    {"alive",              "Panel verbunden",         "",   "connectivity", "mdi:tablet-dashboard",       'b'},
    {"heater_name",        "Heizung",                 "",   nullptr,       "mdi:radiator",                't'},
    {"hvac_mode",          "Raumheizung",             "",   nullptr,       "mdi:power",                   't'},
    {"hvac_action",        "Zustand",                 "",   nullptr,       "mdi:fire",                    't'},
    {"current_temp_room",  "Raumtemperatur",          "°C", "temperature", "mdi:home-thermometer",        'n'},
    {"room_setpoint",      "Sollwert",                "°C", "temperature", "mdi:thermostat",              'n'},
    {"fan_mode",           "Heizstufe",               "",   nullptr,       "mdi:fan",                     't'},
    {"fan_level",          "Lüfterstufe",             "",   nullptr,       "mdi:fan",                     'n'},
    {"current_temp_water", "Wassertemperatur",        "°C", "temperature", "mdi:water-thermometer",       'n'},
    {"water_mode",         "Warmwasser",              "",   nullptr,       "mdi:water-boiler",            't'},
    {"target_temp_water",  "Warmwasser Ziel",         "°C", "temperature", "mdi:water-boiler",            'n'},
    {"water_fast",         "Warmwasser schnell",      "",   nullptr,       "mdi:water-boiler-alert",      'b'},
    {"energy_mix",         "Energieart",              "",   nullptr,       "mdi:gas-burner",              't'},
    {"gas_enabled",        "Gas / Diesel erlaubt",    "",   nullptr,       "mdi:fire-circle",             'b'},
    {"el_power_level",     "Heizstab",                "W",  "power",       "mdi:flash",                   'n'},
    {"mains",              "230 V",                   "",   "plug",        "mdi:power-plug-outline",      'b'},
    {"outdoor_temp",       "Außentemperatur",         "°C", "temperature", "mdi:thermometer",             'n'},
    {"heater_error",       "Störung",                 "",   "problem",     "mdi:alert-circle",            'b'},
    {"error_code",         "Störungscode",            "",   nullptr,       "mdi:alert-circle-outline",    'n'},
    {"no_heat_source",     "Keine Wärmequelle an",    "",   "problem",     "mdi:fire-off",                'b'},
    {"target_temp_room",   "Raum-Ziel (0 = aus)",     "°C", "temperature", "mdi:thermostat",              'n'},
    {"source",             "Quelle",                  "",   nullptr,       "mdi:information-outline",     't'},
};
const uint8_t KEY_COUNT = sizeof(KEYS) / sizeof(KEYS[0]);

static String vals[sizeof(KEYS) / sizeof(KEYS[0])];
static volatile bool changed = true;
static InetxModel ix;

static bool put(const char* key, const char* value) {
    for (uint8_t i = 0; i < KEY_COUNT; i++) {
        if (strcmp(KEYS[i].key, key)) continue;
        if (vals[i] == value) return false;
        vals[i] = value;
        return true;
    }
    return false;   // not shown by this node
}

void sensorInit() {
    inetxModelClear(ix);
    inetxBegin();
}

static void refresh() {
    const bool ready = inetxReady();
    const bool valid = inetxSnapshot(ix);
    HeaterState s;
    inetxToHeater(ix, ready && valid, s);
    bool ch = false;
    heaterTopicsEach(s, [&](const char* key, const char* value) { ch |= put(key, value); });
    if (s.alive == 1) {
        char b[16];
        if (ix.name[0]) ch |= put("heater_name", ix.name);
        if (!isnan(ix.fan_level)) { snprintf(b, sizeof(b), "%.0f", ix.fan_level); ch |= put("fan_level", b); }
        if (!isnan(ix.water_fast)) ch |= put("water_fast", ix.water_fast != 0 ? "ON" : "OFF");
    }
    if ((s.alive == 1) != sensorData.ok) {
        sensorData.ok = s.alive == 1;
        if (sensorData.ok) evlog::add("Heizung gefunden: %s", ix.name[0] ? ix.name : inetxIsAlde(ix) ? "Alde" : "Truma");
        ch = true;
    }
    if (sensorData.ok) sensorData.last_ok = millis();
    if (ch) changed = true;
}

void sensorLoop() {
    static unsigned long last = 0;
    const unsigned long now = millis();
    // Once a second is enough, the panel only sends changes
    if (now - last < 1000) return;
    last = now;
    static bool lastReady = false;
    if (inetxTakeChanged() || inetxReady() != lastReady || vals[0].length() == 0) {
        lastReady = inetxReady();
        refresh();
    }
}

const String& sensorValue(uint8_t i) {
    static const String none;
    return i < KEY_COUNT ? vals[i] : none;
}

bool sensorTakeChanged() {
    if (!changed) return false;
    changed = false;
    return true;
}

void sensorPrint() {
    for (uint8_t i = 0; i < KEY_COUNT; i++) {
        if (!vals[i].length()) continue;
        dbglogf("[READ] %-24s %10s %s -> %s/control_status/%s", KEYS[i].name, vals[i].c_str(), KEYS[i].unit,
                config.heater_prefix, KEYS[i].key);
    }
}
