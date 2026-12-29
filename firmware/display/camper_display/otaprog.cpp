// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "otaprog.h"
#include <Arduino.h>

namespace otaprog {
namespace {
volatile int pct = -1;
volatile uint32_t at = 0;            // last sign of life
const uint32_t STALE_MS = 60000;
}

void set(int p) {
  at = millis();
  pct = p;
}

int get() {
  int p = pct;
  uint32_t t = at;
  if (p >= 0 && (int32_t)(millis() - t) > (int32_t)STALE_MS) return -1;
  return p;
}

}  // namespace otaprog
