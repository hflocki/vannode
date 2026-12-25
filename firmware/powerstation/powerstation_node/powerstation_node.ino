// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

/*
 * Powerstation Node - EcoFlow power station over Bluetooth, on an ESP32-S3
 * ==============================================================
 * Delta 2 family (made for the Delta 2 Max): values (charge level, input / output power,
 * remaining time, solar, AC, USB, 12 V, temperatures, extra batteries) and commands
 * (AC / USB / 12 V outputs, charge limits, AC charging power, energy backup) over MQTT,
 * Home Assistant discovery and the web UI - without the EcoFlow cloud.
 *
 * Core (setup/loop, WiFi, MQTT, web server, BLE) in src/core and the web page in web/ are
 * copies of firmware/_common/ble, shared with the ble-node and the battery-node
 * (tools/common/sync_common.py); the EcoFlow plugin lives in src/plugins.
 * Shared modules of all VanNode devices (sketch root, copies of firmware/_common):
 * fwcheck (upload checks), evlog (event log), safeguard (rollback, WiFi fallback), devinfo.
 */

#include "config.h"   // setup() and loop(): src/core/main.cpp
