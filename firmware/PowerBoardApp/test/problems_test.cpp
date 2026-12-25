// Host test of problems.cpp with in-memory flash. Run: test/run_problems_test.sh
#include <ArduinoJson.h>
#include <cassert>
#include <cstdarg>
#include "FFat.h"
#include "app.h"
#include "config.h"
#include "problems.h"

uint32_t fakeMillis = 1000;
int fileLockHeld;
std::function<void()> onTake;
std::map<std::string, std::string> files;
std::map<std::string, uint32_t> nvs;
bool failAppend;
FFatClass FFat;
static bool fsOk = true;
bool storageBegin() { return fsOk; }
bool storageOk() { return fsOk; }
static int appLocks;
AppLock::AppLock() {
  if (fileLockHeld) { printf("FAIL: AppLock taken while holding the file lock\n"); exit(1); }
  appLocks++;
}
AppLock::~AppLock() { appLocks--; }
static std::string lastLog;
void appLog(const char *fmt, ...) {
  char b[256];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(b, sizeof b, fmt, ap);
  va_end(ap);
  lastLog = b;
}

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static int lines(const char *p) {
  if (!files.count(p)) return -1;
  int n = 0;
  for (char c : files[p]) n += c == '\n';
  return n;
}
static JsonDocument get() {
  JsonDocument d;
  problemsJson(d);
  return d;
}
static std::string texts(JsonDocument &d) {
  std::string s;
  for (JsonObject o : d["problems"].as<JsonArray>()) s += std::string(o["text"] | "?") + "|";
  return s;
}
static uint32_t H = 3600000;

int main() {
  nvs["boots"] = 6;
  problemsBegin();
  CHECK(nvs["boots"] == 7);

  // Keys leave out the numbers after the first ':'
  CHECK(problemKey("12 V current high: 1.62 A") == problemKey("12 V current high: 0.5 A"));
  CHECK(problemKey("12 V current high: 1.62 A") != problemKey("5 V current high: 1.62 A"));
  CHECK(problemKey("J505 (Motor 1) short") != problemKey("J506 (Motor 2) short"));

  // Repeats of a warning are held back for 10 min, then counted
  problem(PB_WARN, "12 V current high: %s", "1.62 A");
  CHECK(lastLog == "12 V current high: 1.62 A");
  CHECK(!problemRecord(PB_WARN, "12 V current high: 1.70 A", false));
  CHECK(!problemRecord(PB_WARN, "12 V current high: 1.75 A", false));
  fakeMillis += PROBLEM_REPEAT_MS - 1;
  CHECK(!problemRecord(PB_WARN, "12 V current high: 1.71 A", false));
  fakeMillis += 2;
  CHECK(problemRecord(PB_WARN, "12 V current high: 1.80 A", false));
  // Latched faults are kept every time
  CHECK(problemRecord(PB_SHORT, "J506 (Motor 2) short", true));
  CHECK(problemRecord(PB_SHORT, "J506 (Motor 2) short", true));
  {
    JsonDocument d = get();
    CHECK(d["problems"].size() == 4);
    CHECK(texts(d).find("1.80 A (and 3 more times since the last entry)") != std::string::npos);
    CHECK(d["boot"] == 7);
    CHECK(d["kept"] == true);
    CHECK(d["problems"][3]["level"] == "short");
    CHECK(!files.count(PROBLEM_FILE));  // not written yet
  }

  // The web task writes them: one line each, all of them
  problemsSaveIfDirty();
  CHECK(lines(PROBLEM_FILE) == 4);
  CHECK(appLocks == 0 && fileLockHeld == 0);
  {
    JsonDocument d = get();
    CHECK(d["problems"].size() == 4);
    CHECK(d["total"] == 4);
    CHECK(d["problems"][0]["text"] == "12 V current high: 1.62 A");
    CHECK(d["problems"][0]["boot"] == 7);
    CHECK(!d["problems"][0]["time"].isNull());  // the host clock counts as set
  }

  // A line cut short by a power cut is skipped
  files[PROBLEM_FILE] += "\n{\"boot\":7,\"ms\":12,\"lev";  // a write cut short
  {
    JsonDocument d = get();
    CHECK(d["problems"].size() == 4);
  }
  problem(PB_ERROR, "after the cut");
  problemsSaveIfDirty();
  {
    JsonDocument d = get();
    CHECK(d["problems"].size() == 5);
    CHECK(d["problems"][4]["text"] == "after the cut");  // not joined to the cut line
  }

  // Clear: gone at once, files removed by the next save
  problemsClear();
  {
    JsonDocument d = get();
    CHECK(d["problems"].size() == 0);
    CHECK(d["total"] == 0);
  }
  problem(PB_WARN, "after the clear");
  {
    JsonDocument d = get();
    CHECK(texts(d) == "after the clear|");
  }
  problemsSaveIfDirty();
  CHECK(lines(PROBLEM_FILE) == 1);
  CHECK(files[PROBLEM_FILE].find("after the clear") != std::string::npos);
  CHECK(problemsText().s.find("after the clear") != std::string::npos);

  // A clear between claiming and writing: the claimed lines are dropped,
  // the problem after the clear is kept
  problem(PB_WARN, "before a racing clear");
  onTake = [] {
    problemsClear();
    problemRecord(PB_FAIL, "right after a racing clear", true);
  };
  problemsSaveIfDirty();
  CHECK(lines(PROBLEM_FILE) == -1);  // removed, nothing written
  problemsSaveIfDirty();
  CHECK(lines(PROBLEM_FILE) == 1);
  CHECK(files[PROBLEM_FILE].find("right after a racing clear") != std::string::npos);
  {
    JsonDocument d = get();
    CHECK(texts(d) == "right after a racing clear|");
  }

  // Hourly limit: 60 an hour, the rest counted in the next entry
  problemsClear();
  problemsSaveIfDirty();
  fakeMillis += 2 * H;
  problemRecord(PB_WARN, "start the hour", true);
  int kept = 1;
  for (int i = 0; i < 70; i++) {
    kept += problemRecord(PB_FAIL, ("fault " + std::to_string(i)).c_str(), true);
    problemsSaveIfDirty();
  }
  CHECK(kept == PROBLEM_MAX_PER_HOUR);
  problemsSaveIfDirty();
  fakeMillis += H;
  CHECK(problemRecord(PB_WARN, "next hour", true));
  problemsSaveIfDirty();
  {
    JsonDocument d = get();
    int n = d["problems"].size();
    CHECK(d["problems"][n - 2]["text"] == "11 more problems not kept (more than 60 in an hour)");
    CHECK(d["problems"][n - 1]["text"] == "next hour");
    CHECK(d["total"] == 62);
  }

  // RAM ring: more than PROBLEM_RAM unsaved ones lose the oldest
  problemsClear();
  problemsSaveIfDirty();
  fakeMillis += 2 * H;
  for (int i = 0; i < 40; i++) problemRecord(PB_WARN, ("burst " + std::to_string(i)).c_str(), true);
  {
    JsonDocument d = get();
    CHECK(d["problems"].size() == PROBLEM_RAM);
    CHECK(d["lost"] == 40 - PROBLEM_RAM);
    CHECK(d["problems"][0]["text"] == "burst 8");
  }
  problemsSaveIfDirty();
  CHECK(lines(PROBLEM_FILE) == PROBLEM_RAM);

  // A failed write is tried again after 10 s, and nothing is lost
  failAppend = true;
  problem(PB_ERROR, "while the flash fails");
  problemsSaveIfDirty();
  CHECK(lines(PROBLEM_FILE) == PROBLEM_RAM);
  CHECK(lastLog.find("writing to flash failed") != std::string::npos);
  CHECK(get()["problems"][PROBLEM_RAM]["text"] == "while the flash fails");  // still shown
  failAppend = false;
  fakeMillis += 5000;
  problemsSaveIfDirty();
  CHECK(lines(PROBLEM_FILE) == PROBLEM_RAM);  // waits the 10 s
  fakeMillis += 5001;
  problemsSaveIfDirty();
  CHECK(lines(PROBLEM_FILE) == PROBLEM_RAM + 1);
  CHECK(get()["total"] == PROBLEM_RAM + 1);  // not shown twice

  // Past PROBLEM_FILE_MAX the file starts again; the old one is kept
  problemsClear();
  problemsSaveIfDirty();
  int made = 0;
  for (int round = 0; round < 100 && (!files.count(PROBLEM_OLD) || lines(PROBLEM_FILE) < 20); round++) {
    fakeMillis += H;
    for (int i = 0; i < 50; i++, made++)
      problemRecord(PB_WARN, ("a fairly long problem text to fill the file, number " + std::to_string(made)).c_str(), true);
    problemsSaveIfDirty();
  }
  CHECK(files[PROBLEM_OLD].size() > PROBLEM_FILE_MAX);
  CHECK(files[PROBLEM_FILE].size() <= PROBLEM_FILE_MAX);
  {
    JsonDocument d = get();
    CHECK(d["total"] == lines(PROBLEM_OLD) + lines(PROBLEM_FILE));
    CHECK(d["problems"].size() == PROBLEM_SHOW);
    CHECK(d["problems"][PROBLEM_SHOW - 1]["text"] ==
          ("a fairly long problem text to fill the file, number " + std::to_string(made - 1)).c_str());
    std::string out;
    serializeJson(d, out);
    printf("GET problems with %d shown: %zu bytes\n", PROBLEM_SHOW, out.size());
  }
  CHECK(problemsText().s.find("older ones not shown") != std::string::npos);

  // Flush before a restart writes at once
  problem(PB_ERROR, "new firmware failed its self-test: going back to the backup");
  problemsFlush();
  CHECK(files[PROBLEM_FILE].find("self-test") != std::string::npos);

  // Without a FAT partition: RAM only, since the clear
  fsOk = false;
  problemsClear();
  problem(PB_WARN, "no partition");
  {
    JsonDocument d = get();
    CHECK(d["kept"] == false);
    CHECK(texts(d) == "no partition|");
  }
  problemsSaveIfDirty();  // does nothing
  CHECK(problemsText().s.find("no FAT partition") != std::string::npos);

  // Status
  {
    JsonDocument d;
    problemsStatusJson(d.to<JsonObject>());
    CHECK(d["count"] == 1);
  }
  CHECK(appLocks == 0 && fileLockHeld == 0);
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
