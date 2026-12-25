/// @file FanControl.cpp
/// @brief PwmFan implementation. See FanControl.h.
#include "FanControl.h"

#ifndef ESP_ARDUINO_VERSION_MAJOR
#define ESP_ARDUINO_VERSION_MAJOR 2
#endif

namespace {
constexpr uint32_t LEDC_CLOCK_HZ = 80000000;  // APB clock used by LEDC
constexpr uint32_t TACH_MIN_US = 300;         // ignore edges closer than this

float clampPct(float p) {
  if (!(p > 0)) return 0;  // also catches NaN
  return p > 100 ? 100 : p;
}

// Finest resolution the LEDC timer allows at this frequency (max 14 bits).
uint8_t resolutionFor(uint32_t freqHz) {
  uint8_t bits = 1;
  while (bits < 14 && (LEDC_CLOCK_HZ / freqHz) >= (2u << bits)) bits++;
  return bits;
}
}  // namespace

bool PwmFan::begin(int pwmPin, int tachPin, bool inverted, float initialDuty,
                   uint32_t freqHz, uint8_t ledcChannel) {
  if (pwmPin < 0 || freqHz == 0) return false;
  pwmPin_ = pwmPin;
  inverted_ = inverted;
  channel_ = ledcChannel;
  uint8_t bits = resolutionFor(freqHz);
  // Writing (2^bits - 1) gives a steady 100 % output on the ESP32 core.
  maxCount_ = (1u << bits) - 1;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  if (!ledcAttach(pwmPin_, freqHz, bits)) return false;
#else
  if (ledcSetup(channel_, freqHz, bits) == 0) return false;
  ledcAttachPin(pwmPin_, channel_);
#endif
  applied_ = -1;  // force the first write
  level_ = 0;
  requested_ = clampPct(initialDuty);
  apply(requested_);

  tachPin_ = tachPin;
  if (tachPin_ >= 0) {
    pinMode(tachPin_, INPUT);  // external pull-up (R615 on the Power board)
    pulses_ = 0;
    lastEdgeUs_ = micros();
    attachInterruptArg(digitalPinToInterrupt(tachPin_), tachIsr, this, FALLING);
  }
  windowStart_ = millis();
  windowPulses_ = 0;
  rpm_ = 0;
  rpmSampleStart_ = windowStart_;
  stalled_ = false;
  return true;
}

void PwmFan::end() {
  if (tachPin_ >= 0) detachInterrupt(digitalPinToInterrupt(tachPin_));
  if (pwmPin_ >= 0) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcDetach(pwmPin_);
#else
    ledcDetachPin(pwmPin_);
#endif
    pinMode(pwmPin_, INPUT);
  }
  pwmPin_ = tachPin_ = -1;
}

// ---- Speed -----------------------------------------------------------------

void PwmFan::setDuty(float percent) {
  requested_ = clampPct(percent);
  autoMode_ = false;
  apply(target());
}

void PwmFan::setMinDuty(float percent) {
  minDuty_ = clampPct(percent);
  apply(target());
}

void PwmFan::setMaxDuty(float percent) {
  maxDuty_ = clampPct(percent);
  apply(target());
}

void PwmFan::setKick(float percent, uint32_t ms) {
  kickDuty_ = clampPct(percent);
  kickMs_ = ms;
  if (ms == 0) kicking_ = false;
}

void PwmFan::boost(uint32_t ms) {
  boosting_ = ms > 0;
  boostStart_ = millis();
  boostMs_ = ms;
  apply(target());
}

float PwmFan::target() const {
  if (boosting_) return maxDuty_;
  if (autoMode_) return curveDuty();
  return requested_;
}

// Limit a requested duty, handle the kick start, and write it.
void PwmFan::apply(float percent) {
  float lvl = clampPct(percent);
  if (lvl > 0) {
    float lo = minDuty_ < maxDuty_ ? minDuty_ : maxDuty_;
    if (lvl < lo) lvl = lo;
    if (lvl > maxDuty_) lvl = maxDuty_;
  }
  uint32_t now = millis();
  if (lvl > 0 && level_ == 0) {  // starting from a stop
    runningSince_ = now;
    stalled_ = false;
    if (kickMs_ > 0) {
      kicking_ = true;
      kickStart_ = now;
    }
  }
  if (lvl == 0) {
    kicking_ = false;
    stalled_ = false;
  }
  level_ = lvl;

  float out = lvl;
  if (kicking_) {
    float k = kickDuty_ < maxDuty_ ? kickDuty_ : maxDuty_;
    if (k > out) out = k;
  }
  if (out != applied_) writeHw(out);
}

void PwmFan::writeHw(float percent) {
  applied_ = percent;
  if (pwmPin_ < 0) return;
  uint32_t count = (uint32_t)(percent * maxCount_ / 100.0f + 0.5f);
  if (count > maxCount_) count = maxCount_;
  // Inverted: the GPIO drives a transistor that pulls the fan's PWM wire
  // low, so a high GPIO means a low (slow) fan input.
  if (inverted_) count = maxCount_ - count;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(pwmPin_, count);
#else
  ledcWrite(channel_, count);
#endif
}

// ---- Temperature control ---------------------------------------------------

void PwmFan::setCurve(float offC, float startC, float fullC) {
  if (startC < offC) startC = offC;
  if (fullC <= startC) fullC = startC + 1;
  offC_ = offC;
  startC_ = startC;
  fullC_ = fullC;
  autoMode_ = true;
  setTemperature(tempC_);
}

void PwmFan::setTemperature(float celsius) {
  tempC_ = celsius;
  if (!isnan(celsius)) {
    if (celsius >= startC_) curveOn_ = true;
    if (celsius < offC_) curveOn_ = false;
  }
  if (autoMode_) apply(target());
}

float PwmFan::curveDuty() const {
  if (isnan(tempC_)) return maxDuty_;  // no reading yet: play safe
  if (!curveOn_) return 0;
  if (tempC_ >= fullC_) return maxDuty_;
  if (tempC_ <= startC_) return minDuty_;
  return minDuty_ +
         (maxDuty_ - minDuty_) * (tempC_ - startC_) / (fullC_ - startC_);
}

// ---- Tach ------------------------------------------------------------------

void PwmFan::setStallLimits(uint32_t belowRpm, uint32_t afterMs) {
  stallRpm_ = belowRpm;
  stallAfterMs_ = afterMs;
}

void IRAM_ATTR PwmFan::tachIsr(void *self) {
  PwmFan *f = static_cast<PwmFan *>(self);
  uint32_t now = micros();
  if (now - f->lastEdgeUs_ >= TACH_MIN_US) {
    f->lastEdgeUs_ = now;
    f->pulses_ = f->pulses_ + 1;
  }
}

// ---- Loop ------------------------------------------------------------------

void PwmFan::update() {
  uint32_t now = millis();
  if (boosting_ && now - boostStart_ >= boostMs_) boosting_ = false;
  if (kicking_ && now - kickStart_ >= kickMs_) kicking_ = false;
  apply(target());

  if (tachPin_ < 0) return;
  uint32_t elapsed = now - windowStart_;
  if (elapsed >= windowMs_) {
    uint32_t p = pulses_;
    uint32_t n = p - windowPulses_;
    rpm_ = (uint32_t)((uint64_t)n * 60000u / ((uint64_t)ppr_ * elapsed));
    rpmSampleStart_ = windowStart_;
    windowPulses_ = p;
    windowStart_ = now;

    // Stall check on each new sample. Only trust a sample that started
    // after the fan was told to run, and after the start-up time.
    bool settled = (int32_t)(rpmSampleStart_ - runningSince_) >= 0 &&
                   now - runningSince_ >= stallAfterMs_;
    if (level_ > 0 && settled && rpm_ < stallRpm_) {
      if (!stalled_) {
        stalled_ = true;
        if (stallCb_) stallCb_(*this);
      }
    } else if (level_ == 0 || rpm_ >= stallRpm_) {
      stalled_ = false;
    }
  }
}
