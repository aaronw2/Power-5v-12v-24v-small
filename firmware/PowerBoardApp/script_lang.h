// PowerBoardApp - expression scripts: the language and the runner.
//
// Plain C++ without Arduino, so it can be tested on a PC
// (test/script_test.cpp). scripts.cpp connects it to the board: the
// buttons on J205, the outputs and the eyes.
//
// A script is one command per line; # starts a comment. Example:
//
//   eyes throb red          # eyes throbbing red
//   on Motor 1              # start motor 1 (J505)
//   wait 500ms
//   on Motor 2
//   hold                    # while the button stays pressed
//   eyes normal
//   off Motor 2
//   wait 500ms
//   off Motor 1
//   end
//
// README.md lists every command.
#pragma once
#include <stddef.h>
#include <stdint.h>

namespace xs {

constexpr int MAX_STEPS = 64;  // commands in one script
constexpr int MAX_DEPTH = 4;   // repeat inside repeat
constexpr int MAX_LINE_LEN = 160;  // characters in one line
constexpr uint32_t FOREVER = 0xFFFFFFFFu;
constexpr uint32_t WAIT_LIMIT_MS = 60000;  // hold and wait press, unless given
constexpr uint32_t TIME_MAX_MS = 600000;   // 10 minutes
constexpr uint8_t SETTINGS_PCT = 255;      // brightness: the eye setting

// Eye effects. The eye settings can use STEADY..FIRE; scripts also OFF and
// NORMAL (back to the settings).
enum Fx : uint8_t {
  FX_STEADY, FX_THROB, FX_BLINK, FX_RAINBOW, FX_FLICKER, FX_FIRE,
  FX_OFF, FX_NORMAL
};
constexpr int FX_SETTABLE = FX_FIRE + 1;
const char *fxName(uint8_t fx);  // "steady", "throb", ...
int fxFromName(const char *name);  // FX_STEADY..FX_FIRE, or -1
// Speed 1..100 to the effect's period: 8 s at 1, about 1 s at 50,
// 125 ms at 100 (a throb or blink cycle).
uint32_t speedToMs(int speed);

enum Random : uint8_t { RANDOM_NONE, RANDOM_SAME, RANDOM_EACH };

struct Eyes {
  uint8_t fx;
  uint8_t random;  // a random colour for all eyes, or one for each eye
  uint8_t pct;  // brightness 0..100, or SETTINGS_PCT
  bool hasColor, hasColor2;  // else the eye colours, and dark
  uint32_t color, color2;    // 0xRRGGBB
  uint32_t periodMs;         // 0 = the eye speed setting
  uint32_t fadeMs;           // change over this long
};

enum Op : uint8_t {
  OP_ON, OP_OFF, OP_TOGGLE, OP_WAIT, OP_HOLD, OP_WAIT_PRESS, OP_EYES,
  OP_FAN, OP_REPEAT, OP_NEXT, OP_END
};
constexpr int16_t REP_FOREVER = -1, REP_HELD = -2;
// Fan speed: percent of 12 V on the fan rail (all fan groups together).
enum FanMode : uint8_t { FAN_SET, FAN_UP, FAN_DOWN, FAN_CYCLE };
constexpr int FAN_MIN_PCT = 50;  // 6 V: the lowest the rail goes
constexpr int FAN_LEVELS = 6;

struct Step {
  Op op;
  uint8_t mask;   // ON, OFF, TOGGLE: outputs (bit 0 = J501)
  uint8_t mode;   // FAN: FanMode
  uint8_t nLevels;
  uint8_t levels[FAN_LEVELS];  // FAN: percent (SET, CYCLE) or step (UP, DOWN)
  uint16_t line;  // in the text, from 1
  int16_t count;  // REPEAT: times, REP_FOREVER or REP_HELD
  int16_t jump;   // REPEAT: the step after its NEXT; NEXT: its REPEAT
  uint32_t ms;    // WAIT; HOLD, WAIT_PRESS, REPEAT while held: the limit
  Eyes eyes;      // EYES
};

struct Program {
  Step steps[MAX_STEPS];
  int n;
};

// The outputs' own names ("Motor 1"): return the mask of the output with
// this name (case ignored), or 0. Numbers 1-8, J501-J508, fans, motors and
// all are known without it.
typedef uint8_t (*NameLookup)(const char *name, void *ctx);

struct ParseError {
  int line;  // 0 = the whole script
  char text[96];
};

bool parse(const char *text, Program &out, NameLookup names, void *ctx,
           ParseError &err);

// What a running script acts on.
class Host {
 public:
  // Switch output index (0 = J501) on or off: nullptr or "" when done,
  // else why not.
  virtual const char *output(int index, bool on) = 0;
  virtual bool outputOn(int index) = 0;  // wanted on now
  // Fan speed in percent of 12 V (FAN_MIN_PCT..100): nullptr or "" when done.
  virtual const char *fanSpeed(int pct) = 0;
  virtual int fanSpeedNow() = 0;
  // Change the eyes; nullptr = back to the settings at once.
  virtual void eyes(const Eyes *e) = 0;

 protected:
  ~Host() = default;
};

class Runner {
 public:
  void start(const Program &p, uint32_t now, bool held);
  // Runs commands until one has to wait. Returns false once the script has
  // ended: done, stopped or failed (error() says why).
  bool step(Host &h, uint32_t now);
  void press() { pressed_ = true; }  // the trigger again: "wait press"
  void setHeld(bool held) { held_ = held; }
  // Stop early: the outputs this run switched on go off, and the eyes go
  // back to the settings if it changed them.
  void abort(Host &h);
  bool running() const { return state_ == RUNNING; }
  bool failed() const { return state_ == FAILED; }
  bool held() const { return held_; }
  int line() const;  // of the command running now
  const char *error() const { return err_; }
  // A wait for the user ended at its time limit (e.g. a stuck button)
  // since the last call.
  bool takeLimitHit() {
    bool b = limitHit_;
    limitHit_ = false;
    return b;
  }

 private:
  struct Frame {
    int16_t start;
    int16_t left;
    uint32_t t0;
  };
  enum State : uint8_t { IDLE, RUNNING, DONE, FAILED };
  void undo(Host &h);
  bool waitingFor(uint32_t limit, uint32_t since, uint32_t now);
  bool fail(Host &h, int line, const char *why);
  Program prog_;
  State state_ = IDLE;
  int pc_ = 0;
  bool timing_ = false, held_ = false, pressed_ = false, eyesChanged_ = false;
  bool limitHit_ = false;
  uint32_t t0_ = 0;
  uint8_t on_ = 0;  // outputs this run switched on
  Frame stack_[MAX_DEPTH];
  int depth_ = 0;
  char err_[128] = "";
};

}  // namespace xs
