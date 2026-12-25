// PowerBoardApp - expression scripts: parser and runner (see script_lang.h)
#include "script_lang.h"
#include <ctype.h>
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace xs {

// ---- Words ------------------------------------------------------------------------------------
static bool ieq(const char *a, const char *b) {
  for (; *a && *b; a++, b++)
    if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
  return *a == *b;
}

static char *trim(char *s) {
  while (isspace((unsigned char)*s)) s++;
  char *e = s + strlen(s);
  while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
  return s;
}

// Splits at spaces, in place. Returns the number of words, -1 if too many.
static int split(char *s, char **tok, int max) {
  int n = 0;
  while (*s) {
    while (isspace((unsigned char)*s)) *s++ = 0;
    if (!*s) break;
    if (n == max) return -1;
    tok[n++] = s;
    while (*s && !isspace((unsigned char)*s)) s++;
  }
  return n;
}

static bool hex6(const char *s) {
  for (int i = 0; i < 6; i++)
    if (!isxdigit((unsigned char)s[i])) return false;
  return s[6] == 0 || isspace((unsigned char)s[6]);
}

// "# ..." or "// ..." ends the line. A "#" that starts a word is a comment
// too, unless it is a colour like #ff0000 after the command.
static void stripComment(char *s) {
  char *first = s;
  while (isspace((unsigned char)*first)) first++;
  for (char *p = s; *p; p++) {
    if (*p == '\r') {
      *p = 0;
      return;
    }
    bool wordStart = p == s || isspace((unsigned char)p[-1]);
    if (!wordStart) continue;
    if ((*p == '#' && (p == first || !hex6(p + 1))) || (p[0] == '/' && p[1] == '/')) {
      *p = 0;
      return;
    }
  }
}

// ---- Effects ----------------------------------------------------------------------------------
static const char *const FX_NAMES[] = {"steady", "throb", "blink", "rainbow",
                                       "flicker", "fire", "off", "normal"};

const char *fxName(uint8_t fx) {
  return fx <= FX_NORMAL ? FX_NAMES[fx] : "?";
}

int fxFromName(const char *s) {
  static const struct {
    const char *name;
    uint8_t fx;
  } A[] = {{"steady", FX_STEADY}, {"solid", FX_STEADY},   {"throb", FX_THROB},
           {"pulse", FX_THROB},   {"breathe", FX_THROB},  {"blink", FX_BLINK},
           {"flash", FX_BLINK},   {"rainbow", FX_RAINBOW}, {"flicker", FX_FLICKER},
           {"fire", FX_FIRE}};
  for (auto &a : A)
    if (ieq(s, a.name)) return a.fx;
  return -1;
}

uint32_t speedToMs(int s) {
  if (s < 1) s = 1;
  if (s > 100) s = 100;
  return (uint32_t)(8000.0 * pow(64.0, -(s - 1) / 99.0) + 0.5);
}

static bool readColor(const char *t, uint32_t &c) {
  static const struct {
    const char *name;
    uint32_t rgb;
  } C[] = {{"red", 0xFF0000},    {"orange", 0xFF5000}, {"amber", 0xFF9000},
           {"yellow", 0xFFE000}, {"lime", 0x80FF00},   {"green", 0x00FF00},
           {"teal", 0x00FF80},   {"cyan", 0x00FFFF},   {"sky", 0x0080FF},
           {"blue", 0x0000FF},   {"purple", 0x8000FF}, {"violet", 0xC000FF},
           {"magenta", 0xFF00FF}, {"pink", 0xFF2080},  {"white", 0xFFFFFF},
           {"warmwhite", 0xFFA050}, {"black", 0x000000}, {"dark", 0x000000}};
  if (*t == '#') t++;
  if (strlen(t) == 6 && hex6(t)) {
    c = strtoul(t, nullptr, 16);
    return true;
  }
  for (auto &x : C)
    if (ieq(t, x.name)) {
      c = x.rgb;
      return true;
    }
  return false;
}

// ---- Times ------------------------------------------------------------------------------------
static bool unitWord(const char *u, double &mult) {
  static const struct {
    const char *name;
    double mult;
  } U[] = {{"ms", 1},         {"s", 1000},     {"sec", 1000},  {"secs", 1000},
           {"second", 1000},  {"seconds", 1000}, {"m", 60000}, {"min", 60000},
           {"mins", 60000},   {"minute", 60000}, {"minutes", 60000}};
  for (auto &x : U)
    if (ieq(u, x.name)) {
      mult = x.mult;
      return true;
    }
  return false;
}

// A time at tok[k]: "500" (ms), "500ms", "1.5s", "2 min". Returns the words
// used, 0 if tok[k] isn't a number, -1 if it is a bad time.
static int readTime(char **tok, int n, int k, uint32_t &ms) {
  if (k >= n) return 0;
  char *end;
  double v = strtod(tok[k], &end);
  if (end == tok[k] || !isdigit((unsigned char)tok[k][strspn(tok[k], ".")])) return 0;
  if (!(v >= 0)) return -1;
  double mult = 1;
  int used = 1;
  if (*end) {
    if (!unitWord(end, mult)) return -1;
  } else if (k + 1 < n && unitWord(tok[k + 1], mult)) {
    used = 2;
  }
  double t = v * mult;
  if (t > TIME_MAX_MS) return -1;
  ms = (uint32_t)(t + 0.5);
  return used;
}

// After hold, wait press and repeat while held: nothing (WAIT_LIMIT_MS),
// "forever", or [max|for] <time>. False if the words don't fit.
static bool readLimit(char **tok, int n, int k, uint32_t &ms) {
  ms = WAIT_LIMIT_MS;
  if (k >= n) return true;
  if (ieq(tok[k], "forever")) {
    ms = FOREVER;
    return k + 1 == n;
  }
  if (ieq(tok[k], "max") || ieq(tok[k], "for")) k++;
  int used = readTime(tok, n, k, ms);
  return used > 0 && k + used == n;
}

// ---- Parser -----------------------------------------------------------------------------------
static bool fail(ParseError &err, int line, const char *fmt, ...) {
  err.line = line;
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(err.text, sizeof err.text, fmt, ap);
  va_end(ap);
  return false;
}

static uint8_t builtinOutput(const char *t) {
  if (ieq(t, "fans")) return 0x0F;
  if (ieq(t, "motors")) return 0xF0;
  if (ieq(t, "all")) return 0xFF;
  if ((t[0] == 'J' || t[0] == 'j') && t[1] == '5' && t[2] == '0' && t[3] >= '1' &&
      t[3] <= '8' && !t[4])
    return 1 << (t[3] - '1');
  if (!strncasecmp(t, "output ", 7)) t = trim((char *)t + 7);
  if (t[0] >= '1' && t[0] <= '8' && !t[1]) return 1 << (t[0] - '1');
  return 0;
}

// "Motor 1, Motor 2" or "5, 6" or "motors".
static bool readOutputs(char *list, uint8_t &mask, NameLookup names, void *ctx,
                        ParseError &err, int line) {
  mask = 0;
  if (!*list) return fail(err, line, "say which outputs, e.g. \"on Motor 1\" or \"on 5, 6\"");
  char *p = list;
  for (;;) {
    char *comma = strchr(p, ',');
    if (comma) *comma = 0;
    char *t = trim(p);
    if (!*t) return fail(err, line, "an output is missing between the commas");
    uint8_t m = names ? names(t, ctx) : 0;
    if (!m) m = builtinOutput(t);
    if (!m) return fail(err, line, "no output called \"%.40s\"", t);
    mask |= m;
    if (!comma) return true;
    p = comma + 1;
  }
}

static bool readPct(const char *t, int lo, uint8_t &v) {
  char *end;
  long x = strtol(t, &end, 10);
  if (end == t || (*end && strcmp(end, "%")) || x < lo || x > 100) return false;
  v = x;
  return true;
}

// fan speed 75% | up [10%] | down [10%] | cycle 60% 80% 100%
static bool readFan(char **tok, int n, Step &st, ParseError &err, int line) {
  const char *how = "fan speed: give 50%-100%, up, down, or cycle with levels, e.g. \"fan speed cycle 60% 80% 100%\"";
  if (n < 2 || !ieq(tok[0], "speed")) return fail(err, line, "%s", how);
  if (ieq(tok[1], "up") || ieq(tok[1], "down")) {
    st.mode = ieq(tok[1], "up") ? FAN_UP : FAN_DOWN;
    st.levels[0] = 10;
    st.nLevels = 1;
    if (n == 3 && !readPct(tok[2], 1, st.levels[0])) return fail(err, line, "%s", how);
    if (n > 3) return fail(err, line, "%s", how);
  } else if (ieq(tok[1], "cycle") || ieq(tok[1], "next")) {
    st.mode = FAN_CYCLE;
    if (n < 4 || n - 2 > FAN_LEVELS)
      return fail(err, line, "fan speed cycle: give 2 to %d levels", FAN_LEVELS);
    for (int k = 2; k < n; k++) {
      if (!readPct(tok[k], FAN_MIN_PCT, st.levels[st.nLevels]))
        return fail(err, line, "fan speed cycle: levels are 50%% to 100%%");
      if (st.nLevels && st.levels[st.nLevels] <= st.levels[st.nLevels - 1])
        return fail(err, line, "fan speed cycle: list the levels slowest first");
      st.nLevels++;
    }
  } else {
    st.mode = FAN_SET;
    st.nLevels = 1;
    if (n != 2 || !readPct(tok[1], FAN_MIN_PCT, st.levels[0]))
      return fail(err, line, "%s", how);
  }
  return true;
}

static bool readEyes(char **tok, int n, Eyes &e, ParseError &err, int line) {
  memset(&e, 0, sizeof e);
  e.fx = FX_STEADY;
  e.pct = SETTINGS_PCT;
  if (!n)
    return fail(err, line, "eyes: say what, e.g. \"eyes red\", \"eyes throb red\" or \"eyes normal\"");
  int k = 0, colors = 0;
  bool fxGiven = true, periodGiven = false;
  if (ieq(tok[0], "normal")) e.fx = FX_NORMAL;
  else if (ieq(tok[0], "off")) e.fx = FX_OFF;
  else if (fxFromName(tok[0]) >= 0) e.fx = fxFromName(tok[0]);
  else fxGiven = false;
  if (fxGiven) k = 1;
  while (k < n) {
    const char *t = tok[k];
    size_t len = strlen(t);
    uint32_t c;
    if (len > 1 && t[len - 1] == '%') {
      char *end;
      long v = strtol(t, &end, 10);
      if (end != t + len - 1 || v < 0 || v > 100)
        return fail(err, line, "eyes: brightness is 0%% to 100%%");
      e.pct = v;
      k++;
    } else if (ieq(t, "random")) {
      if (colors) return fail(err, line, "eyes: \"random\" must be the first colour");
      bool each = k + 1 < n && (ieq(tok[k + 1], "each") || ieq(tok[k + 1], "different"));
      bool same = k + 1 < n && ieq(tok[k + 1], "same");
      e.random = each ? RANDOM_EACH : RANDOM_SAME;
      colors = 1;
      k += each || same ? 2 : 1;
    } else if (readColor(t, c)) {
      if (colors == 2) return fail(err, line, "eyes: two colours at most");
      (colors++ ? e.color2 : e.color) = c;
      (colors == 1 ? e.hasColor : e.hasColor2) = true;
      k++;
    } else if (ieq(t, "fade")) {
      int used = readTime(tok, n, k + 1, e.fadeMs);
      if (used <= 0) return fail(err, line, "eyes: fade needs a time, e.g. \"fade 300ms\"");
      k += 1 + used;
    } else if (ieq(t, "speed")) {
      char *end = nullptr;
      long v = k + 1 < n ? strtol(tok[k + 1], &end, 10) : 0;
      if (!end || *end || v < 1 || v > 100)
        return fail(err, line, "eyes: speed is 1 (slow) to 100 (fast)");
      e.periodMs = speedToMs(v);
      periodGiven = true;
      k += 2;
    } else if (ieq(t, "slow") || ieq(t, "medium") || ieq(t, "fast")) {
      e.periodMs = speedToMs(ieq(t, "slow") ? 25 : ieq(t, "fast") ? 75 : 50);
      periodGiven = true;
      k++;
    } else {
      int at = ieq(t, "every") ? k + 1 : k;
      int used = readTime(tok, n, at, e.periodMs);
      if (used <= 0)
        return fail(err, line, "eyes: don't know \"%.30s\"", t);
      if (e.periodMs < 100)
        return fail(err, line, "eyes: the effect can't repeat faster than every 100 ms");
      periodGiven = true;
      k = at + used;
    }
  }
  bool extras = colors || e.pct != SETTINGS_PCT || periodGiven;
  if ((e.fx == FX_NORMAL || e.fx == FX_OFF) && extras)
    return fail(err, line, "eyes %s: only \"fade <time>\" can follow", fxName(e.fx));
  if (!fxGiven && !colors)
    return fail(err, line, "eyes: give an effect or a colour first, e.g. \"eyes throb red\"");
  return true;
}

bool parse(const char *text, Program &p, NameLookup names, void *ctx, ParseError &err) {
  p.n = 0;
  err.line = 0;
  err.text[0] = 0;
  int open[MAX_DEPTH], depth = 0, lineNo = 0;
  const char *s = text ? text : "";
  while (*s) {
    lineNo++;
    const char *e = strchr(s, '\n');
    size_t len = e ? (size_t)(e - s) : strlen(s);
    if (len >= (size_t)MAX_LINE_LEN)
      return fail(err, lineNo, "line too long (%d characters at most)", MAX_LINE_LEN - 1);
    char buf[MAX_LINE_LEN];
    memcpy(buf, s, len);
    buf[len] = 0;
    s += len + (e ? 1 : 0);
    stripComment(buf);
    char *cmd = trim(buf);
    if (!*cmd) continue;

    char *rest = cmd;
    while (*rest && !isspace((unsigned char)*rest)) rest++;
    if (*rest) *rest++ = 0;
    rest = trim(rest);
    char list[MAX_LINE_LEN];
    strcpy(list, rest);  // output names keep their spaces
    char *tok[24];
    int n = split(rest, tok, 24);
    if (n < 0) return fail(err, lineNo, "too many words");
    if (p.n >= MAX_STEPS)
      return fail(err, lineNo, "too many commands (%d at most)", MAX_STEPS);

    Step &st = p.steps[p.n];
    memset(&st, 0, sizeof st);
    st.line = lineNo;
    if (ieq(cmd, "on") || ieq(cmd, "start")) {
      st.op = OP_ON;
      if (!readOutputs(list, st.mask, names, ctx, err, lineNo)) return false;
    } else if (ieq(cmd, "off") || ieq(cmd, "release")) {
      st.op = OP_OFF;
      if (!readOutputs(list, st.mask, names, ctx, err, lineNo)) return false;
    } else if (ieq(cmd, "toggle")) {
      st.op = OP_TOGGLE;
      if (!readOutputs(list, st.mask, names, ctx, err, lineNo)) return false;
    } else if (ieq(cmd, "fan") || ieq(cmd, "fans")) {
      st.op = OP_FAN;
      if (!readFan(tok, n, st, err, lineNo)) return false;
    } else if (ieq(cmd, "wait") || ieq(cmd, "delay") || ieq(cmd, "pause")) {
      if (n && ieq(tok[0], "press")) {
        st.op = OP_WAIT_PRESS;
        if (!readLimit(tok, n, 1, st.ms))
          return fail(err, lineNo, "wait press: add nothing, a time limit (e.g. 30s) or forever");
      } else if (n && ieq(tok[0], "release")) {
        st.op = OP_HOLD;
        if (!readLimit(tok, n, 1, st.ms))
          return fail(err, lineNo, "wait release: add nothing, a time limit (e.g. 30s) or forever");
      } else {
        st.op = OP_WAIT;
        int used = readTime(tok, n, 0, st.ms);
        if (used <= 0 || used != n)
          return fail(err, lineNo, "wait: give a time, e.g. 500ms or 1.5s (10 minutes at most)");
      }
    } else if (ieq(cmd, "hold")) {
      st.op = OP_HOLD;
      if (!readLimit(tok, n, 0, st.ms))
        return fail(err, lineNo, "hold: add nothing, a time limit (e.g. 30s) or forever");
    } else if (ieq(cmd, "eyes") || ieq(cmd, "eye")) {
      st.op = OP_EYES;
      if (!readEyes(tok, n, st.eyes, err, lineNo)) return false;
    } else if (ieq(cmd, "repeat")) {
      st.op = OP_REPEAT;
      if (!n || ieq(tok[0], "forever")) {
        st.count = REP_FOREVER;
        if (n > 1) return fail(err, lineNo, "repeat forever: nothing can follow");
      } else if (ieq(tok[0], "while")) {
        if (n < 2 || !(ieq(tok[1], "held") || ieq(tok[1], "pressed")))
          return fail(err, lineNo, "repeat while held: the only \"while\" there is");
        st.count = REP_HELD;
        if (!readLimit(tok, n, 2, st.ms))
          return fail(err, lineNo, "repeat while held: add nothing, a time limit or forever");
      } else {
        char *end;
        long c = strtol(tok[0], &end, 10);
        if (*end || c < 1 || c > 1000 || n > 2 || (n == 2 && !ieq(tok[1], "times")))
          return fail(err, lineNo, "repeat: give a count (1-1000), forever or while held");
        st.count = c;
      }
      if (depth == MAX_DEPTH)
        return fail(err, lineNo, "repeat inside repeat: %d deep at most", MAX_DEPTH);
      open[depth++] = p.n;
    } else if (ieq(cmd, "next") || ieq(cmd, "endrepeat") ||
               (ieq(cmd, "end") && n == 1 && ieq(tok[0], "repeat"))) {
      if (!depth) return fail(err, lineNo, "next without repeat");
      st.op = OP_NEXT;
      int r = open[--depth];
      st.jump = r;
      p.steps[r].jump = p.n + 1;
      if (p.steps[r].count < 0) {  // must wait somewhere, or it would never let go
        bool waits = false;
        for (int i = r + 1; i < p.n; i++)
          waits |= p.steps[i].op == OP_WAIT || p.steps[i].op == OP_HOLD ||
                   p.steps[i].op == OP_WAIT_PRESS;
        if (!waits)
          return fail(err, p.steps[r].line, "repeat %s needs a wait inside",
                      p.steps[r].count == REP_FOREVER ? "forever" : "while held");
      }
    } else if (ieq(cmd, "end")) {
      if (n) return fail(err, lineNo, "end: nothing can follow (or \"end repeat\")");
      st.op = OP_END;
    } else {
      return fail(err, lineNo, "unknown command \"%.30s\"", cmd);
    }
    p.n++;
  }
  if (depth) return fail(err, p.steps[open[depth - 1]].line, "repeat without next");
  if (!p.n) return fail(err, 0, "the script has no commands");
  return true;
}

// ---- Runner -----------------------------------------------------------------------------------
void Runner::start(const Program &p, uint32_t now, bool held) {
  prog_ = p;
  state_ = RUNNING;
  pc_ = 0;
  timing_ = false;
  held_ = held;
  pressed_ = false;
  eyesChanged_ = false;
  limitHit_ = false;
  t0_ = now;
  on_ = 0;
  depth_ = 0;
  err_[0] = 0;
}

int Runner::line() const {
  return state_ == RUNNING && pc_ < prog_.n ? prog_.steps[pc_].line : 0;
}

void Runner::undo(Host &h) {
  for (int i = 0; i < 8; i++)
    if (on_ >> i & 1) h.output(i, false);
  on_ = 0;
  if (eyesChanged_) h.eyes(nullptr);
  eyesChanged_ = false;
}

void Runner::abort(Host &h) {
  if (state_ != RUNNING) return;
  undo(h);
  state_ = DONE;
}

bool Runner::fail(Host &h, int line, const char *why) {
  snprintf(err_, sizeof err_, "line %d: %s", line, why);
  undo(h);
  state_ = FAILED;
  return false;
}

// A limit ends a wait for the user (a stuck button, a lost web page).
bool Runner::waitingFor(uint32_t limit, uint32_t since, uint32_t now) {
  if (limit == FOREVER || now - since < limit) return true;
  limitHit_ = true;
  return false;
}

bool Runner::step(Host &h, uint32_t now) {
  if (state_ != RUNNING) return false;
  for (int guard = 0; guard < 2 * MAX_STEPS; guard++) {
    if (pc_ >= prog_.n) {
      state_ = DONE;
      return false;
    }
    const Step &s = prog_.steps[pc_];
    switch (s.op) {
      case OP_ON:
      case OP_OFF:
      case OP_TOGGLE:
        for (int i = 0; i < 8; i++) {
          if (!(s.mask >> i & 1)) continue;
          bool was = h.outputOn(i);
          bool on = s.op == OP_TOGGLE ? !was : s.op == OP_ON;
          const char *e = h.output(i, on);
          if (e && *e) return fail(h, s.line, e);
          if (on && !was)
            on_ |= 1 << i;  // only what this run switched on is undone
          else if (!on)
            on_ &= ~(1 << i);
        }
        pc_++;
        break;
      case OP_FAN: {
        int now = h.fanSpeedNow(), to = s.levels[0];
        if (s.mode == FAN_UP) to = now + s.levels[0] > 100 ? 100 : now + s.levels[0];
        if (s.mode == FAN_DOWN)
          to = now - s.levels[0] < FAN_MIN_PCT ? FAN_MIN_PCT : now - s.levels[0];
        if (s.mode == FAN_CYCLE)  // the next level up, or back to the first
          for (int k = 0; k < s.nLevels; k++)
            if (s.levels[k] > now + 1) {
              to = s.levels[k];
              break;
            }
        const char *e = h.fanSpeed(to);
        if (e && *e) return fail(h, s.line, e);
        pc_++;
        break;
      }
      case OP_WAIT:
        if (!timing_) {
          timing_ = true;
          t0_ = now;
        }
        if (now - t0_ < s.ms) return true;
        timing_ = false;
        pc_++;
        break;
      case OP_HOLD:
        if (!timing_) {
          timing_ = true;
          t0_ = now;
        }
        if (held_ && waitingFor(s.ms, t0_, now)) return true;
        timing_ = false;
        pc_++;
        break;
      case OP_WAIT_PRESS:
        if (!timing_) {
          timing_ = true;
          t0_ = now;
          pressed_ = false;  // only a press from here on
        }
        if (!pressed_ && waitingFor(s.ms, t0_, now)) return true;
        timing_ = false;
        pressed_ = false;
        pc_++;
        break;
      case OP_EYES:
        h.eyes(&s.eyes);
        eyesChanged_ = s.eyes.fx != FX_NORMAL;
        pc_++;
        break;
      case OP_REPEAT:
        if (s.count == REP_HELD && !held_) {
          pc_ = s.jump;
          break;
        }
        stack_[depth_++] = {(int16_t)(pc_ + 1), s.count, now};
        pc_++;
        break;
      case OP_NEXT: {
        Frame &f = stack_[depth_ - 1];
        const Step &r = prog_.steps[s.jump];
        bool again = r.count == REP_FOREVER ? true
                     : r.count == REP_HELD  ? held_ && waitingFor(r.ms, f.t0, now)
                                            : --f.left > 0;
        if (again) {
          pc_ = f.start;
        } else {
          depth_--;
          pc_++;
        }
        break;
      }
      case OP_END:
        pc_ = prog_.n;
        break;
    }
  }
  return true;  // a long run of quick commands: the rest next time
}

}  // namespace xs
