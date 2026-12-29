// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Shared source of the BLE nodes – edit only in firmware/_common/ble, then run
// tools/common/sync_common.py (copies it into firmware/ble, firmware/battery and firmware/powerstation).

#ifndef CT_BLE_H
#define CT_BLE_H

#include <Arduino.h>
#include <ArduinoJson.h>
#include "../../config.h"

// Shared Bluetooth LE: one NimBLE stack, one passive scan for all plugins.
// Every advertisement is handed to the enabled plugins (Plugin::onAdvertisement) and
// remembered in a "nearby" list for picking device addresses in the web UI.

// Default BLE security (bonding, no forced MITM, secure connections). BleLink switches
// MITM on only while pairing with a PIN and restores these values afterwards.
#define BLE_SEC_BOND true
#define BLE_SEC_MITM false
#define BLE_SEC_SC   true

void bleInit();            // Only called when an enabled plugin uses BLE
void bleLoop();
bool bleActive();

// NimBLE cannot scan and initiate a connection at the same time: connecting plugins
// pause the scan while they connect (counted, every pause needs a resume)
void bleScanPause();
void bleScanResume();
// Web upload (firmware, page, language file): true on every chunk pauses the scan so WiFi gets
// the radio, false at the end resumes it. Without a chunk for BLE_UPLOAD_HOLD_MS the scan
// resumes by itself. Safe to call from the web server task.
void bleUploadHold(bool on);
// Connected links (+1 / -1): while at least one is up the scan runs with the smaller
// window BLE_SCAN_WINDOW_LINKED, so the radio has more time for the connections and WiFi
void bleLinkCount(int delta);

// Only one connection attempt at a time (owner = any unique pointer)
bool bleConnectLock(const void* owner);
void bleConnectUnlock(const void* owner);

// Address type (public / random) as seen in the scan; false if the device was not seen yet
bool bleFindAddrType(const char* mac, uint8_t* type);
// Last RSSI of an advertisement of this device (0 = not seen)
int bleLastRssi(const char* mac);

uint32_t bleAdvCount();
bool bleScanning();

// Nearby devices for the web UI (address, name, rssi, company ID, UUID, matching plugins)
void bleFillSeenList(JsonArray arr);
void blePrintSeenList();

#endif // CT_BLE_H
