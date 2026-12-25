# LM51261A Arduino library

Driver for the TI **LM51261A-Q1** wide-input boost controller and its I2C
interface (address 0x60-0x67, set by the CFG pin).

## Use

```cpp
#include <Wire.h>
#include <LM51261A.h>

LM51261A boost;

void setup() {
  Wire.begin();
  boost.begin(Wire, 0x60, 45, 41);   // EN pin, nFAULT pin
  boost.enable(true);                // waits for I2C, restores settings
  boost.setSlewRate(LM51261A::SLEW_1V_800US);
  boost.setVoltage(24);              // 6..60 V, ramps in 1 V steps
  boost.waitRegulating();
}
```

| Area | Calls |
|---|---|
| Enable | `begin()`, `enable(on)`, `isEnabled()`, `isConnected()` |
| VOUT | `setVoltage(V)`, `useTrackingPin()`, `voltageSetting()`, `setSlewRate()` |
| Config | `setOvpMax()`, `setOvpMaxLatch()`, `setNFaultOnTempWarning()`, `setNFaultOnOvp()`, `setMode()`, `setPeakLimitLatch()`, `setSpreadSpectrum()`, `setUvloOverride()`, `setTsdWarning()`, `setDeadTime()`, `setSingleDual()` |
| State | `state()`, `stateName()`, `isSwitching()`, `waitRegulating()` |
| Faults | `status()`, `statusString()`, `clearFaults()`, `clearStatus(bits)`, `readAll()` |
| nFAULT | `faultPinActive()`, `enableFaultInterrupt()`, `faultPending()`, `clearFaultPending()`, `faultCount()`, `onFault()` |
| Low level | `readRegister()`, `writeRegister()`, `updateBits()` |

## DEM and FPWM

`setMode()` chooses how the converter runs at light load. At medium and
heavy load both modes behave the same (continuous conduction). They differ
once the inductor current ripple reaches zero.

| | DEM (diode emulation) | FPWM (forced PWM) |
|---|---|---|
| Light-load switching | DCM, then pulse skipping (COMP < ~0.46 V) | Fixed frequency, always continuous |
| Reverse current (VOUT to VIN) | Blocked: high side turns off at zero current | Allowed, limited to ~-20 mV across the sense resistor |
| Light-load efficiency | High | Lower (switching every cycle, circulating current) |
| Ripple / EMI | Varies with load; low-frequency skip ripple | Fixed frequency, predictable, works with spread spectrum / SYNCIN |
| Light-load transient response | Slower (must leave skip) | Fastest |
| Lowering VOUT with `setVoltage()` | Only as fast as the load discharges the output | Actively pulled down; energy returned to the input |
| Minimum VIN | Not limited by DMAX | Limited by DMAX (datasheet Eq. 23) |
| Bypass (VIN > VOUT target) | Reverse current blocked | Reverse current limited (VNCLTH) |

Soft start always runs in DEM. BYPASS is entered automatically in either
mode. The mode can be changed while the converter is running, and
`state()` reports `ACTIVE_DEM` or `ACTIVE_FPWM`.

**Which to use:**

* **DEM** for battery or idle operation, when the input supply must never
  receive current, or when efficiency at light load matters most.
* **FPWM** for constant-frequency, low-noise operation, the fastest
  transient response, and when VOUT is stepped down under software
  control.

**Power-5v-12v-24v board:** MODE is tied to VCC through R406 (5.1 kOhm), so
the default (`MODE_PIN`) is FPWM. The 10 mOhm input sense resistor (R402)
lets about 2 A flow back into VBUS in FPWM (2.8 A peak limit), for example
while VOUT ramps down. If the USB-C source or the NX20P5090 switch objects
to reverse current, use `setMode(LM51261A::MODE_DEM)`.

## Notes

* **I2C needs EN.** The I2C interface runs only while UVLO/EN is high, and
  is ready 1-2 ms after EN rises. Taking EN low reboots the device from its
  OTP defaults. `enable(true)` waits for the interface, then rewrites every
  register you set through the library (CONFIG3 first).
* **Locked after START.** `DEAD_TIME` and `SINGLE_DUAL` are locked once the
  device reaches START. If EN drives the UVLO threshold straight away, as on
  the Power board, those two cannot be changed.
* **VOUT.** VOUT is 6-60 V in 1 V steps. Changes ramp at the
  `VOUT_SLEW` rate (DVS), and OVP (110 %) and UVP are off during the ramp.
  Settings 0x37-0x3F use the ATRK/DTRK pin. That is the reset default
  (0x3F).
* **Input above VOUT.** A boost cannot go below its input. With VIN at or
  above the target, the device enters BYPASS.
* **nFAULT.** nFAULT is pulled low on UV (and on OVP if `setNFaultOnOvp()`
  is set), in faults, and while the device is shut down. Attach the fault
  interrupt after enabling.
* **Clearing faults.** Reading `CLEAR_FAULTS` (0x06) clears all latched
  status flags. Writing 1s to `STATUS_BYTE` clears single flags.
* **I2C speed.** No clock stretching: 100/400 kHz.

MIT licence.
