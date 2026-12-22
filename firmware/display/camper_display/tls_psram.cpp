// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// The board package builds mbedTLS for internal RAM only. A connection needs buffers of about
// 16 kB in one piece there; with the UI, WiFi, web server and MQTT running the free RAM is in
// smaller pieces and the handshake ends with -0x7F00 (-32512, memory allocation failed).
// Falls back to internal RAM if there is no PSRAM or it is full.
#include "tls_psram.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <mbedtls/platform.h>

static void* tlsCalloc(size_t n, size_t size) {
  void* p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  return p ? p : heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

// heap_caps_free() takes blocks of both kinds, also those mbedTLS got before the switch
static void tlsFree(void* p) { heap_caps_free(p); }

void tlsUsePsram() {
  if (!psramFound()) return;
  if (mbedtls_platform_set_calloc_free(tlsCalloc, tlsFree) != 0) Serial.println("[boot] TLS memory stays in internal RAM");
}
