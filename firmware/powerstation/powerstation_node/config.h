// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>

// Optional personal overrides, not in git (see config_local.h.example). Everything defined there
// wins over the defaults in this file, e.g. own passwords, WiFi / MQTT or a different plugin set.
#if __has_include("config_local.h")
#include "config_local.h"
#endif

// ============================================================
// >>> PLUGINS - device types in the firmware <<<
// ------------------------------------------------------------
// EcoFlow power stations of the Delta 2 family (made for the Delta 2 Max) over Bluetooth.
// The power station is added in the web UI (Geräte, "+ Gerät hinzufügen"). It keeps a BLE
// connection; only one connection to the power station is possible at a time, so the
// EcoFlow app has to stay closed (or use "Bluetooth für App freigeben").
// Shares the core in firmware/_common/ble with the ble-node and the battery-node.
// ============================================================
#ifndef PLUGIN_ECOFLOW
#define PLUGIN_ECOFLOW        1
#endif

// Max. simultaneous BLE connections (NimBLE default CONFIG_BT_NIMBLE_MAX_CONNECTIONS = 3)
#ifndef MAX_BLE_LINKS
#define MAX_BLE_LINKS         3
#endif
// Max. devices (power stations) in total
#ifndef MAX_PLUGINS
#define MAX_PLUGINS           3
#endif

#if MAX_BLE_LINKS > 3
#error "MAX_BLE_LINKS: NimBLE allows 3 connections by default"
#endif

// Derived switches (do not edit): which code parts of the shared core are compiled.
#define CT_BLE_PASSIVE  0
#define CT_GAS          0
#define CT_BMS          0
#define CT_BLE_LINKS    PLUGIN_ECOFLOW
#define CT_USE_BLE      ((CT_BLE_PASSIVE + CT_BLE_LINKS) > 0)
#define CT_PLUGIN_COUNT (CT_BLE_PASSIVE + CT_BLE_LINKS)

#if CT_PLUGIN_COUNT == 0
#warning "No device type selected in config.h - the device only offers WiFi, MQTT and the web UI"
#endif

// ============================================================
// GENERAL CONSTANTS
// ============================================================
// Language of the web page: "de" (default) or "en". Set it in config_local.h before the
// first flash; the browser then shows the page in that language (vannode-i18n.js).
#ifndef UI_LANG
#define UI_LANG               "de"
#endif
#define FW_VERSION            "0.8.0"
#define FW_DEVICE             "powerstation"   // device id in the firmware marker (fwcheck.h); up to 0.7.0 "ecoflow",
                                          // so devices with 0.7.0 or older need one upload over USB / Arduino IDE
#define NODE_TITLE            "Powerstation Node" // web page without index.html.gz, Home Assistant model, serial
#define NODE_DIR              "powerstation"   // repo folder (about card)
#define NODE_RENAMED_FROM     "ecoflow"   // default names up to 0.7.0 (camper/ecoflow, ecoflow-node), moved to:
#define NODE_RENAMED_TO       "powerstation"   // camper/powerstation, powerstation-node (settings.cpp)

// Network upload from the Arduino IDE (port in the IDE, password DEFAULT_OTA_PASSWORD).
// 0 = off, updates then only through the web UI (with login, if set).
#ifndef ENABLE_ARDUINO_OTA
#define ENABLE_ARDUINO_OTA    1
#endif

#ifndef DEFAULT_NODE_NAME
#define DEFAULT_NODE_NAME     "powerstation-node"      // Node name (web UI, MQTT tab): host name, Home Assistant
#endif                                            // device and web UI title
#ifndef DEFAULT_AP_SSID
#define DEFAULT_AP_SSID       "Powerstation-Node"          // Base name; "-XXXXXX" (last 3 MAC bytes) is appended
#endif
#ifndef DEFAULT_AP_PASSWORD
#define DEFAULT_AP_PASSWORD   "powerstation1234"   // Test placeholder (min. 8 characters) - change in the web UI
#endif
#ifndef DEFAULT_OTA_PASSWORD
#define DEFAULT_OTA_PASSWORD  "powerstation1234"   // Test placeholder - change before the first flash
#endif
#ifndef DEFAULT_MQTT_SERVER
#define DEFAULT_MQTT_SERVER   ""                 // Set in the web UI
#endif
#ifndef DEFAULT_MQTT_PORT
#define DEFAULT_MQTT_PORT     1883
#endif

// ---- Factory defaults for WiFi / MQTT / web login -----------------------
// Used only while nothing is stored on the device yet: first boot, after "factory
// reset" in the web UI or after flashing with "Erase All Flash". Put your own values
// into config_local.h, then a freshly flashed device connects right away.
#ifndef DEFAULT_WIFI_SSID
#define DEFAULT_WIFI_SSID       ""
#endif
#ifndef DEFAULT_WIFI_PASSWORD
#define DEFAULT_WIFI_PASSWORD   ""
#endif
#ifndef DEFAULT_MQTT_USER
#define DEFAULT_MQTT_USER       ""
#endif
#ifndef DEFAULT_MQTT_PASSWORD
#define DEFAULT_MQTT_PASSWORD   ""
#endif
#ifndef DEFAULT_WEB_USER
#define DEFAULT_WEB_USER        "admin"      // login is always on; empty input keeps the stored value
#endif
#ifndef DEFAULT_WEB_PASSWORD
#define DEFAULT_WEB_PASSWORD    "admin"
#endif
// Topics: <prefix>/<plugin>/<value>, commands <prefix>/cmd/<plugin>/<value>/set,
// <prefix>/status, <prefix>/info (docs/TOPICS.md). The Home Assistant node ID is derived
// from it ("camper/powerstation" -> "camper_ecoflow"), so two nodes need two prefixes.
#ifndef DEFAULT_MQTT_PREFIX
#define DEFAULT_MQTT_PREFIX   "camper/powerstation"
#endif

// WiFi TX power in 0.25 dBm steps: 70 = 17.5 dBm (factory default, selectable in the web UI).
// If the connection keeps dropping, try 8.5 dBm (34) first.
#ifndef DEFAULT_TX_POWER
#define DEFAULT_TX_POWER      70
#endif

// Own access point while connected to the WiFi (web UI, tab "WLAN"):
//   true  = AP always on (reachable at 192.168.4.1 at any time)
//   false = AP only as fallback when the WiFi is not reachable (more stable STA connection)
#ifndef DEFAULT_AP_ALWAYS
#define DEFAULT_AP_ALWAYS     true
#endif
#ifndef AP_FALLBACK_MS
#define AP_FALLBACK_MS        60000  // AP-only-as-fallback: start the AP after 60 s without WiFi
#endif

#ifndef MQTT_PUB_CACHE
#define MQTT_PUB_CACHE        256    // Remembered plugin topics (skip unchanged values between periodic publishes)
#endif
#ifndef MQTT_CORE_MS
#define MQTT_CORE_MS          30000  // Device status / WiFi RSSI publish interval
#endif
#ifndef WS_UPDATE_MS
#define WS_UPDATE_MS          1000   // Web UI live update interval
#endif

#ifndef CONFIG_FILE
#define CONFIG_FILE           "/config.json"
#endif

// ============================================================
// BLUETOOTH (shared by all BLE plugins)
// ============================================================
// Passive scan duty cycle (units of 0.625 ms). Window < interval leaves airtime for WiFi.
// Safe start: this many power-on / crash starts in a row, each ending before the
// window is over, start the node with all devices switched off (web UI stays usable)
#ifndef SAFE_START_BOOTS
#define SAFE_START_BOOTS      3
#endif
#ifndef SAFE_START_WINDOW_MS
#define SAFE_START_WINDOW_MS  30000
#endif
// Event log entry when the largest free heap block drops below this (bytes)
#ifndef HEAP_LOW_WARN
#define HEAP_LOW_WARN         16000
#endif

#ifndef BLE_SCAN_INTERVAL
#define BLE_SCAN_INTERVAL     160    // 100 ms
#endif
#ifndef BLE_SCAN_WINDOW
#define BLE_SCAN_WINDOW       80     // 50 ms (50 % duty cycle)
#endif
#ifndef BLE_SCAN_WINDOW_LINKED
#define BLE_SCAN_WINDOW_LINKED 32    // 20 ms (20 %) while a device connection is up
#endif
#ifndef BLE_MAX_SEEN
#define BLE_MAX_SEEN          30     // Devices kept in the "nearby" list of the web UI
#endif
#ifndef BLE_SEEN_TIMEOUT_MS
#define BLE_SEEN_TIMEOUT_MS   120000 // Drop devices from that list after 2 min silence
#endif
#ifndef BLE_RAW_MAX
#define BLE_RAW_MAX           32     // Max. bytes kept for the raw data view
#endif
// Connecting plugins (power station)
#ifndef BLE_CONNECT_TIMEOUT
#define BLE_CONNECT_TIMEOUT   4000   // Connection attempt timeout in ms (non-blocking)
#endif
#ifndef BLE_RETRY_MS
#define BLE_RETRY_MS          10000  // Wait between connection attempts
#endif
// Clock (NTP over WiFi)
#ifndef NTP_SERVER
#define NTP_SERVER            "pool.ntp.org"
#endif
#ifndef TIME_ZONE
#define TIME_ZONE             "CET-1CEST,M3.5.0,M10.5.0/3"   // POSIX TZ: Central Europe
#endif
#ifndef BLE_PAIR_PAUSE_MS
#define BLE_PAIR_PAUSE_MS     300000 // Pause after all pairing variants failed (other devices keep running)
#endif
#ifndef BLE_RETRY_MAX_MS
#define BLE_RETRY_MAX_MS      60000  // Back-off limit while the device is out of range
#endif
#ifndef BLE_RELEASE_MS
#define BLE_RELEASE_MS        (30UL * 60UL * 1000UL) // "Release for the app" ends after 30 min (0 = never)
#endif

// ============================================================
// PLUGIN: ECOFLOW
// ------------------------------------------------------------
// Protocol from rabits/ha-ef-ble (Apache-2.0) and lollokara/ESP32-Ecoflow-BLE (GPL-3.0),
// see src/plugins/ecoflow_proto.h. The power station sends its values by itself.
// ============================================================
#ifndef EF_STEP_TIMEOUT_MS
#define EF_STEP_TIMEOUT_MS    8000   // Wait for each answer of the login
#endif
#ifndef EF_SILENCE_MS
#define EF_SILENCE_MS         30000  // Logged in but no data for that long: reconnect
#endif
#ifndef EF_STALE_MS
#define EF_STALE_MS           60000  // Values older than this count as unavailable
#endif
#ifndef EF_PUBLISH_MS
#define EF_PUBLISH_MS         5000   // Changed values go to MQTT at most this often
#endif
#ifndef EF_AUTH_TRIES
#define EF_AUTH_TRIES         3      // Refused logins in a row before the node stops trying
#endif

// ============================================================
// STATUS LED (optional RGB LED, WS2812)
// ESP32-S3 DevKitC-1: RGB LED on GPIO48 (some boards: GPIO38) - set STATUS_LED_PIN in
// config_local.h. -1 = no LED (default).
//   green  = every switched-on device delivers values
//   yellow = at least one device missing / no data
//   red    = no WiFi or no MQTT connection (blinking)
//   blue   = no device set up yet
// ============================================================
#ifndef STATUS_LED_PIN
#define STATUS_LED_PIN        -1
#endif
#ifndef STATUS_LED_BRIGHTNESS
#define STATUS_LED_BRIGHTNESS 24     // 0-255, kept low so it does not light up the camper at night
#endif

// ============================================================
// CORE CONFIGURATION (stored in /config.json; plugin settings live in the plugins)
// ============================================================
struct AppConfig {
    char wifi_ssid[64];
    char wifi_pass[64];
    char ap_ssid[32];
    char ap_pass[32];
    int8_t wifi_tx_power;  // TX power in 0.25 dBm steps (see TX_POWER_OPTIONS)
    bool ap_always;        // true = own AP stays on while connected, false = fallback only
    bool debug;            // web UI shows the debug tab (node status, device logs)
    uint8_t led_brightness; // status LED 0-255, 0 = off (factory default STATUS_LED_BRIGHTNESS)

    char mqtt_server[64];
    uint16_t mqtt_port;
    char mqtt_fb[72];      // fallback broker "host[:port]", empty = off (mqttfb.h)
    char mqtt_user[32];
    char mqtt_pass[32];
    char mqtt_prefix[32];

    char web_user[32];     // Web UI login, always on (factory login admin / admin)
    char web_pass[32];

    char node_name[24];    // "powerstation-node" ...: host name, HA device, web UI title
};

// Device wide runtime values (WiFi diagnosis)
struct CoreData {
    int rssi;              // WiFi signal strength (written by wifi_manager)
    uint32_t wifi_drops;   // WiFi disconnects since boot
    char wifi_reason[32];  // Reason of the last WiFi disconnect
};

extern AppConfig config;
extern CoreData coreData;

#endif // CONFIG_H
