// PowerBoardApp - expressions: buttons, running scripts and their file
// (see scripts.h; the language is script_lang.h)
#include "scripts.h"
#include "app.h"
#include "board.h"
#include "config.h"
#include "script_lang.h"
#include "problems.h"
#include "settings.h"
#include "storage.h"
#include <FFat.h>

namespace {

struct Stored {
  bool used;
  char name[SCRIPT_NAME_MAX];
  uint8_t button;  // 0 = none
  String text;
};
Stored store[SCRIPT_MAX];

struct Run {
  int8_t id;       // 0 = free
  uint8_t button;  // the button that started it, 0 = web or console
  const char *by;
  xs::Runner r;
};
Run runs[SCRIPT_RUN_MAX];

xs::Program prog;  // parse buffer (big: not on the stack). Under the lock.
bool fsOk;
volatile bool dirty;  // the file needs writing
uint32_t saveRetryAt;
String lastError;
bool stepping;           // inside a runner's step
const char *stopPending;  // scriptsStopAll() while stepping: done after

bool btnState[BUTTON_COUNT], btnRaw[BUTTON_COUNT], btnArmed[BUTTON_COUNT];
uint32_t btnChange[BUTTON_COUNT];
const char *const BTN_NAME[] = {"button 1", "button 2", "button 3", "button 4",
                                "button 5", "button 6", "button 7", "button 8"};
static_assert(BUTTON_COUNT <= 8, "BTN_NAME");

// What the scripts act on.
struct Board : xs::Host {
  String err;
  const char *output(int i, bool on) override {
    err = appScriptOutput(i, on);
    return err.c_str();
  }
  bool outputOn(int i) override { return appOutputsWanted() >> i & 1; }
  const char *fanSpeed(int pct) override {
    err = appScriptFanSpeed(pct);
    return err.c_str();
  }
  int fanSpeedNow() override { return appFanSpeedPct(); }
  void eyes(const xs::Eyes *e) override { appScriptEyes(e); }
} board;

uint8_t outputByName(const char *name, void *) {
  for (int i = 0; i < OUTPUT_COUNT; i++)
    if (!strcasecmp(name, S.outName[i])) return 1 << i;
  return 0;
}

bool validId(int id) {
  return id >= 1 && id <= SCRIPT_MAX && store[id - 1].used;
}

Run *runOf(int id) {
  for (auto &r : runs)
    if (r.id == id) return &r;
  return nullptr;
}

String parseError(const xs::ParseError &e) {
  return e.line ? "line " + String(e.line) + ": " + e.text : String(e.text);
}

void stopRun(Run &run, const char *why) {
  run.r.abort(board);
  appLog("expression \"%s\" stopped: %s", store[run.id - 1].name, why);
  run.id = 0;
}

String startRun(int id, uint8_t button, const char *by, bool held) {
  Stored &st = store[id - 1];
  xs::ParseError pe;
  if (!xs::parse(st.text.c_str(), prog, outputByName, nullptr, pe)) {
    lastError = String(st.name) + ", " + parseError(pe);  // e.g. an output renamed since
    problem(PB_ERROR, "expression \"%s\" can't start: %s", st.name, parseError(pe).c_str());
    return lastError;
  }
  for (auto &run : runs)
    if (!run.id) {
      run.id = id;
      run.button = button;
      run.by = by;
      run.r.start(prog, millis(), held);
      return "";
    }
  return "already " + String(SCRIPT_RUN_MAX) + " expressions running";
}

void stepRun(Run &run, uint32_t now) {
  const char *name = store[run.id - 1].name;
  stepping = true;
  bool more = run.r.step(board, now);
  stepping = false;
  if (run.r.takeLimitHit())
    problem(PB_WARN, "expression \"%s\": stopped waiting for %s (time limit)", name, run.by);
  if (more) return;
  if (run.r.failed()) {
    lastError = String(name) + ", " + run.r.error();
    problem(PB_ERROR, "expression \"%s\" stopped at %s", name, run.r.error());
  }
  run.id = 0;
}

int scriptOfButton(int b) {
  for (int i = 0; i < SCRIPT_MAX; i++)
    if (store[i].used && store[i].button == b) return i + 1;
  return 0;
}

void buttonEvent(int b, bool down) {
  int id = scriptOfButton(b);
  if (!id) return;
  Run *run = runOf(id);
  if (!down) {
    if (run) run->r.setHeld(false);
  } else if (run) {
    run->r.setHeld(true);
    run->r.press();  // for "wait press"
  } else {
    startRun(id, b, BTN_NAME[b - 1], true);
  }
}

// Examples for a new board: no button starts them until one is chosen.
const struct {
  const char *name, *text;
} EXAMPLES[] = {
    {"Snarl",
     "# Hold the button to snarl\n"
     "eyes throb red fast\n"
     "on Motor 1\n"
     "wait 500ms\n"
     "on Motor 2\n"
     "hold                # while the button stays pressed (60 s at most)\n"
     "eyes normal fade 300ms\n"
     "off Motor 2\n"
     "wait 500ms\n"
     "off Motor 1\n"},
    {"Fans 1 on/off", "# Each press switches fan group 1 on or off\ntoggle Fans 1\n"},
    {"Fan speed steps",
     "# Each press: the next speed (all fan groups; 50% = 6 V, 100% = 12 V)\n"
     "fan speed cycle 60% 80% 100%\n"},
    {"Rainbow while held", "eyes rainbow fast fade 200ms\nhold\neyes normal fade 500ms\n"},
    {"Random eyes", "# New random colours, a different one for each eye\neyes random each fade 300ms\n"},
};

void loadExamples() {
  int i = 0;
  for (auto &x : EXAMPLES) {
    Stored &s = store[i++];
    s.used = true;
    strlcpy(s.name, x.name, sizeof s.name);
    s.button = 0;
    s.text = x.text;
  }
  dirty = true;
}

void fill(JsonDocument &d) {
  d["version"] = 1;
  JsonArray a = d["scripts"].to<JsonArray>();
  for (int i = 0; i < SCRIPT_MAX; i++)
    if (store[i].used) {
      JsonObject x = a.add<JsonObject>();
      x["id"] = i + 1;
      x["name"] = store[i].name;
      x["button"] = store[i].button;
      x["text"] = store[i].text;
    }
}

}  // namespace

// ---- Setup and loop ------------------------------------------------------------------------
void scriptsBegin() {
  for (int b = 0; b < BUTTON_COUNT; b++) btnArmed[b] = !buttonDown(b + 1);
  // The first start formats the partition (a second or so): before the
  // safety monitor starts, with 12 V and 36 V off.
  fsOk = storageBegin();
  if (!fsOk) {
    problem(PB_ERROR, "no FAT partition (ffat): expressions and problems aren't kept after a restart");
    loadExamples();
    return;
  }
  const char *path = FFat.exists(SCRIPT_FILE) ? SCRIPT_FILE : "/expressions.tmp";
  File f = FFat.open(path, "r");
  if (!f) {
    loadExamples();
    return;
  }
  JsonDocument d;
  DeserializationError e = deserializeJson(d, f);
  f.close();
  if (e) {
    problem(PB_ERROR, "expressions: %s unreadable (%s)", path, e.c_str());
    return;
  }
  for (JsonObjectConst x : d["scripts"].as<JsonArrayConst>()) {
    int id = x["id"] | 0;
    if (id < 1 || id > SCRIPT_MAX) continue;
    Stored &s = store[id - 1];
    s.used = true;
    strlcpy(s.name, x["name"] | "?", sizeof s.name);
    s.button = x["button"] | 0;
    if (s.button > BUTTON_COUNT) s.button = 0;
    s.text = x["text"] | "";
  }
}

void scriptsLoop() {
  uint32_t now = millis();
  for (int b = 0; b < BUTTON_COUNT; b++) {
    bool raw = buttonDown(b + 1);
    if (raw != btnRaw[b]) {
      btnRaw[b] = raw;
      btnChange[b] = now;
      continue;
    }
    if (raw == btnState[b] || now - btnChange[b] < BUTTON_DEBOUNCE_MS) continue;
    btnState[b] = raw;
    // A button held at power-up (or a shorted cable) does nothing until it
    // has been released once.
    if (!btnArmed[b]) {
      btnArmed[b] = !raw;
      continue;
    }
    buttonEvent(b + 1, raw);
  }
  for (auto &run : runs)
    if (run.id) stepRun(run, now);
  if (stopPending) {
    const char *why = stopPending;
    stopPending = nullptr;
    scriptsStopAll(why);
  }
}

void scriptsStopAll(const char *why) {
  if (stepping) {  // from inside a command: after the step
    stopPending = why;
    return;
  }
  for (auto &run : runs)
    if (run.id) stopRun(run, why);
}

void scriptsSaveIfDirty() {
  if (!dirty || !fsOk || (saveRetryAt && (int32_t)(millis() - saveRetryAt) < 0)) return;
  String json;
  {
    AppLock lock;
    dirty = false;
    JsonDocument d;
    fill(d);
    serializeJson(d, json);
  }
  // Write a new file, then swap: a power cut leaves the old or the new one.
  File f = FFat.open("/expressions.tmp", "w");
  bool ok = f && f.print(json) == json.length();
  if (f) f.close();
  ok = ok && (!FFat.exists(SCRIPT_FILE) || FFat.remove(SCRIPT_FILE)) &&
       FFat.rename("/expressions.tmp", SCRIPT_FILE);
  if (ok) {
    saveRetryAt = 0;
  } else {
    problem(PB_ERROR, "expressions: saving to flash failed; trying again in 10 s");
    saveRetryAt = millis() + 10000;
    dirty = true;
  }
}

// ---- Commands ---------------------------------------------------------------------------------
String scriptCheck(const String &text) {
  if (text.length() > SCRIPT_TEXT_MAX)
    return "too long: " + String(SCRIPT_TEXT_MAX) + " characters at most";
  xs::ParseError pe;
  return xs::parse(text.c_str(), prog, outputByName, nullptr, pe) ? String("") : parseError(pe);
}

String scriptSave(int &id, const String &name, int button, const String &text) {
  if (id < 0 || id > SCRIPT_MAX) return "id: 0 (new) or 1-" + String(SCRIPT_MAX);
  if (id && !store[id - 1].used) return "no expression " + String(id);
  String n = name;
  n.trim();
  if (!n.length() || n.length() >= SCRIPT_NAME_MAX)
    return "name: 1-" + String(SCRIPT_NAME_MAX - 1) + " characters";
  if (button < 0 || button > BUTTON_COUNT)
    return "button: 0 (none) or 1-" + String(BUTTON_COUNT);
  String e = scriptCheck(text);
  if (e.length()) return e;
  for (int i = 0; i < SCRIPT_MAX; i++)
    if (button && store[i].used && store[i].button == button && i + 1 != id)
      return "button " + String(button) + " already starts \"" + store[i].name + "\"";
  if (!id) {
    for (int i = 0; i < SCRIPT_MAX && !id; i++)
      if (!store[i].used) id = i + 1;
    if (!id) return "all " + String(SCRIPT_MAX) + " places are taken: delete one first";
  }
  if (Run *run = runOf(id)) stopRun(*run, "changed");
  Stored &s = store[id - 1];
  s.used = true;
  strlcpy(s.name, n.c_str(), sizeof s.name);
  s.button = button;
  s.text = text;
  dirty = true;
  return "";
}

String scriptDelete(int id) {
  if (!validId(id)) return "no expression " + String(id);
  if (Run *run = runOf(id)) stopRun(*run, "deleted");
  store[id - 1] = Stored();
  dirty = true;
  return "";
}

String scriptRun(int id, bool hold, const char *by) {
  if (!validId(id)) return "no expression " + String(id);
  if (Run *run = runOf(id)) {
    if (hold) run->r.setHeld(true);
    run->r.press();
    return "";
  }
  return startRun(id, 0, by, hold);
}

String scriptRelease(int id) {
  if (!validId(id)) return "no expression " + String(id);
  if (Run *run = runOf(id)) run->r.setHeld(false);
  return "";
}

// A phone or page that held Run went away: let go of what it held.
void scriptsReleaseBy(const char *by) {
  for (Run &run : runs)
    if (run.id && run.by && !strcmp(run.by, by)) run.r.setHeld(false);
}

String scriptStop(int id) {
  if (!id) {
    scriptsStopAll("stopped by hand");
    return "";
  }
  if (!validId(id)) return "no expression " + String(id);
  if (Run *run = runOf(id)) stopRun(*run, "stopped by hand");
  return "";
}

// ---- Reports ---------------------------------------------------------------------------------
void scriptsJson(JsonDocument &d) {
  fill(d);
  d.remove("version");
  d["max"] = SCRIPT_MAX;
  d["nameMax"] = SCRIPT_NAME_MAX - 1;
  d["textMax"] = SCRIPT_TEXT_MAX;
  d["buttons"] = BUTTON_COUNT;
  d["kept"] = fsOk;  // false: lost at the next restart
}

void scriptsStatusJson(JsonObject o) {
  JsonArray b = o["buttons"].to<JsonArray>();
  for (bool x : btnState) b.add(x);
  JsonArray a = o["running"].to<JsonArray>();
  for (auto &run : runs)
    if (run.id) {
      JsonObject x = a.add<JsonObject>();
      x["id"] = run.id;
      x["name"] = store[run.id - 1].name;
      x["line"] = run.r.line();
      x["held"] = run.r.held();
      x["by"] = run.by;
    }
  if (lastError.length()) o["lastError"] = lastError;
}

String scriptsText() {
  String s = "Expressions. Buttons on J205:";
  for (int b = 0; b < BUTTON_COUNT; b++)
    s += String("  ") + (b + 1) + (btnState[b] ? " PRESSED" : " up");
  s += "\n";
  for (int i = 0; i < SCRIPT_MAX; i++) {
    if (!store[i].used) continue;
    char line[80];
    snprintf(line, sizeof line, "  %d %-19s %s", i + 1, store[i].name,
             store[i].button ? BTN_NAME[store[i].button - 1] : "no button");
    s += line;
    if (Run *run = runOf(i + 1))
      s += "  running, line " + String(run->r.line()) + (run->r.held() ? " (held)" : "");
    s += "\n";
  }
  if (lastError.length()) s += "Last error: " + lastError + "\n";
  if (!fsOk) s += "No FAT partition: changes are lost at the next restart.\n";
  return s;
}

String scriptText(int id) {
  return validId(id) ? store[id - 1].text : String("");
}
bool scriptExists(int id) {
  return validId(id);
}
String scriptName(int id) {
  return validId(id) ? String(store[id - 1].name) : String("");
}
int scriptButton(int id) {
  return validId(id) ? store[id - 1].button : 0;
}
