// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// High level heater control shared by MQTT and web UI: remembered setpoint/fan mode, decoking, command mapping.
#pragma once

#include <Arduino.h>

#include "inetbox.h"

namespace heater {

void begin(truma::InetBox *box);
void loop();

// Latest state snapshot (refreshed in loop()).
const truma::TrumaState &state();

// Room heating
bool set_room_on(bool on);                  // uses the remembered setpoint and fan mode
bool set_room_temp(float celsius);          // 0 = off; while off only remembers the setpoint
bool set_setpoint(float celsius);           // HA thermostat: remember, apply only if heating is on
// off/eco/high/boost. With power_on=false (HA thermostat) the mode is only remembered while heating is off.
bool set_fan_mode(const String &mode, bool power_on);
bool set_water_mode(const String &mode);    // off/eco/high/boost
bool set_water_temp(float celsius);         // 0/40/60/200
bool set_energy_mix(const String &mix, uint16_t power_level);
bool sync_clock();

// CP Plus timer. spec: "off", "on" (re-activate stored times) or "HH:MM-HH:MM[,temp[,fan[,water]]]".
// Missing temp/fan fall back to the timer's current values, then to the remembered setpoint and fan mode.
// water: off/eco/high/boost or °C; missing = unchanged.
bool set_timer(const String &spec);
bool set_timer_active(bool on);

// Aircon (Truma Aventa, via CP Plus). available(): listed in the device list or reporting a mode.
bool aircon_available();
bool aircon_on();
const char *aircon_mode();                  // off / fan_only / cool / heat / auto
float aircon_setpoint();                    // current target, or the remembered one while off
const char *aircon_action();                // off / fan / cooling / heating / idle (best guess, see .cpp)
const char *aircon_fan();                   // off / low / medium / high / night / auto
int aircon_light();                         // 0-5, -1 = unknown
bool set_aircon_mode(const String &mode);   // off / fan_only / cool / heat / auto
bool set_aircon_fan(const String &fan);     // low / medium / high / night / auto
bool set_aircon_light(int level);           // 0-5
bool set_aircon_temp(float celsius);        // remembered; applied if cool / auto is on

// Decoking ("Freibrennen"): max. temperature + fan HIGH for a limited time, then restore.
bool decoke_start();
void decoke_stop(bool restore);
bool decoke_active();
uint32_t decoke_remaining_s();
void set_decoke_minutes(uint16_t minutes);

// Derived values for publishing
bool room_on();
bool running();                                // burner/fan really active (status 4 only shortly after demand)
truma::OperatingStatus operating_status();     // status 4 reported as OFF once the after-run is over
const char *hvac_action();  // off / idle / heating
float room_setpoint();      // remembered or current target
const char *fan_mode();     // current fan mode, or the remembered one while off
// Fan modes of the selected model (eco/high[/boost] or night/auto/boost). Returns the count.
int fan_modes(const char *out[], int max);
int error_code();

// LIN sniffer (diagnostics): logs every changed frame of all other PIDs as warning "SNIFF ..."
// so it shows up in the web log and the MQTT log with default settings. Not persisted.
// all = true: full capture, every frame of every PID with a millisecond timestamp ("t=...").
void set_sniffer(bool on, bool all = false);
bool sniffer();
bool sniff_all();
// LIN bus diagnosis: plain-text verdict of the last 10 s, raw hex dump for 60 s
String lin_diag();
void set_raw_dump(bool on);
bool raw_dump();

}  // namespace heater
