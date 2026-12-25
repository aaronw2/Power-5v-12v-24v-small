// PC test of the expression scripts (script_lang.cpp): parser errors and
// timed runs against a fake board. The Arduino IDE doesn't build this
// folder.
//
//   g++ -std=c++17 -Wall -Wextra -o script_test test/script_test.cpp script_lang.cpp
//   ./script_test
#include "../script_lang.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <strings.h>

static int failures;
static std::string events;
static uint32_t now;

#define CHECK(c)                                                  \
  do {                                                            \
    if (!(c)) {                                                   \
      printf("  FAILED line %d: %s\n", __LINE__, #c);             \
      failures++;                                                 \
    }                                                             \
  } while (0)

struct Board : xs::Host {
  uint8_t outs = 0;
  int fan = 100;
  uint8_t refuse = 0;  // outputs that fail to switch on
  const char *output(int i, bool on) override {
    if (on && (refuse >> i & 1)) return "J50x was switched off by a fault";
    char b[48];
    snprintf(b, sizeof b, "%u J50%d %s\n", (unsigned)now, i + 1, on ? "on" : "off");
    events += b;
    outs = on ? outs | 1 << i : outs & ~(1 << i);
    return nullptr;
  }
  bool outputOn(int i) override { return outs >> i & 1; }
  const char *fanSpeed(int pct) override {
    char b[48];
    snprintf(b, sizeof b, "%u fan %d%%\n", (unsigned)now, pct);
    events += b;
    fan = pct;
    return nullptr;
  }
  int fanSpeedNow() override { return fan; }
  void eyes(const xs::Eyes *e) override {
    char b[80];
    if (!e || e->fx == xs::FX_NORMAL)  // both: back to the settings
      snprintf(b, sizeof b, "%u eyes reset\n", (unsigned)now);
    else
      snprintf(b, sizeof b, "%u eyes %s #%06X pct %d period %u fade %u\n", (unsigned)now,
               xs::fxName(e->fx), (unsigned)e->color, e->pct, (unsigned)e->periodMs,
               (unsigned)e->fadeMs);
    events += b;
  }
};

static uint8_t names(const char *n, void *) {
  static const char *const N[] = {"Fans 1", "Fans 2", "Fans 3", "Fans 4",
                                  "Motor 1", "Motor 2", "Motor 3", "Motor 4"};
  for (int i = 0; i < 8; i++)
    if (!strcasecmp(n, N[i])) return 1 << i;
  return 0;
}

static xs::Program prog;

static bool parses(const char *text) {
  xs::ParseError e;
  bool ok = xs::parse(text, prog, names, nullptr, e);
  if (!ok) printf("  (parse error, line %d: %s)\n", e.line, e.text);
  return ok;
}

static std::string error(const char *text) {
  xs::ParseError e;
  if (xs::parse(text, prog, names, nullptr, e)) return "(no error)";
  return std::to_string(e.line) + ": " + e.text;
}

// Runs until the script ends or `until`, stepping 2 ms like loop().
// held(t) says whether the trigger is held at time t.
template <typename F>
static void run(xs::Runner &r, Board &b, uint32_t until, F held) {
  for (; now <= until; now += 2) {
    r.setHeld(held(now));
    if (!r.step(b, now)) return;
  }
}

int main() {
  Board b;
  xs::Runner r;

  puts("Snarl, button held 3 s");
  CHECK(parses("# Snarl: button 1\n"
               "eyes throb red          # eyes throbbing red\n"
               "start Motor 1\n"
               "delay 500ms\n"
               "start Motor 2\n"
               "hold                    # while the button stays pressed\n"
               "eyes normal\n"
               "release Motor 2\n"
               "delay 500ms\n"
               "release Motor 1\n"
               "end\n"));
  now = 0;
  events.clear();
  r.start(prog, now, true);
  run(r, b, 10000, [](uint32_t t) { return t < 3000; });
  printf("%s", events.c_str());
  CHECK(events ==
        "0 eyes throb #FF0000 pct 255 period 0 fade 0\n"
        "0 J505 on\n"
        "500 J506 on\n"
        "3000 eyes reset\n"
        "3000 J506 off\n"
        "3500 J505 off\n");
  CHECK(!r.running() && !r.failed());
  CHECK(b.outs == 0);

  puts("Snarl tapped (not held): hold passes at once");
  now = 0;
  events.clear();
  r.start(prog, now, false);
  run(r, b, 10000, [](uint32_t) { return false; });
  CHECK(events.find("500 eyes reset") != std::string::npos);
  CHECK(events.find("1000 J505 off") != std::string::npos);

  puts("Stuck button: hold ends at 60 s");
  now = 0;
  events.clear();
  r.start(prog, now, true);
  bool hit = false;
  for (; now <= 70000; now += 2) {
    r.setHeld(true);
    bool more = r.step(b, now);
    hit |= r.takeLimitHit();
    if (!more) break;
  }
  CHECK(hit);
  CHECK(events.find("60500 eyes reset") != std::string::npos);
  CHECK(b.outs == 0);

  puts("Stopped while holding: what it switched on goes off, eyes reset");
  now = 0;
  events.clear();
  b.outs = 0x01;  // Fans 1 was already on: not the script's to undo
  CHECK(parses("on Fans 1, Motor 1\neyes rainbow fast\nhold forever\n"));
  r.start(prog, now, true);
  run(r, b, 1000, [](uint32_t) { return true; });
  CHECK(r.running());
  r.abort(b);
  printf("%s", events.c_str());
  CHECK(b.outs == 0x01);
  CHECK(events.find("eyes reset") != std::string::npos);

  puts("A command fails: the run stops and undoes");
  now = 0;
  events.clear();
  b.outs = 0;
  b.refuse = 0x20;  // J506
  CHECK(parses("on Motor 1\nwait 100\non Motor 2\nhold\n"));
  r.start(prog, now, true);
  run(r, b, 1000, [](uint32_t) { return true; });
  CHECK(r.failed());
  printf("  error: %s\n", r.error());
  CHECK(!strncmp(r.error(), "line 3: ", 8));
  CHECK(b.outs == 0);
  b.refuse = 0;

  puts("Toggle a fan group: press 1 on, press 2 off");
  CHECK(parses("toggle Fans 2"));
  now = 0;
  r.start(prog, now, true);
  run(r, b, 100, [](uint32_t) { return true; });
  CHECK(b.outs == 0x02);
  r.start(prog, now, true);
  run(r, b, 200, [](uint32_t) { return true; });
  CHECK(b.outs == 0x00);

  puts("Fan speed cycle 60/80/100, then up and down");
  CHECK(parses("fan speed cycle 60% 80% 100%"));
  b.fan = 100;
  int seen[4];
  for (int k = 0; k < 4; k++) {
    r.start(prog, now, false);
    run(r, b, now + 10, [](uint32_t) { return false; });
    seen[k] = b.fan;
  }
  CHECK(seen[0] == 60 && seen[1] == 80 && seen[2] == 100 && seen[3] == 60);
  CHECK(parses("fans speed down 20%"));
  r.start(prog, now, false);
  run(r, b, now + 10, [](uint32_t) { return false; });
  CHECK(b.fan == 50);  // not below 50 %
  CHECK(parses("fan speed up"));
  r.start(prog, now, false);
  run(r, b, now + 10, [](uint32_t) { return false; });
  CHECK(b.fan == 60);

  puts("Repeat 3 times, and repeat while held");
  CHECK(parses("repeat 3 times\n on 7\n wait 100\n off 7\n wait 100\nnext\n"));
  now = 0;
  events.clear();
  r.start(prog, now, false);
  run(r, b, 5000, [](uint32_t) { return false; });
  CHECK(events == "0 J507 on\n100 J507 off\n200 J507 on\n300 J507 off\n400 J507 on\n500 J507 off\n");
  CHECK(parses("repeat while held\n toggle 8\n wait 250ms\nend repeat\noff 8\n"));
  now = 0;
  events.clear();
  r.start(prog, now, true);
  run(r, b, 5000, [](uint32_t t) { return t < 900; });
  printf("%s", events.c_str());
  // Released at 900: the loop ends at its next pass (1000), then "off 8".
  CHECK(events == "0 J508 on\n250 J508 off\n500 J508 on\n750 J508 off\n1000 J508 off\n");

  puts("Wait press: press again to let go");
  CHECK(parses("on motors\nwait press forever\noff motors"));
  now = 0;
  r.start(prog, now, true);
  run(r, b, 3000, [](uint32_t) { return false; });
  CHECK(r.running() && b.outs == 0xF0);
  r.press();
  r.step(b, now);
  CHECK(!r.running() && b.outs == 0);

  puts("Eyes: colours, brightness, speed, fade");
  CHECK(parses("eyes #ff8000 60% fade 300ms\neyes blink red blue 2s\neyes flicker speed 80\n"
               "eyes fire\neyes off fade 1s\neyes normal"));
  CHECK(prog.steps[0].eyes.color == 0xFF8000 && prog.steps[0].eyes.pct == 60 &&
        prog.steps[0].eyes.fadeMs == 300);
  CHECK(prog.steps[1].eyes.fx == xs::FX_BLINK && prog.steps[1].eyes.color2 == 0x0000FF &&
        prog.steps[1].eyes.periodMs == 2000);
  CHECK(prog.steps[2].eyes.periodMs == xs::speedToMs(80));
  CHECK(xs::speedToMs(1) == 8000 && xs::speedToMs(100) == 125);
  CHECK(parses("eyes random\neyes throb random each slow\neyes random same 40%"));
  CHECK(prog.steps[0].eyes.random == xs::RANDOM_SAME && prog.steps[0].eyes.fx == xs::FX_STEADY);
  CHECK(prog.steps[1].eyes.random == xs::RANDOM_EACH && prog.steps[1].eyes.fx == xs::FX_THROB);
  CHECK(prog.steps[2].eyes.random == xs::RANDOM_SAME && prog.steps[2].eyes.pct == 40);
  CHECK(error("eyes red random").find("must be the first colour") != std::string::npos);

  puts("Parse errors");
  struct {
    const char *text, *want;
  } bad[] = {
      {"strat Motor 1", "1: unknown command \"strat\""},
      {"on Motor 9", "1: no output called \"Motor 9\""},
      {"wait", "1: wait: give a time"},
      {"wait 11min", "1: wait: give a time"},
      {"# only a comment", "0: the script has no commands"},
      {"repeat\n on 5\nnext", "1: repeat forever needs a wait inside"},
      {"on 5\nnext", "2: next without repeat"},
      {"repeat 2\n wait 1s", "1: repeat without next"},
      {"eyes", "1: eyes: say what"},
      {"eyes normal red", "1: eyes normal: only \"fade <time>\" can follow"},
      {"eyes blink red 50ms", "1: eyes: the effect can't repeat faster"},
      {"eyes red 120%", "1: eyes: brightness is 0% to 100%"},
      {"fan speed 40%", "1: fan speed: give 50%-100%"},
      {"fan speed cycle 80% 60%", "1: fan speed cycle: list the levels slowest first"},
      {"hold 5 apples", "1: hold: add nothing"},
  };
  for (auto &t : bad) {
    std::string e = error(t.text);
    bool ok = e.compare(0, strlen(t.want), t.want) == 0;
    std::string shown = t.text;
    for (auto &c : shown)
      if (c == '\n') c = '|';
    printf("  %-28s -> %s\n", shown.c_str(), e.c_str());
    if (!ok) {
      printf("     expected: %s\n", t.want);
      failures++;
    }
  }
  CHECK(parses("eyes red   # a comment\neyes #00ff00 // another\n#comment line\n"));
  CHECK(prog.n == 2 && prog.steps[1].eyes.color == 0x00FF00);

  printf(failures ? "\n%d FAILED\n" : "\nall passed\n", failures);
  return failures != 0;
}
