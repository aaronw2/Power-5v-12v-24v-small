#pragma once
#include <Arduino.h>
#include <map>
#include <string>
extern std::map<std::string, uint32_t> nvs;
class Preferences {
 public:
  bool begin(const char *, bool) { return true; }
  uint32_t getUInt(const char *k, uint32_t d) { auto i = nvs.find(k); return i == nvs.end() ? d : i->second; }
  size_t putUInt(const char *k, uint32_t v) { nvs[k] = v; return 4; }
  void end() {}
};
