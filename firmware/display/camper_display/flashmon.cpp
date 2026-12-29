// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#include "flashmon.h"
#include "evlog.h"
#include <Arduino.h>
#include <esp_flash.h>
#include <esp_partition.h>
#include <esp_timer.h>
#include <nvs.h>
#include <spi_flash_chip_driver.h>

namespace {

struct Ev {
  uint32_t addr;
  uint32_t us;
  char     task[12];
};

// Everything the hooks touch must be in internal RAM: they run while the flash is not readable
const int RING = 64;
DRAM_ATTR Ev ring[RING];
DRAM_ATTR volatile uint32_t head = 0;
DRAM_ATTR spi_flash_chip_t drv;                 // copy of the chip driver with our two hooks
DRAM_ATTR const spi_flash_chip_t* orig = nullptr;

void IRAM_ATTR note(uint32_t addr, int64_t t0) {
  Ev& e = ring[head % RING];
  e.addr = addr;
  e.us = (uint32_t)(esp_timer_get_time() - t0);
  const char* n = pcTaskGetName(nullptr);        // in the task control block, internal RAM
  int i = 0;
  for (; i < (int)sizeof(e.task) - 1 && n[i]; i++) e.task[i] = n[i];
  e.task[i] = 0;
  head = head + 1;
}

esp_err_t IRAM_ATTR eraseSector(esp_flash_t* chip, uint32_t addr) {
  int64_t t0 = esp_timer_get_time();
  esp_err_t r = orig->erase_sector(chip, addr);
  note(addr, t0);
  return r;
}

esp_err_t IRAM_ATTR eraseBlock(esp_flash_t* chip, uint32_t addr) {
  int64_t t0 = esp_timer_get_time();
  esp_err_t r = orig->erase_block(chip, addr);
  note(addr, t0);
  return r;
}

const char* partOf(uint32_t addr) {
  static char name[17];
  strcpy(name, "?");
  esp_partition_iterator_t it = esp_partition_find(ESP_PARTITION_TYPE_ANY, ESP_PARTITION_SUBTYPE_ANY, nullptr);
  while (it) {
    const esp_partition_t* p = esp_partition_get(it);
    if (addr >= p->address && addr < p->address + p->size) {
      strlcpy(name, p->label, sizeof(name));
      break;
    }
    it = esp_partition_next(it);
  }
  esp_partition_iterator_release(it);
  return name;
}

const uint32_t WINDOW_MS = 60000;    // one report per window
const uint32_t FIRST_MS = 30000;     // the first one comes earlier
const uint32_t MANY = 6;             // erases per window that are worth an entry
const uint32_t REPEAT_MS = 600000;   // repeat the entry at most every 10 min

struct Sum {
  char part[17], task[12];
  uint32_t n, maxUs;
};
Sum sum[6];
int nSum = 0;
uint32_t tail = 0, winAt = 0, saidAt = 0;
bool first = true;

void add(const Ev& e) {
  const char* p = partOf(e.addr);
  int i = 0;
  while (i < nSum && (strcmp(sum[i].part, p) || strcmp(sum[i].task, e.task))) i++;
  if (i == nSum) {
    if (nSum == 6) return;
    nSum++;
    strlcpy(sum[i].part, p, sizeof(sum[i].part));
    strlcpy(sum[i].task, e.task, sizeof(sum[i].task));
    sum[i].n = sum[i].maxUs = 0;
  }
  sum[i].n++;
  if (e.us > sum[i].maxUs) sum[i].maxUs = e.us;
}

}  // namespace

namespace flashmon {

void begin() {
  if (orig || !esp_flash_default_chip || !esp_flash_default_chip->chip_drv) return;
  orig = esp_flash_default_chip->chip_drv;
  drv = *orig;
  drv.erase_sector = eraseSector;
  if (orig->erase_block) drv.erase_block = eraseBlock;
  esp_flash_default_chip->chip_drv = &drv;
}

void loop() {
  uint32_t h = head;
  if (h - tail > (uint32_t)RING) tail = h - RING;   // overrun: only the newest
  while (tail != h) add(ring[tail++ % RING]);
  uint32_t now = millis();
  uint32_t win = first ? FIRST_MS : WINDOW_MS;
  if (now - winAt < win) return;
  winAt = now;
  uint32_t total = 0;
  for (int i = 0; i < nSum; i++) {
    total += sum[i].n;
    Serial.printf("[flash] %u erases in %s by %s, longest %u ms\n", (unsigned)sum[i].n, sum[i].part, sum[i].task,
                  (unsigned)(sum[i].maxUs / 1000));
  }
  // the first window is always reported, it shows how long this chip takes to erase
  if (first || (total >= MANY && (!saidAt || now - saidAt > REPEAT_MS))) {
    if (!first) saidAt = now;
    if (!total) evlog::add("Flash: 0 Löschungen seit dem Start");
    nvs_stats_t st;
    if (first && nvs_get_stats(nullptr, &st) == ESP_OK && st.total_entries)
      evlog::add("Einstellungsspeicher (NVS): %u von %u Einträgen belegt", (unsigned)st.used_entries, (unsigned)st.total_entries);
    for (int i = 0; i < nSum; i++)
      evlog::add("Flash: %u Löschungen in %u s, %s, Task %s, max. %u ms", (unsigned)sum[i].n, (unsigned)(win / 1000), sum[i].part, sum[i].task,
                 (unsigned)(sum[i].maxUs / 1000));
  }
  first = false;
  nSum = 0;
}

}  // namespace flashmon
