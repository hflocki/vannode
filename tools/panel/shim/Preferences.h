// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>
// Settings storage: always empty, so the UI starts with the factory values
class Preferences {
public:
    bool begin(const char*, bool = false) { return true; }
    void end() {}
    bool clear() { return true; }
    bool remove(const char*) { return true; }
    bool isKey(const char*) { return false; }
    String getString(const char*, const String& d = String()) { return d; }
    template <class T> size_t putString(const char*, const T&) { return 1; }
    bool getBool(const char*, bool d = false) { return d; }
    uint8_t getUChar(const char*, uint8_t d = 0) { return d; }
    int8_t getChar(const char*, int8_t d = 0) { return d; }
    uint16_t getUShort(const char*, uint16_t d = 0) { return d; }
    int16_t getShort(const char*, int16_t d = 0) { return d; }
    int32_t getInt(const char*, int32_t d = 0) { return d; }
    uint32_t getUInt(const char*, uint32_t d = 0) { return d; }
    float getFloat(const char*, float d = 0) { return d; }
    int32_t getLong(const char*, int32_t d = 0) { return d; }
    uint32_t getULong(const char*, uint32_t d = 0) { return d; }
    size_t putBool(const char*, bool) { return 1; }
    size_t putUChar(const char*, uint8_t) { return 1; }
    size_t putChar(const char*, int8_t) { return 1; }
    size_t putUShort(const char*, uint16_t) { return 1; }
    size_t putShort(const char*, int16_t) { return 1; }
    size_t putInt(const char*, int32_t) { return 1; }
    size_t putUInt(const char*, uint32_t) { return 1; }
    size_t putLong(const char*, int32_t) { return 1; }
    size_t putULong(const char*, uint32_t) { return 1; }
    size_t putFloat(const char*, float) { return 1; }
    size_t getBytesLength(const char*) { return 0; }
    size_t getBytes(const char*, void*, size_t) { return 0; }
    size_t putBytes(const char*, const void*, size_t) { return 1; }
};
