// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Shared source of the BLE nodes – edit only in firmware/_common/ble, then run
// tools/common/sync_common.py (copies it into firmware/ble, firmware/battery and firmware/powerstation).

#ifndef CT_PLUGIN_H
#define CT_PLUGIN_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include <stddef.h>
#include "../../config.h"

// ============================================================
// Plugin interface
// ------------------------------------------------------------
// A plugin describes itself with three tables, the core does the rest:
//   Field  : its settings (stored in /config.json, shown in the web UI, validated by the core)
//   Entity : its Home Assistant entities (MQTT discovery, topics and commands)
//   live() : its current values for the web UI (gauge, rows, controls)
// New plugin = one .cpp file in src/plugins/ + one line in registry.cpp + a switch in config.h.
// See README.md, section "Eigenes Plugin".
//
// Threads: begin(), loop(), command(), publish(), live() and onConfigChanged() run in the
// Arduino loop task. onAdvertisement() runs in the NimBLE host task - copy the data there
// and process it in loop().
// ============================================================

class NimBLEAdvertisedDevice;

// ---- Settings --------------------------------------------------------------
enum FieldType : uint8_t {
    F_TEXT,     // char[size]; max = max. length (0 = size - 1)
    F_MAC,      // char[18], normalized to "AA:BB:CC:DD:EE:FF", empty allowed
    F_FLOAT,    // float, min..max
    F_INT,      // int32_t, min..max
    F_BOOL,     // bool
    F_SELECT,   // uint8_t index into options "Label 0|Label 1|..."
};

struct Field {
    const char* key;       // JSON key
    const char* label;     // Web UI label (German)
    FieldType type;
    uint16_t offset;       // offsetof() in the plugin's config struct
    uint16_t size;         // sizeof() of that member
    float min, max, step;
    const char* unit;      // Web UI only (nullptr = none)
    const char* options;   // F_SELECT: "A|B|C"
    const char* help;      // Hint below the input (nullptr = none)
    uint8_t flags;         // FF_* (0 = none); the FLD_* macros leave it 0
};

// Field flags
#define FF_EXPERT    0x01   // Web UI shows the field only with the "Expertenmodus" switch on

// Marks a field as expert setting: fieldExpert(FLD_TEXT(...))
constexpr Field fieldExpert(Field f) { f.flags |= FF_EXPERT; return f; }

#define FLD_TEXT(S, m, key, label, help)  {key, label, F_TEXT, (uint16_t)offsetof(S, m), (uint16_t)sizeof(((S*)0)->m), 0, 0, 0, nullptr, nullptr, help, 0}
#define FLD_MAC(S, m, key, label, help)   {key, label, F_MAC, (uint16_t)offsetof(S, m), (uint16_t)sizeof(((S*)0)->m), 0, 0, 0, nullptr, nullptr, help, 0}
#define FLD_FLOAT(S, m, key, label, unit, mn, mx, st, help) {key, label, F_FLOAT, (uint16_t)offsetof(S, m), (uint16_t)sizeof(float), mn, mx, st, unit, nullptr, help, 0}
#define FLD_INT(S, m, key, label, unit, mn, mx, help) {key, label, F_INT, (uint16_t)offsetof(S, m), (uint16_t)sizeof(int32_t), mn, mx, 1, unit, nullptr, help, 0}
#define FLD_BOOL(S, m, key, label, help)  {key, label, F_BOOL, (uint16_t)offsetof(S, m), (uint16_t)sizeof(bool), 0, 1, 1, nullptr, nullptr, help, 0}
#define FLD_SELECT(S, m, key, label, opts, help) {key, label, F_SELECT, (uint16_t)offsetof(S, m), (uint16_t)sizeof(uint8_t), 0, 0, 1, nullptr, opts, help, 0}

// ---- Home Assistant entities --------------------------------------------
enum EntityKind : uint8_t {
    E_SENSOR,   // state <prefix>/<id>/<key>
    E_BINARY,   // state ON / OFF
    E_SWITCH,   // state ON / OFF, command <prefix>/cmd/<id>/<key>/set
    E_SELECT,   // options "A|B|C", state = option text, command = option text
    E_BUTTON,   // command payload "PRESS"
    E_COVER,    // state <key> (open/closed/opening/closing), position <key>_position,
                // commands OPEN / CLOSE on <key>, position on <key>_position
};

// Entity flags
#define EF_DIAG      0x01   // entity_category diagnostic
#define EF_HIDDEN    0x02   // enabled_by_default false
#define EF_ALWAYS    0x04   // available while the ESP is online, even without the plugin's device
#define EF_CONFIG    0x08   // entity_category config (switches / selects that change settings)

struct Entity {
    EntityKind kind;
    const char* key;
    const char* name;          // German, shown in Home Assistant
    const char* unit;          // nullptr = none
    const char* devClass;      // nullptr = none
    const char* stateClass;    // nullptr = none
    const char* icon;          // nullptr = HA default
    uint8_t flags;
    const char* options;       // E_SELECT only
};

// Output used by publish(): topics are <prefix>/<plugin id>/<key>, retained
class MqttOut {
public:
    virtual ~MqttOut() {}
    virtual void text(const char* key, const char* value) = 0;
    virtual void num(const char* key, float value, int decimals) = 0;   // NAN = not published
    virtual void integer(const char* key, long value) = 0;
    void onoff(const char* key, bool on) { text(key, on ? "ON" : "OFF"); }
};

// ---- BLE usage --------------------------------------------------------------
#define BLE_NONE     0
#define BLE_PASSIVE  1   // listens to advertisements
#define BLE_LINK     2   // keeps a GATT connection

// ============================================================
// Plugin base class
// ============================================================
class Plugin {
public:
    // type     : short id of the plugin type ("dimes"); instance ids are "dimes", "dimes2" ...
    // typeName : human readable type ("DIMES / SRG WAVE")
    // title    : default display name ("Gas"); instances 2+ get " 2", " 3" appended
    Plugin(const char* type, const char* typeName, const char* title, uint8_t index);
    virtual ~Plugin() {}

    const char* type;
    const char* typeName;
    uint8_t index;
    char id[16];
    char name[32];             // Display name (web UI, HA device), editable
    bool enabled = false;      // Running in this boot (set at boot from enabledNext)
    bool enabledNext = false;  // Switch in the web UI / config.json, takes effect at the next restart
    bool removed = false;      // Removed in the web UI: no longer saved or published, gone after the restart
    uint32_t updates = 0;      // Increment on relevant changes: MQTT publishes right away

    // ---- Settings ----
    virtual size_t fields(const Field*& out) { out = nullptr; return 0; }
    virtual void* cfg() { return nullptr; }          // Base address for Field::offset
    virtual void setDefaults() {}                     // Factory values of cfg()
    virtual void onConfigChanged() {}                 // After load and after every save from the web UI

    // ---- Lifecycle (only called when enabled) ----
    virtual uint8_t bleUse() const { return BLE_NONE; }
    virtual void begin() {}
    virtual void loop() {}

    // ---- BLE (NimBLE host task!) ----
    // addr is the upper case MAC "AA:BB:CC:DD:EE:FF"
    virtual void onAdvertisement(const NimBLEAdvertisedDevice* dev, const char* addr) {}
    // Configured device address (keeps it on top of the "nearby" list)
    virtual const char* bleAddress() const { return ""; }
    // Label for a configured address in the "nearby" list ("Reifendruck: Vorne links"), nullptr =
    // not this plugin's device. Default: the instance name for bleAddress(). Plugins with several
    // devices (tpms) override it. Called from the NimBLE host task too: no allocation, no locks.
    virtual const char* bleLabel(const char* addr, char* buf, size_t size) const {
        const char* a = bleAddress();
        if (!a[0] || strcmp(a, addr) != 0) return nullptr;
        strlcpy(buf, name, size);
        return buf;
    }
    // Device sends its values only in the scan response (e.g. Govee H5179): the scan then
    // runs active (asks every device for its scan response) as long as such a plugin exists
    virtual bool bleActiveScan() const { return false; }
    // Could this advertisement be a device of this plugin? (marks it in the "nearby" list)
    virtual bool bleCandidate(int32_t company, const char* uuid, const char* name) const { return false; }

    // ---- Web UI ----
    // Fills o with: "state" (text), "ok" (bool), optional "gauge" {v, unit, label, max},
    // "zones" [{l, v, unit, s, k, on}, ...] (equal panels side by side, optional switch k),
    // "rows" [[label, value, unit], ...], "ctrl" [{t: switch|select|buttons|slider, ...}], "raw",
    // "tanks" [{l, p, v, u, s, r, off}, ...] (equal tank tiles: label, fill 0..100 for the picture,
    // shown value + unit, sub line, small raw value, off = channel not used)
    virtual void live(JsonObject o) = 0;

    // ---- MQTT / Home Assistant ----
    virtual size_t entities(const Entity*& out) { out = nullptr; return 0; }
    virtual bool entityActive(const Entity& e) { return true; }  // false = removed from HA
    // Name shown in Home Assistant; plugins may build it at runtime (e.g. from settings)
    virtual const char* entityName(const Entity& e, char* buf, size_t size) { return e.name; }
    virtual void publish(MqttOut& out) {}
    virtual uint32_t publishIntervalMs() const { return 30000; }
    virtual bool available() { return true; }        // Device reachable (HA availability)
    virtual const char* manufacturer() const { return ""; }
    virtual const char* model() const { return typeName; }

    // Command from MQTT (<prefix>/cmd/<id>/<key>/set) or from the web UI (same key / value)
    virtual void command(const char* key, const char* value) {}

    // Vehicle is driving according to this device (OBD: engine running). Other plugins ask
    // registryDriving(), which also takes the departure check of the display (MQTT).
    virtual bool driving() const { return false; }

    // ---- Warning "does not report" (registry.cpp) ----
    // The device is unavailable (available() false) for missMin minutes: the node raises a warning
    // (<prefix>/<id>/missing ON, text in <prefix>/alarm_text for the display). 0 = off.
    uint16_t missMin = 0;                              // web UI field "miss", default missDefault()
    virtual uint16_t missDefault() const { return 15; }
    virtual bool missPaused() { return false; }        // not expected to report now (released for the app ...)
    uint32_t missSince = 0;                            // millis() since unavailable, 0 = available
    bool missing = false;
};

// Helpers for live() and command()
JsonArray liveRow(JsonObject o, const char* label);   // adds [label, ...] to o["rows"]
void liveRowNum(JsonObject o, const char* label, float v, int decimals, const char* unit);
void liveRowText(JsonObject o, const char* label, const char* v);
JsonObject liveCtrl(JsonObject o, const char* t, const char* key, const char* label);
// Adds a zone panel to o["zones"]: big value, small line below, optional on / off switch
// (switchKey nullptr = no switch). Returns the panel, e.g. for liveZoneStep().
JsonObject liveZone(JsonObject o, const char* label, float v, int decimals, const char* unit,
              const char* sub, const char* switchKey, bool on);
// Adds - / + buttons to a zone panel: command key, current value, range, step
void liveZoneStep(JsonObject z, const char* key, int v, int min, int max, int step = 1);
bool payloadOn(const char* v);   // "ON", "on", "true", "1"

#endif // CT_PLUGIN_H
