# CYPD3177 Arduino library

Driver for the Infineon (Cypress) **CYPD3177 EZ-PD BCR** USB Power Delivery
sink controller, over its I2C Host Processor Interface (HPI, address 0x08).

## What it does

| Area | Calls |
|---|---|
| Identify | `deviceMode()`, `siliconId()`, `isConnected()` |
| Status | `contract()`, `typeCStatus()`, `pdStatus()`, `busVoltageMv()`, `currentPdo()`, `currentRdo()` |
| Source capabilities | `sourceCapabilities()`, `cachedSourceCapabilities()`, `maxSourceVoltageMv()`, `maxSourceCurrentMa(mv)`, `maxSourcePowerMw()` |
| Set voltage/current | `requestFixed(mV, mA)`, `requestRange(min, max, mA)`, `requestBest(maxmV, minmA)`, `requestPps(mV, mA)`, `setSinkPdos()`, `setSinkPdoMask()`, `restoreDefaultSinkPdos()`, `sendRequest(rdo)`, `waitContract()` |
| PD messages | `pdControl()`, `hardReset()`, `softReset()`, `sendDataMessage()` (VDMs) |
| Events | `setEventMask()`, `poll()`, `onEvent()` |
| Interrupt | `begin(..., intPin, true)`, `enableInterrupt()`, `disableInterrupt()`, `interruptPending()`, `interruptCount()`, `onInterrupt()`, `notifyTaskOnInterrupt()`, `startEventTask()`, `stopEventTask()`, `end()` |
| Protection / FETs | `setFaultPinMask()`, `setOvp()`, `setOcp()`, `setOtp()`, `setSinkFet()`, `sinkFetDisableOnLowCurrent()`, `setSafePower()`, `disableLegacyCharging()`, `busCurrentMa()`, `eventStatus()`, `chargingModeStatus()` |
| Reset | `resetI2C()`, `resetDevice()` |
| Helpers | `Pdo::decode()`, `Pdo::toString()`, `Rdo::decode()`, `makeFixedPdo()`, `makeVariablePdo()`, `makeBatteryPdo()`, `makePpsPdo()`, `makeFixedRdo()`, `makePpsRdo()`, `responseName()` |

Commands return the chip's response code (`cypd::RESP_SUCCESS` = 0x02);
`cypd::responseName()` turns it into text.

## Use

```cpp
#include <Wire.h>
#include <CYPD3177.h>

CYPD3177 pd;

void setup() {
  Wire.begin();
  pd.begin(Wire, 0x08, 48);   // HPI_INT pin, or -1 to poll
  cypd::Pdo caps[7];
  int n = pd.sourceCapabilities(caps, 7);
  for (int i = 0; i < n; i++) Serial.println(caps[i].toString());
  if (pd.requestFixed(12000, 2000) == cypd::RESP_SUCCESS) {
    cypd::Contract c;
    pd.waitContract(c);
  }
}

void loop() { pd.poll(); }
```

Examples: `PDInfo` (status and source capabilities), `PDControl` (serial
console for changing the voltage) and `PDInterrupt` (events from HPI_INT).

## Interrupts

Pass the HPI_INT pin to `begin()`. A falling-edge interrupt is attached and
its ISR only sets a flag (I2C is not allowed in an ISR). Then either:

* call `pd.poll()` from `loop()`; it returns at once when nothing is
  pending, or
* on ESP32, call `pd.startEventTask()`. A FreeRTOS task sleeps until the
  interrupt fires, reads the events and calls your `onEvent()` handler.
  Every public call takes an internal recursive mutex, so other tasks can
  keep using the library. `notifyTaskOnInterrupt(task)` wakes your own task
  instead.

`onInterrupt(fn, arg)` runs `fn` inside the ISR (keep it short; IRAM_ATTR on
ESP32). The chip keeps HPI_INT low while events are queued and re-asserts it
50 us after each clear, so no event is lost between edges. Without a pin,
`poll()` reads the INTERRUPT register over I2C.

## Notes

* **Power blips.** Asking for the source capabilities, changing the sink
  PDOs, sending a request and resets all make the CYPD3177 re-negotiate. VBUS
  after the sink FET can drop for a moment. Power the MCU from something that
  survives this, and turn off loads first.
* **Not stored.** Sink PDO changes are lost at power-off or reset. The chip
  then goes back to its VBUS_MIN/VBUS_MAX/ISNK resistor settings.
* **Sink FET.** The CYPD3177 datasheet says VBUS_FET_EN turns on only when a
  contract is made "within the requested range". Check on your board that the
  FET still turns on after you ask for a voltage outside the resistor-set
  range.
* **Register source.** The register map comes from Infineon's
  *EZ-PD BCR-PLUS/BCR-LITE HPI Specification* (002-33575 Rev \*A). It uses the
  same HPI as the CYPD3177. Registers that spec added (marked `[BCR-PLUS]` in
  the header) may answer *invalid command* or *not supported* on a CYPD3177.
* **PDO/RDO layouts** follow the USB PD 3.1/3.2 specification, section 6.4.
* **Threads.** On ESP32 the calls are serialised by a mutex. Elsewhere, use
  one context. Other devices on the same `Wire` bus need their own locking.
* **I2C.** The chip stretches the clock, and the bus runs at up to 400 kHz.

MIT licence.
