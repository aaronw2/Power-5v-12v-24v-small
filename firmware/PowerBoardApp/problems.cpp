// PowerBoardApp - the problem log (see problems.h)
//
// Each problem is one line of JSON in PROBLEM_FILE:
//   {"boot":12,"ms":83211,"time":1766349000,"level":"fail","text":"..."}
// boot: the start it happened in (counted in NVS); ms: time since that
// start; time: Unix time, if the clock was set by the page (no RTC). Each
// line starts with its newline, so a line cut short by a power loss stays
// apart from the next one; it is skipped when reading.
#include "problems.h"
#include "app.h"
#include "config.h"
#include "storage.h"
#include <FFat.h>
#include <Preferences.h>
#include <stdarg.h>
#include <sys/time.h>
#include <time.h>

static const char *const LEVELS[] = {"warn", "error", "fail", "short"};

// This start's newest problems. All below is under the AppLock.
struct Entry {
  uint32_t seq, ms, unixTime;
  uint8_t level;
  char text[PROBLEM_TEXT_MAX];
};
static Entry ring[PROBLEM_RAM];
static uint32_t made;       // problems made this start (seq of the newest)
static uint32_t claimed;    // the newest one handed to the file writer
static uint32_t shownFrom;  // after a clear: only seq > shownFrom
static uint32_t clears;     // clear count, so a failed write doesn't bring old ones back
static uint32_t lost;       // overwritten in RAM before they reached flash
static uint32_t boot;

// Repeats of the same problem (problemKey) within PROBLEM_REPEAT_MS.
struct Seen {
  bool used;
  uint32_t key, lastMs;
  uint16_t heldBack;
};
static Seen seen[16];
static int seenNext;
static uint32_t hourStart;
static uint16_t hourCount, overHour;

static volatile bool clearWanted;  // the files go in the web task
static uint32_t retryAt;
static bool failedBefore;
// The files. Never wait for the AppLock while holding it (loop() holds the
// AppLock when it flushes before a restart).
static SemaphoreHandle_t fileMtx;

// ---- Making problems ---------------------------------------------------------------------------
static uint32_t clockNow() {
  time_t t = time(nullptr);
  return t > 1600000000 ? (uint32_t)t : 0;  // 0: not set since the start
}

void problemsBegin() {
  fileMtx = xSemaphoreCreateMutex();
  Preferences p;
  if (p.begin("pwrapp", false)) {
    boot = p.getUInt("boots", 0) + 1;
    p.putUInt("boots", boot);
    p.end();
  }
}

// FNV-1a of the text, leaving out the numbers after the first ":", so
// "12 V current high: 1.62 A" and "...: 1.70 A" are the same problem.
uint32_t problemKey(const char *t) {
  uint32_t h = 2166136261u;
  bool after = false;
  for (; *t; t++) {
    if (*t == ':') after = true;
    if (after && (isdigit((unsigned char)*t) || *t == '.')) continue;
    h = (h ^ (uint8_t)*t) * 16777619u;
  }
  return h;
}

static void add(ProblemLevel lv, const char *text) {
  if (storageOk() && made - claimed >= PROBLEM_RAM) lost++;  // the oldest unsaved one goes
  Entry &e = ring[made % PROBLEM_RAM];
  e.seq = ++made;
  e.ms = millis();
  e.unixTime = clockNow();
  e.level = lv;
  strlcpy(e.text, text, sizeof e.text);
}

bool problemRecord(ProblemLevel lv, const char *text, bool repeats) {
  AppLock lock;
  uint32_t now = millis();
  char buf[PROBLEM_TEXT_MAX];
  strlcpy(buf, text, sizeof buf);
  if (!repeats) {
    uint32_t key = problemKey(text);
    Seen *s = nullptr;
    for (Seen &x : seen)
      if (x.used && x.key == key) s = &x;
    if (s && now - s->lastMs < PROBLEM_REPEAT_MS) {
      if (s->heldBack < 65535) s->heldBack++;
      return false;
    }
    if (!s) {
      s = &seen[seenNext];
      seenNext = (seenNext + 1) % 16;
      *s = {true, key, 0, 0};
    }
    if (s->heldBack) {
      size_t n = strlen(buf);
      snprintf(buf + n, sizeof buf - n, " (and %u more times since the last entry)", s->heldBack);
    }
    s->lastMs = now;
    s->heldBack = 0;
  }
  if (now - hourStart >= 3600000UL) {
    hourStart = now;
    hourCount = 0;
  }
  if (hourCount >= PROBLEM_MAX_PER_HOUR) {
    overHour++;
    return false;
  }
  if (overHour) {
    char m[PROBLEM_TEXT_MAX];
    snprintf(m, sizeof m, "%u more problems not kept (more than %d in an hour)", overHour,
             PROBLEM_MAX_PER_HOUR);
    add(PB_WARN, m);
    overHour = 0;
  }
  hourCount++;
  add(lv, buf);
  return true;
}

void problem(ProblemLevel lv, const char *fmt, ...) {
  char t[PROBLEM_TEXT_MAX];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(t, sizeof t, fmt, ap);
  va_end(ap);
  appLog("%s", t);
  problemRecord(lv, t, false);
}

void problemsSetClock(uint32_t unixTime) {
  struct timeval tv = {(time_t)unixTime, 0};
  settimeofday(&tv, nullptr);
}

void problemsClear() {
  AppLock lock;
  shownFrom = claimed = made;  // nothing before is shown or written
  clears++;
  lost = overHour = 0;
  for (Seen &s : seen) s = {};
  clearWanted = true;
  appLog("problem log cleared");
}

// ---- Writing (web task; loop() only right before a restart) --------------------------------------
static void entryJson(JsonObject o, const Entry &e) {
  o["boot"] = boot;
  o["ms"] = e.ms;
  if (e.unixTime) o["time"] = e.unixTime;
  o["level"] = LEVELS[e.level];
  o["text"] = e.text;
}

// Writes the problems not yet written, and empties the files first if a
// clear is waiting. Lines claimed before a clear are dropped.
static bool writeNew() {
  String lines;
  uint32_t from, upTo, gen;
  {
    AppLock lock;
    from = claimed;
    upTo = made;
    gen = clears;
    for (uint32_t s = from + 1; s <= upTo; s++) {
      const Entry &e = ring[(s - 1) % PROBLEM_RAM];
      if (e.seq != s) continue;  // overwritten before it was written
      JsonDocument d;
      entryJson(d.to<JsonObject>(), e);
      String line;  // serializeJson() empties the String it writes to
      serializeJson(d, line);
      lines += '\n';  // before, not after: a line cut by a power loss stays apart
      lines += line;
    }
    claimed = upTo;
  }
  bool ok = true;
  xSemaphoreTake(fileMtx, portMAX_DELAY);
  if (clearWanted) {
    clearWanted = false;
    if (FFat.exists(PROBLEM_FILE)) FFat.remove(PROBLEM_FILE);
    if (FFat.exists(PROBLEM_OLD)) FFat.remove(PROBLEM_OLD);
  }
  if (gen != clears) lines = "";  // cleared since they were claimed
  if (lines.length()) {
    File f = FFat.open(PROBLEM_FILE, FILE_APPEND);
    ok = f && f.print(lines) == lines.length();
    size_t size = f ? f.size() : 0;
    if (f) f.close();
    if (ok && size > PROBLEM_FILE_MAX) {  // start a new file; the old one stays
      if (FFat.exists(PROBLEM_OLD)) FFat.remove(PROBLEM_OLD);
      FFat.rename(PROBLEM_FILE, PROBLEM_OLD);
    }
  }
  xSemaphoreGive(fileMtx);
  if (!ok) {
    AppLock lock;
    if (clears == gen && claimed == upTo) claimed = from;  // again later
  }
  return ok;
}

void problemsSaveIfDirty() {
  if (!storageOk() || (made == claimed && !clearWanted)) return;
  if (!clearWanted && retryAt && (int32_t)(millis() - retryAt) < 0) return;
  if (writeNew()) {
    retryAt = 0;
    failedBefore = false;
  } else {
    retryAt = millis() + 10000;
    if (!failedBefore) appLog("problem log: writing to flash failed; trying again every 10 s");
    failedBefore = true;
  }
}

void problemsFlush() {
  if (storageOk()) writeNew();
}

// ---- Reading -------------------------------------------------------------------------------------
// Calls fn with each line of the file (lines longer than the buffer are cut,
// and then don't parse).
template <typename Fn>
static void eachLine(const char *path, Fn fn) {
  File f = FFat.open(path, "r");
  if (!f) return;
  char buf[256], line[PROBLEM_TEXT_MAX + 160];
  size_t n, len = 0;
  while ((n = f.read((uint8_t *)buf, sizeof buf)) > 0)
    for (size_t i = 0; i < n; i++) {
      if (buf[i] == '\n') {
        line[len] = 0;
        if (len) fn(line);
        len = 0;
      } else if (len < sizeof line - 1) {
        line[len++] = buf[i];
      }
    }
  if (len) {
    line[len] = 0;
    fn(line);
  }
  f.close();
}

// The newest `keep` lines of both files, oldest first; total counts all.
static void newestLines(String *out, int keep, uint32_t &total) {
  total = 0;
  if (!storageOk() || clearWanted) return;
  xSemaphoreTake(fileMtx, portMAX_DELAY);
  for (const char *path : {PROBLEM_OLD, PROBLEM_FILE})
    eachLine(path, [&](const char *l) { out[total++ % keep] = l; });
  xSemaphoreGive(fileMtx);
}

// Problems of this start that aren't in the files yet (or all of them, if
// there is no FAT partition).
template <typename Fn>
static void unsaved(Fn fn) {
  uint32_t first = storageOk() ? claimed : shownFrom;
  if (first < shownFrom) first = shownFrom;
  for (uint32_t s = first + 1; s <= made; s++) {
    const Entry &e = ring[(s - 1) % PROBLEM_RAM];
    if (e.seq == s) fn(e);
  }
}

void problemsJson(JsonDocument &d) {
  JsonArray a = d["problems"].to<JsonArray>();
  String *lines = new String[PROBLEM_SHOW];
  uint32_t total;
  newestLines(lines, PROBLEM_SHOW, total);
  uint32_t first = total > PROBLEM_SHOW ? total - PROBLEM_SHOW : 0;
  uint32_t now = clockNow(), ms = millis();
  for (uint32_t i = first; i < total; i++) {
    JsonDocument x;
    if (deserializeJson(x, lines[i % PROBLEM_SHOW]) || !x.is<JsonObject>()) continue;
    // This start's problems get a date once the clock is set.
    if (now && x["time"].isNull() && x["boot"] == boot)
      x["time"] = now - (ms - x["ms"].as<uint32_t>()) / 1000;
    a.add(x.as<JsonObjectConst>());
  }
  delete[] lines;
  AppLock lock;
  unsaved([&](const Entry &e) {
    JsonObject o = a.add<JsonObject>();
    entryJson(o, e);
    if (now && !e.unixTime) o["time"] = now - (ms - e.ms) / 1000;
    total++;
  });
  while (a.size() > PROBLEM_SHOW) a.remove(0);
  d["total"] = total;
  d["boot"] = boot;
  d["kept"] = storageOk();
  d["clockSet"] = now != 0;
  if (lost) d["lost"] = lost;
}

void problemsStatusJson(JsonObject o) {
  o["count"] = made - shownFrom;  // this start, since a clear
  o["rev"] = made + clears;       // changes with every new problem and clear
  o["kept"] = storageOk();
}

static String when(uint32_t b, uint32_t ms, uint32_t unixTime) {
  char s[48];
  if (unixTime) {
    time_t t = unixTime;
    struct tm tm;
    gmtime_r(&t, &tm);
    strftime(s, sizeof s, "%Y-%m-%d %H:%M:%S UTC", &tm);
  } else {
    snprintf(s, sizeof s, "start %lu +%lu:%02lu:%02lu", (unsigned long)b,
             (unsigned long)(ms / 3600000), (unsigned long)(ms / 60000 % 60),
             (unsigned long)(ms / 1000 % 60));
  }
  return s;
}

String problemsText() {
  String *lines = new String[PROBLEM_CONSOLE];
  uint32_t total;
  newestLines(lines, PROBLEM_CONSOLE, total);
  String s = "Problem log (start " + String(boot) + " now";
  s += storageOk() ? ", kept in flash)\n" : "; no FAT partition: this start only)\n";
  uint32_t first = total > PROBLEM_CONSOLE ? total - PROBLEM_CONSOLE : 0;
  if (first) s += "  (" + String(first) + " older ones not shown)\n";
  for (uint32_t i = first; i < total; i++) {
    JsonDocument x;
    if (deserializeJson(x, lines[i % PROBLEM_CONSOLE])) continue;
    s += "  " + when(x["boot"] | 0, x["ms"] | 0, x["time"] | 0) + "  " +
         String(x["level"] | "?") + "  " + String(x["text"] | "") + "\n";
  }
  delete[] lines;
  AppLock lock;
  int n = 0;
  unsaved([&](const Entry &e) {
    s += "  " + when(boot, e.ms, e.unixTime) + "  " + LEVELS[e.level] + "  " + e.text + "\n";
    n++;
  });
  if (!total && !n) s += "  none\n";
  return s;
}
