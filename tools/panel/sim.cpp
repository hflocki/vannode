// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
// Draws pages of the display panel (firmware/display/camper_display/ui.cpp, LVGL) on a PC with
// sample data and writes them as PPM pictures. Built and run by panel.py.
//   sim <values file> <page or -> <out.ppm>
// Values file: "key=value" lines: keys of datastore.cpp (dpKey), home (tiles), wx_code, wx_gust.
#include <Arduino.h>
static uint8_t certStub[1];
#include "weather.cpp"   // for its private data (wx::cur)

#include "alerts.h"
#include "bledev.h"
#include "broker.h"
#include "datastore.h"
#include "depart.h"
#include "display_hw.h"
#include "history.h"
#include "lvgl_check.h"
#include "mqtt_client.h"
#include "mqttfb.h"
#include "netdev.h"
#include "otaprog.h"
#include "router.h"
#include "rules.h"
#include "safeguard.h"
#include "sensors.h"
#include "tailscale.h"
#include "ui.h"
#include <fstream>
#include <map>
#include <string>

HardwareSerial Serial;
EspClass ESP;
static uint32_t now_ = 1000;
static time_t clock_ = 1793173200;   // 28.10.2026 08:40, always the same picture
extern "C" time_t time(time_t* t) { if (t) *t = clock_; return clock_; }
uint32_t millis() { return now_; }
void delay(uint32_t ms) { now_ += ms; }
long random(long a, long) { return 0 * a; }
bool getLocalTime(struct tm* t, uint32_t) { time_t c = clock_; *t = *localtime(&c); return true; }
void configTzTime(const char*, const char*, const char*, const char*) {}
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

// ---- parts of the firmware the picture does not need
namespace mqttc {
bool connected() { return true; }
void resubscribe() {}
void publishSelfState() {}
bool publishTo(const String&, const String&) { return true; }
bool publishRetained(const String&, const String&) { return true; }
}
namespace cmd {
bool heater(const String& k, const String& v) { printf("heater %s = %s\n", k.c_str(), v.c_str()); return true; }
bool fan(const String&, const String&) { return true; }
bool heki(const String&, const String&, uint8_t) { return true; }
bool level(const String&) { return true; }
bool tile(size_t, const String&) { return true; }
bool light(size_t, const String&, const String&) { return true; }
}
namespace disp {
void setBrightness(uint8_t) {}
void wake() {}
void sleep() {}
bool isAwake() { return true; }
void setNight(uint8_t) {}
bool nightActive() { return false; }
bool touchOk() { return true; }
}
namespace wifimgr {
bool apActive() { return false; }
bool staConnected() { return true; }
String apSsid() { return "Display-Node"; }
String ipString() { return "192.168.1.17"; }
int rssi() { return -52; }
bool timeValid() { return true; }
bool staticIpValid(const String&, const String&, const String&, String&) { return true; }
bool dhcpFallback() { return false; }
}
namespace ts {
String ip() { return ""; }
String name() { return ""; }
bool needsLogin() { return false; }
void json(JsonObject) {}
void forget() {}
}
namespace rutos {
bool enabled() { return false; }
bool online() { return false; }
bool gpsActive() { return false; }
String warnings() { return ""; }
bool command(const String&, const String&) { return true; }
bool sample = false;   // --set router=1: page with example values
Brief brief() {
    Brief b;
    if (!sample) return b;
    b.on = b.ok = true;
    b.head = "Telekom \xC2\xB7 DE";
    b.sub = "LTE B20 \xC2\xB7 RSRP -95 dBm \xC2\xB7 SIM 1 \xC2\xB7 Internet";
    b.wans = "wan: offline\nmob1s1a1: online";
    b.info = "SIM 1: 3.20 GB / 10.00 GB (32 %)\nHeute 410 MB, Monat 6.10 GB\nGeparkt 24.12. 18:05 \xC2\xB7 Beispielort";
    b.aim = 252;
    b.n = 48;
    for (int i = 0; i < b.n; i++) b.sig[i] = -108 + (i < 30 ? i / 2 : 30 - i / 2) + (i * 7 % 3);
    b.best = -90;
    b.rsrp = b.sig[b.n - 1];
    return b;
}
}
namespace sso { bool enabled() { return false; } }
namespace cerbo { bool active() { return false; } }
namespace otaprog { int get() { return -1; } void set(int) {} }
namespace mqttfb { bool active() { return false; } bool configured() { return false; } const char* host() { return ""; } }
namespace broker { bool running() { return false; } String summary() { return ""; } }
namespace rt { bool fresh() { return true; } int bars() { return 4; } String type() { return "LTE"; } }
namespace guard { bool onProbation() { return false; } String status() { return ""; } void plannedRestart() {} }

namespace wx {
static void sample() {
    cur.valid = true;
    cur.at = clock_;
    cur.temp = 13.2f; cur.feels = 11.4f; cur.hum = 71; cur.wind = 14; cur.gust = 26; cur.dir = 250; cur.code = 2; cur.day = true;
    cur.rainNext = 0.2f; cur.popNext = 35;
    const int c[DAYS] = {2, 63, 3, 0};
    const float hi[DAYS] = {14, 12, 13, 16}, lo[DAYS] = {7, 6, 5, 6}, r[DAYS] = {0.8f, 6.4f, 0.4f, 0}, p[DAYS] = {40, 90, 25, 5}, g[DAYS] = {28, 38, 30, 22};
    for (int i = 0; i < DAYS; i++) { cur.dCode[i] = c[i]; cur.tMax[i] = hi[i]; cur.tMin[i] = lo[i]; cur.rainSum[i] = r[i]; cur.popMax[i] = p[i]; cur.gustMax[i] = g[i]; }
    struct tm t = *localtime(&clock_);
    t.tm_min = 14; t.tm_hour = 7; cur.sunrise = mktime(&t);
    t.tm_min = 46; t.tm_hour = 18; cur.sunset = mktime(&t);
    lastStatus = "Stand 08:30";
}
}

static uint16_t fb[LCD_WIDTH * LCD_HEIGHT], buf[LCD_WIDTH * LCD_HEIGHT];
static void flush(lv_display_t* d, const lv_area_t* a, uint8_t* px) {
    const uint16_t* s = (const uint16_t*)px;
    for (int y = a->y1; y <= a->y2; y++)
        for (int x = a->x1; x <= a->x2; x++) fb[y * LCD_WIDTH + x] = *s++;
    lv_display_flush_ready(d);
}

// --set scroll=<px>: lower part of a page that is higher than the screen
static void scrollAll(lv_obj_t* o, int px) {
    if (lv_obj_get_scroll_bottom(o) > 0 && lv_obj_is_visible(o)) lv_obj_scroll_by_bounded(o, 0, -px, LV_ANIM_OFF);
    for (uint32_t i = 0; i < lv_obj_get_child_count(o); i++) scrollAll(lv_obj_get_child(o, i), px);
}

// --set tap=<x>,<y>,<ms>[;...]: finger down at x/y for so long, after the scrolling
static int tapX = 0, tapY = 0;
static bool tapDown = false;
static void touch(lv_indev_t*, lv_indev_data_t* d) {
    d->point.x = tapX;
    d->point.y = tapY;
    d->state = tapDown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    setenv("TZ", "CET-1CEST,M3.5.0,M10.5.0/3", 1);
    tzset();
    cfg::load();
    settings.wxOn = true;
    settings.wxName = "Beispielort";
    settings.wxLat = "50.0";
    settings.wxLon = "10.0";
    std::map<std::string, std::string> v;
    std::ifstream in(argv[1]);
    for (std::string l; std::getline(in, l);) {
        size_t e = l.find('=');
        if (l.empty() || l[0] == '#' || e == std::string::npos) continue;
        v[l.substr(0, e)] = l.substr(e + 1);
    }
    if (v.count("heater_src")) { settings.heaterSrc = atoi(v["heater_src"].c_str()); v.erase("heater_src"); }   // 2 = Alde
    int scroll = v.count("scroll") ? atoi(v["scroll"].c_str()) : 0;
    v.erase("scroll");
    std::string taps = v.count("tap") ? v["tap"] : "";
    v.erase("tap");
    if (v.count("router")) { rutos::sample = settings.builtin[BP_ROUTER] = true; v.erase("router"); }
    if (v.count("home")) settings.ovTiles = v["home"].c_str();
    lv_init();
    lv_tick_set_cb([]() -> uint32_t { return now_; });
    lv_display_t* d = lv_display_create(LCD_WIDTH, LCD_HEIGHT);
    lv_display_set_flush_cb(d, flush);
    lv_display_set_buffers(d, buf, nullptr, sizeof(buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_indev_t* indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, touch);
    store::begin();
    store::rebuildTopics();
    wx::sample();
    if (v.count("wx_code")) wx::cur.code = wx::cur.dCode[0] = atoi(v["wx_code"].c_str());
    if (v.count("wx_gust")) wx::cur.gust = wx::cur.gustMax[0] = atof(v["wx_gust"].c_str());
    ui::begin();
    int unknown = 0;
    for (int pass = 0; pass < 2; pass++)
        for (auto& kv : v) {
            bool hit = false;
            for (int i = 0; i < DP_COUNT; i++)
                if (kv.first == store::dpKey((DpId)i)) {
                    String t = store::dpTopic((DpId)i);
                    hit = true;
                    if (t.length()) store::onMessage(t.c_str(), kv.second.c_str(), kv.second.size());
                }
            if (!hit && kv.first != "home" && kv.first.compare(0, 3, "wx_") && !pass) { fprintf(stderr, "unknown key %s\n", kv.first.c_str()); unknown++; }
        }
    auto run = [&](int ms) { for (int i = 0; i < ms; i += 20) { now_ += 20; ui::loop(); lv_timer_handler(); } };
    run(1500);
    if (strncmp(argv[2], "home", 5) == 0) argv[2] = (char*)"0";
    if (strcmp(argv[2], "-") != 0) { ui::showPageByName(argv[2]); run(2500); }
    store::markAllDirty();
    run(1500);
    if (scroll) { scrollAll(lv_screen_active(), scroll); run(300); }
    for (const char* s = taps.c_str(); *s;) {
        int x, y, ms, n = 0;
        if (sscanf(s, "%d,%d,%d%n", &x, &y, &ms, &n) != 3) break;
        tapX = x; tapY = y; tapDown = true; run(ms);
        tapDown = false; run(200);
        s += n + (s[n] == ';');
    }
    FILE* f = fopen(argv[3], "wb");
    fprintf(f, "P6 %d %d 255\n", LCD_WIDTH, LCD_HEIGHT);
    for (uint16_t p : fb) {
        const uint8_t c[3] = {(uint8_t)((p >> 11) * 255 / 31), (uint8_t)(((p >> 5) & 63) * 255 / 63), (uint8_t)((p & 31) * 255 / 31)};
        fwrite(c, 1, 3, f);
    }
    fclose(f);
    return unknown ? 1 : 0;
}
