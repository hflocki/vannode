// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Truma iNet Box protocol definitions (enums, frame layouts, helpers).
// Ported from https://github.com/skrebber/esphome-truma_inetbox (fork of Fabian-Schmidt/esphome-truma_inetbox),
// stripped of all ESPHome dependencies. Aircon (Truma Aventa) frames: layout as in esphome-truma_inetbox,
// values and the write frame checked against community captures of an original iNet Box (tests/README.md).
#pragma once

#include <Arduino.h>
#include <math.h>

namespace truma {

// ---------------------------------------------------------------------------------------------
// Enums
// ---------------------------------------------------------------------------------------------

enum class HeatingMode : uint16_t {
  // Prefixed because Arduino defines HIGH/LOW as macros
  MODE_OFF = 0x0,
  MODE_ECO = 0x1,    // Combi
  MODE_NIGHT = 0x2,  // Vario Heat
  MODE_AUTO = 0x3,   // Vario Heat
  MODE_HIGH = 0xA,   // Combi
  MODE_BOOST = 0xB,  // Combi gas, Vario Heat (not available on diesel)
};

enum class ElectricPowerLevel : uint16_t {
  LEVEL_0 = 0,
  LEVEL_900 = 900,
  LEVEL_1800 = 1800,
};

// Temperatures are transferred in 1/10 Kelvin.
enum class TargetTemp : uint16_t {
  OFF = 0x0,
  WATER_ECO = (40 + 273) * 10,
  WATER_HIGH = (60 + 273) * 10,
  WATER_BOOST = (200 + 273) * 10,
  ROOM_MIN = (5 + 273) * 10,
  ROOM_MAX = (30 + 273) * 10,
};

enum class EnergyMix : uint8_t {
  NONE = 0b00,
  GAS = 0b01,  // also diesel
  ELECTRICITY = 0b10,
  MIX = 0b11,
};

enum class OperatingStatus : uint8_t {
  OFF = 0x0,
  WARNING = 0x1,
  START_OR_COOL_DOWN = 0x4,
  ON_5 = 0x5,
  ON_6 = 0x6,
  ON_7 = 0x7,
  ON_8 = 0x8,
  ON_9 = 0x9,
};

// Aircon (Aventa) operating mode, byte 0 of the aircon status / write frame.
enum class AirconMode : uint8_t {
  OFF = 0x0,
  VENT = 0x4,   // ventilation only
  COOL = 0x5,
  HEAT = 0x6,
  AUTO = 0x7,   // cooling and heating automatically (with the heater)
};

// Byte 2 of the aircon frame: fan level. 0x70 is only written to switch off; the CP Plus then
// reports 0x71 again. AUTO belongs to aircon mode AUTO, the other levels to vent / cool / heat.
enum class AirconVent : uint8_t {
  SWITCH_OFF = 0x70,
  FAN_LOW = 0x71,
  FAN_MID = 0x72,
  FAN_HIGH = 0x73,
  FAN_NIGHT = 0x74,
  AUTO = 0x77,
};

// Aventa light in bytes 6-7: raw = level * 20, level 0 (off) to 5.
static const uint16_t AIRCON_LIGHT_STEP = 20;
static const uint8_t AIRCON_LIGHT_MAX = 5;

enum class ResponseAckResult : uint8_t {
  OKAY = 0x0,
  ERROR_INVALID_MSG = 0x2,
  ERROR_INVALID_ID = 0x3,
};

enum class ClockMode : uint8_t { H24 = 0x0, H12 = 0x1 };
enum class ClockSource : uint8_t { MANUAL = 0x1, PROG = 0x2 };
enum class TimerActive : uint8_t { OFF = 0x0, ON = 0x1 };

enum class Company : uint8_t { UNKNOWN = 0x00, TRUMA = 0x1E, ALDE = 0x1A };

enum class Device : uint8_t {
  UNKNOWN = 0x00,
  HEATER_COMBI = 0x01,  // Combi 6 gas (H1.02.00)
  HEATER_COMBI4 = 0x02,
  HEATER_VARIO = 0x03,
  CPPLUS_COMBI = 0x04,
  CPPLUS_VARIO = 0x05,  // also old CP6 heater
  HEATER_COMBI6D = 0x06,
};

// ---------------------------------------------------------------------------------------------
// Frame layouts
// ---------------------------------------------------------------------------------------------

#define LIN_SID_RESPONSE 0x40
#define LIN_SID_READ_STATE_BUFFER 0xBA
#define LIN_SID_FILL_STATE_BUFFER 0xBB

#define STATUS_FRAME_RESPONSE_INIT_REQUEST 0x0A
#define STATUS_FRAME_DEVICES 0x0B
#define STATUS_FRAME_RESPONSE_ACK 0x0D
#define STATUS_FRAME_CLOCK 0x15
#define STATUS_FRAME_CLOCK_RESPONSE (STATUS_FRAME_CLOCK - 1)
#define STATUS_FRAME_CONFIG 0x17
#define STATUS_FRAME_HEATER 0x33
#define STATUS_FRAME_HEATER_RESPONSE (STATUS_FRAME_HEATER - 1)
#define STATUS_FRAME_AIRCON_MANUAL 0x35
#define STATUS_FRAME_AIRCON_MANUAL_RESPONSE (STATUS_FRAME_AIRCON_MANUAL - 1)
#define STATUS_FRAME_AIRCON_AUTO 0x37  // ACC (climate automatic of the CP Plus), see tests/README.md
#define STATUS_FRAME_TIMER 0x3D
#define STATUS_FRAME_TIMER_RESPONSE (STATUS_FRAME_TIMER - 1)
#define STATUS_FRAME_AIRCON_MANUAL_INIT 0x3F  // actually the aircon timer status (community captures)
#define STATUS_FRAME_AIRCON_AUTO_INIT 0x41

struct StatusFrameHeader {
  uint8_t service_identifier;
  uint8_t header[10];
  uint8_t header_2;  // 'T'
  uint8_t header_3;  // 0x01
  uint8_t message_length;
  uint8_t message_type;
  uint8_t command_counter;
  uint8_t checksum;
} __attribute__((packed));

// Length 20 (0x14)
struct StatusFrameHeater {
  TargetTemp target_temp_room;
  HeatingMode heating_mode;
  ElectricPowerLevel el_power_level_a;
  TargetTemp target_temp_water;
  ElectricPowerLevel el_power_level_b;
  EnergyMix energy_mix_a;
  EnergyMix energy_mix_b;
  uint16_t current_temp_water;
  uint16_t current_temp_room;
  OperatingStatus operating_status;
  uint8_t error_code_low;
  uint8_t error_code_high;
  uint8_t heater_unknown_2;
} __attribute__((packed));

// Length 12 (0x0C)
struct StatusFrameHeaterResponse {
  TargetTemp target_temp_room;
  HeatingMode heating_mode;
  ElectricPowerLevel el_power_level_a;
  TargetTemp target_temp_water;
  ElectricPowerLevel el_power_level_b;
  EnergyMix energy_mix_a;
  EnergyMix energy_mix_b;
} __attribute__((packed));

// Length 24 (0x18)
struct StatusFrameTimer {
  TargetTemp timer_target_temp_room;
  HeatingMode timer_heating_mode;
  ElectricPowerLevel timer_el_power_level_a;
  TargetTemp timer_target_temp_water;
  ElectricPowerLevel timer_el_power_level_b;
  EnergyMix timer_energy_mix_a;
  EnergyMix timer_energy_mix_b;
  uint8_t unused[5];
  uint8_t timer_unknown_3;
  uint8_t timer_unknown_4;
  TimerActive timer_active;
  uint8_t timer_start_minutes;
  uint8_t timer_start_hours;
  uint8_t timer_stop_minutes;
  uint8_t timer_stop_hours;
} __attribute__((packed));

// Length 2 (0x02)
struct StatusFrameResponseAck {
  ResponseAckResult error_code;
  uint8_t unknown;
} __attribute__((packed));

// Length 10 (0x0A)
struct StatusFrameClock {
  uint8_t clock_hour;
  uint8_t clock_minute;
  uint8_t clock_second;
  uint8_t display_1;  // must be 0x1
  uint8_t display_2;  // must be 0x1
  uint8_t display_3;
  ClockMode clock_mode;
  ClockSource clock_source;
  uint8_t display_4;
  uint8_t display_5;
} __attribute__((packed));

// Length 10 (0x0A)
struct StatusFrameConfig {
  uint8_t display_brightness;
  uint8_t language;
  TargetTemp ac_offset;
  TargetTemp temp_offset;
  uint8_t temp_units;
  uint8_t unknown_6;
  uint8_t unknown_7;
  uint8_t unknown_8;
} __attribute__((packed));

// Length 12 (0x0C)
struct StatusFrameDevice {
  uint8_t device_count;
  uint8_t device_id;
  uint8_t state;
  uint8_t unknown_1;
  uint16_t hardware_revision_major;
  uint8_t hardware_revision_minor;
  uint8_t software_revision[3];  // [0] = Device type
  uint8_t unknown_2;
  uint8_t unknown_3;
} __attribute__((packed));

// Length 18 (0x12). Aircon status. The CP Plus sends it also without an aircon (all zero except
// operation 0x71 and the current temperature), so presence comes from the device list.
struct StatusFrameAirconManual {
  AirconMode mode;
  uint8_t unknown_1;
  AirconVent vent;            // fan level
  EnergyMix energy_mix;
  TargetTemp target_temp;     // 1/10 K, 0 = none (ventilation, off)
  uint16_t light;             // level * AIRCON_LIGHT_STEP
  uint16_t current_temp;      // aircon room sensor, 1/10 K
  uint8_t unknown_10[2];      // copied into the write frame (seen non-zero with ACC enabled)
  uint8_t unknown_12[4];
  uint16_t temp_16;           // second temperature, meaning unclear (not used)
} __attribute__((packed));

// Length 12 (0x0C). Written to the CP Plus to change the aircon.
struct StatusFrameAirconManualResponse {
  AirconMode mode;
  uint8_t unknown_1;
  AirconVent vent;
  EnergyMix energy_mix;
  TargetTemp target_temp;
  uint16_t light;             // same position as in the status, 0 switches the light off
  uint8_t unknown_8[2];
  uint8_t unknown_10[2];
} __attribute__((packed));

// Length 18 (0x12). ACC status (only with climate automatic enabled on the CP Plus): room and water
// target of the combined heater / aircon control. Read only.
struct StatusFrameAirconAuto {
  EnergyMix energy_mix_a;
  uint8_t unknown_1;
  EnergyMix energy_mix_b;
  uint8_t unknown_3[3];
  TargetTemp target_temp_room;
  uint8_t unknown_8[2];
  TargetTemp target_temp_water;
  uint8_t unknown_12[2];
  uint16_t current_temp_room;
  uint16_t current_temp_water;
} __attribute__((packed));

// Only needed for their size.
struct StatusFrameAirconManualInit { uint8_t raw[22]; } __attribute__((packed));
struct StatusFrameAirconAutoInit { uint8_t raw[20]; } __attribute__((packed));

// Length 18 (0x12). Sent to the CP Plus to set or disable the timer.
// Layout and length verified against an original iNet Box (Truma app, community capture):
// the 17 bytes known from esphome-truma_inetbox plus one trailing zero byte.
struct StatusFrameTimerResponse {
  TargetTemp timer_target_temp_room;
  HeatingMode timer_heating_mode;
  ElectricPowerLevel timer_el_power_level_a;
  TargetTemp timer_target_temp_water;
  ElectricPowerLevel timer_el_power_level_b;
  EnergyMix timer_energy_mix_a;
  EnergyMix timer_energy_mix_b;
  TimerActive timer_resp_active;
  uint8_t timer_resp_start_minutes;
  uint8_t timer_resp_start_hours;
  uint8_t timer_resp_stop_minutes;
  uint8_t timer_resp_stop_hours;
  uint8_t timer_resp_unknown;  // always 0x00 in the original iNet Box frames
} __attribute__((packed));

union StatusFrame {
  uint8_t raw[41];
  struct {
    StatusFrameHeader genericHeader;
    union {
      StatusFrameHeater heater;
      StatusFrameHeaterResponse heaterResponse;
      StatusFrameTimer timer;
      StatusFrameTimerResponse timerResponse;
      StatusFrameResponseAck responseAck;
      StatusFrameClock clock;
      StatusFrameConfig config;
      StatusFrameDevice device;
      StatusFrameAirconManual airconManual;
      StatusFrameAirconManualResponse airconManualResponse;
      StatusFrameAirconManualInit airconManualInit;
      StatusFrameAirconAuto airconAuto;
      StatusFrameAirconAutoInit airconAutoInit;
    } __attribute__((packed));
  };
} __attribute__((packed));

static_assert(sizeof(StatusFrameHeader) == 17, "header size");
static_assert(sizeof(StatusFrameHeater) == 20, "heater frame size");
static_assert(sizeof(StatusFrameHeaterResponse) == 12, "heater response size");
static_assert(sizeof(StatusFrameTimer) == 24, "timer frame size");
static_assert(sizeof(StatusFrameTimerResponse) == 18, "timer response size");
static_assert(sizeof(StatusFrameClock) == 10, "clock frame size");
static_assert(sizeof(StatusFrameDevice) == 12, "device frame size");
static_assert(sizeof(StatusFrameAirconManual) == 18, "aircon frame size");
static_assert(sizeof(StatusFrameAirconManualResponse) == 12, "aircon response size");
static_assert(sizeof(StatusFrameAirconAuto) == 18, "acc frame size");
static_assert(sizeof(StatusFrame) == 41, "status frame size");

// First byte is the service identifier and ignored. The last three bytes may be 0xFF or 0x00.
static const uint8_t TRUMA_MESSAGE_HEADER[11] = {0x00, 0x00, 0x1F, 0x00, 0x1E, 0x00, 0x00, 0x22, 0xFF, 0xFF, 0xFF};
static const uint8_t ALDE_MESSAGE_HEADER[11] = {0x00, 0x00, 0x1F, 0x00, 0x1A, 0x00, 0x00, 0x22, 0xFF, 0xFF, 0xFF};

// ---------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------

// LIN protected identifier parity bits (P0, P1) for a 6 bit frame id.
inline uint8_t addr_parity(uint8_t pid) {
  uint8_t p0 = ((pid >> 0) + (pid >> 1) + (pid >> 2) + (pid >> 4)) & 1;
  uint8_t p1 = ~((pid >> 1) + (pid >> 3) + (pid >> 4) + (pid >> 5)) & 1;
  return (p0 | (p1 << 1));
}

// sum = 0: classic LIN 1.x checksum, sum = protected id: enhanced LIN 2.x checksum.
inline uint8_t data_checksum(const uint8_t *message, uint8_t length, uint16_t sum) {
  for (uint8_t i = 0; i < length; i++) {
    sum += message[i];
    if (sum >= 256) sum -= 255;
  }
  return (uint8_t) (~sum);
}

// Current temperature codes (1/10 K) with a special meaning in the heater status
constexpr uint16_t TEMP_CODE_NO_DATA = 0x0AAA;         // 0.0 °C: no data from the heater
constexpr uint16_t TEMP_CODE_WAKE_UP_ROOM = 0x0BE1;    // 31.1 °C after a bus wake-up (Combi 6)
constexpr uint16_t TEMP_CODE_WAKE_UP_WATER = 0x0C9E;   // 50.0 °C after a bus wake-up (Combi 6)

inline float temp_code_to_decimal(uint16_t val, float zero = NAN) {
  if (val == 0) return zero;
  return ((float) val) / 10.0f - 273.0f;
}
inline float temp_code_to_decimal(TargetTemp val, float zero = NAN) {
  return temp_code_to_decimal((uint16_t) val, zero);
}

inline TargetTemp decimal_to_temp(float val) { return (TargetTemp) (uint16_t) lroundf((val + 273.0f) * 10.0f); }

inline TargetTemp decimal_to_room_temp(float val) {
  if (isnan(val) || val < 5) return TargetTemp::OFF;
  if (val >= 30) return TargetTemp::ROOM_MAX;
  return decimal_to_temp(val);
}

inline TargetTemp decimal_to_water_temp(float val) {
  if (isnan(val) || val < 40) return TargetTemp::OFF;
  if (val < 60) return TargetTemp::WATER_ECO;
  if (val < 80) return TargetTemp::WATER_HIGH;
  return TargetTemp::WATER_BOOST;
}

inline ElectricPowerLevel decimal_to_el_power_level(uint16_t val) {
  if (val >= 1800) return ElectricPowerLevel::LEVEL_1800;
  if (val >= 900) return ElectricPowerLevel::LEVEL_900;
  return ElectricPowerLevel::LEVEL_0;
}

inline const char *heating_mode_to_str(HeatingMode m) {
  switch (m) {
    case HeatingMode::MODE_ECO: return "eco";
    case HeatingMode::MODE_HIGH: return "high";
    case HeatingMode::MODE_BOOST: return "boost";
    case HeatingMode::MODE_NIGHT: return "night";
    case HeatingMode::MODE_AUTO: return "auto";
    default: return "off";
  }
}

inline const char *water_mode_to_str(TargetTemp t) {
  switch (t) {
    case TargetTemp::WATER_ECO: return "eco";
    case TargetTemp::WATER_HIGH: return "high";
    case TargetTemp::WATER_BOOST: return "boost";
    default: return "off";
  }
}

inline const char *energy_mix_to_str(EnergyMix e) {
  switch (e) {
    case EnergyMix::GAS: return "gas";
    case EnergyMix::ELECTRICITY: return "electricity";
    case EnergyMix::MIX: return "mix";
    default: return "none";
  }
}

// Fan / ventilation nibble of the CP Plus -> heater frame PID 0x20 (byte 5, high nibble), as used by
// inetbox2mqtt and esphome-truma_inetbox (VENT_MODE). Only some heaters use PID 0x20 (seen on Combi 4 and
// a Combi gas heater; the Combi D6 E in the WomoLIN captures uses PIDs 0x03-0x07 instead).
// 0 = off, 1..10 = ventilation level, 0x0B = eco, 0x0D = high (heating).
inline int vent_level_from_raw(uint8_t raw) { return (raw >= 1 && raw <= 10) ? raw : 0; }
inline const char *vent_mode_to_str(uint8_t raw) {
  static const char *levels[] = {"off", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10"};
  if (raw <= 10) return levels[raw];
  if (raw == 0x0B) return "eco";
  if (raw == 0x0D) return "high";
  return "unknown";
}

// Aircon target range per mode (CP Plus limits): cool / heat 16-31 °C, auto 18-25 °C.
inline TargetTemp decimal_to_aircon_temp(float val, AirconMode mode) {
  if (isnan(val)) return TargetTemp::OFF;
  float lo = mode == AirconMode::AUTO ? 18 : 16, hi = mode == AirconMode::AUTO ? 25 : 31;
  if (val < lo) val = lo;
  if (val > hi) val = hi;
  return decimal_to_temp(roundf(val));
}

inline const char *aircon_mode_to_str(AirconMode m) {
  switch (m) {
    case AirconMode::VENT: return "fan_only";
    case AirconMode::COOL: return "cool";
    case AirconMode::HEAT: return "heat";
    case AirconMode::AUTO: return "auto";
    case AirconMode::OFF: return "off";
    default: return "unknown";
  }
}

inline const char *aircon_vent_to_str(AirconVent v) {
  switch (v) {
    case AirconVent::FAN_LOW: return "low";
    case AirconVent::FAN_MID: return "medium";
    case AirconVent::FAN_HIGH: return "high";
    case AirconVent::FAN_NIGHT: return "night";
    case AirconVent::AUTO: return "auto";
    default: return "unknown";
  }
}

// Fan levels the Aventa accepts per mode (the CP Plus rejects others with code 2):
// heat low / high, cool low / medium / high / night, ventilation low / medium / high, auto only auto.
inline bool aircon_vent_allowed(AirconMode m, AirconVent v) {
  switch (m) {
    case AirconMode::HEAT: return v == AirconVent::FAN_LOW || v == AirconVent::FAN_HIGH;
    case AirconMode::COOL: return v >= AirconVent::FAN_LOW && v <= AirconVent::FAN_NIGHT;
    case AirconMode::VENT: return v >= AirconVent::FAN_LOW && v <= AirconVent::FAN_HIGH;
    case AirconMode::AUTO: return v == AirconVent::AUTO;
    default: return false;
  }
}

inline uint8_t aircon_light_level(uint16_t raw) {
  uint16_t l = (raw + AIRCON_LIGHT_STEP / 2) / AIRCON_LIGHT_STEP;
  return l > AIRCON_LIGHT_MAX ? AIRCON_LIGHT_MAX : (uint8_t) l;
}

inline const char *operating_status_to_str(OperatingStatus s) {
  switch (s) {
    case OperatingStatus::OFF: return "off";
    case OperatingStatus::WARNING: return "warning";
    case OperatingStatus::START_OR_COOL_DOWN: return "start/cool down";
    default: return "on";
  }
}

}  // namespace truma
