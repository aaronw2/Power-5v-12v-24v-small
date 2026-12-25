// Host stand-in for the parts of Arduino problems.cpp uses (test/run_problems_test.sh)
#pragma once
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
extern uint32_t fakeMillis;
inline uint32_t millis() { return fakeMillis; }

class String {
 public:
  std::string s;
  String() {}
  String(const char *c) : s(c ? c : "") {}
  String(const std::string &x) : s(x) {}
  explicit String(int v) : s(std::to_string(v)) {}
  explicit String(unsigned v) : s(std::to_string(v)) {}
  explicit String(unsigned long v) : s(std::to_string(v)) {}
  String &operator=(const char *c) { s = c ? c : ""; return *this; }  // like Arduino: null empties
  size_t length() const { return s.size(); }
  const char *c_str() const { return s.c_str(); }
  bool concat(const char *c) { s += c; return true; }
  String &operator+=(char c) { s += c; return *this; }
  String &operator+=(const char *c) { s += c; return *this; }
  String &operator+=(const String &o) { s += o.s; return *this; }
  bool operator==(const char *c) const { return s == c; }
  int indexOf(const char *c) const { auto p = s.find(c); return p == std::string::npos ? -1 : (int)p; }
};
inline String operator+(const String &a, const String &b) { return String(a.s + b.s); }
inline String operator+(const String &a, const char *b) { return String(a.s + b); }
inline String operator+(const char *a, const String &b) { return String(a + b.s); }
inline String operator+(const String &a, char b) { return String(a.s + b); }

// FreeRTOS mutex: counts how deep the file lock is held; a hook runs on take.
typedef void *SemaphoreHandle_t;
#define portMAX_DELAY 0xffffffffu
extern int fileLockHeld;
extern std::function<void()> onTake;
inline SemaphoreHandle_t xSemaphoreCreateMutex() { return (void *)1; }
inline int xSemaphoreTake(SemaphoreHandle_t, uint32_t) {
  if (onTake) { auto f = onTake; onTake = nullptr; f(); }
  fileLockHeld++;
  return 1;
}
inline int xSemaphoreGive(SemaphoreHandle_t) { fileLockHeld--; return 1; }
