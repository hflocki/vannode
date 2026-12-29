// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <math.h>
#include <stddef.h>

// Sum over several gas bottles. Plain C++ without Arduino types, can be tested on the host.
namespace gascalc {

// Capacity of a bottle from its content and level: the kg value has one decimal, so the result
// is moved to the next common bottle size when it is close to one. NAN if the level is too low.
inline float capacity(float kg, float pct) {
  if (isnan(kg) || isnan(pct) || pct < 5 || kg <= 0) return NAN;
  float c = kg * 100.0f / pct;
  const float sizes[] = {5, 6, 11, 14, 33};
  for (float s : sizes) if (fabsf(c - s) <= s * 0.07f) return s;
  return roundf(c * 10) / 10;
}

struct Item { float pct, kg, cap; bool live; };
struct Total { int n = 0, live = 0; float pct = NAN, kg = NAN, cap = NAN; };

// Percent of the whole capacity (not the mean of the percentages: 5 kg and 11 kg bottles differ).
// Only bottles with current values count; if there is none, the last values of all are used.
inline Total total(const Item* it, size_t n) {
  Total t;
  t.n = (int)n;
  for (size_t i = 0; i < n; i++) if (it[i].live) t.live++;
  float kg = 0, cap = 0, pct = 0;
  int used = 0;
  bool weighed = true;
  for (size_t i = 0; i < n; i++) {
    if ((t.live && !it[i].live) || isnan(it[i].pct)) continue;
    used++;
    pct += it[i].pct;
    if (isnan(it[i].kg) || isnan(it[i].cap)) { weighed = false; continue; }
    kg += it[i].kg;
    cap += it[i].cap;
  }
  if (!used) return t;
  if (weighed && cap > 0) {
    t.kg = kg;
    t.cap = cap;
    t.pct = fminf(100.0f, kg * 100.0f / cap);
  } else t.pct = pct / used;
  return t;
}

}  // namespace gascalc
