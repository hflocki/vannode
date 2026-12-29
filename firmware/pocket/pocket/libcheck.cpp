// SPDX-License-Identifier: GPL-3.0-only
// Build check: board package and libraries in the versions VanNode is built with
// (docs/ARDUINO.md, .github/workflows/build.yml). A wrong version (e.g. the newest one the
// Arduino library manager picks, or a fork with the same name) then stops the build with a
// clear message instead of unclear compiler errors somewhere in the code.
//
// Only libraries this sketch actually uses are checked: the Arduino IDE adds the include path
// of a library only when the sketch includes it, so __has_include() is false for all others.
// The file holds no code; the firmware does not change.

#include <Arduino.h>

#define VN_LC_STR2(x) #x
#define VN_LC_STR(x) VN_LC_STR2(x)
#define VN_LC_VAL(a, b, c) (((a) << 16) | ((b) << 8) | (c))

// ---- Board package -------------------------------------------------------
#if defined(ESP32)
#include <esp_arduino_version.h>
#if ESP_ARDUINO_VERSION_MAJOR != 3 || ESP_ARDUINO_VERSION_MINOR < 3
#pragma message("Installed board package esp32: " VN_LC_STR(ESP_ARDUINO_VERSION_MAJOR) "." VN_LC_STR(ESP_ARDUINO_VERSION_MINOR) "." VN_LC_STR(ESP_ARDUINO_VERSION_PATCH))
#error "Board package esp32 (Espressif Systems) 3.3.x needed, see docs/ARDUINO.md"
#endif
#elif defined(ESP8266)
#include <core_version.h>
// 0 = unknown (core installed from git), not checked
#if defined(ARDUINO_ESP8266_MAJOR) && ARDUINO_ESP8266_MAJOR != 0 && ARDUINO_ESP8266_MAJOR != 3
#error "Board package esp8266 (ESP8266 Community) 3.1.x needed, see docs/ARDUINO.md"
#endif
#endif

// ---- ArduinoJson (Benoit Blanchon) 7.x --------------------------------------
#if __has_include(<ArduinoJson.h>)
#include <ArduinoJson.h>
#if ARDUINOJSON_VERSION_MAJOR != 7
#pragma message("Installed ArduinoJson: " VN_LC_STR(ARDUINOJSON_VERSION_MAJOR) "." VN_LC_STR(ARDUINOJSON_VERSION_MINOR) "." VN_LC_STR(ARDUINOJSON_VERSION_REVISION))
#error "ArduinoJson 7.x needed (Library Manager: ArduinoJson by Benoit Blanchon, version 7.4.2)"
#endif
#endif

// ---- ESP Async WebServer (ESP32Async) 3.12 or newer 3.x -----------------------
#if __has_include(<ESPAsyncWebServer.h>)
#if !__has_include(<AsyncWebServerVersion.h>)
#error "ESP Async WebServer by ESP32Async 3.12.1 needed (an old version or the one by me-no-dev is installed)"
#else
#include <AsyncWebServerVersion.h>
#if ASYNCWEBSERVER_VERSION_MAJOR != 3 || ASYNCWEBSERVER_VERSION_MINOR < 12
#pragma message("Installed ESP Async WebServer: " ASYNCWEBSERVER_VERSION)
#error "ESP Async WebServer by ESP32Async 3.12.1 (or newer 3.x) needed"
#endif
#endif
#endif

// ---- Async TCP (ESP32Async) 3.5 or newer 3.x, only ESP32 --------------------------
#if defined(ESP32) && __has_include(<AsyncTCP.h>)
#if !__has_include(<AsyncTCPVersion.h>)
#error "Async TCP by ESP32Async 3.5.0 needed (an old version or the one by me-no-dev is installed)"
#else
#include <AsyncTCPVersion.h>
#if ASYNCTCP_VERSION_MAJOR != 3 || ASYNCTCP_VERSION_MINOR < 5
#pragma message("Installed Async TCP: " ASYNCTCP_VERSION)
#error "Async TCP by ESP32Async 3.5.0 (or newer 3.x) needed"
#endif
#endif
#endif

// ---- NimBLE-Arduino (h2zero) 2.x ---------------------------------------------
#if __has_include(<NimBLEDevice.h>)
#if !__has_include(<NimBLECppVersion.h>)
#error "NimBLE-Arduino 2.x needed (version 2.5.1), 1.x is installed"
#else
#include <NimBLECppVersion.h>
#if NIMBLE_CPP_VERSION_MAJOR != 2
#pragma message("Installed NimBLE-Arduino: " VN_LC_STR(NIMBLE_CPP_VERSION_MAJOR) "." VN_LC_STR(NIMBLE_CPP_VERSION_MINOR) "." VN_LC_STR(NIMBLE_CPP_VERSION_PATCH))
#error "NimBLE-Arduino 2.x needed (version 2.5.1)"
#endif
#endif
#endif

// ---- M5Unified (M5Stack) 0.2.27 or newer 0.2.x ----------------------------------
#if __has_include(<M5Unified.h>) && __has_include(<gitTagVersion.h>)
#include <gitTagVersion.h>
#if defined(M5UNIFIED_VERSION_MAJOR) && \
    (VN_LC_VAL(M5UNIFIED_VERSION_MAJOR, M5UNIFIED_VERSION_MINOR, M5UNIFIED_VERSION_PATCH) < VN_LC_VAL(0, 2, 27) || \
     VN_LC_VAL(M5UNIFIED_VERSION_MAJOR, M5UNIFIED_VERSION_MINOR, M5UNIFIED_VERSION_PATCH) >= VN_LC_VAL(0, 3, 0))
#pragma message("Installed M5Unified: " VN_LC_STR(M5UNIFIED_VERSION_MAJOR) "." VN_LC_STR(M5UNIFIED_VERSION_MINOR) "." VN_LC_STR(M5UNIFIED_VERSION_PATCH))
#error "M5Unified 0.2.27 (or newer 0.2.x) needed"
#endif
#endif
