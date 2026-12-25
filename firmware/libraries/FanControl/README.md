# FanControl Arduino library

Speed control and tach reading for a 4-wire PWM fan on an ESP32. Written
for the 5 V case fan on **J602** of the Power-5v-12v-24v board
(Wakefield-Vette DB0300305H1A-BT0), but works with any 4-wire PWM fan.

## Use

```cpp
#include <FanControl.h>

PwmFan fan;

void setup() {
  fan.begin(14, 7);          // PWM GPIO14 (inverted by Q601), tach GPIO7
  fan.setMaxDuty(70);        // limit current and noise
  fan.setCurve(45, 50, 70);  // °C: off < 45 (113 °F), min at 50 (122 °F), max at 70 (158 °F)
}

void loop() {
  fan.setTemperature(boardTemperature());  // e.g. the TMP102
  fan.update();
}

void motorsOn() {
  fan.boost(30000);  // full (max) speed for 30 s
  // ... turn on the 36 V rail
}
```

| Area | Calls |
|---|---|
| Setup | `begin(pwm, tach, inverted, duty, freq, channel)`, `end()` |
| Speed | `setDuty(%)`, `off()`, `duty()`, `requestedDuty()` |
| Limits | `setMinDuty(%)`, `setMaxDuty(%)`, `setKick(%, ms)` |
| Temperature | `setCurve(offC, startC, fullC)`, `setTemperature(°C)`, `manual()`, `automatic()` |
| Boost | `boost(ms)`, `boosting()` |
| Tach | `rpm()`, `pulseCount()`, `setPulsesPerRev()`, `setRpmWindow(ms)` |
| Stall | `setStallLimits(rpm, ms)`, `stalled()`, `onStall(callback)` |
| Loop | `update()` |

All duties are the fan's own: **0 % = stopped, 100 % = full speed**. The
library handles the inversion when `inverted` is true (the default).

## How the duty is chosen

1. **Boost** wins while it runs: the fan gets the maximum duty.
2. Otherwise **automatic** mode (after `setCurve()`) uses the temperature
   curve, and **manual** mode (after `setDuty()`) uses the duty you set.
3. A duty above 0 is raised to the minimum and lowered to the maximum.
4. Starting from a stop, the fan gets the **kick** duty (default 60 % for
   500 ms) so it starts reliably at a low duty.

The temperature curve has hysteresis: the fan starts at `startC` and stops
only below `offC`. With no temperature given yet, automatic mode runs at
the maximum duty.

## Power board (J602)

| Signal | GPIO | Notes |
|---|---|---|
| FAN_PWM | 14 | Through Q601 (BSS138, R613 1 kΩ, R612 10 kΩ pull-down). Inverted. |
| FAN_TACH | 7 | R615 10 kΩ to 3.3 V, R614 1 kΩ, C615 1 nF. |

* **Boot:** until `begin()` runs, Q601 is off and the fan runs at **full
  speed**. The same happens after `end()` or a crash that resets the GPIO.
  That is the safe default.
* **Current:** the DB03003 draws 0.10 A typical and up to 0.33 A at 100 %.
  `setMaxDuty(70)` keeps it near 0.1 A and quieter.
* **Minimum duty:** the datasheet gives none. Run the `sweep` command in
  the FanTest example and set `setMinDuty()` a little above the lowest
  duty that still turns the fan.
* **Stall detection** needs the fan to reach `belowRpm` (default 1000 RPM)
  at the minimum duty. Lower it if `sweep` shows slower speeds.

## Notes

* **PWM:** LEDC at 25 kHz (fan accepts 20–100 kHz), 11-bit resolution.
  On ESP32 core 2.x it uses LEDC channel 7 by default; pass another
  channel to `begin()` if that one is taken. Core 3.x picks the channel
  itself.
* **Tach:** a GPIO interrupt on the falling edge counts pulses. Edges
  closer than 300 µs are ignored as noise (enough for 100,000 RPM at 2
  pulses per turn). `rpm()` is recomputed every `setRpmWindow()` ms
  (default 1000) from `update()`.
* **Not thread-safe:** call the methods from one task.

MIT licence.
