# DRV81646 Arduino library

Driver for the TI **DRV81646** quad low-side switch in SPI mode. It handles
one device or a daisy chain of up to 8 (32 channels).

## Use

```cpp
#include <SPI.h>
#include <DRV81646.h>

DRV81646 drv;

void setup() {
  SPI.begin();
  drv.begin(10, 2, SPI, 1000000, MISO, 47);  // CS, devices, ..., nFAULT
  drv.enableFaultInterrupt();
  DRV81646::Status st;
  drv.set(0, true, &st);          // channel 1 on, read back
  if (!st.spiStat || st.fault) { /* ... */ }
}
```

| Area | Calls |
|---|---|
| Setup | `begin()` (hardware SPI), `beginSoftware()` (bit-banged), `end()` |
| Outputs | `write(mask)`, `set(ch, on)`, `setDevice(dev, nibble)`, `allOff()`, `pulse()`, `commanded()` |
| Status | `read()`, `isOn()`, `hasFault()`, `checkChannel()`, `testParityDetection()` |
| nFAULT | `faultPinActive()`, `enableFaultInterrupt()`, `faultPending()`, `clearFaultPending()`, `faultCount()`, `onFault()` |
| Low level | `frame()`, `decodeState()`, `decodeFault()`, `transfer()` |

`Status` holds `spiStat`, `noResponse`, a `state` bit mask, a `fault` bit
mask and the raw response bytes.

## Notes

* **Channel numbering.** Channel *c* is OUT((c % 4) + 1) of device c / 4.
  Device 0 is the one whose SDI is driven by the MCU. The library handles
  the chain order: the last device's byte is sent first.
* **SPI mode only.** The RSLEW/CNTL resistor selects SPI or GPIO mode and
  the slew rate, and is latched at power-up. In GPIO mode, drive the INx
  pins directly; this library is not used.
* **VM must be up.** Below VM UVLO, SPI is off and SDO is Hi-Z, so `read()`
  returns all 0xFF (`noResponse`).
* **SPISTAT.** SPISTAT is SDO between nSCS falling and the first SCLK. It
  equals SDI AND NOT(previous frame error). `beginSoftware()` holds SDI high
  in that window, so SPISTAT is exact. With hardware SPI, the library clocks
  0xFF while nSCS is high to leave MOSI high, but many SPI peripherals put
  MOSI back to an idle level after each transfer, and then `spiStat` always
  reads false. On the ESP32-S2/S3/C3 and later that level is the `d_pol`
  bit, which arduino-esp32's `SPI.begin()` clears (idle low). Set it after
  `SPI.begin()`, e.g. on the S3 for `SPI` (FSPI):
  `GPSPI2.ctrl.d_pol = 1; GPSPI2.cmd.update = 1; while (GPSPI2.cmd.update) {}`
  (include `soc/spi_struct.h`).
* **Parity.** The datasheet's worked example (0x9C) is wrong. The formula
  and TI's EVM code give 0x9E, which is what this library sends.
* **Faults.** Faults latch until the end of the next valid frame, so each
  `read()` reports a fault once. nFAULT is shared by all devices, and is low
  for up to 30 us after VM comes up.
* **Timing.** SCLK runs at up to 2 MHz in SPI mode 1, with at least 1 us
  from nSCS low to the first SCLK. Outputs latch within 2 us of nSCS rising.

MIT licence.
