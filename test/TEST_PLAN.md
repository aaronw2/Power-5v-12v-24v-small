# Power-5v-12v-24v — Board Test Plan

Revision 1.0 — 2026-12-14
Firmware: `firmware/PowerBoardTest` (v1.4.0-small), Arduino board **ESP32S3 Power Small 5V/12V/36V** (`esp32:esp32:esp32s3-power-small`)

## 1. Purpose

This plan checks that an assembled board works before it goes into use. It covers:

- every power rail (3.3 V, VBUS, 5 V, 12 V, 36 V)
- the USB-PD sink
- the MCU module
- the I²C devices
- both DRV81646 low-side switch chips and all 8 motor outputs (J501–J508)
- the status LED and its J203 LED chain
- the 5 V level-shifted outputs (J204)
- the 3.3 V button inputs (J205)
- Wi-Fi firmware update (OTA)

Most checks are automatic; the test firmware runs them. The operator measures voltages, connects loads and presses buttons.

To practise before a board is on the bench, open [`PowerBoardTest-console.html`](PowerBoardTest-console.html) in a browser. It works offline and copies this firmware's console (commands, test messages, the button prompts) with a made-up board behind it. You can choose the charger and SW101, try faults (a shorted output, a silent chip), hold the J205 and BOOT buttons and change the temperatures. A second tab shows PowerBoardApp's numbered menus.

## 2. Equipment

| Item | Notes |
|---|---|
| USB-C PD power supply | Must offer the voltage SW101 selects (see §3) at 3 A or more. Use a supply with a current readout if available |
| USB-C cable (data) | Programming and serial console. Can be the same cable as the PD supply if it goes through a PD-capable hub/dock; otherwise program first, then move to the PD supply |
| Digital multimeter | Voltage and resistance |
| Oscilloscope (100 MHz or more) with a 10:1 probe and ground spring | J204 outputs, rail ripple, 12 V switching frequency (step 8.11) |
| 8 test loads | One per motor output, rated for the output's supply: J501–J504 at **12 V**, J505–J508 at **36 V** with default jumpers. A 12 V / 36 V lamp, LED + resistor, or power resistor drawing 50–500 mA |
| 4 push buttons on a PicoBlade 6-pin cable | J205: button between pin 2/3/4/5 and **pin 6 (GND)** |
| 4 LEDs + 1 kΩ resistors on a PicoBlade 6-pin cable (optional) | J204 pins 2–5 to pin 6 (GND), to see the 5 V outputs |
| WS2812 strip on a PicoBlade 3-pin cable (optional) | J203: 1 = data, 2 = +5 V through fuse F201 (no more than 5 LEDs), 3 = GND |
| PC with Arduino IDE 2 and the ESP32 core 4.0.0 | Board definition installed (see §6) |
| Wi-Fi network or phone/laptop that can join the board's access point | OTA test |

## 3. Board configuration (check before power-up)

| Item | Default | Meaning |
|---|---|---|
| JP501 (VSEL_12_36) | pads 1–2 bridged | VM1 (J501–J504, U501) = **+12 V** |
| JP502 (VSEL_36_12) | pads 1–2 bridged | VM2 (J505–J508, U502) = **+36 V** |
| JP101 / JP102 | bridged | USB-C PWR / BUS indicator LEDs enabled |
| SW101 | per application | CYPD3177 minimum PD voltage (switches 1–5) and current (6–8). Record the setting on the result sheet |

> **Never bridge all three pads of JP501 or JP502.** That shorts +12 V to +36 V.

## 4. Safety

- Up to 36 V is present on J505–J508 and TP402. Don't touch the outputs or loads while the 36 V rail is on.
- The motor outputs are low-side switches. Each J50x has VM on pin 1 and the switched return on pin 2. The load goes between them, with no ground connection.
- Use **All off** (web page), the `off` command (console) or the RESET button to remove 12 V and 36 V at any time. The 5 V rail stays on because it powers the status LED.
- The firmware turns 12 V, 36 V and all outputs off after every test run.

## 5. Inspection and unpowered checks

| # | Check | Pass |
|---|---|---|
| 5.1 | Visual: no solder bridges, all parts present and the right way round; D201, D501 and the diodes facing the right way | OK |
| 5.2 | QFN/DFN/WLCSP joints (U101, U102, U204–U207, D105, D208, U301, U302, U401, U601, Q401, Q405): X-ray or close inspection | No bridges or opens |
| 5.3 | Resistance to GND (TP304/TP404/TP603), meter positive on the rail. Measure TP101 VUSB, TP102 VBUS, TP303 +12V, TP402 +36V, J601-1 +5V and J205-1 +3V3 | None below 100 Ω. Record values; boards should agree within ±20 % |
| 5.4 | JP501/JP502 as in §3 | OK |

## 6. First power-up and programming

1. Connect the USB-C data cable to the PC (5 V only, no PD contract yet).
2. Measure **+3V3 at J205 pin 1: 3.20–3.40 V**. The ESP32 runs from VUSB through U203, so it is powered even before a PD contract.
3. Measure **VUSB at TP101: 4.75–5.25 V**.
4. In Arduino IDE, select the board **ESP32S3 Power Small 5V/12V/36V** and the board's USB port. Leave the defaults: USB CDC On Boot = Enabled, PSRAM = OPI, 16 MB flash, partition "16M Flash (3MB APP/9.9MB FATFS)".
5. Open `firmware/PowerBoardTest/PowerBoardTest.ino` and upload.
   - If no port appears, hold **BOOT (SW202)**, tap **RESET (SW201)** and release BOOT, then upload. Press RESET afterwards.
   - Alternative: a 3.3 V USB-UART on J201 (DTR/RTS do the auto-reset).
6. Open the Serial Monitor at 115200 baud. The firmware prints its version and the help text, and the LED shows dim white (idle).
7. Optional, to join a network: type `wifi <ssid> <password>`. Otherwise the board starts the access point **PowerBoard-XXXX** (password `powerboard`) at http://192.168.4.1/.
8. Move the board to the **USB-PD supply** (or a PD hub that also carries data) for the rest of the tests.

## 7. Automated tests

Start a run in any of these ways:

- hold **BOOT for 1 s**
- type `all` in the console (`all -c` keeps going after a failure; `quick` skips the button test)
- click **Run all** on the web page

Each test can also be run on its own (`test <id>` or the **Run** button).

**LED legend:** each test lights its colour while it runs. **Red** = a test failed (the run stops at the first failure). **Green** = every test passed. **White flash** = a button press was detected. **Dim white** = idle. **Cyan blinking** = OTA update in progress.

| # | ID | LED colour | What it does | Pass criteria |
|---|---|---|---|---|
| 1 | `mcu` | white | Reads chip model, flash and PSRAM size, MAC | ESP32-S3, 16 MB flash, ≥7 MB PSRAM (N16R8) |
| 2 | `i2c` | cyan | Scans 0x08–0x77 | CYPD3177 at 0x08, INA3221 at 0x40 and TMP102 at 0x48 answer. TPS55289 (0x74) answers only while 12 V is enabled. LM51261A (0x60) answers only while 36 V is enabled |
| 3 | `temp` | blue | Reads TMP102 | 5–60 °C (41–140 °F), ALERT (GPIO9) not active |
| 4 | `usbpd` | magenta | Reads CYPD3177 DEVICE_MODE, BUS_VOLTAGE, CURRENT_PDO/RDO, TYPE_C/PD status; reads NX20P5090 ACK | VBUS ≥ 4.5 V and VBUS switch on. Contract voltage/current is reported; check it matches SW101 |
| 5 | `5v` | yellow | Cycles EN_5V; times PG_5V | PG high and 4.75–5.25 V within 500 ms, and stays there. *The LED goes dark for a moment while 5 V is off.* PG dropping after disable is reported but not required |
| 6 | `12v` | orange | Cycles EN_12V, sets the TPS55289 to 12 V over I²C, measures the rail with the INA3221 | 11.4–12.6 V and PG_12 high within 1 s and stays there; no over-current, short-circuit or over-voltage flag. PG drop after disable is reported only |
| 7 | `36v` | pink | Enables EN_36V; waits for nFAULT; reads LM51261A VOUT, OPERATION_STATE and STATUS_BYTE over I²C; reads the converter's input from VBUS on INA3221 channel 3 (R402); disables | nFAULT high within 3 s; state Active DEM/FPWM or Bypass; no fault flags (TSD warning allowed); channel 3 reads VBUS ≥ 4.5 V and 0–0.3 A with nothing connected (negative = IN+3/IN−3 swapped); nFAULT low after disable |
| 8 | `drvspi` | purple | Turns on 12 V and 36 V (VM1/VM2); checks +12V ≥ 5 V before any SPI clock (the DRV81646s run their logic from VM); reads both DRV81646; sends a frame with bad parity on purpose | Response not stuck at 0xFF; no states or faults set; SPISTAT = 1 on good frames and 0 after the bad-parity frame; ~PWR_SW_FAULT inactive |
| 9 | `motors` | teal | Switches J501…J508 on one at a time for 500 ms and reads back | Only the commanded channel reads on, no fault bit, ~PWR_SW_FAULT stays high, channel reads off afterwards. **Operator: each load lights or runs in turn** |
| 10 | `j204` | azure | Walking-1 on IO41, IO42, IO39 and IO40 through the NTS0104, 3 passes of 300 ms steps | Always passes. **Operator: confirm each J204 output goes to 5 V in turn** (LED or scope) |
| 11 | `buttons` | gold (white flash on press) | Checks no button is held, then asks for J205 pins 2, 3, 4, 5 and BOOT in turn (20 s each). The prompt appears on the console and the web page | Each press is detected |
| 12 | `wifi` | light blue | Reports the network state | Joined a network or running the access point, with OTA ready |

The web page and `list` show the result of every test with its message. The same lines appear on the serial console with timestamps.

## 8. Manual measurements

Use the console (`12v`, `rail`, `out`, `outs`, `led`, `j204`, `status`, `drv`, `pd`, `boost`) or the **Manual control** section of the web page. `pd` shows the contract and the source PDOs seen since boot; `pd caps` asks the source for them again, and VBUS may blink while the CYPD3177 renegotiates. `pd v <5|9|12|15|20>` asks the charger for that voltage, and `pd default` goes back to the SW101 setting. Both turn the motor outputs, 12 V and 36 V off first. `boost` shows the LM51261A state and registers. With the 36V rail on, `boost v <6-36>`, `boost track`, `boost dem|fpwm|pin` and `boost clear` change it.

The firmware is built on the libraries in `firmware/libraries/` (CYPD3177, DRV81646, LM51261A, TPS55289). Copy them to `~/Arduino/libraries/` before compiling.

| # | Setup | Measure | Pass |
|---|---|---|---|
| 8.1 | PD supply attached | TP102 VBUS | Within ±5 % of the PD contract voltage shown by `status` |
| 8.2 | `rail 5 on` | J601 pin 1 | 4.85–5.15 V |
| 8.2a | `rail 5 on`, nothing on J203 | J203 pin 2 to pin 3 | Within 0.05 V of the J601 reading (fuse F201 is good) |
| 8.3 | `rail 12 on` | TP303 (+12V) | 11.4–12.6 V |
| 8.4 | `rail 36 on` | TP402 (+36V) | Within ±5 % of the design value set by the ATRK resistor (R409). Record the reading |
| 8.5 | `rail 36 off`, 12 V on | J505 pin 1 (VM2) | About VBUS minus one diode drop (the boost passes VBUS through when off) |
| 8.6 | 12 V and 36 V on | J501 pin 1 (VM1) and J505 pin 1 (VM2) | Same as 8.3 and 8.4 |
| 8.7 | `led ff0000`, `led 00ff00`, `led 0000ff` | D201 | Red, green and blue appear correctly. A strip on J203 follows D201's colour on its first LED |
| 8.8 | `out 1 on` … `out 8 on` with loads | Load on each output | Load runs; `drv` shows the state bit set and no fault |
| 8.9 | Full load on each 12 V output, then each 36 V output (optional) | Rail voltage, converter temperature (`status`) | Rail stays within tolerance; temperature reasonable |
| 8.10 | Compare 20 V and 15 V input (optional): `pd v 20`, `rail 12 on`, the same fans or load each time, 15 minutes. Repeat with `pd v 15` | USB-C input voltage and current (USB-C power meter), 12 V output voltage and current, `status` temperature | Record both. Input power and temperature should be lower at 15 V. Use the same room temperature and airflow |
| 8.11 | 12 V switching frequency (scope): `pd v 20`, `rail 12 on`, all fans running, so the converter isn't skipping pulses. 10:1 probe with a short ground spring | L301, the end on the input side of U301 (SW1), to GND | About 395 kHz (set by R303 = 49.9 kΩ) and steady, also while `status` is repeated (I²C traffic). Record the frequency |
| 8.12 | ESP32 chip temperature offset: PowerBoardApp running, a phone showing its web page (Wi-Fi in use), 5 V on only, board out of the case in still room air, 15 minutes | The page's "ESP32 chip" reading, and a thermocouple in the air 5 mm (0.2 in) above U201's metal shield, touching nothing. Also note the shield's own temperature and the "Board" reading | Record the offset: chip reading minus the air beside the module. Set PowerBoardApp's ESP32 chip limits to 60 °C (140 °F) plus the offset (warning) and 65 °C (149 °F) plus the offset (motors off), on the Settings page or console menu 4, items 10 and 11. The defaults, 70 and 75 °C (158 and 167 °F), assume 10 °C (18 °F). `status` in PowerBoardTest also shows the chip reading |

## 9. Firmware update over Wi-Fi

1. Change `FW_VERSION` in `config.h` (for example to `1.0.1-test`).
2. **Browser method:** Sketch > Export Compiled Binary, then open http://power-board.local/update (or the IP shown on the web page). Log in as **admin / powerboard** and upload `PowerBoardTest.ino.bin`. The page reports "Update Success" and the board reboots.
3. **IDE method:** in Tools > Port, choose the network port **power-board at <ip>**, upload, and enter the password **powerboard**. The LED blinks cyan during the transfer.
4. Pass: after the reboot, the console and web page show the new version, and the Wi-Fi settings are kept.

## 10. Result sheet

| Field | Value |
|---|---|
| Board serial / date / tester | |
| SW101 setting, PD supply used | |
| 5.3 resistances (VUSB / VBUS / 12V / 36V / 5V / 3V3) | |
| 6.2 +3V3, 6.3 VUSB | |
| 7: tests 1–12 (PASS / FAIL + message) | |
| 8.1–8.6 measured voltages | |
| 8.7 LED colours, 8.8 outputs J501–J508 | |
| 8.12 ESP32 chip offset (chip reading − air beside U201), limits set to | |
| 9 OTA (browser / IDE) | |
| Overall result | PASS / FAIL |

## 11. Known points to watch

- **WS2812 drive level.** D201 runs from +5 V but is driven with 3.3 V data from GPIO46, which is close to its input-high threshold. If colours flicker or are wrong, note it; the fix is a level shifter or a lower LED supply.
- **DRV81646 parity.** The datasheet's worked example (0x9C for OUT4 = OUT1 = 1, write) is wrong: its P[1] line uses the wrong bit values. The firmware follows the datasheet formula and TI's EVM code, which give 0x9E. `drvspi` confirms the device accepts these frames (SPISTAT = 1) and rejects a deliberately bad one.
- **DRV81646 needs VM to talk.** U501 needs VM1 (12 V) and U502 needs VM2 present for SPI to work. That's why `drvspi` and `motors` turn on 12 V and 36 V first. The DRV81646 SPI/hardware mode is set by the RSLEW/CNTL resistors (R503, R506). If the chain reads 0xFF, check those first.
- **Power-good after disable.** PG_5V and PG_12 may not drop when a converter is disabled, because the pull-up stays powered. The firmware reports this but doesn't fail on it. The LM51261A nFAULT does pull low in shutdown, so it is checked.
- **LM51261A I²C.** The LM51261A only answers at 0x60 while EN_36V is high.
- **Rails depend on VBUS.** 5 V, 12 V and 36 V all run from VBUS, after the NX20P5090 switch, which turns on only once the CYPD3177 is satisfied with the source. Without a suitable PD source, tests 4–9 fail; only 3.3 V and the MCU work.
- **J204 outputs.** The NTS0104 is an auto-direction translator with weak drive. It is meant for logic inputs such as LED-strip data, not loads. Use high-impedance loads (LED + 1 kΩ) for the test.
