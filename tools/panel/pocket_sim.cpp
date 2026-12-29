// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Draws the pages of the pocket-node on a PC: the drawing code of pocket.ino (cut out by
// pocket.py as pocket_cut.h), sample values and M5GFX with a sprite instead of the screen.
// Usage: pocket_sim <folder>, writes <page>.ppm (320 x 240)
#define LGFX_LINUX_FB
#include <M5GFX.h>
#include "Arduino.h"

// ---- stand-ins for the hardware and network parts the pages ask ----
struct SimCanvas : lgfx::LGFX_Sprite {   // takes the String class of the Arduino core
  explicit SimCanvas(void*) {}
  using lgfx::LGFX_Sprite::drawString;
  using lgfx::LGFX_Sprite::textWidth;
  size_t drawString(const String& s, int x, int y) { return lgfx::LGFX_Sprite::drawString(s.c_str(), x, y); }
  int textWidth(const String& s) { return lgfx::LGFX_Sprite::textWidth(s.c_str()); }
  void pushSprite(int, int) {}
};
#define M5Canvas SimCanvas
namespace m5 { struct Power_Class { enum is_charging_t { is_discharging, is_charging }; }; }
struct {
  int Display = 0;
  struct {
    int getBatteryLevel() { return 81; }
    m5::Power_Class::is_charging_t isCharging() { return m5::Power_Class::is_discharging; }
  } Power;
} M5;
enum { WL_CONNECTED = 3 };
struct Ip { String toString() { return "192.168.1.31"; } };
struct { int status() { return WL_CONNECTED; } int RSSI() { return -58; } Ip localIP() { return {}; } Ip softAPIP() { return {}; } } WiFi;
struct WiFiClient {};
struct PubSubClient { explicit PubSubClient(WiFiClient&) {} bool connected() { return true; } };
namespace mqttfb { const char* host() { return "192.168.1.1"; } bool active() { return false; } }
#define RTC_DATA_ATTR
uint32_t millis() { return 93600000UL; }
void delay(uint32_t) {}
size_t strlcpy_(char* d, const char* s, size_t n) {
    size_t l = strlen(s);
    if (n) { size_t c = l < n - 1 ? l : n - 1; memcpy(d, s, c); d[c] = 0; }
    return l;
}

// newlib has these, glibc does not
extern "C" char* utoa(unsigned v, char* s, int base) {
    char t[34];
    int n = 0;
    do { t[n++] = "0123456789abcdefghijklmnopqrstuvwxyz"[v % base]; v /= base; } while (v);
    for (int i = 0; i < n; i++) s[i] = t[n - 1 - i];
    s[n] = 0;
    return s;
}
extern "C" char* itoa(int v, char* s, int base) {
    if (v < 0 && base == 10) { *s = '-'; utoa(0u - (unsigned)v, s + 1, base); return s; }
    return utoa((unsigned)v, s, base);
}

#include "pocket_cut.h"

static void save(const std::string& file) {
  FILE* f = fopen(file.c_str(), "wb");
  fprintf(f, "P6\n320 240\n255\n");
  for (int y = 0; y < 240; y++)
    for (int x = 0; x < 320; x++) {
      auto c = canvas.readPixelRGB(x, y);
      fputc(c.r, f); fputc(c.g, f); fputc(c.b, f);
    }
  fclose(f);
}

static void addTemp(int i, const char* name, float t) {
  strlcpy(temps[i].name, name, sizeof(temps[i].name));
  temps[i].t = t;
  temps[i].alarm = 0;
}

int main(int, char** argv) {
  canvas.setColorDepth(16);
  canvas.createSprite(320, 240);
  waterPercent = 68; waterLiters = 68; waterOnline = waterStatusKnown = true;
  gasPercent = 57; gasLiters = 6.3f; gasBattery = 88; gasOnline = gasStatusKnown = true;
  tempCount = 3; tempOnline = tempStatusKnown = true;
  addTemp(0, "Kuehlschrank", 5.1f); addTemp(1, "Gefrierfach", -17.9f); addTemp(2, "Innenraum", 18.2f);
  pitch = 1.2f; roll = -0.4f; havePitch = haveRoll = true; levelOnline = levelStatusKnown = true;
  isLevelState = 0; lastPitchMs = lastRollMs = millis();
  const float w[4] = {0, 1.4f, 6.8f, 8.2f};
  memcpy(wedge, w, sizeof(wedge));
  const std::pair<PageId, const char*> pages[] = {{PAGE_WATER, "water"}, {PAGE_GAS, "gas"}, {PAGE_LEVEL, "level"}, {PAGE_TEMP1, "temp"}};
  for (auto& p : pages) {
    for (int i = 0; i < PAGE_COUNT; i++) if (PAGES[i] == p.first) page_index = i;
    canvas.fillSprite(COL_BG);
    switch (p.first) {
      case PAGE_WATER: drawPageWater(); break;
      case PAGE_GAS:   drawPageGas(); break;
      case PAGE_LEVEL: drawPageLevel(); break;
      default:         drawPageTemp(0); break;
    }
    drawFooter();
    save(std::string(argv[1]) + "/" + p.second + ".ppm");
  }
}
