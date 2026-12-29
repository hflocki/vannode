// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).
#pragma once
#include <Arduino.h>
// No network on the PC: weather.cpp only compiles against this, sim.cpp fills in the data
struct NetworkClientSecure { void setCACertBundle(const uint8_t*, size_t) {} void setInsecure() {} };
class HTTPClient {
public:
    void setTimeout(int) {}
    void setConnectTimeout(int) {}
    void useHTTP10(bool) {}
    void setUserAgent(const String&) {}
    bool begin(NetworkClientSecure&, const String&) { return false; }
    int GET() { return -1; }
    void end() {}
    String errorToString(int) { return ""; }
    std::string getStream() { return ""; }
};
