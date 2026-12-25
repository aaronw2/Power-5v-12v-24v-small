// In-memory FAT partition
#pragma once
#include <Arduino.h>
#include <map>
#include <string>
#define FILE_APPEND "a"
extern std::map<std::string, std::string> files;
extern bool failAppend;
class File {
 public:
  std::string path; bool ok = false, append = false; size_t pos = 0;
  explicit operator bool() const { return ok; }
  size_t print(const String &t) { if (failAppend) return 0; files[path] += t.s; return t.length(); }
  size_t size() { return files[path].size(); }
  size_t read(uint8_t *b, size_t n) {
    const std::string &d = files[path];
    size_t k = std::min(n, d.size() - pos);
    memcpy(b, d.data() + pos, k); pos += k; return k;
  }
  void close() { ok = false; }
};
struct FFatClass {
  File open(const char *p, const char *mode = "r") {
    File f; f.path = p;
    if (!strcmp(mode, "a")) { if (failAppend) return f; files[p]; f.ok = true; return f; }
    f.ok = files.count(p) > 0; return f;
  }
  bool exists(const char *p) { return files.count(p) > 0; }
  bool remove(const char *p) { return files.erase(p) > 0; }
  bool rename(const char *a, const char *b) { if (!files.count(a)) return false; files[b] = files[a]; files.erase(a); return true; }
};
extern FFatClass FFat;
