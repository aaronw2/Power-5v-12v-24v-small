// PowerBoardApp - test of the colour maths and the ambient light dimming
// (app.cpp), on the PC: run_light_test.sh cuts the code out of app.cpp.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "config.h"
using std::min;

// Stand-ins for what the cut-out code uses.
struct {
  bool lightOn = true, lightStatus = true;
  uint8_t lightDarkPct = LIGHT_DARK_PCT;
  uint16_t lightDarkLux = LIGHT_DARK_LUX, lightBrightLux = LIGHT_BRIGHT_LUX;
} S;
struct {
  bool lightFound, lightOk;
  uint8_t lightMisses;
  float lux;
} M;
static void appLog(const char *, ...) {}
static int stubResult = 1;
static float stubLux = 50;
static bool lightBegin() { return true; }
static int lightRead(float &lux) {
  lux = stubLux;
  return stubResult;
}

#include "light_block.inc"
#include "light_mix.inc"

static int fails;
#define CHECK(c, ...)                \
  do {                               \
    if (!(c)) {                      \
      fails++;                       \
      printf("FAIL: " __VA_ARGS__);  \
      printf("\n");                  \
    }                                \
  } while (0)

static double channel(uint32_t c, int i) { return c >> (16 - 8 * i) & 0xFF; }

int main() {
  const uint32_t cols[] = {0x00A0FF, 0xFFA000, 0x00FF00, 0xFF0000,
                           0x808080, 0x123456, 0xFFFFFF};
  // Full brightness changes nothing; mixing a colour with itself neither.
  for (uint32_t c : cols) {
    CHECK(scale(c, 100) == c, "scale(%06X, 100) = %06X", (unsigned)c, (unsigned)scale(c, 100));
    CHECK(scale(c, 0) == 0, "scale(%06X, 0)", (unsigned)c);
    CHECK(mix(c, c, 0.37f) == c, "mix(%06X, itself)", (unsigned)c);
    CHECK(mix(0, c, 1) == c && mix(c, 0, 0) == c, "mix ends %06X", (unsigned)c);
  }
  // The hue holds: PWM channel ratios at lower light match the colour's own.
  double worst = 0;
  for (uint32_t c : cols)
    for (float k : {0.6f, 0.3f, 0.1f, 0.05f})
      for (int pct : {100, 40, 15}) {
        uint32_t p = toPwm(scale(c, pct), k);
        double full[3], got[3];
        for (int i = 0; i < 3; i++) {
          full[i] = toLight((uint8_t)channel(c, i));
          got[i] = channel(p, i);
        }
        int m = full[0] >= full[1] && full[0] >= full[2] ? 0 : full[1] >= full[2] ? 1 : 2;
        if (got[m] < 20) continue;  // too few PWM steps to judge
        for (int i = 0; i < 3; i++)
          worst = std::max(worst, fabs(full[i] / full[m] - got[i] / got[m]));
      }
  printf("largest channel ratio error (brightest channel >= 20 steps): %.3f\n", worst);
  CHECK(worst < 0.02, "hue shift %.3f", worst);
  // Brightness is a share of the light: 40 % white = 40 % PWM.
  CHECK(toPwm(scale(0xFFFFFF, 40), 1) == 0x666666, "40 %% white = %06X",
        (unsigned)toPwm(scale(0xFFFFFF, 40), 1));
  // Eye light for the light measured.
  M.lightOk = true;
  M.lux = 1;
  float dark = lightTarget();
  M.lux = LIGHT_DARK_LUX;
  CHECK(lightTarget() == dark, "dark threshold");
  M.lux = 0;
  CHECK(lightTarget() == dark, "0 lx");
  M.lux = LIGHT_BRIGHT_LUX;
  CHECK(lightTarget() == 1, "bright threshold");
  M.lux = 5000;
  CHECK(lightTarget() == 1, "above the range");
  M.lux = sqrtf((float)LIGHT_DARK_LUX * LIGHT_BRIGHT_LUX);
  float mid = lightTarget();
  printf("dark: light %.3f; log middle: light %.3f\n", powf(dark, LED_GAMMA),
         powf(mid, LED_GAMMA));
  CHECK(fabsf(powf(dark, LED_GAMMA) - LIGHT_DARK_PCT / 100.0f) < 1e-3, "dark share");
  CHECK(fabsf(mid - (dark + 1) / 2) < 1e-3, "even steps in log(lux)");
  S.lightOn = false;
  CHECK(lightTarget() == 1, "dimming off");
  S.lightOn = true;
  M.lightOk = false;
  CHECK(lightTarget() == 1, "no sensor");
  // Smoothing as updateLeds() does it, every 20 ms: about a second.
  float level = 1, target = dark;
  int t = 0, t90 = -1, t96 = -1;
  while (t < 3000) {
    t += 20;
    level += (target - level) * (1 - expf(-20.0f / LIGHT_TAU_MS));
    float done = (1 - level) / (1 - target);
    if (t90 < 0 && done >= 0.90f) t90 = t;
    if (t96 < 0 && done >= 0.96f) t96 = t;
  }
  printf("a step: 90 %% after %d ms, 96 %% after %d ms\n", t90, t96);
  CHECK(t96 >= 800 && t96 <= 1200, "about a second");
  // The sensor comes and goes.
  M = {};
  readLight();
  CHECK(M.lightFound && !M.lightOk, "found, no reading yet");
  readLight();
  CHECK(M.lightOk && M.lux == stubLux, "reading");
  stubResult = -1;
  for (int i = 1; i < LIGHT_MISSES; i++) readLight();
  CHECK(M.lightFound && M.lightOk, "a few misses keep it");
  readLight();
  CHECK(!M.lightFound && !M.lightOk, "gone after LIGHT_MISSES");
  stubResult = 1;
  readLight();
  CHECK(M.lightFound && !M.lightOk, "back: found again");
  printf(fails ? "%d FAILED\n" : "all passed\n", fails);
  return fails != 0;
}
