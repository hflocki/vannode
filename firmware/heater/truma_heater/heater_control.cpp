// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "heater_control.h"

#include "config.h"
#include "heater_model.h"
#include "logger.h"
#include "mqtt_ha.h"
#include "settings.h"

using namespace truma;

namespace heater {

static const char *const TAG = "heater";

static InetBox *g_box = nullptr;
static TrumaState g_state;

// Decoking
static bool g_decoke_active = false;
static bool g_decoke_confirmed = false;
static uint32_t g_decoke_start_ms = 0;
// The end of a cycle (also one cut off by a restart) is repeated until the CP Plus confirms it.
// Pending flag and previous values are in g_settings (NVS).
static bool g_restore_sent = false;
static uint32_t g_restore_ms = 0;
static const uint32_t DECOKE_RESTORE_RETRY_MS = 30000;

// Last time room, water, ventilation or decoking was requested (for the after-run window)
static bool g_had_demand = false;
static uint32_t g_last_demand_ms = 0;

// Decoking is only offered for diesel heaters, which have no fan BOOST.
static const HeatingMode DECOKE_MODE = HeatingMode::MODE_HIGH;

static bool parse_fan_mode(const String &s, HeatingMode &out);
static void decoke_forget();

// ---- model --------------------------------------------------------------------------------------

const ModelInfo &model() {
  int i = model_index(g_settings.heater_model);
  return MODELS[i < 0 ? 2 : i];
}

bool set_model(const String &key) {
  int i = model_index(key);
  if (i < 0) {
    LOGW(TAG, "Unknown heater model '%s'", key.c_str());
    return false;
  }
  if (g_settings.heater_model == MODELS[i].key) return true;
  g_settings.heater_model = MODELS[i].key;
  // The remembered fan mode must exist on the new model.
  HeatingMode m;
  if (!parse_fan_mode(g_settings.fan_mode, m) || m == HeatingMode::MODE_OFF)
    g_settings.fan_mode = MODELS[i].vario ? "auto" : "eco";
  settings_save_heater();
  LOGI(TAG, "Heater model: %s", MODELS[i].name);
  if (!MODELS[i].diesel) decoke_stop(false);
  mqtt::request_discovery();
  return true;
}

const char *detected_name(Device d) {
  switch (d) {
    case Device::HEATER_COMBI: return "Combi";
    case Device::HEATER_COMBI4: return "Combi 4";
    case Device::HEATER_COMBI6D: return "Combi 6 / D 6";
    case Device::HEATER_VARIO: return "VarioHeat";
    default: return nullptr;
  }
}

const char *model_mismatch(Device d) {
  // Only the VarioHeat family is told apart reliably; gas/diesel and E variants are not reported.
  if (d == Device::HEATER_VARIO && !model().vario) return "Die CP Plus meldet eine VarioHeat, eingestellt ist eine Combi.";
  if ((d == Device::HEATER_COMBI || d == Device::HEATER_COMBI4 || d == Device::HEATER_COMBI6D) && model().vario)
    return "Die CP Plus meldet eine Combi, eingestellt ist eine VarioHeat.";
  return nullptr;
}

// ---- helpers ------------------------------------------------------------------------------------

// Fan modes of the active model: Combi eco/high(/boost), VarioHeat night/auto/boost.
static bool parse_fan_mode(const String &s, HeatingMode &out) {
  String m = s;
  m.trim();
  m.toLowerCase();
  const ModelInfo &mi = model();
  if (m == "off") out = HeatingMode::MODE_OFF;
  else if (!mi.vario && m == "eco") out = HeatingMode::MODE_ECO;
  else if (!mi.vario && m == "high") out = HeatingMode::MODE_HIGH;
  else if (mi.vario && m == "night") out = HeatingMode::MODE_NIGHT;
  else if (mi.vario && m == "auto") out = HeatingMode::MODE_AUTO;
  else if (mi.fan_boost && m == "boost") out = HeatingMode::MODE_BOOST;
  else return false;
  return true;
}

static HeatingMode remembered_fan_mode() {
  HeatingMode m;
  if (!parse_fan_mode(g_settings.fan_mode, m) || m == HeatingMode::MODE_OFF)
    m = model().vario ? HeatingMode::MODE_AUTO : HeatingMode::MODE_ECO;
  return m;
}

int fan_modes(const char *out[], int max) {
  const ModelInfo &mi = model();
  int n = 0;
  auto add = [&](const char *m) {
    if (n < max) out[n++] = m;
  };
  if (mi.vario) {
    add("night");
    add("auto");
  } else {
    add("eco");
    add("high");
  }
  if (mi.fan_boost) add("boost");
  return n;
}

static bool send(const Command &cmd) {
  if (g_box == nullptr) return false;
  if (!g_state.heater_valid) {
    LOGW(TAG, "Command ignored: no heater status from CP Plus yet");
    return false;
  }
  if (!g_box->send_command(cmd)) {
    LOGW(TAG, "Command queue full");
    return false;
  }
  return true;
}

static bool send_room(float temp, HeatingMode mode) {
  Command c;
  c.type = CommandType::SET_ROOM;
  c.value = temp;
  c.mode = mode;
  return send(c);
}

static void user_override() {
  // Any manual change of the room heating ends a running decoke cycle without restoring.
  if (g_decoke_active) {
    LOGI(TAG, "Decoking cancelled by user change");
    g_decoke_active = false;
  }
  decoke_forget();
}

// ---- public -------------------------------------------------------------------------------------

void begin(InetBox *box) { g_box = box; }

const TrumaState &state() { return g_state; }

bool room_on() { return g_state.heater_valid && g_state.heater.target_temp_room != TargetTemp::OFF; }

float room_setpoint() {
  if (room_on() && !g_decoke_active && !g_settings.decoke_pending) return temp_code_to_decimal(g_state.heater.target_temp_room, 0);
  return g_settings.room_setpoint;
}

const char *fan_mode() {
  if (room_on()) return heating_mode_to_str(g_state.heater.heating_mode);
  return heating_mode_to_str(remembered_fan_mode());
}

static bool vent_active() { return g_state.vent_valid && vent_level_from_raw(g_state.vent_raw) > 0; }

bool running() {
  if (!g_state.heater_valid) return false;
  const uint8_t st = (uint8_t) g_state.heater.operating_status;
  if (st > (uint8_t) OperatingStatus::START_OR_COOL_DOWN) return true;
  if (st < (uint8_t) OperatingStatus::START_OR_COOL_DOWN) return false;
  // Status 4: burner start or after-run. Some CP Plus units (seen with an Aventa on the bus) keep
  // reporting it while everything is off, so it only counts shortly after the last demand.
  if (vent_active()) return true;
  return g_had_demand && (millis() - g_last_demand_ms) < AFTERRUN_MAX_MS;
}

OperatingStatus operating_status() {
  const OperatingStatus st = g_state.heater.operating_status;
  return (st == OperatingStatus::START_OR_COOL_DOWN && !running()) ? OperatingStatus::OFF : st;
}

const char *hvac_action() {
  const bool running = heater::running();
  if (!room_on()) {
    // Ventilation selected on the CP Plus (or fan after-run): the status frame only shows the
    // heater running with room and water off; the vent level itself is not reported to the
    // iNet Box (verified with community captures, levels 1-10).
    bool water_off = !g_state.heater_valid || g_state.heater.target_temp_water == TargetTemp::OFF;
    return (running && water_off) ? "fan" : "off";
  }
  return running ? "heating" : "idle";
}

int error_code() {
  if (!g_state.heater_valid) return 0;
  return g_state.heater.error_code_high * 100 + g_state.heater.error_code_low;
}

bool set_room_on(bool on) {
  user_override();
  if (!on) return send_room(0, HeatingMode::MODE_OFF);
  return send_room(g_settings.room_setpoint, remembered_fan_mode());
}

bool set_room_temp(float celsius) {
  user_override();
  if (isnan(celsius) || celsius < 5) return send_room(0, HeatingMode::MODE_OFF);
  if (celsius > 30) celsius = 30;
  g_settings.room_setpoint = celsius;
  settings_save_heater();
  if (room_on()) {
    Command c;
    c.type = CommandType::SET_ROOM_TEMP;
    c.value = celsius;
    return send(c);
  }
  return send_room(celsius, remembered_fan_mode());
}

bool set_setpoint(float celsius) {
  if (isnan(celsius)) return false;
  if (celsius < 5) celsius = 5;
  if (celsius > 30) celsius = 30;
  g_settings.room_setpoint = celsius;
  settings_save_heater();
  if (!room_on()) return true;  // only remembered, applied on next "heat"
  user_override();
  Command c;
  c.type = CommandType::SET_ROOM_TEMP;
  c.value = celsius;
  return send(c);
}

bool set_fan_mode(const String &mode, bool power_on) {
  HeatingMode m;
  if (!parse_fan_mode(mode, m)) {
    LOGW(TAG, "Unsupported fan mode '%s'", mode.c_str());
    return false;
  }
  if (m == HeatingMode::MODE_OFF) {
    user_override();
    return send_room(0, HeatingMode::MODE_OFF);
  }
  g_settings.fan_mode = heating_mode_to_str(m);
  settings_save_heater();

  if (room_on()) {
    user_override();
    Command c;
    c.type = CommandType::SET_FAN_MODE;
    c.mode = m;
    return send(c);
  }
  if (!power_on) return true;  // remembered for the next switch-on
  user_override();
  return send_room(g_settings.room_setpoint, m);
}

bool set_water_temp(float celsius) {
  if (!model().water) {
    LOGW(TAG, "This heater has no hot water");
    return false;
  }
  if (!model().water_boost && celsius >= 80) celsius = 60;
  Command c;
  c.type = CommandType::SET_WATER;
  c.value = celsius;
  return send(c);
}

bool set_water_mode(const String &mode) {
  String m = mode;
  m.trim();
  m.toLowerCase();
  if (m == "off") return set_water_temp(0);
  if (m == "eco") return set_water_temp(40);
  if (m == "high") return set_water_temp(60);
  if (m == "boost") return set_water_temp(200);
  LOGW(TAG, "Unsupported water mode '%s'", mode.c_str());
  return false;
}

bool set_energy_mix(const String &mix, uint16_t power_level) {
  String m = mix;
  m.trim();
  m.toLowerCase();
  Command c;
  c.type = CommandType::SET_ENERGY_MIX;
  c.level = decimal_to_el_power_level(power_level);
  if (m == "gas" || m == "diesel") c.mix = EnergyMix::GAS;
  else if (m == "mix") c.mix = EnergyMix::MIX;
  else if (m == "electricity" || m == "electric") c.mix = EnergyMix::ELECTRICITY;
  else return false;
  if (c.mix != EnergyMix::GAS && !model().electric) {
    LOGW(TAG, "This heater has no electric heating element");
    return false;
  }
  return send(c);
}

bool sync_clock() {
  Command c;
  c.type = CommandType::SYNC_CLOCK;
  return send(c);
}

// ---- timer --------------------------------------------------------------------------------------

static bool parse_hhmm(const String &s, uint16_t &minutes) {
  int colon = s.indexOf(':');
  if (colon < 1) return false;
  long h = s.substring(0, colon).toInt();
  long m = s.substring(colon + 1).toInt();
  if (h < 0 || h > 23 || m < 0 || m > 59) return false;
  minutes = h * 60 + m;
  return true;
}

static bool parse_water(const String &s, float &out) {
  String w = s;
  w.trim();
  w.toLowerCase();
  if (w.isEmpty()) return false;
  if (w == "off") out = 0;
  else if (w == "eco") out = 40;
  else if (w == "high") out = 60;
  else if (w == "boost") out = 200;
  else out = w.toFloat();
  if (!model().water_boost && out >= 80) out = 60;
  return true;
}

// Defaults for a timer command: current timer values if set, else the remembered room settings.
static void timer_defaults(float &temp, HeatingMode &mode) {
  temp = g_settings.room_setpoint;
  mode = remembered_fan_mode();
  if (!g_state.timer_valid) return;
  const auto &t = g_state.timer;
  if (t.timer_target_temp_room != TargetTemp::OFF) temp = temp_code_to_decimal(t.timer_target_temp_room, temp);
  if (t.timer_heating_mode != HeatingMode::MODE_OFF) mode = t.timer_heating_mode;
}

static bool send_timer(uint16_t start, uint16_t stop, float temp, HeatingMode mode, float water) {
  if (start == stop) {
    LOGW(TAG, "Timer: start and stop are equal");
    return false;
  }
  if (!g_state.timer_valid) {
    LOGW(TAG, "Timer: no timer status from CP Plus yet");
    return false;
  }
  Command c;
  c.type = CommandType::SET_TIMER;
  c.start = start;
  c.stop = stop;
  c.value = temp;
  c.mode = mode;
  c.water = water;
  return send(c);
}

bool set_timer_active(bool on) {
  if (!on) {
    Command c;
    c.type = CommandType::TIMER_OFF;
    return send(c);
  }
  if (!g_state.timer_valid) {
    LOGW(TAG, "Timer: no timer status from CP Plus yet");
    return false;
  }
  const auto &t = g_state.timer;
  float temp;
  HeatingMode mode;
  timer_defaults(temp, mode);
  return send_timer(t.timer_start_hours * 60 + t.timer_start_minutes, t.timer_stop_hours * 60 + t.timer_stop_minutes,
                    temp, mode, NAN);
}

bool set_timer(const String &spec) {
  String s = spec;
  s.trim();
  if (s.equalsIgnoreCase("off") || s == "0") return set_timer_active(false);
  if (s.equalsIgnoreCase("on") || s == "1") return set_timer_active(true);

  // Split "HH:MM-HH:MM,temp,fan,water"
  String parts[4];
  int n = 0;
  int from = 0;
  while (n < 4) {
    int comma = s.indexOf(',', from);
    parts[n++] = comma < 0 ? s.substring(from) : s.substring(from, comma);
    if (comma < 0) break;
    from = comma + 1;
  }
  for (auto &p : parts) p.trim();

  int dash = parts[0].indexOf('-');
  uint16_t start, stop;
  if (dash < 0 || !parse_hhmm(parts[0].substring(0, dash), start) || !parse_hhmm(parts[0].substring(dash + 1), stop)) {
    LOGW(TAG, "Timer: invalid format '%s' (expected HH:MM-HH:MM[,temp[,fan[,water]]])", spec.c_str());
    return false;
  }

  float temp;
  HeatingMode mode;
  timer_defaults(temp, mode);
  if (n > 1 && !parts[1].isEmpty()) temp = parts[1].toFloat();
  if (n > 2 && !parts[2].isEmpty() && !parse_fan_mode(parts[2], mode)) {
    LOGW(TAG, "Timer: unsupported fan mode '%s'", parts[2].c_str());
    return false;
  }
  float water = NAN;
  if (n > 3 && !parse_water(parts[3], water)) water = NAN;
  return send_timer(start, stop, temp, mode, water);
}

// ---- aircon ------------------------------------------------------------------------------------

static float g_ac_setpoint = 22;   // remembered target for switching cool / auto on (RAM)

bool aircon_available() {
  return g_state.aircon_present || (g_state.aircon_valid && g_state.aircon.mode != AirconMode::OFF);
}

bool aircon_on() { return g_state.aircon_valid && g_state.aircon.mode != AirconMode::OFF; }

const char *aircon_mode() { return g_state.aircon_valid ? aircon_mode_to_str(g_state.aircon.mode) : "off"; }

float aircon_setpoint() {
  if (g_state.aircon_valid && g_state.aircon.target_temp != TargetTemp::OFF)
    return temp_code_to_decimal(g_state.aircon.target_temp, g_ac_setpoint);
  return g_ac_setpoint;
}

// The status frame has no "compressor running" flag: cool / auto are shown as cooling while the
// measured temperature is above the target, otherwise idle.
const char *aircon_action() {
  if (!aircon_on()) return "off";
  const auto &a = g_state.aircon;
  if (a.mode == AirconMode::VENT) return "fan";
  float cur = temp_code_to_decimal(a.current_temp);
  float tgt = temp_code_to_decimal(a.target_temp);
  if (isnan(cur) || isnan(tgt)) return "idle";
  if (a.mode == AirconMode::HEAT) return cur < tgt ? "heating" : "idle";
  return cur > tgt ? "cooling" : "idle";
}

const char *aircon_fan() {
  if (!g_state.aircon_valid || g_state.aircon.mode == AirconMode::OFF) return "off";
  return aircon_vent_to_str(g_state.aircon.vent);
}

int aircon_light() { return g_state.aircon_valid ? aircon_light_level(g_state.aircon.light) : -1;
}

static bool send_aircon(AirconMode mode, float temp, uint8_t vent = 0, int8_t light = -1) {
  if (g_box == nullptr) return false;
  if (!g_state.aircon_valid) {
    LOGW(TAG, "Aircon command ignored: no aircon status from CP Plus yet");
    return false;
  }
  Command c;
  c.type = CommandType::SET_AIRCON;
  c.ac_mode = mode;
  c.value = temp;
  c.ac_vent = vent;
  c.ac_light = light;
  if (!g_box->send_command(c)) {
    LOGW(TAG, "Command queue full");
    return false;
  }
  return true;
}

bool set_aircon_mode(const String &mode) {
  String m = mode;
  m.trim();
  m.toLowerCase();
  AirconMode am;
  if (m == "off") am = AirconMode::OFF;
  else if (m == "fan_only" || m == "fan" || m == "vent") am = AirconMode::VENT;
  else if (m == "cool") am = AirconMode::COOL;
  else if (m == "heat") am = AirconMode::HEAT;
  else if (m == "auto" || m == "heat_cool") am = AirconMode::AUTO;
  else {
    LOGW(TAG, "Unsupported aircon mode '%s'", mode.c_str());
    return false;
  }
  bool temp_mode = am == AirconMode::COOL || am == AirconMode::HEAT || am == AirconMode::AUTO;
  return send_aircon(am, temp_mode ? g_ac_setpoint : NAN);
}

bool set_aircon_temp(float celsius) {
  if (isnan(celsius)) return false;
  if (celsius < 16) celsius = 16;
  if (celsius > 31) celsius = 31;
  g_ac_setpoint = roundf(celsius);
  if (!aircon_on() || g_state.aircon.mode == AirconMode::VENT) return true;  // applied on the next switch-on
  return send_aircon(g_state.aircon.mode, g_ac_setpoint);
}

// Fan level. "auto" switches the aircon to AUTO; a manual level leaves AUTO for cool (like the CP Plus)
// and switches an aircon that is off to ventilation.
bool set_aircon_fan(const String &fan) {
  String f = fan;
  f.trim();
  f.toLowerCase();
  AirconVent v;
  if (f == "low") v = AirconVent::FAN_LOW;
  else if (f == "medium" || f == "mid") v = AirconVent::FAN_MID;
  else if (f == "high") v = AirconVent::FAN_HIGH;
  else if (f == "night") v = AirconVent::FAN_NIGHT;
  else if (f == "auto") v = AirconVent::AUTO;
  else {
    LOGW(TAG, "Unsupported aircon fan '%s'", fan.c_str());
    return false;
  }
  AirconMode m = g_state.aircon_valid ? g_state.aircon.mode : AirconMode::OFF;
  if (v == AirconVent::AUTO) m = AirconMode::AUTO;
  else if (m == AirconMode::OFF) m = v == AirconVent::FAN_NIGHT ? AirconMode::COOL : AirconMode::VENT;
  else if (m == AirconMode::AUTO) m = AirconMode::COOL;
  if (!aircon_vent_allowed(m, v)) {
    LOGW(TAG, "Aircon fan '%s' not available in mode %s", fan.c_str(), aircon_mode_to_str(m));
    return false;
  }
  return send_aircon(m, m == AirconMode::VENT ? NAN : g_ac_setpoint, (uint8_t) v);
}

// Light 0 (off) to 5. Works in every mode; with the aircon off the CP Plus may ignore it.
bool set_aircon_light(int level) {
  if (level < 0) level = 0;
  if (level > AIRCON_LIGHT_MAX) level = AIRCON_LIGHT_MAX;
  AirconMode m = g_state.aircon_valid ? g_state.aircon.mode : AirconMode::OFF;
  return send_aircon(m, NAN, 0, (int8_t) level);
}

// ---- decoking -----------------------------------------------------------------------------------

// Nothing left to restore. Writes to flash only if a cycle was pending.
static void decoke_forget() {
  g_restore_sent = false;
  if (!g_settings.decoke_pending) return;
  g_settings.decoke_pending = false;
  settings_save_heater();
}

static void send_decoke_restore() {
  const HeatingMode mode = (HeatingMode) g_settings.decoke_prev_mode;
  if (g_settings.decoke_prev_temp < 5 || mode == HeatingMode::MODE_OFF) send_room(0, HeatingMode::MODE_OFF);
  else send_room(g_settings.decoke_prev_temp, mode);
  g_restore_sent = true;
  g_restore_ms = millis();
}

bool decoke_start() {
  if (!model().diesel) {
    LOGW(TAG, "Decoking is only available on diesel heaters");
    return false;
  }
  if (!g_state.heater_valid) {
    LOGW(TAG, "Decoking not possible: no heater status");
    return false;
  }
  if (g_decoke_active) return true;
  // Started again while the end of the last cycle is not confirmed: keep the values from before it.
  if (!g_settings.decoke_pending) {
    g_settings.decoke_prev_temp = temp_code_to_decimal(g_state.heater.target_temp_room, 0);
    g_settings.decoke_prev_mode = (uint16_t) g_state.heater.heating_mode;
  }
  if (!send_room(DECOKE_TARGET_TEMP, DECOKE_MODE)) return false;
  // Was already 30 C / HIGH before: nothing to restore.
  g_settings.decoke_pending = !(g_settings.decoke_prev_temp >= DECOKE_TARGET_TEMP &&
                                (HeatingMode) g_settings.decoke_prev_mode == DECOKE_MODE);
  g_restore_sent = false;
  settings_save_heater();
  g_decoke_active = true;
  g_decoke_confirmed = false;
  g_decoke_start_ms = millis();
  LOGI(TAG, "Decoking started for %u min (previous: %.0f C / %s)", g_settings.decoke_minutes,
       g_settings.decoke_prev_temp, heating_mode_to_str((HeatingMode) g_settings.decoke_prev_mode));
  return true;
}

void decoke_stop(bool restore) {
  if (!g_decoke_active) return;
  g_decoke_active = false;
  LOGI(TAG, "Decoking finished%s", restore ? ", restoring previous settings" : "");
  if (!restore) {
    decoke_forget();
    return;
  }
  if (g_settings.decoke_pending) send_decoke_restore();   // repeated in loop() until confirmed
}

bool decoke_active() { return g_decoke_active; }

uint32_t decoke_remaining_s() {
  if (!g_decoke_active) return 0;
  uint32_t total = (uint32_t) g_settings.decoke_minutes * 60;
  uint32_t elapsed = (millis() - g_decoke_start_ms) / 1000;
  return elapsed >= total ? 0 : total - elapsed;
}

void set_decoke_minutes(uint16_t minutes) {
  if (minutes < 1) minutes = 1;
  if (minutes > 240) minutes = 240;
  g_settings.decoke_minutes = minutes;
  settings_save_heater();
}

// ---- loop ---------------------------------------------------------------------------------------

void set_sniffer(bool on, bool all) {
  if (g_box != nullptr) g_box->set_sniffer(on, all);
}

bool sniffer() { return g_box != nullptr && g_box->sniffer(); }
bool sniff_all() { return g_box != nullptr && g_box->sniff_all(); }

String lin_diag() {
  if (g_box == nullptr) return "LIN nicht gestartet";
  char b[200];
  g_box->diag_text(b, sizeof(b));
  return b;
}
void set_raw_dump(bool on) { if (g_box != nullptr) g_box->set_raw_dump(on); }
bool raw_dump() { return g_box != nullptr && g_box->raw_dump(); }

static void sniffer_loop() {
  SniffFrame f;
  const bool all = g_box->sniff_all();
  for (int i = 0; i < 16 && g_box->sniff_pop(f); i++) {
    char hex[3 * 8 + 1];
    char *p = hex;
    for (uint8_t j = 0; j < f.len; j++) p += snprintf(p, 4, j ? " %02X" : "%02X", f.data[j]);
    *p = 0;
    // Full capture: add the LIN task timestamp so gaps and timing are visible in the log.
    if (all) LOGW("sniff", "SNIFF PID %02X: %s t=%lu", f.pid, hex, (unsigned long) f.ms);
    else LOGW("sniff", "SNIFF PID %02X: %s", f.pid, hex);
  }
  // Report lost frames (queue full) once per change, so a capture is known to be incomplete.
  static uint32_t reported = 0;
  const uint32_t dropped = g_box->sniff_dropped();
  if (dropped != reported) {
    LOGW("sniff", "Sniffer: %lu frames dropped so far (queue full)", (unsigned long) dropped);
    reported = dropped;
  }
}

void loop() {
  if (g_box == nullptr) return;
  g_box->get_state(g_state);
  sniffer_loop();
  // Follow aircon target changes made on the CP Plus (RAM only).
  if (g_state.aircon_valid && g_state.aircon.target_temp != TargetTemp::OFF && !g_state.update_pending)
    g_ac_setpoint = temp_code_to_decimal(g_state.aircon.target_temp, g_ac_setpoint);
  if (!g_state.heater_valid) return;

  if (room_on() || g_state.heater.target_temp_water != TargetTemp::OFF || vent_active() || g_decoke_active) {
    g_had_demand = true;
    g_last_demand_ms = millis();
  }

  // Log error changes once (also reaches the MQTT log and the web UI log).
  static int last_error = 0;
  const int err = error_code();
  if (err != last_error) {
    if (err != 0) LOGW(TAG, "Heater error code %d", err);
    else LOGI(TAG, "Heater error code %d cleared", last_error);
    last_error = err;
  }

  const auto &h = g_state.heater;
  const float target = temp_code_to_decimal(h.target_temp_room, 0);

  const bool at_decoke = target >= DECOKE_TARGET_TEMP && h.heating_mode == DECOKE_MODE;
  if (g_decoke_active) {
    if (!g_decoke_confirmed) {
      if (at_decoke && !g_state.update_pending) g_decoke_confirmed = true;
    } else if (!at_decoke && !g_state.update_pending) {
      // Changed on the CP Plus or elsewhere: respect it.
      LOGI(TAG, "Decoking cancelled: heater settings changed externally");
      g_decoke_active = false;
      decoke_forget();
    }
    if (g_decoke_active && decoke_remaining_s() == 0) decoke_stop(true);
    return;
  }

  // Cycle over, or cut off by a restart: put the previous values back until the CP Plus shows them.
  if (g_settings.decoke_pending) {
    if (g_state.update_pending) return;
    if (!at_decoke) {
      decoke_forget();
    } else {
      if (!g_restore_sent) LOGW(TAG, "Decoking was interrupted by a restart, restoring previous settings");
      if (!g_restore_sent || millis() - g_restore_ms >= DECOKE_RESTORE_RETRY_MS) send_decoke_restore();
      return;   // 30 C / HIGH is not a value the user picked
    }
  }

  // Follow changes made on the CP Plus so "heat" restores what was used last (RAM only).
  if (target >= 5 && !g_state.update_pending) {
    g_settings.room_setpoint = target;
    if (h.heating_mode != HeatingMode::MODE_OFF) {
      const char *m = heating_mode_to_str(h.heating_mode);
      if (g_settings.fan_mode != m) g_settings.fan_mode = m;
    }
  }
}

}  // namespace heater
