# TPS55289 Arduino library

Driver for the TI **TPS55289** and **TPS55289-Q1** buck-boost converter and
its I2C interface (address 0x74 with the MODE pin high, 0x75 with it low).
Written from the TPS55289-Q1 datasheet, SLVSGT5, December 2023.

## Use

```cpp
#include <Wire.h>
#include <TPS55289.h>

TPS55289 supply;

void setup() {
  Wire.begin();
  supply.begin(Wire, 0x74, 7, 21);     // EN pin, FB/INT pin
  supply.enable(true);                 // waits for I2C, output still off
  supply.setRange(TPS55289::RANGE_20V);
  supply.setVoltage(12000);            // mV
  supply.setCurrentLimit(2000, 25);    // mA, sense resistor in milliohms
  supply.output(true);
}
```

| Area | Calls |
|---|---|
| Enable | `begin()`, `enable(on)`, `isEnabled()`, `isConnected()`, `output(on)`, `outputOn()` |
| Voltage | `setRange()`, `setVoltage(mV)`, `voltageSetting()`, `maxMv()`, `setSlewRate()`, `setExternalFeedback()` |
| Current | `setCurrentLimit(mA, mOhm)`, `disableCurrentLimit()`, `currentLimitMa(mOhm)`, `setOcpDelay()`, `setCableCompensation()` |
| Config | `setForcedPwm()`, `setFrequencyDoubling()`, `setHiccup()`, `setDischarge()`, `setForceDischarge()`, `setFaultMask()` |
| Faults | `status()`, `statusString()`, `operationName()`, `readAll()` |
| FB/INT | `faultPinActive()`, `enableFaultInterrupt()`, `faultPending()`, `clearFaultPending()`, `faultCount()`, `onFault()` |
| Low level | `readRegister()`, `writeRegister()`, `updateBits()` |

## Voltage ranges

| Range | Output | Step |
|---|---|---|
| `RANGE_5V` | 0.8-5 V | 2.5 mV |
| `RANGE_10V` | 0.8-10 V | 5 mV |
| `RANGE_15V` | 0.8-15 V | 7.5 mV |
| `RANGE_20V` (reset default) | 0.8-20 V | 10 mV |

## Notes

* **Two switches.** EN wakes the chip and its I2C interface. The output stays
  off until `output(true)` sets the OE bit. The voltage after reset is 5 V, so
  set yours first.
* **EN low resets the registers.** `enable(true)` writes back what you set
  through the library, except the OE bit.
* **Range.** The same register value gives another voltage in every range, so
  `setRange()` is refused while the output is on.
* **Current limit.** It is 0.5-63.5 mV across the sense resistor in 0.5 mV
  steps, 50 mV after reset. With 25 milliohms, 50 mV is 2 A.
* **FB/INT is not a power-good signal.** With internal feedback it goes low on
  a short circuit, on the current limit and on overvoltage. Measure the output
  to know whether it is up.
* **FB/INT needs its pull-up to the chip's VCC, not the MCU's 3.3 V.** The pin
  may not go more than 0.3 V above VCC, and VCC is off while EN is low.
  `begin()` sets the MCU pin as a plain input (no internal pull-up).
* **Reading `status()` clears the flags.** A fault that is still there sets
  its flag again. `readAll()` leaves the STATUS register alone.
* **Switching frequency** is set by the resistor on the FSW pin:
  f (MHz) = 1000 / (0.05 x R + 35), R in ohms. 49.9 k gives 395 kHz.
* **Power-5v-12v-24v-small board:** U301, EN on GPIO7 and FB/INT (PG_12) on
  GPIO21, pulled up by R301 to VCC_12 with R302 to GND (about 2.85 V high). Its I2C lines go through Q301/Q302, so it only answers while EN_12V
  is high.

MIT licence.
