// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

// Minimal Arduino environment for drawing the display UI on a PC (tools/panel). String comes from
// the Arduino core (WString.cpp), everything else is the little the UI sources really use.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <strings.h>

#define ARDUINO 10607
#define ESP_ARDUINO_VERSION_MAJOR 3
#define PROGMEM
#define F(x) x
#define IRAM_ATTR
#define DEG_TO_RAD 0.017453292519943295
#define LOW 0
#define HIGH 1
typedef uint8_t byte;
typedef bool boolean;
using std::isnan;
using std::max;
using std::min;
#define constrain(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))
#include "WString.h"

uint32_t millis();
void delay(uint32_t ms);
long random(long a, long b = 0);
inline bool isDigit(int c) { return isdigit(c); }
bool getLocalTime(struct tm* t, uint32_t ms = 0);
void configTzTime(const char*, const char*, const char* = nullptr, const char* = nullptr);
size_t strlcpy_(char* d, const char* s, size_t n);
#ifndef strlcpy
#define strlcpy strlcpy_
#endif

class Print {
public:
    virtual ~Print() {}
    virtual size_t write(uint8_t) { return 1; }
    virtual size_t write(const uint8_t*, size_t n) { return n; }
    size_t print(const String&) { return 0; }
    size_t println(const String& = String()) { return 0; }
    size_t printf(const char*, ...) { return 0; }
};
class Stream : public Print {
public:
    virtual int available() { return 0; }
    virtual int read() { return -1; }
    virtual int peek() { return -1; }
    size_t readBytes(char*, size_t) { return 0; }
};
class HardwareSerial : public Stream {
public:
    void begin(int) {}
};
extern HardwareSerial Serial;

struct EspClass {
    void restart() {}
    uint32_t getFreeHeap() { return 111 * 1024; }
    uint32_t getFreePsram() { return 7000 * 1024; }
    uint32_t getMaxAllocHeap() { return 68 * 1024; }
    const char* getSdkVersion() { return "sim"; }
    uint64_t getEfuseMac() { return 0x0100C40A24ULL; }
};
extern EspClass ESP;
