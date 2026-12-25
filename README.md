# Power-5v-12v-24v: USB-C PD Power and Motor Controller Board

An ESP32-S3 controller board powered from USB-C Power Delivery. It
makes 3.3 V, 5 V, 12 V and 36 V rails. It switches four 12 V fan outputs
and four 36 V motor outputs, drives an addressable LED chain for the
eyes, and brings out I²C, 5 V logic outputs and 3.3 V analog/button
inputs.

- **Board:** 76.2 × 88 mm (3.00 × 3.46 in), 4 layers,
  1.6 mm (0.063 in) thick,
  ENIG, M3 holes in the four corners
- **MCU:** ESP32-S3-WROOM-1-N16R8 (16 MB flash, 8 MB PSRAM, Wi-Fi, BLE)
- **Input:** USB-C, 5–20 V USB PD, up to 5 A (100 W)
- **Arduino board:** ESP32S3 Power Small 5V/12V/36V
  (`esp32:esp32:esp32s3-power-small`)
- **Firmware:** `firmware/PowerBoardTest` (board test) and
  `firmware/PowerBoardApp` (application: web page, limits, expressions). The libraries
  are in `firmware/libraries/` (CYPD3177, DRV81646, LM51261A,
  TPS55289, FanControl).
- **Datasheet:** [PDF](documents/Power-5v-12v-24v-small_Datasheet.pdf),
  [source](documents/Power-5v-12v-24v-small_Datasheet.md),
  [schematic](documents/Power-5v-12v-24v-small_Schematic.pdf). After
  changing the source, run `python3 documents/make_pdf.py` (needs pandoc
  and Chromium) to make the PDF again.
- **Test plan:** [`test/TEST_PLAN.md`](test/TEST_PLAN.md)

Positions are (x, y) from the **top-left corner** of the board, with the
component side up: x to the right, y down. Sizes and positions are in mm
and inches. The USB-C connector is on the left edge. The eight
motor/fan connectors are along the bottom edge.

---

## 1. Quick start

1. Set **SW101** for the USB-PD contract (§2). Recommended: switch
   **3 ON** (12 V minimum) and switch **8 ON** (3 A). Leave the rest
   OFF.
2. Check that the solder jumpers are in their default position:
   - **JP501** pads 1–2: VM1 = 12 V for J501–J504.
   - **JP502** pads 1–2: VM2 = 36 V for J505–J508.

   Never bridge all three pads.
3. Plug in a USB-C cable. The ESP32 runs from USB 5 V even before a PD
   contract is made, so it can be programmed from any PC port.
4. Use a USB-PD charger that offers the selected voltage at 3 A or more.
   The green (VUSB) and blue (VBUS) LEDs light and the red FAULT LED
   stays off.
5. The firmware does the rest:
   - turns on the 12 V rail (EN_12V);
   - sets the boost to 36 V over I²C and turns it on (EN_36V);
   - switches the fan and motor outputs over SPI.

---

## 2. DIP switch SW101: USB-PD voltage and current

SW101 is an 8-position slide DIP switch next to J101. It sets the
resistor dividers that the **CYPD3177** USB-PD sink controller reads at
power-up:

- **Switches 1–5** set **VBUS_MIN**, the lowest voltage the board
  accepts.
- **Switches 6–8** set **ISNK_COARSE**, the current the board asks for.
- VBUS_MAX is tied to VDDD, so the maximum is always **20 V**.
- ISNK_FINE is tied to GND (+0 mA).

The CYPD3177 asks the charger for a fixed-voltage contract **between
VBUS_MIN and 20 V** that can supply at least the selected current.

- **When a contract is made:** it closes the NX20P5090 VBUS switch, so
  VBUS powers the 5 V, 12 V and 36 V converters.
- **When no offer fits:** FAULT goes high and the red LED **D103**
  lights. The VBUS switch stays open. The ESP32 still runs from USB 5 V,
  so the board can still be programmed and can report the problem.
  Firmware can read the charger's offers and request another contract
  over I²C (CYPD3177 library).

The settings are read only at attach. Unplug and replug USB-C after
changing them.

### Minimum voltage: turn ON one of switches 1–5

| Switch ON | Pull-down    | VBUS_MIN | Notes                            |
|-----------|--------------|----------|----------------------------------|
| 1         | 0 Ω (R110)   | **5 V**  | Any charger; 12 V/motors weak    |
| 2         | 1 kΩ (R111)  | **9 V**  | Minimum for the 12 V fan rail    |
| 3         | 2.4 kΩ (R112)| **12 V** | **Recommended**                  |
| 4         | 5.1 kΩ (R114)| **15 V** | Better for heavy motor loads     |
| 5         | to VDDD      | **20 V** | Only 20 V is accepted            |
| none      | —            | **20 V** | Same as switch 5 (R108 pull-up)  |

### Current: turn ON one of switches 6–8

| Switch ON | Pull-down     | ISNK    | Notes                           |
|-----------|---------------|---------|---------------------------------|
| 6         | 1 kΩ (R115)   | **1 A** | CPU and small loads only        |
| 7         | 2.4 kΩ (R116) | **2 A** |                                 |
| 8         | 5.1 kΩ (R117) | **3 A** | **Recommended**; any cable      |
| none      | —             | **5 A** | Needs a 100 W charger and a     |
|           |               |         | 5 A e-marked cable              |

- **More than one switch ON:** if more than one switch in a group is ON,
  the lowest resistance wins, giving the lower voltage or current.
- **No current enforcement:** the CYPD3177 doesn't limit the current
  the board draws (datasheet note 2). The firmware must keep the total
  load inside the contract (§5). An overloaded charger turns its output
  off.

### Recommended settings

| Use                         | SW101 ON       | Charger                     |
|-----------------------------|----------------|-----------------------------|
| Programming / CPU only      | 1, 6           | Any USB port                |
| Fans only                   | 3, 8           | 12 V or more, 3 A (≥ 36 W)  |
| Fans + motors (normal use)  | 3, 8 (or 4, 8) | **15–20 V, 3 A (≥ 45 W)**   |
| Heavy motor load            | all OFF        | 20 V 5 A (100 W), 5 A cable |

---

## 3. Connectors

Signal levels:

- **3.3 V logic:** ESP32 GPIOs.
- **5 V logic:** the "_H" nets, through the NTS0104 level shifter.

Connector families:

- **PicoBlade:** J201–J205 are Molex PicoBlade 1.25 mm (0.049 in)
  vertical headers.
  Use mating housing 51021-xx00 with 50079/50058 crimps. Rated
  **1 A per pin**.
- **JST SUR:** J602 (case blower) is a JST SUR 0.8 mm (0.031 in) 4-pin,
  side entry (SM04B-SURS-TF). Mating plug 04SUR-32S (IDC, 32 AWG), which
  the Delta blower comes with. Rated **0.5 A**, 30 V.
- **JST PH:** J301, J401, J501–J508 and J601 are JST PH 2.0 mm (0.079 in),
  2-pin, side entry (S2B-PH-K-S). Use mating housing PHR-2. Rated
  **2 A per pin**, 100 V.

### Where to buy the mating connectors

**Kits**

- **PicoBlade, J201–J205:** 1.25 mm (0.049 in) kit with pre-crimped wires:
  <https://www.amazon.com/dp/B07S18D3RN>
  One kit covers both sizes: 6-pin for J201, J202, J204 and J205, and
  3-pin for J203. Check that the listing includes 6-pin housings. No
  crimping is needed. J602 (blower) takes the Delta blower's own JST SUR
  plug (see J602).
- **JST PH, J301, J401, J501–J508 and J601:** 2-pin kit with headers,
  housings and crimps: <https://www.amazon.com/dp/B09DP9FZTX>
  The crimping tool is separate.

The kits are compatible parts, not original Molex or JST. **Don't go by
the wire colors of a kit.** Check each wire against the pin tables below
before you connect power.

**Original parts at DigiKey**

Each board connector needs one housing, plus one crimp per wire.

| Connector | Housing               | Crimp                        |
|-----------|-----------------------|------------------------------|
| PB 6-pin  | [51021-0600][hsg-pb6] | [50079-8000][crimp-pb]       |
| PB 3-pin  | [51021-0300][hsg-pb3] | [50079-8000][crimp-pb]       |
| SUR 4-pin (J602) | [04SUR-32S][hsg-sur4] | none: IDC, comes on the Delta blower |
| PH 2-pin  | [PHR-2][hsg-ph]       | [SPH-002T-P0.5S][crimp-ph]   |

- **PicoBlade (PB) wire:** 50079-8000 takes 26–28 AWG. For 28–32 AWG use
  [50058-8000][crimp-pbs].
- **JST SUR:** the 04SUR-32S is an insulation-displacement plug. A
  bare-wire fan needs JST's press tool, or a ready-made SUR cable.
- **JST PH wire:** 24–30 AWG. The 2 A rating needs 24 AWG.

[hsg-pb6]: https://www.digikey.com/en/products/detail/molex/0510210600/242846
[hsg-pb3]: https://www.digikey.com/en/products/detail/molex/0510210300/242843
[hsg-sur4]: https://www.digikey.com/en/products/detail/jst-sales-america-inc/04SUR-32S/3961423
[crimp-pb]: https://www.digikey.com/en/products/detail/molex/0500798000/467822
[crimp-pbs]: https://www.digikey.com/en/products/detail/molex/0500588000/634442
[hsg-ph]: https://www.digikey.com/en/products/detail/jst-sales-america-inc/PHR-2/608607
[crimp-ph]: https://www.digikey.com/en/products/detail/jst-sales-america-inc/SPH-002T-P0-5S/527359

### Pin summary

Each connector has its own section below, with details and limits.

| Connector        | Pin 1          | Pin 2            | Pin 3     | Pin 4      | Pin 5 | Pin 6 |
|------------------|----------------|------------------|-----------|------------|-------|-------|
| J201 serial      | DTR            | RTS              | TXD0 (in) | RXD0 (out) | GND   | +5V   |
| J202 I²C         | +5V            | +3V3             | ~INT2     | SCL        | SDA   | GND   |
| J203 eye LEDs    | Data out       | +5V              | GND       |            |       |       |
| J204 5 V I/O     | +5V            | IO41             | IO42      | IO39       | IO40  | GND   |
| J205 inputs      | +3V3           | IO3              | IO4       | IO5        | IO6   | GND   |
| J301 12 V        | +12V           | GND              |           |            |       |       |
| J401 36 V        | +36V           | GND              |           |            |       |       |
| J601 5 V         | +5V            | GND              |           |            |       |       |
| J602 5 V blower  | +5V            | GND              | Tach      | PWM        |       |       |
| J501–J504 fans   | +12V (fan +)   | Switched fan −   |           |            |       |       |
| J505–J508 motors | +36V (motor +) | Switched motor − |           |            |       |       |

**Finding pin 1** (component side up, USB-C on the left):

- **J202–J205:** the top pin.
- **J201:** the left pin.
- **J301, J401 and J601:** the **lower** pin, so GND is the upper one.
- **J602:** the lowest pin of the column at the left edge.
- **J501–J508:** the left pin.

### J101: USB-C (power and programming)

GCT USB4085-GF-A, USB 2.0 receptacle, on the left edge at (6.2, 20.4) mm = (0.24, 0.80) in.
Its VBUS pins are rated 5 A together.

| Pin              | Net    | Function                                               |
|------------------|--------|--------------------------------------------------------|
| A1, A12, B1, B12 | GND    | Ground                                                 |
| A4, A9, B4, B9   | VUSB   | VBUS power input, 5–20 V                               |
| A5               | CC1    | USB PD negotiation and plug direction, to the CYPD3177 |
| B5               | CC2    | Same as CC1, for the plug the other way up             |
| A6, B6           | USB_PP | USB D+ to ESP32 GPIO20 (through U202)                  |
| A7, B7           | USB_PN | USB D− to ESP32 GPIO19 (through U202)                  |
| A8, B8           | SBU1/2 | Not connected                                          |
| Shell            | SHIELD | Cable shield, to GND through 1 MΩ ∥ 100 nF             |

- **VUSB** feeds the CYPD3177, the 3.3 V regulator and the NX20P5090
  VBUS switch. The CYPD3177 has the Rd pull-downs inside.
- **USB** gives the ESP32 a USB-CDC serial port and JTAG. Use it for
  uploading (Arduino IDE), the serial console and power.
- **No port?** If no port appears, hold **BOOT (SW202)**, tap
  **RESET (SW201)**, then release BOOT.

### J201: Serial port (programming / debug, normally unused)

PicoBlade 6-pin (0530470660) at (54.2, 28.5) mm = (2.13, 1.12) in. It takes a 3.3 V
USB-UART adapter. It isn't needed in normal use, because J101 does
programming and debugging.

**Not fitted:** J201 and its auto-reset transistor Q201 are marked Do
Not Populate, and the case lid has no window for J201. The footprints
stay on the board.

| Pin | Net  | Dir | Function                                       |
|-----|------|-----|------------------------------------------------|
| 1   | DTR  | in  | Auto-reset/boot with RTS, through Q201         |
| 2   | RTS  | in  | Auto-reset/boot (see pin 1)                    |
| 3   | TXD0 | in  | Adapter TX to ESP32 U0RXD (GPIO44)             |
| 4   | RXD0 | out | ESP32 U0TXD (GPIO43) to adapter RX             |
| 5   | GND  | —   | Ground                                         |
| 6   | +5V  | out | Board 5 V rail; don't feed 5 V in here         |

**Logic is 3.3 V only.**

### J202: I²C (light sensor or other sensors)

PicoBlade 6-pin at (72.4, 26.2) mm = (2.85, 1.03) in, right edge, below J203.

| Pin | Net   | Function                                           |
|-----|-------|----------------------------------------------------|
| 1   | +5V   | 5 V supply for the sensor board                    |
| 2   | +3V3  | 3.3 V supply (keep under about 200 mA)             |
| 3   | ~INT2 | Active-low interrupt to GPIO38, 10 kΩ pull-up      |
| 4   | SCL   | I²C clock (GPIO2), 33 Ω series (R212), 2.2 kΩ pull-up to 3.3 V |
| 5   | SDA   | I²C data (GPIO1), 33 Ω series (R213), 2.2 kΩ pull-up to 3.3 V |
| 6   | GND   | Ground                                             |

- **Shared bus:** this is the same bus as the on-board devices (§6).
- **3.3 V levels:** the pull-ups go to 3.3 V, so sensors must accept
  3.3 V on SDA/SCL. On a 5 V sensor board, remove any 5 V I²C pull-ups.
- **Speed:** 100 or 400 kHz.
- **Reserved addresses:** avoid 0x08, 0x40, 0x48, 0x60 and 0x74 (§6).

#### Light sensor board (light-sensor2)

The matching sensor board is the KiCad project
`~/kicad/Projects/light-sensor2`. It is a 2-layer board,
17.0 × 7.9 mm (0.67 × 0.31 in).

| Ref    | Part                     | Function                        |
|--------|--------------------------|---------------------------------|
| U1     | Vishay VEML7700-TR       | Ambient light sensor, **0x10**  |
| U2     | Sensirion STS4L-AD1B-R3  | Temperature sensor, **0x44**    |
| R1, R2 | 4.7 kΩ                   | SDA / SCL pull-ups to 3.3 V     |
| C1–C3  | 100 nF, 10 µF, 100 nF    | 3.3 V decoupling                |
| J1     | JST SH 4-pin, 1.0 mm (0.039 in) | Cable connector (Qwiic pinout)  |
| J2     | 1.27 mm (0.050 in) 4-pin header | Same signals as J1              |

Cable from J202 (PicoBlade 6-pin) to the sensor board J1 (JST SH
4-pin):

| J202 pin | Signal | Sensor J1 pin |
|----------|--------|---------------|
| 1        | +5V    | — (not used)  |
| 2        | +3V3   | 2             |
| 3        | ~INT2  | — (not used)  |
| 4        | SCL    | 4             |
| 5        | SDA    | 3             |
| 6        | GND    | 1             |

- **Power:** the sensor board runs from +3V3 only, and draws well under
  1 mA.
- **No interrupt:** neither sensor has an interrupt output, so ~INT2
  isn't used. Poll the sensors from firmware.
- **Pull-ups:** the board's 4.7 kΩ pull-ups are in parallel with the
  2.2 kΩ on the power board, giving about 1.5 kΩ (2.2 mA low current at
  3.3 V). That is within the 3 mA I²C limit, so leave both fitted.
- **Addresses:** 0x10 and 0x44 don't clash with the power board
  (0x08, 0x40, 0x48, 0x60, 0x74). The STS4L address is fixed at the factory by the
  "-AD1B" suffix: BD1B is 0x45 and CD1B is 0x46.
- **Cable length:** up to about 76 cm (30 in). Run the bus at 100 kHz with
  a cable this long; the sensors don't need more. At 400 kHz the 300 ns
  rise-time limit and 1.5 kΩ of pull-up allow about 236 pF for the whole
  bus. The bus is estimated at 140–185 pF with a 76 cm cable, so check
  the rise time on a scope before using 400 kHz.
- **Cable wiring:** twist SDA with GND and SCL with +3V3 (or GND). Don't
  twist SDA and SCL together.
- **No bus accelerator (LTC4311):** it is meant for buses near or above
  400 pF. If one is ever needed, it can go at the sensor end.

### J203: Eye LEDs (addressable LED chain)

PicoBlade 3-pin (0530470360) at (72.4, 19.5) mm = (2.85, 0.77) in, right edge.

| Pin | Net    | Function                                                    |
|-----|--------|-------------------------------------------------------------|
| 1   | STS_DO | 5 V data **out**, to DIN of the first eye LED (WS2812 type) |
| 2   | EYE_5V | LED power: +5V through resettable fuse F201 (0.75 A hold)   |
| 3   | GND    | Ground, for LED power and data                              |

- **Data source:** the data comes from the **DOUT of the on-board status
  LED D201** (WS2812C-2020), through a 100 Ω series resistor (R210).
  D201 is driven by GPIO46.
- **Pixel numbering:** the eye chain starts at **pixel 1**, and pixel 0
  is the status LED.
- **Signal level:** D201 regenerates the data, so the signal on J203 is
  a full 5 V level.
- **Data protection:** D208 (TPD1E05U06DPYR) clamps ESD on the data pin,
  next to the connector and after R210.
- **Fuse:** F201 (Littelfuse 1206L075THYR) feeds J203 pin 2 and J202
  pin 1 (+5V), so a short in either cable should not stop the case fan.
  The two loads share its rating. D205 and C218 are on the LED side of
  the fuse.
  - It holds 0.75 A at 20 °C (68 °F), 0.54 A at 60 °C (140 °F) and
    0.49 A at 70 °C (158 °F). It trips at 1.5 A at 20 °C (68 °F).
  - Between hold and trip it may or may not trip, so it protects against
    shorts, not small overloads. Remove power to reset it.
  - **Don't coat F201 with silicone conformal coating.** Littelfuse warns
    that some silicone oils can harm this type of fuse, and that it
    needs room to expand. Mask it.
- **Current budget:** allow about 60 mA per pixel at full white. The
  design load is up to 4 through-hole WS2812B type LEDs, 0.24 A. Keep
  to 5 pixels at full white when the board is hot, or limit the
  brightness in firmware.

### J204: 5 V I/O (more LEDs or servos)

PicoBlade 6-pin at (60.8, 14.6) mm = (2.39, 0.57) in, top right.

| Pin | Net    | GPIO | Function                                     |
|-----|--------|------|----------------------------------------------|
| 1   | +5V    | —    | 5 V supply **out** for LEDs/servos (max 1 A) |
| 2   | IO41_H | 41   | 5 V logic I/O 1: LED data or servo signal    |
| 3   | IO42_H | 42   | 5 V logic I/O 2: LED data or servo signal    |
| 4   | IO39_H | 39   | 5 V logic I/O 3: LED data or servo signal    |
| 5   | IO40_H | 40   | 5 V logic I/O 4: LED data or servo signal    |
| 6   | GND    | —    | Ground, for supply and signals               |

- **Level shifting:** pins 2–5 go through the **NTS0104** auto-direction
  level shifter (3.3 V ↔ 5 V, always enabled).
- **Good loads:** LED-strip data inputs (RMT) and servo PWM inputs
  (LEDC / MCPWM).
- **Weak drive:** the NTS0104 has weak drive. Don't drive LEDs, relays
  or long cables directly. Use a buffer for loads over about 1 mA.
- **Servo power:** power more than one small servo from J601 or a
  separate 5 V supply, with only signal and ground on J204.

### J205: Analog / button inputs

PicoBlade 6-pin at (72.4, 9.1) mm = (2.85, 0.36) in, top right corner.

| Pin | Net  | GPIO | ADC      | Function                                 |
|-----|------|------|----------|------------------------------------------|
| 1   | +3V3 | —    | —        | 3.3 V supply **out** for pots or sensors |
| 2   | IO3  | 3    | ADC1_CH2 | Input 1: analog, touch, or button to GND |
| 3   | IO4  | 4    | ADC1_CH3 | Input 2: analog, touch, or button to GND |
| 4   | IO5  | 5    | ADC1_CH4 | Input 3: analog, touch, or button to GND |
| 5   | IO6  | 6    | ADC1_CH5 | Input 4: analog, touch, or button to GND |
| 6   | GND  | —    | —        | Ground: common side of all buttons       |

- **Wi-Fi safe:** all four inputs are on ADC1, so they work with Wi-Fi
  on.
- **Input modes:** analog (0–3.1 V at 12 dB attenuation), digital, or
  capacitive touch (TOUCH3–6).
- **Buttons:** connect each one from its input pin to **GND (pin 6)**.
  See "Connecting buttons" below.
- **3.3 V maximum.** Inputs aren't 5 V tolerant.
- **GPIO3** is a strapping pin (JTAG source select). It is ignored
  unless eFuses are set, but avoid holding it in a fixed state at reset.

**Connecting buttons**

Wire each button **between its input pin and ground**. Pressing it
connects the input to GND, which activates it.

| Button | One side to   | Other side to |
|--------|---------------|---------------|
| 1      | Pin 2 (GPIO3) | Pin 6 (GND)   |
| 2      | Pin 3 (GPIO4) | Pin 6 (GND)   |
| 3      | Pin 4 (GPIO5) | Pin 6 (GND)   |
| 4      | Pin 5 (GPIO6) | Pin 6 (GND)   |

- **Type:** use normally-open push buttons. All four share the one GND
  wire on pin 6.
- **Pull-up needed:** the board has no pull-up resistors, so turn on the
  ESP32's internal ones. Without a pull-up, an open input floats and
  gives random readings.
- **Active low:** the input reads `HIGH` when released and `LOW` when
  pressed.

  ```cpp
  pinMode(4, INPUT_PULLUP);               // J205 pin 3
  bool pressed = digitalRead(4) == LOW;
  ```

- **Debounce:** ignore changes shorter than about 30 ms, as the test
  firmware does.
- **Don't use pin 1 for buttons.** With the internal pull-up on, a
  button to +3V3 does nothing. Never connect an input to +5V.
- **Long wires:** for cables over about 30 cm (12 in), add a 10 kΩ pull-up from
  the input to +3V3 (pin 1). The internal pull-up is weak, about 45 kΩ.
- **Mixing:** each input works on its own, so some can be buttons and
  others analog.

### J501–J504: 12 V fan outputs (VM1)

JST PH 2-pin, along the bottom edge (y = 81.7 mm = 3.22 in). From left to
right: J504 (x = 11.3 mm), J503 (18.6), J502 (26.0), J501 (33.4).

| Connector | Pin | Net  | Function                                   |
|-----------|-----|------|--------------------------------------------|
| J501      | 1   | VM1  | **+12 V** to fan + (not switched)          |
| J501      | 2   | OUT1 | **Switched ground** from fan − (U501 OUT1) |
| J502      | 1   | VM1  | **+12 V** to fan + (not switched)          |
| J502      | 2   | OUT2 | **Switched ground** from fan − (U501 OUT2) |
| J503      | 1   | VM1  | **+12 V** to fan + (not switched)          |
| J503      | 2   | OUT3 | **Switched ground** from fan − (U501 OUT3) |
| J504      | 1   | VM1  | **+12 V** to fan + (not switched)          |
| J504      | 2   | OUT4 | **Switched ground** from fan − (U501 OUT4) |

- **Channels:** J501 = OUT1, J502 = OUT2, J503 = OUT3, J504 = OUT4.
- **Supply:** VM1 is present whenever the 12 V rail is on (EN_12V high).
- **Low-side switching:** the fan's + wire stays at 12 V, and the
  driver switches its − wire to ground. Don't connect a fan's − wire to
  ground anywhere else, or it can't be turned off.
- **Fan type:** 2-wire fans. Control is on/off, or slow PWM through SPI
  (direct PWM inputs exist only in the DRV81646 hardware mode).
- **Current limit:** 60 / 30 kΩ = **2 A typ** per channel (1.4 A min,
  2.6 A max), with an inrush allowance (COD, R505 121 kΩ). Keep
  continuous current **≤ 1 A per channel**.
- **Total fan current:** keep the 12 V rail at **1.5 A or less**. See
  "How much fan current is safe" below.
- **Protection:** each channel has short-circuit, over-temperature and
  open-load reporting. The internal freewheel diode to VCLAMP = VM1
  absorbs the fan's inductive kick.
- **JP501** (back side) sets VM1: pads 1–2 = +12 V (default), pads 2–3
  = +36 V.

**How much fan current is safe**

| Limit                          | Continuous   | Set by                  |
|--------------------------------|--------------|-------------------------|
| All fans plus J301             | **1.5 A**    | +12V limit, 1.9 A min   |
| One output (J501–J504)         | **1.0 A**    | Driver limit, 1.4 A min |

- **Expected load:** seven fans at 180 mA = **1.26 A** (15.1 W). That
  leaves **0.24 A**, or one more of the same fans (8 fans, 1.44 A).
- **Sharing outputs:** there are four fan outputs, so seven fans need
  some in parallel, for example 2 + 2 + 2 + 1 (0.36 A at most each).
- **Bigger fans:** add up the rated currents. Keep each output at or
  below 1.0 A and the total at or below 1.5 A.
- **Starting:** fans can draw 2–3× their running current for a moment.
  Turn the outputs on one at a time, or the 12 V rail can dip. Turn on
  the output with a single fan last. Starting the last pair can still
  reach the 1.9 A minimum limit for a moment.
- **Why not 2 A:** 2.0 A is the typical limit. Part tolerance puts it
  anywhere from about 1.9 to 2.2 A (TPS55289-Q1: ±2 mV on the sense
  voltage; R313: ±1 %), and 12 V drops once it is reached.
- **Charger:** 1.5 A of fans takes about 19 W from VBUS. With the CPU
  and four running motors that is about 35 W, so use a 15–20 V, 3 A
  contract.

### J505–J508: 36 V motor outputs (VM2)

JST PH 2-pin, along the bottom edge (y = 81.7 mm = 3.22 in). From left to
right: J508 (x = 40.8 mm), J507 (48.2), J506 (55.6), J505 (63.0).

| Connector | Pin | Net  | Function                                     |
|-----------|-----|------|----------------------------------------------|
| J505      | 1   | VM2  | **+36 V** to motor + (not switched)          |
| J505      | 2   | OUT1 | **Switched ground** from motor − (U502 OUT1) |
| J506      | 1   | VM2  | **+36 V** to motor + (not switched)          |
| J506      | 2   | OUT2 | **Switched ground** from motor − (U502 OUT2) |
| J507      | 1   | VM2  | **+36 V** to motor + (not switched)          |
| J507      | 2   | OUT3 | **Switched ground** from motor − (U502 OUT3) |
| J508      | 1   | VM2  | **+36 V** to motor + (not switched)          |
| J508      | 2   | OUT4 | **Switched ground** from motor − (U502 OUT4) |

- **Channels:** J505 = OUT1, J506 = OUT2, J507 = OUT3, J508 = OUT4.
- **Control:** on/off in one direction, for brushed DC motors, solenoids
  and similar loads. Reversing needs an external H-bridge.
- **Current:** the motors typically draw 0.1 A each at 36 V. Each
  channel has a 2 A typ limit; keep continuous current ≤ 1 A. The total
  is limited by the 36 V rail (§4.6).
- **VM2 is not 0 V when the boost is off.** With EN_36V low, the boost
  passes VBUS through, so VM2 ≈ VBUS − 0.5 V. With the outputs off, no
  current flows.
- **JP502** (back side) sets VM2: pads 1–2 = +36 V (default), pads 2–3
  = +12 V.

### J601: 5 V output

JST PH 2-pin at (69.9, 39.0) mm = (2.75, 1.53) in, right side, below J202.

| Pin | Net | Function                                              |
|-----|-----|-------------------------------------------------------|
| 1   | +5V | 5 V output from the TPS552892 buck-boost              |
| 2   | GND | Ground                                                |

- **Use:** main LED or servo power, rated **2 A** (connector).
- **Shared rail:** J601, J602, J201–J204 and the status LED share the 5 V
  rail. The converter limits the total to about **3.85 A** (§4.4).
  Keep J601 itself ≤ 2 A.

### J602: 5 V case blower

JST SUR 4-pin, 0.8 mm (0.031 in) pitch, side entry (SM04B-SURS-TF), at
the left edge just below the blower: pins in a column at x 2.25 mm, pin 1
the lowest at (2.25, 77.9) mm = (0.09, 3.07) in, the mouth facing right.
It is for the **Delta KDB0305HA3-00C1J** blower (30 × 30 × 3.5 mm max =
1.18 × 1.18 × 0.14 in, 5 V, 4-wire with PWM and tach) inside the case.
Its 04SUR-32S plug fits as delivered, with the same pin order.

| Pin | Net         | Delta wire   | Function                                       |
|-----|-------------|--------------|------------------------------------------------|
| 1   | +5V         | Red          | Fan power (always on)                          |
| 2   | GND         | Black        | Ground                                         |
| 3   | TACH_IN     | Blue (FG)    | Tach to GPIO47, 10 kΩ pull-up to 3.3 V         |
| 4   | FAN_PWM_OUT | Yellow (PWM) | Speed: Q601 pulls it low, R616 pulls it up     |

- **PWM:** GPIO45 (FAN_PWM) drives Q601 (BSS138) through R613 (1 kΩ).
  R612 (10 kΩ) holds Q601 off. R616 (1 kΩ) pulls FAN_PWM_OUT up to
  3.3 V; it sits at (5.9, 67.6) mm, clear of the blower screw's nut and
  not in front of J602 (moved 2026-12-22). The signal is **inverted**: GPIO high
  pulls the fan's PWM wire low and slows the fan. Use 25 kHz (the Delta
  accepts 20–50 kHz). It needs **30 % duty or more to start** from rest.
- **Speed:** 0 % duty stops the fan. 100 % duty, or an open PWM wire,
  runs it at full speed. Q601 is off during boot and reset, so the fan
  runs at **full speed** until the firmware takes over.
- **Tach:** open drain, 2 pulses per turn (about 417 Hz at 12,500 RPM).
  R615 pulls it up to 3.3 V, R614 (1 kΩ) feeds GPIO47 (FAN_TACH), and
  C615 (1 nF) filters it. Keep the blue wire from touching the red or
  black wire.
- **Current:** 0.35 A typical at full speed, up to **0.50 A** (its
  label). J602 is rated 0.5 A with 32 AWG wire, so don't fit a larger
  fan. Slowing it in firmware saves most of that: at half speed it uses
  about 1/8 of its power.
- **Noise:** 42.0 dB(A) (46.0 max) at 0.5 m (20 in), against 34.1 dB(A)
  for the Wakefield-Vette blower chosen first. Close to the ear it is
  much louder; slow it down when the board is cool.
- **Other fans:** any 5 V 4-wire PWM fan with tach on pin 3 and PWM on
  pin 4. The Wakefield-Vette DB0300305H1A-BT0 (0.10 A, 0.70 CFM) fits the
  same case, but needs a 04SUR-32S plug: red, black, yellow (tach) to
  pin 3, blue (PWM) to pin 4.
- **Firmware:** `firmware/libraries/FanControl`.

### J301: 12 V output

JST PH 2-pin at (69.9, 46.0) mm = (2.75, 1.81) in, right side, below J601.

| Pin | Net  | Function                                            |
|-----|------|-----------------------------------------------------|
| 1   | +12V | 12 V from the TPS55289, after the 24 mΩ sense (R313)|
| 2   | GND  | Ground                                              |

- **Always on with the rail:** J301 is not switched by the DRV81646.
  It is live once EN_12V (GPIO7) is high and firmware has switched the
  TPS55289's output on (§4.5).
- **Current:** the TPS55289 limits the whole +12V rail to **2.0 A typ**.
  Plan for 1.5 A or less in total.
  That is shared with J501–J504 when JP501 selects 12 V for VM1.
- **Local capacitor:** C305 (10 µF 25 V) next to the connector.

### J401: 36 V output

JST PH 2-pin at (69.9, 78.5) mm = (2.75, 3.09) in, right side, near the
bottom corner.

| Pin | Net  | Function                                            |
|-----|------|-----------------------------------------------------|
| 1   | +36V | Boost output (36 V when set by firmware)            |
| 2   | GND  | Ground                                              |

- **Always on with the rail:** J401 is not switched by the DRV81646.
- **Not 0 V when off:** with EN_36V low, the boost passes VBUS through,
  so J401 sits at about **VBUS − 0.5 V**. Before a PD contract it is
  0 V. With EN_36V high and no I²C setting, it is 24.1 V.
- **Current:** limited by the boost's 3 A input limit (§4.6): about
  1.55 A at 36 V from a 20 V contract, shared with J505–J508 when JP502
  selects 36 V for VM2.
- **Capacitor:** C412 (4.7 µF 100 V), about 22 mm (0.87 in) above the
  connector.

### Switches, jumpers and LEDs

| Ref           | Where       | Function                                |
|---------------|-------------|-----------------------------------------|
| SW101         | (7.4, 12.9) mm, (0.29, 0.51) in | PD voltage/current DIP switch (§2)      |
| SW201         | (22.2, 29.6) mm, (0.87, 1.17) in | **RESET**: pulls ESP32 EN low           |
| SW202         | (15.6, 29.6) mm, (0.61, 1.17) in | **BOOT**: GPIO0 low; user button too    |
| JP101         | back        | Bridged: green **D101** shows VUSB      |
| JP102         | back        | Bridged: blue **D102** shows VBUS on    |
| D103          | left edge   | Red: CYPD3177 **FAULT** (no contract)   |
| D501          | left edge   | Red: DRV81646 **~FAULT**                |
| D201          | left edge, (2.4, 39.2) mm, (0.09, 1.54) in | RGB status LED (GPIO46), pixel 0        |
| JP501 / JP502 | back        | VM1 / VM2 voltage selection             |

- **SW202 BOOT:** hold BOOT while resetting to enter download mode.
- **D501 ~FAULT:** shows a short, over-temperature or open load on any
  output.

---

## 4. Power supplies

```
USB-C J101 -- VUSB -+- CYPD3177 (PD sink) --VBUS_FET_EN--+
  5-20 V            +- TPS54202 buck ------ +3V3         |
                    +- NX20P5090 5 A switch <------------+
                              |
                            VBUS -+- TPS552892 buck-boost - +5V -- J601
                                  +- TPS55289 buck-boost -- +12V -- J301
                                  |      -- JP501 -- VM1 -- J501-J504
                                  +- LM51261A boost ------- +36V -- J401
                                         -- JP502 -- VM2 -- J505-J508
```

| Rail | Converter (ref)     | Input | Output            | Max            |
|------|---------------------|-------|-------------------|----------------|
| VUSB | USB-C J101          | —     | 5–20 V            | 5 A connector  |
| VBUS | NX20P5090 (U101)    | VUSB  | = VUSB            | 5 A, OVLO 23 V |
| +3V3 | TPS54202 (U203)     | VUSB  | 3.30 V            | 2 A            |
| +5V  | TPS552892-Q1 (U601) | VBUS  | 5.00 V            | 3.85 A CC limit|
| +12V | TPS55289-Q1 (U301)  | VBUS  | 12.0 V (I²C)      | 2.0 A CC limit |
| +36V | LM51261A-Q1 (U401)  | VBUS  | 36 V (see §4.6)   | 3.0 A input    |

Recommended loads:

- **VUSB / VBUS:** stay within the PD contract current.
- **+3V3:** about 0.5 A in total, of which at most 200 mA external.
- **+5V:** 3 A (2 A on J601, 1 A per PicoBlade pin).
- **+12V:** 1.5 A.
- **+36V:** see §4.6.

| Rail | Enable                         | Status                      |
|------|--------------------------------|-----------------------------|
| VBUS | CYPD3177 VBUS_FET_EN           | ACK to GPIO8 (~USBC_PWR)    |
| +3V3 | Always on                      | —                           |
| +5V  | EN_5V, GPIO15 (on by default)  | PG_5V to GPIO18             |
| +12V | EN_12V, GPIO7, then I²C (off)  | PG_12 to GPIO21 (fault only)|
| +36V | EN_36V, GPIO14 (off by default)| nFAULT (PG_36) to GPIO17    |

### 4.1 USB-C input and VBUS switch (CYPD3177 + NX20P5090)

- **Switch on:** the CYPD3177 negotiates the contract set by SW101 (§2).
  When it is happy, it pulls VBUS_FET_EN low and the NX20P5090 connects
  VUSB to VBUS.
- **NX20P5090 protection:** 5 A continuous, soft-start (inrush limit),
  reverse-current blocking, and over-voltage lockout at **23 V** (OVLO
  pin to GND, internal default).
- **Before a contract:** VBUS is off. Only the 3.3 V rail and the ESP32
  run, from VUSB.
- **Renegotiation:** asking for a new contract can make VBUS blink.
  Turn loads off first.

### 4.2 +3.3 V (TPS54202)

- **Converter:** buck from VUSB. Vout = 0.596 V × (1 + 100 k / 22 k) =
  **3.30 V**. 10 µH inductor (SRP7028CC-100M). Input 4.5–28 V.
- **Always on:** EN is left open, so the rail is on whenever USB is
  plugged in, with or without a PD contract.
- **Loads:**
  - the ESP32-S3, up to about 355 mA in Wi-Fi TX bursts;
  - the TMP102, the pull-ups and the NTS0104 A side;
  - J202 pin 2 and J205 pin 1.

### 4.3 VBUS-powered converters

The 5 V, 12 V and 36 V converters run from VBUS, so they work only after
a PD contract is made. The 5 V and 12 V converters are buck-boost, so
their outputs stay correct with any contract from 5 V to 20 V.

### 4.4 +5 V (TPS552892-Q1)

- **Converter:** Vout = 1.2 V × (1 + 100 k / 31.6 k) = **5.00 V**.
  4.7 µH inductor (MWSA0603S-4R7MT). Input 3–36 V.
- **Mode:** auto PFM at light load (MODE tied to GND), for better
  efficiency at the expected 0.35 A and below.
- **Output current limit:** 50 mV / 13 mΩ (R609, Susumu
  PRL1632-R013-F-T1, 1 W) = **3.85 A** typical. With the 48–52 mV
  threshold and the 1 % resistor, the range is 3.66–4.04 A.
  - Above the limit, the output voltage drops (constant current).
  - The CC pin goes low 128 µs after the limit is reached. It is only
    pulled up to VCC_5 (R608) and isn't connected to the ESP32.
  - On a hard short (output < 0.8 V for 2 ms) the converter goes into
    hiccup mode: 76 ms off, then a 3.6 ms soft start.
  - The 8 A average and 13 A peak inductor limits still apply.
- **Sense wiring:**
  - R609 sits between VOUT_5 (U601 VOUT, pin 11, and the output
    capacitors C601, C607–C609) and +5V.
  - ISP and ISN are Kelvin taps from the ends of R609's pads. Each goes
    through a 100 Ω resistor (R610, R611), with C611 (1 µF) across ISP
    and ISN next to the IC.
  - The feedback divider (R605) is on +5V, after R609, so +5V stays at
    5.00 V under load. VOUT_5 is about 50 mV higher at the limit.
  - CDC (pin 16) is open, so there is no cable-droop compensation.
- **Enable:** EN_5V has a 100 k / 121 k divider from 3.3 V, so the rail
  **turns on by itself** when VBUS appears. GPIO15 can drive it low to
  turn it off.
- **Practical limit:** the converter stops at about 3.85 A, but the
  connectors are smaller: J601 is rated 2 A, and each PicoBlade +5V pin
  is rated 1 A. Keep the total ≤ 3 A. The status LED D201 is also on
  this rail.

### 4.5 +12 V (TPS55289-Q1): fans

- **Converter:** I²C buck-boost with built-in MOSFETs and a 4.7 µH
  inductor (MWSA0603S-4R7MT). Firmware sets the voltage in 10 mV steps
  with the library in `firmware/libraries/TPS55289`.
- **Enable, two steps:**
  1. EN_12V (GPIO7) high wakes the chip. The output is still off. EN_12V
     has a pull-down, so the rail is off until firmware runs.
  2. Firmware sets 12 V and the current limit, then switches the output on
     (OE bit). After every EN_12V low, the chip has forgotten its settings:
     5 V, output off.

  Enable it only with a PD contract of ≥ 9 V.
- **I²C:** address 0x74 (MODE tied to VCC). The bus reaches the chip
  through Q301 and Q302 (BSS138), so it answers only while EN_12V is high.
- **Output current limit:** 48 mV / 24 mΩ (R313) = **2.0 A** typical, set by
  firmware in 0.5 mV (20.8 mA) steps. The chip's own default is 50 mV
  (2.08 A). Above the limit, the output voltage drops
  (constant current). On a hard short (output < 0.8 V for 2 ms) it goes
  into hiccup mode: 76 ms off, then a 3.6 ms soft start.
- **Switching frequency:** f (MHz) = 1000 / (0.05 × R303 + 35), R303 in ohms
  (TPS55289-Q1 datasheet, Equation 3). R303 = 49.9 kΩ gives **395 kHz**.
- **PG_12 is a fault signal, not power good.** It goes low on a short
  circuit, on the current limit and on over-voltage. The firmware measures
  the rail with the INA3221 (U302) to know whether it is up.
  - Its high level is about 2.8 V, not 3.3 V: R301 and R302 divide the
    chip's own 5 V supply (VCC_12). It reads low while EN_12V is low.
  - **Don't switch on the ESP32's pull-up on GPIO21.** The chip's pin
    may not go more than 0.3 V above VCC_12 (TPS55289-Q1 datasheet,
    absolute maximum ratings, p. 5), and VCC_12 is 0 V while EN_12V is
    low.
- **Fan drivers need this rail:** U501 is supplied from VM1. With JP501
  at its default (12 V), the SPI chain through U501 and U502 only works
  while +12V is on, so switch on +12V before using the motors too.
- **Outputs:** J301 (always on with the rail), and VM1 for J501–J504
  when JP501 is on pads 1–2.
- **Expected load:** 1.26 A for seven 180 mA fans. Keep it at or below
  1.5 A (18 W) continuous.

### 4.6 +36 V (LM51261A-Q1): motors

- **Output voltage:** synchronous boost from VBUS through a 10 mΩ input
  sense resistor (R402).
  - Hardware default: R409 = 40.2 kΩ on ATRK with CFG at level 1, so
    6 V × 40.2 k / 10 k = **24.1 V**.
  - The firmware sets **36 V** over I²C: `boost.setVoltage(36)`
    (6–60 V in 1 V steps).
  - **Don't set above 45 V:** the VM TVS diodes (D502–D505) have a 48 V
    working voltage, and the DRV81646 is rated 65 V.
- **Input current limit:** 1 V / 71.5 kΩ (R405) = 14 µA. Less the 4 µA
  offset, 10 µA / 0.333 µA/mV = 30 mV across 10 mΩ = **3.0 A average**
  from VBUS (LM51261A-Q1 datasheet, Equation 18). Above that, the
  output voltage is reduced.
- **Other limits:** peak switch current 60 mV / 10 mΩ = **6 A**.
  Over-voltage at 110 %, under-voltage at 90 %, thermal shutdown.

  | VBUS | Input power at 3 A | Max current at 36 V (≈94 %) |
  |------|--------------------|-----------------------------|
  | 9 V  | 27 W               | 0.7 A                       |
  | 12 V | 36 W               | 0.95 A                      |
  | 15 V | 45 W               | 1.2 A                       |
  | 20 V | 60 W               | **1.55 A**                  |

- **Enable:** EN_36V (GPIO14) has a pull-down, so the rail is off by
  default.
  - **I²C:** the LM51261A answers on I²C only while EN_36V is high.
  - **Mode:** FPWM by default (MODE to VCC through R406). FPWM can return
    current into VBUS while the output ramps down. If the charger
    objects, use DEM.
  - **While off:** the output sits at about VBUS − 0.5 V.
- **Outputs:** J401 (always on with the rail), and VM2 for J505–J508
  when JP502 is on pads 1–2.
- **Expected output:** 36 V ±1.5 %, while VBUS < 36 V. If VBUS is at or
  above the set voltage, the device enters bypass.

### 4.7 Fan and motor drivers (2 × DRV81646)

- **Outputs:** four-channel 65 V low-side switches, 140 mΩ each, with a
  freewheel clamp to VM.
  - U501 drives J501–J504 from VM1.
  - U502 drives J505–J508 from VM2.
- **Settings:**
  - current limit 2 A typ per channel (R501/R504 = 30 kΩ);
  - inrush/cut-off delay set by R502/R505 = 121 kΩ;
  - SPI mode set by RSLEW = 249 kΩ.
- **SPI daisy chain:** the two chips share one chain. GPIO11 (SDI) goes
  to U501, U501 feeds U502, and U502 returns to GPIO13 (SDO). GPIO12 is
  SCLK and GPIO10 is ~CS. These are the ESP32-S3's standard SPI2 (FSPI)
  pins.
- **Fault line:** the shared open-drain **~PWR_SW_FAULT** line goes to
  GPIO16 and the red LED D501.
- **VM must be up for SPI:** each chip answers on SPI only while its VM
  is present.

---

## 5. Expected USB-C power draw

These are estimates from datasheet figures. The example loads are
seven 12 V fans at 0.18 A and four 36 V motors at 0.1 A (typical). Scale
them for your fans and motors.

| State                     | Input power        | At 5 V | At 12 V | At 20 V |
|---------------------------|--------------------|--------|---------|---------|
| CPU only, Wi-Fi on        | 0.7 W (1.6 W peak) | 140 mA | 60 mA   | 35 mA   |
| CPU + 7 fans (15.1 W)     | 16.7 W             | —      | 1.4 A   | 0.84 A  |
| CPU + fans + 4 motors     | 32.0 W             | —      | 2.7 A   | 1.6 A   |
| **Expected:** the above, 4 eye LEDs, blower | 35 W | — | 2.9 A | 1.8 A |
| Everything at its limits  | about 100 W        | —      | —       | 5 A     |

Estimated converter efficiency at the expected load, from 20 V. These come
from the makers' curves, not from measurement:

| Rail | Load                                      | Output | Loss  | Efficiency |
|------|-------------------------------------------|--------|-------|------------|
| +36V | 0.4 A (4 motors)                          | 14.4 W | 0.9 W | 94 %       |
| +12V | 1.26 A (7 fans)                           | 15.1 W | 0.9 W | 95 %       |
| +5V  | 0.60 A (4 LEDs, blower, status LED)       | 3.0 W  | 0.3 W | 90 %       |
| +3V3 | ESP32                                     | 0.5 W  | 0.1 W | 85 %       |

With the ESP32 itself and the input parts, the board makes about 3.0 W of
heat. The blower is the Delta KDB0305HA3-00C1J at full speed (0.35 A); the
Wakefield-Vette blower chosen first drew 0.10 A (34 W in all).

- **CPU only:**
  - The 12 V and 36 V rails are off, and the 5 V rail is on but idle.
  - The ESP32-S3 draws about 95 mA receiving and up to 355 mA in Wi-Fi
    TX bursts at 3.3 V. The TPS54202 is about 85 % efficient.
  - The 5 V rail in PFM adds only a few tens of mW at no load (turn
    EN_5V off to save it).
  - The CYPD3177, NX20P5090, TMP102 and LEDs add a few tens of mW.
  - Peak current is about 320 mA at 5 V and 80 mA at 20 V.
- **Fans:** the TPS55289 is about 94–95 % efficient (estimate, read from
  the graphs of its sister part TPS552892-Q1).
- **Motors:** the motors typically draw 0.1 A each at 36 V, so four add
  14.4 W, or about 15 W from VBUS (the boost is about 94 % efficient).
  - A 12 V 3 A (36 W) contract only just covers the CPU, fans and
    motors while running, with nothing on the 5 V rail. With the four eye
    LEDs and the blower the total is about 35 W, so use a **15–20 V, 3 A
    (≥ 45 W)** contract. Use more power if the motors start under full
    load.
  - Start-up current is often 3–5× the running current, so about
    0.3–0.5 A per motor. Start motors one at a time: all four together
    could need 2 A, more than the 36 V rail can supply (§4.6).
- **Everything at its limits:** 12 V at 2 A (24 W), plus the boost at its
  3 A input limit (56 W out), plus 5 V at 3 A (15 W). That needs a 100 W
  charger. At its 3.85 A limit the 5 V rail takes about 21 W from
  VBUS. **Cooling:** the board then loses about 9 W as heat. It needs
  a fan, and must not run this way in a closed enclosure (datasheet
  §11). A printed case is in [`enclosure/`](enclosure/README.md), with
  wire clamps, a hardware list and what to do before wearing it.
- **Firmware budget:** the CYPD3177 doesn't enforce the contract
  current, so keep the sum of the loads inside it. Otherwise the charger
  shuts VBUS off, which removes 5/12/36 V. The ESP32 keeps running from
  VUSB.

---

## 6. I²C bus

The bus uses SDA = GPIO1 and SCL = GPIO2, with 2.2 kΩ pull-ups to
3.3 V. It runs at 100 or 400 kHz. J202 brings it out through 33 Ω series
resistors (R212 on SCL, R213 on SDA), behind the ESD array U206.

| Addr | Device             | Ref  | Address set by           |
|------|--------------------|------|--------------------------|
| 0x08 | CYPD3177 PD sink   | U102 | Fixed                    |
| 0x40 | INA3221 currents   | U302 | A0 = GND                 |
| 0x48 | TMP102 temperature | U209 | ADD0 = GND               |
| 0x60 | LM51261A-Q1 boost  | U401 | CFG = GND (level 1)      |
| 0x74 | TPS55289-Q1 12 V   | U301 | MODE = VCC               |
| 0x10 | VEML7700 light     | ext. | Light sensor board, J202 |
| 0x44 | STS4L temperature  | ext. | Light sensor board, J202 |
| ext. | Other sensors      | J202 | Interrupt ~INT2, GPIO38  |

- **CYPD3177 (0x08):**
  - HPI interrupt ~INT3 goes to GPIO48. It stretches the clock.
  - Reads the contract and the source PDOs.
  - Can request a new contract.
- **TMP102 (0x48):** board temperature. U209 sits at (41.0, 63.1) mm = (1.61, 2.48) in,
  1.2 mm (0.05 in) from the 12 V converter U301. ALERT goes to GPIO9
  (~TEMP, 10 kΩ pull-up). At power-up it trips at 80 °C (176 °F) and
  clears at 75 °C (167 °F), without firmware.
- **LM51261A (0x60):** **answers only while EN_36V is high.** Gives
  output voltage, mode, status and faults.
- **TPS55289 (0x74):** **answers only while EN_12V is high** (§4.5).
- **INA3221 (0x40):** measures +12V across R313 (channel 1), +5V across
  R609 (channel 2) and the 36 V boost's input current on VBUS across R402
  (channel 3, 10 mΩ, shared with the LM51261A's sense pins). Channel 3 is
  the boost's input, not the 36 V output, and includes the pass-through
  current while the boost is off. Over its limits it pulls ~PWR_SW_FAULT
  low, like the DRV81646.

Avoid these addresses on J202:

- **0x40 and 0x74:** INA219, PCA9685, SHT2x and others clash with the
  INA3221; some TCA9548A settings clash with the TPS55289.
- **0x60:** VCNL4040, MCP4725, SI1145 and others clash with the
  LM51261A.
- **0x48:** ADS1115 (ADDR = GND), VEML6030 (ADDR high) and others clash
  with the TMP102.
- **0x10, 0x44:** used by the light sensor board (§3, J202). With that
  board fitted, other sensors must avoid these too.

Other light sensors that fit the bus: BH1750 (0x23 / 0x5C), TSL2591
(0x29), OPT3001 (0x45–0x47; 0x44 clashes with the STS4L) and
LTR-329/303 (0x29). The VEML7700 (0x10) is the one on the light sensor
board.

The DRV81646 drivers are on SPI, not I²C (§4.7).

---

## 7. ESD and transient protection

| Connector | Lines             | Protection                            |
|-----------|-------------------|---------------------------------------|
| J101      | CC1, CC2          | U102 internal, ±8 kV; D104 not fitted |
|           | VBUS              | D105 TDS2211P, NX20P5090 OVLO 23 V    |
|           | D+, D−            | U202 USBLC6-2SC6, ±8 kV contact       |
|           | Shield            | 1 MΩ ∥ 100 nF to GND (R118, C109)     |
| J201      | DTR/RTS/TXD/RXD   | None (ESP32 internal, ±2 kV HBM)      |
|           | +5V               | D206 SMAJ5.0A                         |
| J202      | SDA/SCL/~INT2     | U206 D3V3XA4B10LP, 3.3 V, ±12 kV      |
|           | +5V / +3V3        | D203 PJSD05TS; D202 PJSD03TS on +3V3  |
| J203      | STS_DO            | D208 TPD1E05U06, 5.5 V, ±12 kV; R210  |
|           | EYE_5V            | F201 0.75 A resettable fuse; D205     |
| J204      | IO41/42/39/40_H   | U205 TPD4E05U06, 5.5 V, ±12 kV        |
|           | +5V               | D204 PJSD05TS                         |
| J205      | IO3–IO6, +3V3     | U207 D3V3XA4B10LP; D207 SMAJ3.3CA     |
| J601      | +5V               | D206 SMAJ5.0A, D204 PJSD05TS on rail  |
| J301      | +12V              | D504, D505 via JP501; C305 10 µF      |
| J401      | +36V              | D502, D503 via JP502; C412 4.7 µF     |
| J501–J504 | VM1               | D504, D505 ESDSBLC48VLB, 48 V, ±30 kV |
|           | OUT1–4            | DRV81646 clamp to VM1, body diode     |
| J505–J508 | VM2               | D502, D503 ESDSBLC48VLB, 48 V, ±30 kV |
|           | OUT1–4            | DRV81646 clamp to VM2, body diode     |

Notes:

- **Ratings:**
  - CYPD3177 (U102), CC1 and CC2: ±8 kV contact, ±15 kV air. It also
    protects both pins against shorts to VBUS.
  - TDS2211P (D105): IEC 61000-4-2 ±30 kV contact and air, 40 A surge
    (8/20 µs). 22 V working voltage. It holds VUSB to 28 V or less,
    below the 29–30 V limits of U101, U102 and U203.
  - USBLC6-2SC6: IEC 61000-4-2 level 4 (±8 kV contact, ±15 kV air). It
    clamps to +3V3.
  - D3V3XA4B10LP and TPD4E05U06: ±12 kV contact.
  - ESDSBLC48VLB: ±30 kV.
  - SMAJ diodes: 400 W.
- **Shield:** the 1 MΩ ∥ 100 nF network bleeds static and keeps the
  shield off signal ground at DC.
- **J204:** U205 is the TI TPD4E05U06DQAR. It has a 5.5 V working
  voltage and 6.5 V minimum breakdown, so 5 V logic doesn't leak into
  it. Its flow-through pinout matches the D3V3XA4B10LP.
- **Fan and motor outputs:** a spike on OUTx is clamped by the
  DRV81646 freewheel diode to VCLAMP = VM, and the VM TVS diodes absorb
  it. Negative spikes go through the FET body diode to GND. Each channel
  also has a current limit.
- **J301 and J401:** these power outputs have no TVS of their own.
  With JP501 and JP502 in the default position, +12V and +36V are VM1
  and VM2, so the 48 V ESDSBLC48VLB diodes and the rail capacitors
  absorb ESD. If a jumper is moved, only the capacitors (C305 or C412
  and the converter output capacitors) protect that connector.
- **D104:** do not populate. The footprint (SOT-23, ESD762DBZR) is an
  option for extra margin on CC1 and CC2. It sits next to U102, not next
  to J101.
- **Placement:** each other TVS/ESD part sits between its connector and
  the circuit it protects, close to the connector.
- **No TVS on J201.** Add one if its cable leaves the enclosure.

---

## 8. Test points

All test points are 1.0 mm (0.039 in) through-hole pads with a 0.5 mm
(0.020 in) drill, on the top
side, except TP201, which is a 1 × 1 mm (0.039 in) SMD pad. Use **TP304, TP404 or
TP603** as the ground reference.

| TP    | Net           | mm           | inches       | Expected                         |
|-------|---------------|--------------|--------------|----------------------------------|
| TP101 | VUSB          | (8.8, 27.6)  | (0.35, 1.09) | 5 V, then the contract voltage   |
| TP102 | VBUS          | (27.6, 17.4) | (1.09, 0.69) | 0 V, then the contract ±5 %      |
| TP103 | VBUS_FET_EN   | (24.5, 14.8) | (0.96, 0.58) | ≈ VUSB = off, **0 V = on**       |
| TP104 | FAULT         | (7.4, 34.8)  | (0.29, 1.37) | **Low = OK**, high = no contract |
| TP201 | ~RESET        | (57.7, 24.7) | (2.27, 0.97) | 3.3 V; short to GND to reset     |
| TP301 | PG_12         | (58.6, 44.5) | (2.31, 1.75) | 3.3 V = no fault (not "good")    |
| TP302 | EN_12V        | (36.0, 51.3) | (1.42, 2.02) | 0 V off, 3.3 V on                |
| TP303 | VOUT_12       | (50.3, 52.9) | (1.98, 2.08) | 12.0 V + I × 24 mΩ               |
| TP304 | GND           | (63.8, 44.5) | (2.51, 1.75) | 0 V                              |
| TP401 | PG_36         | (66.9, 54.4) | (2.63, 2.14) | **3.3 V = 36 V OK**              |
| TP402 | +36V          | (67.0, 57.6) | (2.64, 2.27) | 36 V on (24.1 V default)         |
| TP403 | EN_36V        | (38.8, 30.1) | (1.53, 1.18) | 0 V off, 3.3 V on                |
| TP404 | GND           | (65.6, 51.6) | (2.58, 2.03) | 0 V                              |
| TP501 | ~PWR_SW_FAULT | (8.5, 61.8)  | (0.33, 2.43) | **3.3 V = OK**, low = fault      |
| TP601 | PG_5V         | (56.8, 40.5) | (2.24, 1.59) | **3.3 V = 5 V good**             |
| TP602 | EN_5V         | (34.6, 41.6) | (1.36, 1.64) | ≈ 1.8 V or 3.3 V = on, 0 V = off |
| TP603 | GND           | (14.4, 7.7)  | (0.57, 0.30) | 0 V                              |

Notes:

- **Power rails:**
  - **TP101** is the USB-C input, before the VBUS switch.
  - **TP102** is VBUS, the input to the 5/12/36 V converters.
  - **TP303** is the TPS55289 output **before** the 24 mΩ current sense,
    so it reads a little above +12V under load.
  - **TP402** is the boost output (VM2 by default). With the boost off
    it reads about VBUS − 0.5 V.
- **USB-PD status:**
  - **TP103** is the CYPD3177 gate drive to the NX20P5090 ~EN, with a
    10 kΩ pull-up to VUSB.
  - **TP104** is the CYPD3177 FAULT output, which also lights the red
    LED D103.
- **Power-good and fault lines:**
  - TP401 and TP601 are pulled up to 3.3 V. TP301 is high at about
    2.8 V, from the 12 V chip's own supply (§4.5). They also go to
    GPIO17, GPIO18 and GPIO21.
  - TP401 is the LM51261A nFAULT output. It is low when the rail is off,
    under-voltage or faulted.
  - **TP501** is the shared DRV81646 open-drain fault line (also GPIO16
    and D501).
- **Enable lines:**
  - TP302 and TP403 have 10 kΩ pull-downs and are driven by GPIO7 and
    GPIO14.
  - TP602 sits at about 1.8 V from its divider, which means on.
- **+5V and +3V3** have no dedicated test points. Measure them at
  **J601 pin 1** (+5V) and **J205 pin 1** (+3V3).

---

## 9. ESP32-S3 GPIO map

| GPIO    | Net               | Use                                  |
|---------|-------------------|--------------------------------------|
| 0       | ~INT              | BOOT button SW202 / auto-program     |
| 1, 2    | SDA, SCL          | I²C (§6)                             |
| 3–6     | IO3–IO6           | J205 inputs                          |
| 7       | EN_12V            | 12 V enable, pulled low              |
| 8       | ~USBC_PWR         | NX20P5090 ACK, low = VBUS on         |
| 9       | ~TEMP             | TMP102 ALERT                         |
| 10      | ~PWR_SW_CS        | DRV81646 SPI chip select             |
| 11      | PWR_SW_SDI        | DRV81646 SPI data out (MOSI)         |
| 12      | PWR_SW_CLK        | DRV81646 SPI clock                   |
| 13      | PWR_SW_SDO        | DRV81646 SPI data in (MISO)          |
| 14      | EN_36V            | 36 V enable, pulled low              |
| 15      | EN_5V             | 5 V enable, on by default            |
| 16      | ~PWR_SW_FAULT     | DRV81646 and INA3221 fault           |
| 17      | PG_36             | 36 V nFAULT                          |
| 18      | PG_5V             | 5 V power good                       |
| 19, 20  | USB D−, D+        | USB-C J101                           |
| 21      | PG_12             | 12 V fault (TPS55289 FB/INT)         |
| 38      | ~INT2             | J202 interrupt                       |
| 39, 40  | IO39, IO40        | J204 (via NTS0104)                   |
| 41, 42  | IO41, IO42        | J204 (via NTS0104)                   |
| 43, 44  | U0TXD, U0RXD      | J201 serial                          |
| 45      | FAN_PWM           | J602 fan PWM, inverted (strapping)   |
| 46      | STATUS_LED        | D201, then J203 LEDs (strapping)     |
| 47      | FAN_TACH          | J602 fan tach (input)                |
| 48      | ~INT3             | CYPD3177 HPI interrupt               |

GPIO35–37 are used by the module's octal PSRAM. No GPIOs are free.

**Backup shutdown by the RTC core.** The low-power (RTC) core reaches only
GPIO0–21, so every fault input and every enable output is there: GPIO7–9,
14–18 and 21. The fan tach is on GPIO47, so only the main cores can read it.

- The RTC core's own I²C works on GPIO1/2, so it can read U209 and U302.
- The RTC program must own the enable pins (RTC pin function), so a hung
  main core can't switch a rail back on.
- EN_5V is on by default: drive it low to switch 5 V off.
- PG_12, PG_36 and PG_5V are also low while their rail is off. Ignore
  them then.
- GPIO45 and GPIO46 must be low at boot. R612 (10 kΩ, through R613) holds
  GPIO45 low. The ESP32's internal pull-down holds GPIO46 low, so don't add
  a pull-up to STATUS_LED.

---

## 10. Datasheets

Local copies are in [`Datasheets/`](Datasheets/). Some URLs are longer
than 80 columns and can't be wrapped.

**ICs**

- [ESP32-S3-WROOM-1-N16R8][esp32]: MCU module
- [CYPD3177-24LQXQT][cypd3177]: USB-PD sink controller
- [NX20P5090UKAZ][nx20p5090]: 5 A USB-PD VBUS switch
- [TPS54202DDCR][tps54202]: 3.3 V buck
- [TPS552892QWRYQRQ1][tps552892]: 5 V buck-boost
- [TPS55289QWRYQRQ1][tps55289]: 12 V buck-boost (I²C)
- [INA3221AIRGVR][ina3221]: 12 V, 5 V and VBUS (36 V boost input) current
  monitor (I²C)
- [LM51261AQRHBRQ1][lm51261a]: 36 V boost controller (I²C)
- [DRV81646PWPR][drv81646]: 4-channel 65 V low-side driver
- [TMP102AIDRLR][tmp102]: I²C temperature sensor
- [NTS0104BQ,115][nts0104]: 3.3 V ↔ 5 V level shifter
- [WS2812C-2020-V6][ws2812c]: RGB status LED
- [VEML7700-TR][veml7700]: ambient light sensor (light sensor board)
- [STS4L-AD1B-R3][sts4x]: temperature sensor (light sensor board)

**Discretes**

- [NTMFS5C670NLT1G][ntmfs5c670]: 60 V MOSFET (36 V converter)
- [BSS138][bss138]: 50 V small-signal MOSFET (fan PWM, Q601; I²C to the
  12 V converter, Q301 and Q302)
- [PRL1632-R013-F-T1][prl1632]: Susumu 13 mΩ 1 W current sense (5 V,
  R609)
- PRL1632-R024-F-T1: Susumu 24 mΩ 1 W current sense (12 V, R313), same
  series and pads, `Datasheets/PRL1632-R030-F-T1.pdf`
- [UMH3NFHATN][umh3n]: dual transistor (auto-program)
- 150060GS/BS/RS75000: Würth green/blue/red 0603 LEDs,
  `Datasheets/150060*.pdf`

**ESD and TVS**

- [USBLC6-2SC6][usblc6]: USB D+/D− ESD
- [TDS2211P.C][tds2211p]: USB-C VBUS surge and ESD clamp (D105)
- [ESD762DBZR][esd762]: option for D104 on CC, not fitted
- [TPD4E05U06DQAR][tpd4e05u06]: 4-channel 5.5 V ESD (J204)
- [TPD1E05U06DPYR][tpd1e05u06]: 1-channel 5.5 V ESD (J203 data)
- [1206L075THYR][ptc]: Littelfuse 0.75 A resettable fuse (J202, J203
  power)
- [D3V3XA4B10LP-7][d3v3xa4b10lp]: 4-channel 3.3 V ESD (J202, J205)
- [ESDSBLC48VLB-TP][esdsblc48]: 48 V ESD (VM1, VM2)
- [SMAJ5.0A][smaj]: 5 V TVS
- [SMAJ3.3CA][smaj33]: 3.3 V TVS
- PJSD03TS: Panjit 3.3 V ESD diode, `Datasheets/PJSD03TS_R1_00001.pdf`

**Inductors**

- [SRP7028CC-100M][srp7028cc]: 10 µH (3.3 V)
- [MWSA0603S-4R7MT][mwsa0603s]: 4.7 µH (5 V, 12 V)
- [SRP1265A-220M][srp1265a]: 22 µH (36 V)

**Connectors and switches**

- [USB4085-GF-A][usb4085]: USB-C receptacle
- [0530470660][picoblade6] / [0530470360][picoblade3] /
  [0530470460][picoblade4]: PicoBlade 6/3/4-pin
- KDB0305HA3-00: Delta 5 V blower (J602), the one fitted in the case
  (DigiKey 603-2069-ND). Spec KDB0305HA3-00C1J, rev 02:
  <https://www.delta-fan.com/Download/Spec/KDB0305HA3-00C1J.pdf>,
  `Datasheets/Delta_KDB0305HA3-00C1J_rev02.pdf`
- SM04B-SURS-TF / 04SUR-32S: JST SUR header and plug (J602):
  <https://www.jst-mfg.com/product/pdf/eng/eSUR.pdf>, `Datasheets/JST_eSUR.pdf`
- DB0300305H1A-BT0: Wakefield-Vette 5 V blower, the earlier choice,
  `Datasheets/Wakefield_Vette_Slim_Line_Blower_Datasheet_Rev_A-1947880.pdf`
- S2B-PH-K-S: JST PH 2-pin header, `Datasheets/JST_PH_S2B-PH-K-S.pdf`
- [DSHP08TS-S][dshp08]: 8-position DIP switch
- [KMR211NG LFS][kmr2]: reset and boot buttons

[esp32]: https://www.espressif.com/sites/default/files/documentation/esp32-s3-wroom-1_wroom-1u_datasheet_en.pdf
[cypd3177]: https://www.infineon.com/assets/row/public/documents/24/49/infineon-ez-pd-bcr-datasheet-usb-type-c-port-controller-for-power-sinks-datasheet-en.pdf
[nx20p5090]: https://www.nxp.com/docs/en/data-sheet/NX20P5090.pdf
[tps54202]: https://www.ti.com/lit/ds/symlink/tps54202.pdf
[tps552892]: https://www.ti.com/lit/ds/symlink/tps552892-q1.pdf
[tps55289]: https://www.ti.com/lit/ds/symlink/tps55289-q1.pdf
[ina3221]: https://www.ti.com/lit/ds/symlink/ina3221.pdf
[lm51261a]: https://www.ti.com/lit/ds/symlink/lm51261a-q1.pdf
[drv81646]: https://www.ti.com/lit/gpn/drv81646
[tmp102]: https://www.ti.com/lit/ds/symlink/tmp102.pdf
[nts0104]: https://www.nxp.com/docs/en/data-sheet/NTS0104.pdf
[veml7700]: https://www.vishay.com/docs/84286/veml7700.pdf
[sts4x]: https://partsplanai.com/d/4925fb966b1d03c69123e12bb7d76732a99bd2a375ac64280d8b07a4d00f2fcd
[ws2812c]: https://www.world-semi.com/downloads/datasheets/en/ws2812c-2020-v6-2.1.pdf
[ntmfs5c670]: https://www.onsemi.com/pdf/datasheet/ntmfs5c670nl-d.pdf
[bss138]: https://www.onsemi.com/pub/Collateral/BSS138-D.PDF
[prl1632]: https://www.digikey.com/en/products/detail/susumu/PRL1632-R013-F-T1/948795
[umh3n]: https://fscdn.rohm.com/en/products/databook/datasheet/discrete/transistor/digital/emh3t2r-e.pdf
[usblc6]: https://www.st.com/resource/en/datasheet/usblc6-2.pdf
[tds2211p]: https://www.semtech.com/products/circuit-protection/surgeswitch/tds2211p
[esd762]: https://www.ti.com/lit/ds/symlink/esd762.pdf
[tpd4e05u06]: https://www.ti.com/lit/ds/symlink/tpd4e05u06.pdf
[tpd1e05u06]: https://www.ti.com/lit/ds/symlink/tpd1e05u06.pdf
[ptc]: https://www.digikey.com/en/products/detail/littelfuse-inc/1206L075THYR/2090973
[d3v3xa4b10lp]: https://www.diodes.com/assets/Datasheets/D3V3XA4B10LP.pdf
[esdsblc48]: https://www.mccsemi.com/pdf/Products/ESDSBLC48VLB(DFN1006-2).pdf
[smaj]: https://www.littelfuse.com/media?resourcetype=datasheets&itemid=75e32973-b177-4ee3-a0ff-cedaf1abdb93&filename=smaj-datasheet
[smaj33]: https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/9058/SMAJ3.3CA%20SMA.pdf
[srp7028cc]: https://www.bourns.com/docs/product-datasheets/srp7028cc.pdf
[mwsa0603s]: https://www.lcsc.com/product-detail/C408447.html
[srp1265a]: https://www.bourns.com/docs/Product-Datasheets/SRP1265A.pdf
[usb4085]: https://gct.co/files/drawings/usb4085.pdf
[picoblade6]: https://www.molex.com/pdm_docs/sd/530470610_sd.pdf
[picoblade3]: https://www.molex.com/pdm_docs/sd/530470360_sd.pdf
[picoblade4]: https://www.molex.com/pdm_docs/sd/530470460_sd.pdf
[dshp08]: https://www.lcsc.com/datasheet/C319047.pdf
[kmr2]: https://www.ckswitches.com/media/1479/kmr2.pdf
