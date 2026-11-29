// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 hflocki - part of VanNode, https://github.com/hflocki/vannode
// GNU GPL v3 with additional terms (section 7); third-party parts keep their own license.
// See LICENSE and NOTICE.md. NO WARRANTY - use at your own risk (disclaimer in NOTICE.md).

#pragma once
#include <Arduino.h>
#include <string>
#include <vector>
#include <esp_heap_caps.h>

// Containers and strings in PSRAM: data that grows with the installation (BLE plugin devices
// and their entities) must not eat the internal heap - Tailscale needs about 60 kB of it.
template <class T>
struct PsramAlloc {
  using value_type = T;
  PsramAlloc() = default;
  template <class U> PsramAlloc(const PsramAlloc<U>&) {}
  T* allocate(size_t n) {
    void* p = heap_caps_malloc(n * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!p) p = malloc(n * sizeof(T));
    if (!p) abort();
    return (T*)p;
  }
  void deallocate(T* p, size_t) { heap_caps_free(p); }
  template <class U> bool operator==(const PsramAlloc<U>&) const { return true; }
  template <class U> bool operator!=(const PsramAlloc<U>&) const { return false; }
};

template <class T> using PsVec = std::vector<T, PsramAlloc<T>>;

// Text in PSRAM with the few String-like helpers the UI uses; converts to Arduino String
class PsStr {
 public:
  PsStr() = default;
  PsStr(const char* s) : s_(s ? s : "") {}
  PsStr(const String& s) : s_(s.c_str(), s.length()) {}
  PsStr& operator=(const char* s) { s_ = s ? s : ""; return *this; }
  PsStr& operator=(const String& s) { s_.assign(s.c_str(), s.length()); return *this; }
  void assign(const char* p, size_t n) { s_.assign(p, n); }
  const char* c_str() const { return s_.c_str(); }
  size_t length() const { return s_.size(); }
  bool isEmpty() const { return s_.empty(); }
  bool startsWith(const char* p) const { return s_.compare(0, strlen(p), p) == 0; }
  bool operator==(const char* o) const { return s_ == o; }
  bool operator!=(const char* o) const { return s_ != o; }
  bool operator==(const String& o) const { return s_.size() == o.length() && s_ == o.c_str(); }
  bool operator!=(const String& o) const { return !(*this == o); }
  bool operator==(const PsStr& o) const { return s_ == o.s_; }
  bool operator!=(const PsStr& o) const { return s_ != o.s_; }
  operator String() const { return String(s_.c_str()); }
  void shrink() { s_.shrink_to_fit(); }

 private:
  std::basic_string<char, std::char_traits<char>, PsramAlloc<char>> s_;
};
