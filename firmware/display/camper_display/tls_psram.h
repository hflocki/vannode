// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once

// Memory of mbedTLS (HTTPS: GitHub, weather, Pushover, router) in PSRAM instead of internal RAM.
// Call once at the start of setup(), before WiFi and any TLS connection.
void tlsUsePsram();
