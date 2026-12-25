/// @file FanControl.h
/// @brief Speed control and tach reading for a 4-wire PWM fan on an ESP32.
///
/// Written for the 5 V case fan on J602 of the Power-5v-12v-24v board
/// (Wakefield-Vette DB0300305H1A-BT0), but works with any 4-wire PWM fan.
///
/// Fan PWM input (Wakefield-Vette Slim-Line datasheet, page 3): high
/// > 2.6 V, low < 0.5 V, 20-100 kHz (25 kHz nominal), sink current up to
/// 8 mA. 0 % duty stops the fan; 100 % duty or an open wire runs it at full
/// speed. Tach (FG): open collector, 2 pulses per turn.
///
/// On the Power board the ESP32 drives the fan's PWM wire through a BSS138
/// (Q601) that pulls it low, so the signal is inverted: begin() takes an
/// `inverted` flag and the library hides the inversion. All speeds in this
/// API are the fan's own duty: 0 % = stopped, 100 % = full speed.
///
/// Needs the ESP32 Arduino core (LEDC for PWM, a GPIO interrupt for the
/// tach). Core 2.x and 3.x are both supported.
///
/// MIT licence.
#pragma once
#include <Arduino.h>

/// One 4-wire PWM fan. One object per fan.
class PwmFan {
 public:
  static constexpr uint32_t DEFAULT_FREQ_HZ = 25000;  ///< fan nominal
  static constexpr uint8_t DEFAULT_PULSES_PER_REV = 2;

  /// Start PWM and (optionally) tach counting.
  /// @param pwmPin       GPIO that drives the fan's PWM wire
  /// @param tachPin      GPIO with the tach signal, or -1 for none
  /// @param inverted     true if a transistor between the GPIO and the fan
  ///                     inverts the signal (Power board: true)
  /// @param initialDuty  fan duty to start with, 0-100 %
  /// @param freqHz       PWM frequency (fan accepts 20-100 kHz)
  /// @param ledcChannel  LEDC channel, used on ESP32 core 2.x only
  /// @return false if the PWM could not be set up
  bool begin(int pwmPin, int tachPin = -1, bool inverted = true,
             float initialDuty = 0, uint32_t freqHz = DEFAULT_FREQ_HZ,
             uint8_t ledcChannel = 7);

  /// Stop PWM and the tach interrupt. The PWM pin is left as an input, so
  /// on the Power board the fan then runs at full speed.
  void end();

  // ---- Speed ---------------------------------------------------------------

  /// Set the fan duty, 0-100 %, and switch to manual control (this turns
  /// the temperature curve off). 0 stops the fan. Values between 0 and the
  /// minimum duty are raised to the minimum; values above the maximum duty
  /// are lowered to the maximum. Starting from a stop, the fan first gets
  /// the kick duty for the kick time so it starts reliably.
  void setDuty(float percent);
  void off() { setDuty(0); }
  /// Duty last asked for with setDuty().
  float requestedDuty() const { return requested_; }
  /// Duty actually sent to the fan (after limits, kick and boost).
  float duty() const { return applied_; }

  /// Lowest duty at which the fan still turns (default 20 %). The datasheet
  /// gives none: measure it with the FanTest example.
  void setMinDuty(float percent);
  /// Highest duty allowed (default 100 %). The DB03003 draws up to 0.33 A
  /// at 100 %: about 60-70 % keeps it near 0.1 A and quieter.
  void setMaxDuty(float percent);
  float minDuty() const { return minDuty_; }
  float maxDuty() const { return maxDuty_; }

  /// Kick start: duty and time used when the fan starts from a stop
  /// (default 60 % for 500 ms). A kick time of 0 turns it off.
  void setKick(float percent, uint32_t ms);

  /// Run at the maximum duty for `ms`, then go back to the requested or
  /// temperature-curve duty. Use it before the board gets hot, for example
  /// when turning on the 36 V motors: boost(30000). Calling it again
  /// extends the time. boost(0) ends it.
  void boost(uint32_t ms);
  bool boosting() const { return boosting_; }

  // ---- Temperature control -------------------------------------------------

  /// Turn on automatic control from temperature. Below `offC` the fan is
  /// off; from `startC` it runs at the minimum duty, rising linearly to the
  /// maximum duty at `fullC`. It turns off again only below `offC`
  /// (hysteresis). Call setTemperature() with new readings.
  /// Example: setCurve(45, 50, 70).
  void setCurve(float offC, float startC, float fullC);
  /// Back to manual control with setDuty(). The fan keeps its current duty.
  void manual() { autoMode_ = false; }
  bool automatic() const { return autoMode_; }
  /// Give a new temperature, in °C, to the curve. In manual mode it is only
  /// stored.
  void setTemperature(float celsius);
  float temperature() const { return tempC_; }

  // ---- Tach ----------------------------------------------------------------

  /// Tach pulses per fan revolution (default 2).
  void setPulsesPerRev(uint8_t ppr) { ppr_ = ppr ? ppr : 1; }
  /// How often rpm() is recomputed (default 1000 ms). Longer is steadier.
  void setRpmWindow(uint32_t ms) { windowMs_ = ms < 100 ? 100 : ms; }
  /// Last measured speed, in RPM. 0 if there is no tach pin.
  uint32_t rpm() const { return rpm_; }
  /// Tach pulses counted since begin().
  uint32_t pulseCount() const { return pulses_; }
  bool hasTach() const { return tachPin_ >= 0; }

  /// Stall detection: the fan counts as stalled when the duty has been at
  /// least `minDuty` for `afterMs` and the speed is below `belowRpm`
  /// (defaults: 1000 RPM, 3000 ms). Without a tach pin it never stalls.
  void setStallLimits(uint32_t belowRpm, uint32_t afterMs);
  bool stalled() const { return stalled_; }
  /// Called once each time the fan becomes stalled (from update()).
  void onStall(void (*callback)(PwmFan &fan)) { stallCb_ = callback; }

  // ---- Loop ----------------------------------------------------------------

  /// Call often from loop(): ends the kick and the boost, follows the
  /// temperature curve, measures RPM and checks for a stall.
  void update();

 private:
  float target() const;
  void apply(float percent);
  void writeHw(float percent);
  float curveDuty() const;
  static void tachIsr(void *self);

  int pwmPin_ = -1;
  int tachPin_ = -1;
  bool inverted_ = true;
  uint8_t channel_ = 7;
  uint32_t maxCount_ = 1023;

  float requested_ = 0;
  float level_ = 0;    // steady duty after limits (no kick)
  float applied_ = 0;  // duty sent to the fan
  float minDuty_ = 20;
  float maxDuty_ = 100;
  float kickDuty_ = 60;
  uint32_t kickMs_ = 500;
  bool kicking_ = false;
  uint32_t kickStart_ = 0;
  bool boosting_ = false;
  uint32_t boostStart_ = 0;
  uint32_t boostMs_ = 0;

  bool autoMode_ = false;
  bool curveOn_ = false;  // fan running under the curve (hysteresis)
  float offC_ = 45, startC_ = 50, fullC_ = 70;
  float tempC_ = NAN;

  volatile uint32_t pulses_ = 0;
  volatile uint32_t lastEdgeUs_ = 0;
  uint8_t ppr_ = DEFAULT_PULSES_PER_REV;
  uint32_t windowMs_ = 1000;
  uint32_t windowStart_ = 0;
  uint32_t windowPulses_ = 0;
  uint32_t rpm_ = 0;
  uint32_t rpmSampleStart_ = 0;

  uint32_t stallRpm_ = 1000;
  uint32_t stallAfterMs_ = 3000;
  uint32_t runningSince_ = 0;  // millis() when duty last went from 0 to >0
  bool stalled_ = false;
  void (*stallCb_)(PwmFan &) = nullptr;
};
