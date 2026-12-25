# Power-5v-12v-24v (small): datasheet

USB-C PD power, fan and motor controller board · Revision 1.1.0 · 2026-12-21

**Status: design data.** No board of this revision has been built or measured. Efficiency, heat and temperature figures are estimates and are marked as such.

## 1. Features

- USB-C Power Delivery input, 5 to 20 V, up to 5 A (100 W)
- Four rails: 3.3 V, 5 V, 12 V and 36 V (12 V and 36 V are set over I²C)
- Four switched 12 V fan outputs and four switched 36 V motor outputs, with current limit, over-temperature and open-load reporting
- ESP32-S3 module with 16 MB flash, 8 MB PSRAM, Wi-Fi and BLE
- Addressable LED output, four 5 V logic outputs, four analog/button/touch inputs, I²C and serial connectors
- 5 V blower connector with PWM speed control and tach
- Current measurement on +12V, +5V and the 36 V supply's input from USB-C (with the USB-C voltage), and a board temperature sensor beside the 12 V supply
- ESD protection on the external connectors, except the J201 serial signals (section 9)
- 76.2 × 88 mm (3.00 × 3.46 in), 4 layers, laid out to pass heat to an aluminium plate under the board

## 2. Description

The board takes its power from a USB-C PD charger. DIP switch SW101 sets the lowest voltage and the current it asks for. When the charger offers a match, the VBUS switch closes and feeds three converters. The ESP32-S3 has its own 3.3 V supply from the USB-C input, so it runs and can be programmed from any USB port, even without a PD contract.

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

Positions in this document are (x, y) from the **top-left corner**, component side up: x to the right, y down.

## 3. Specifications

### 3.1 Operating conditions

| Item | Value |
|---|---|
| Input voltage (USB PD) | 5 to 20 V; 9 V or more for the 12 V rail; 15 to 20 V recommended |
| Input current | up to 5 A (needs a 100 W charger and a 5 A cable) |
| Input over-voltage lockout | 23 V |
| ESP32-S3-WROOM-1-N16R8 limit, air around the module | 65 °C (149 °F) |
| USB-C connector limit | 85 °C (185 °F) |
| Over-temperature alert (U209) | on at 80 °C (176 °F), off at 75 °C (167 °F) |
| Logic level of GPIO pins | 3.3 V, not 5 V tolerant |

### 3.2 Power rails

| Rail | Converter | Input | Output | Limit | Recommended load |
|---|---|---|---|---|---|
| VBUS | NX20P5090 (U101) | VUSB | = VUSB | 5 A | the PD contract current |
| +3V3 | TPS54202 (U203) | VUSB | 3.30 V | 2 A | 0.5 A, of which 0.2 A external |
| +5V | TPS552892-Q1 (U601) | VBUS | 5.00 V | 3.85 A typ (3.66 to 4.04 A) | 3 A in total |
| +12V | TPS55289-Q1 (U301) | VBUS | 12.0 V, by I²C | 2.0 A typ (about 1.9 to 2.2 A) | 1.5 A in total |
| +36V | LM51261A-Q1 (U401) | VBUS | 36 V, by I²C (24.1 V without firmware) | 3.0 A at the input | see the next table |

| VBUS | Boost input at 3 A | Most current at 36 V (about 94 %) |
|---|---|---|
| 9 V | 27 W | 0.7 A |
| 12 V | 36 W | 0.95 A |
| 15 V | 45 W | 1.2 A |
| 20 V | 60 W | 1.55 A |

- **+36V is not 0 V when off.** The boost then passes VBUS through, so J401 and VM2 sit at about VBUS − 0.5 V.
- **Don't set +36V above 45 V.** The VM protection diodes have a 48 V working voltage.
- **The 36 V supply's input is measured.** U302 channel 3 reads the current through R402 (10 mΩ, between VBUS and the inductor L401) and the voltage of VBUS. The range is ±16 A in 4 mA steps. The current at 36 V is about the input current × VBUS ÷ 36 V × 0.94. R402 is also the converter's own sense resistor: the LM51261A limits its average input to 3.0 A typical (2.3 to 3.7 A, set by R405) and its peak inductor current to 6 A (5.4 to 6.6 A: 60 mV across R402).
- **A short on +36V is fed from VBUS even with the boost off,** through L401 and the body diode of Q401. R402 is in that path, so U302 sees the current and the firmware reports it, but nothing on the board can switch it off: the charger's own protection, or unplugging, stops it.

![36 V input sense: R402 between VBUS and L401](images/sch-r402.png)

![U302 channel 3: IN+3 on VBUS, IN−3 on VBUS_S](images/sch-u302.png)

*Schematic close-ups: R402 on sheet 4 and the current monitor U302 on sheet 3. VBUS_S is the inductor side of R402.*

### 3.3 Enable and status

| Rail | Enable | Status |
|---|---|---|
| VBUS | CYPD3177, automatic | ~USBC_PWR to GPIO8, low = on |
| +3V3 | always on | none |
| +5V | EN_5V, GPIO15, on by default | PG_5V to GPIO18 |
| +12V | EN_12V, GPIO7, then I²C; off by default | PG_12 to GPIO21: a fault signal, not power good; no pull-up on GPIO21 (below) |
| +36V | EN_36V, GPIO14, off by default | PG_36 to GPIO17 |

**Don't switch on the ESP32's pull-up on GPIO21.** R301 pulls PG_12 up to VCC_12, the TPS55289's own 5 V supply, with R302 to GND: about 2.85 V while the converter runs, above the ESP32's 2.48 V input-high level. VCC_12 is 0 V while EN_12V is low, and the pin may not go more than 0.3 V above it (TPS55289-Q1 absolute maximum ratings). So PG_12 reads low whenever the 12 V supply is off, and only means something while it is on.

### 3.4 Power use (estimates)

| State | Input power | At 5 V | At 12 V | At 20 V |
|---|---|---|---|---|
| CPU only, Wi-Fi on | 0.7 W (1.6 W peak) | 140 mA | 60 mA | 35 mA |
| CPU and 7 fans (15.1 W) | 16.7 W | not possible | 1.4 A | 0.84 A |
| CPU, 7 fans and 4 motors | 32.0 W | not possible | 2.7 A | 1.6 A |
| **Expected:** the above, 4 eye LEDs, blower | **35 W** | not possible | 2.9 A | 1.8 A |
| Everything at its limits | about 100 W | not possible | not possible | 5 A |

The fans are taken as 180 mA each at 12 V, and the motors as 100 mA each at 36 V.

## 4. Board views

![Top side](images/top.png)

![Bottom side](images/bottom.png)

## 5. Major components

| Ref | Part | Function |
|---|---|---|
| U201 | ESP32-S3-WROOM-1-N16R8 | Controller, Wi-Fi, BLE |
| U102 | CYPD3177-24LQXQT | USB PD sink controller |
| U101 | NX20P5090UKAZ | 5 A VBUS switch |
| U203, L201 | TPS54202DDCR, SRP7028CC-100M | 3.3 V supply |
| U601, L601, R609 | TPS552892QWRYQRQ1, MWSA0603S-4R7MT, PRL1632-R013-F-T1 (13 mΩ) | 5 V supply |
| U301, L301, R313 | TPS55289QWRYQRQ1, MWSA0603S-4R7MT, PRL1632-R024-F-T1 (24 mΩ) | 12 V supply |
| U401, L401, R402 | LM51261AQRHBRQ1, SRP1265A-220M, CSR1206FK10L0 (10 mΩ) | 36 V supply |
| Q401, Q405 | NTMFS5C670NLT1G | 36 V supply MOSFETs |
| U501, U502 | DRV81646PWPR | Fan and motor switches |
| U302 | INA3221AIRGVR | +12V, +5V and VBUS (36 V boost input) current monitor |
| U209 | TMP102AIDRLR | Temperature sensor |
| U204 | NTS0104BQ | 3.3 V to 5 V level shifter |
| Q601 | BSS138 | Blower PWM |
| F201 | 1206L075THYR | 0.75 A resettable fuse for J202 and J203 |
| C301, C302 | EEHZC1V470P | 47 µF 35 V |
| C501, C502 | EEEFT1H470AP | 47 µF 50 V |
| C610 | 16SVPF82M | 82 µF 16 V |

## 6. Connectors

### 6.1 Overview and mating parts

| Connector | Position | Type | Housing | Crimp | Limit |
|---|---|---|---|---|---|
| J101 | left edge, (6.2, 20.4) mm, (0.24, 0.80) in | USB-C, GCT USB4085-GF-A | USB-C cable | | 5 A |
| J201 | (54.2, 28.5) mm, (2.13, 1.12) in | PicoBlade 6-pin, not fitted (6.12) | 51021-0600 | 50079-8000 | 1 A per pin |
| J202 | (72.4, 26.2) mm, (2.85, 1.03) in | PicoBlade 6-pin | 51021-0600 | 50079-8000 | 1 A per pin |
| J203 | (72.4, 19.5) mm, (2.85, 0.77) in | PicoBlade 3-pin | 51021-0300 | 50079-8000 | 0.75 A (F201) |
| J204 | (60.8, 14.6) mm, (2.39, 0.57) in | PicoBlade 6-pin | 51021-0600 | 50079-8000 | 1 A per pin |
| J205 | (72.4, 9.1) mm, (2.85, 0.36) in | PicoBlade 6-pin | 51021-0600 | 50079-8000 | 1 A per pin |
| J301 | (69.9, 46.0) mm, (2.75, 1.81) in | JST PH 2-pin | PHR-2 | SPH-002T-P0.5S | 1.5 A, whole rail |
| J401 | (69.9, 78.5) mm, (2.75, 3.09) in | JST PH 2-pin | PHR-2 | SPH-002T-P0.5S | see 3.2 |
| J501 to J508 | bottom edge, y = 81.7 mm (3.22 in) | JST PH 2-pin | PHR-2 | SPH-002T-P0.5S | 1 A each |
| J601 | (69.9, 39.0) mm, (2.75, 1.53) in | JST PH 2-pin | PHR-2 | SPH-002T-P0.5S | 2 A |
| J602 | pin 1 at (2.25, 77.9) mm, (0.09, 3.07) in | JST SUR 4-pin, side entry | 04SUR-32S | none: insulation displacement, comes on the Delta blower | 0.5 A |

- **Wire:** 50079-8000 takes 26 to 28 AWG, JST SUR (J602) 32 AWG, and JST PH takes 24 to 30 AWG. The 2 A rating of JST PH needs 24 AWG.
- **Pin 1:** the top pin on J202 to J205, the lowest pin on J602, the left pin on J201 and J501 to J508, and the **lower** pin on J301, J401 and J601.
- **Ready-made cables:** don't trust the wire colors. Check each wire against the tables below before connecting power.

### 6.2 J101: USB-C

| Pin | Net | Function |
|---|---|---|
| A1, A12, B1, B12 | GND | Ground |
| A4, A9, B4, B9 | VUSB | Power input, 5 to 20 V |
| A5, B5 | CC1, CC2 | USB PD negotiation |
| A6, B6 | USB_PP | USB D+ (GPIO20) |
| A7, B7 | USB_PN | USB D− (GPIO19) |
| A8, B8 | SBU1, SBU2 | Not connected |
| Shell | SHIELD | To GND through 1 MΩ and 100 nF in parallel |

### 6.3 J201: serial port, 3.3 V logic only

**Not fitted.** J201 and its reset transistor Q201 are left off this board. Section 6.12 says how to add them.

| Pin | Net | Direction | Function |
|---|---|---|---|
| 1 | DTR | in | Automatic reset and boot, with RTS |
| 2 | RTS | in | Automatic reset and boot, with DTR |
| 3 | TXD0 | in | Adapter TX to ESP32 GPIO44 |
| 4 | RXD0 | out | ESP32 GPIO43 to adapter RX |
| 5 | GND | | Ground |
| 6 | +5V | out | Don't feed 5 V in here |

### 6.4 J202: I²C

| Pin | Net | Function |
|---|---|---|
| 1 | +5V | 5 V through F201, shared with J203 |
| 2 | +3V3 | 3.3 V, 200 mA at most |
| 3 | ~INT2 | Interrupt to GPIO38, active low, 10 kΩ pull-up |
| 4 | SCL | Clock, GPIO2, 33 Ω series, 2.2 kΩ pull-up to 3.3 V |
| 5 | SDA | Data, GPIO1, 33 Ω series, 2.2 kΩ pull-up to 3.3 V |
| 6 | GND | Ground |

### 6.5 J203: eye LEDs

| Pin | Net | Function |
|---|---|---|
| 1 | STS_DO | 5 V data out, from the status LED D201 through 100 Ω |
| 2 | EYE_5V | LED power through F201 |
| 3 | GND | Ground |

F201 holds 0.75 A at 20 °C (68 °F), 0.54 A at 60 °C (140 °F) and 0.49 A at 70 °C (158 °F). Allow 60 mA per LED at full white, and keep to 5 LEDs when the board is hot. The status LED is pixel 0, so the eye LEDs start at pixel 1.

### 6.6 J204: 5 V logic outputs

| Pin | Net | GPIO | Function |
|---|---|---|---|
| 1 | +5V | | 5 V out, 1 A at most |
| 2 | IO41_H | 41 | LED data or servo signal |
| 3 | IO42_H | 42 | LED data or servo signal |
| 4 | IO39_H | 39 | LED data or servo signal |
| 5 | IO40_H | 40 | LED data or servo signal |
| 6 | GND | | Ground |

The level shifter drives only light loads, about 1 mA. Use a buffer for LEDs, relays or long cables.

### 6.7 J205: analog and button inputs, 3.3 V maximum

| Pin | Net | GPIO | Function |
|---|---|---|---|
| 1 | +3V3 | | 3.3 V out for sensors |
| 2 | IO3 | 3 | Input 1: analog (ADC1_CH2), touch or button |
| 3 | IO4 | 4 | Input 2: analog (ADC1_CH3), touch or button |
| 4 | IO5 | 5 | Input 3: analog (ADC1_CH4), touch or button |
| 5 | IO6 | 6 | Input 4: analog (ADC1_CH5), touch or button |
| 6 | GND | | Ground, the common side of all buttons |

Connect each button between its input and pin 6, and turn on the ESP32's internal pull-up. A pressed button reads LOW.

### 6.8 J501 to J504: 12 V fans

| Connector | x | Pin 1 | Pin 2 |
|---|---|---|---|
| J501 | 33.4 mm (1.31 in) | VM1, +12 V, not switched | U501 OUT1, switched ground |
| J502 | 26.0 mm (1.02 in) | VM1, +12 V, not switched | U501 OUT2, switched ground |
| J503 | 18.6 mm (0.73 in) | VM1, +12 V, not switched | U501 OUT3, switched ground |
| J504 | 11.3 mm (0.44 in) | VM1, +12 V, not switched | U501 OUT4, switched ground |

Keep each output at 1 A or less and all fans together, with J301, at 1.5 A or less. Seven fans at 180 mA draw 1.26 A. Start the outputs one at a time.

### 6.9 J505 to J508: 36 V motors

| Connector | x | Pin 1 | Pin 2 |
|---|---|---|---|
| J505 | 63.0 mm (2.48 in) | VM2, +36 V, not switched | U502 OUT1, switched ground |
| J506 | 55.6 mm (2.19 in) | VM2, +36 V, not switched | U502 OUT2, switched ground |
| J507 | 48.2 mm (1.90 in) | VM2, +36 V, not switched | U502 OUT3, switched ground |
| J508 | 40.8 mm (1.61 in) | VM2, +36 V, not switched | U502 OUT4, switched ground |

On/off in one direction, for brushed motors and solenoids. Start the motors one at a time.

### 6.10 J301, J401 and J601: power outputs

| Connector | Pin 1 | Pin 2 |
|---|---|---|
| J301 | +12V | GND |
| J401 | +36V | GND |
| J601 | +5V | GND |

These outputs are live whenever their rail is on. J401 is also live, at about VBUS − 0.5 V, while the boost is off.

### 6.11 J602: 5 V blower

JST SUR 4-pin (SM04B-SURS-TF), 0.8 mm pitch, side entry, at the left edge: pins in a column at x 2.25 mm, pin 1 the lowest at (2.25, 77.9) mm, the mouth facing right. It mates with the **JST 04SUR-32S** plug (32 AWG, insulation displacement), which the Delta blower comes with.

| Pin | Net | Delta wire | Function |
|---|---|---|---|
| 1 | +5V | Red | Always on while the 5 V rail is on |
| 2 | GND | Black | Ground |
| 3 | TACH_IN | Blue (FG) | 2 pulses per turn (about 417 Hz at 12,500 RPM), to GPIO47; 10 kΩ pull-up to 3.3 V |
| 4 | FAN_PWM_OUT | Yellow (PWM) | Speed. GPIO45 high turns Q601 on, pulls it low and slows the fan |

- **Blower:** Delta **KDB0305HA3-00** (Digi-Key 603-2069-ND; spec KDB0305HA3-00C1J rev 02), 30 × 30 × 3.5 mm max (1.18 × 1.18 × 0.14 in). 5 V, 0.35 A typical, 0.50 A max (its label), 12,500 RPM, 0.95 CFM free air, 24.0 mm H₂O (0.95 in H₂O) highest pressure, 42.0 dB(A) at 0.5 m (20 in). Its plug fits J602 as delivered, with the same pin order.
- **PWM:** 25 kHz (the Delta accepts 20 to 50 kHz). It needs 30 % duty or more to start, runs at full speed with the PWM wire open, and so runs at full speed until the firmware takes over.
- **Current:** J602 is rated 0.5 A with 32 AWG wire (JST SUR catalogue), the Delta's maximum. Don't fit a larger fan.
- **Other fans:** any 5 V 4-wire PWM fan with pin 3 tach and pin 4 PWM. The Wakefield-Vette DB0300305H1A-BT0 (30 × 30 × 3.2 mm, 0.10 A, 34.1 dB(A)) fits the case too, but needs a 04SUR-32S plug: red to 1, black to 2, yellow (tach) to 3, blue (PWM) to 4.
- **Never connect a 5 V fan to J501 to J504.** Those are 12 V.

### 6.12 Adding the serial port (J201 and Q201)

The board has the pads for a serial port, but the two parts are not fitted. Add them to program the ESP32 and read its boot messages through a 3.3 V USB-serial adapter: for example when the USB-C cable comes from a charger with no USB data. J201 carries UART0 (GPIO43 and GPIO44). The PowerBoardApp console stays on USB.

**Parts**

| Ref | Part | Maker and part number | Package | LCSC | Digi-Key |
|---|---|---|---|---|---|
| J201 | PicoBlade header, 6 pins, 1.25 mm (0.049 in) pitch, vertical | Molex 53047-0660 (0530470660) | through-hole | C17516497 | 900-0530470660-ND |
| Q201 | Two NPN transistors with 4.7 kΩ base resistors, 50 V, 100 mA | ROHM UMH3NFHATN (UMH3N) | SOT-363 (SC-70-6), 0.65 mm (0.026 in) pitch | C3194552 | |

For the cable: a 51021-0600 housing and six 50079-8000 crimps (6.1).

**Where they go** (top side; positions from the top-left corner of the board, as everywhere in this document)

| Ref | Position | Orientation | Pin 1 |
|---|---|---|---|
| J201 | pin 1 at (54.2, 28.5) mm, (2.13, 1.12) in; pin 6 at (60.45, 28.5) mm, (2.38, 1.12) in | pins in a row along x, 0° | the left pin, at the small triangle on the silkscreen |
| Q201 | centre (55.3, 24.2) mm, (2.18, 0.95) in, 4.2 mm (0.17 in) above J201 | turned 90° clockwise (−90° in KiCad): pins 1 to 3 along the top, 4 to 6 along the bottom | the top-right pad, at (55.95, 23.36) mm, (2.20, 0.92) in |

![J201 and Q201 on the board](images/serial-placement.png)

*Left: the whole board, top side, with the area and the two parts marked. Right: close-up. Red: the outlines of J201 and Q201. Blue rings: pin 1 of each.*

![The serial port on schematic sheet 2](images/sch-serial.png)

*Schematic, sheet 2. The crossed-out parts are the ones not fitted. Q201A pulls ~RESET (EN) low and Q201B pulls ~INT (GPIO0, the BOOT line) low, from DTR and RTS.*

**Fitting them**

1. **Q201 first.** It is small and sits between R201 and TP201. Line up its pin 1 mark with the top-right pad, solder it with a fine tip or hot air, and check the six pins for bridges.
2. **J201 from the top side.** Its housing sits off-centre on the pins: match it to the silkscreen outline, which reaches further towards Q201 than towards the bottom edge. Solder the pins on the back and trim them to 1.0 mm (0.04 in) or less. The case base has a recess there.
3. **Check, without power:** J201 pin 5 to GND (TP603) and pin 6 to J601 pin 1 (+5V) read 0 Ω; pins 1 to 4 have no short to GND or to each other. Between pins 1 and 2 (DTR and RTS) a meter may show a reading through Q201's 4.7 kΩ base resistors and transistor junctions; that is normal.
4. **Case:** the lid has no window over J201. Cut one by hand, or make `cover_serial` with `SERIAL=1 FreeCADCmd make_case.py` (it isn't checked for 1 mm walls).

To have the assembler fit them instead: in the schematic, clear "Do not populate", "Exclude from bill of materials" and "Exclude from position files" on J201 and Q201, then export the BOM and the position file again. J201 is a through-hole part, so the order then needs a through-hole step.

**Wiring a USB-serial adapter**

| J201 pin | Signal | Adapter pin |
|---|---|---|
| 1 | DTR | DTR |
| 2 | RTS | RTS |
| 3 | TXD0 | TX (TXD) |
| 4 | RXD0 | RX (RXD) |
| 5 | GND | GND |
| 6 | +5V | leave unconnected |

- **The adapter must use 3.3 V logic.** The ESP32 pins are not 5 V tolerant.
- **Don't connect the adapter's 5 V or VCC.** Pin 6 is the board's own 5 V output; the board is powered from USB-C.
- **Automatic programming:** with DTR and RTS connected, esptool and the Arduino IDE put the ESP32 into its bootloader and restart it by themselves, through Q201. With only TX, RX and GND, hold BOOT (SW202), tap RESET (SW201) and release BOOT before the upload.
- The ESP32 sends its boot messages at 115200 baud.
- The four signals have no ESD protection (9). Keep the cable inside the case, or unplug it before the case is worn.

## 7. Configuration

### 7.1 SW101: USB PD voltage and current

Turn ON **one** switch from 1 to 5 and **one** from 6 to 8. The setting is read only when the cable is plugged in.

| Switch ON | Lowest voltage accepted | | Switch ON | Current asked for |
|---|---|---|---|---|
| 1 | 5 V | | 6 | 1 A |
| 2 | 9 V | | 7 | 2 A |
| **3** | **12 V, recommended** | | **8** | **3 A, recommended** |
| 4 | 15 V | | none of 6 to 8 | 5 A, needs a 5 A cable |
| 5, or none of 1 to 5 | 20 V | | | |

| Use | Switches ON | Charger |
|---|---|---|
| Programming only | 1, 6 | Any USB port |
| Fans only | 3, 8 | 12 V or more, 3 A |
| Fans and motors | 3, 8 or 4, 8 | 15 to 20 V, 3 A (45 W or more) |
| Heavy motor load | all OFF | 20 V, 5 A (100 W) |

The PD controller doesn't limit the current. The firmware must keep the total load inside the contract.

### 7.2 Jumpers, buttons and LEDs

| Ref | Position | Function |
|---|---|---|
| JP501 | back, (14.0, 71.3) mm, (0.55, 2.81) in | VM1 for J501 to J504: 1–2 = 12 V (default), 2–3 = 36 V |
| JP502 | back, (28.0, 71.3) mm, (1.10, 2.81) in | VM2 for J505 to J508: 1–2 = 36 V (default), 2–3 = 12 V |
| JP101 | back, (7.9, 30.3) mm, (0.31, 1.19) in | Bridged: D101 shows VUSB |
| JP102 | back, (7.9, 33.1) mm, (0.31, 1.30) in | Bridged: D102 shows VBUS |
| SW201 | (22.2, 29.6) mm, (0.87, 1.17) in | RESET |
| SW202 | (15.6, 29.6) mm, (0.61, 1.17) in | BOOT/PROG (GPIO0), also a user button |
| D101 | (2.3, 31.4) mm, (0.09, 1.24) in | Green: USB power present |
| D102 | (2.3, 33.1) mm, (0.09, 1.30) in | Blue: VBUS on |
| D103 | (2.3, 34.9) mm, (0.09, 1.37) in | Red: no PD contract |
| D501 | (2.3, 36.6) mm, (0.09, 1.44) in | Red: output fault |
| D201 | (2.4, 39.2) mm, (0.09, 1.54) in | RGB status LED (GPIO46) |

**Never bridge all three pads of JP501 or JP502:** that joins 12 V to 36 V.

## 8. Interfaces

### 8.1 I²C addresses

GPIO1 is SDA and GPIO2 is SCL, at 100 or 400 kHz.

| Address | Device | Note |
|---|---|---|
| 0x08 | CYPD3177 (U102) | PD contract, interrupt on GPIO48 |
| 0x40 | INA3221 (U302) | +12V across R313, +5V across R609, 36 V boost input current (VBUS) across R402 |
| 0x48 | TMP102 (U209) | Alert on GPIO9 |
| 0x60 | LM51261A-Q1 (U401) | Answers only while EN_36V is high |
| 0x74 | TPS55289-Q1 (U301) | Answers only while EN_12V is high |
| 0x10, 0x44 | VEML7700, STS4L | On the external light sensor board |

The matching light sensor board (light-sensor2) uses J202 pin 2 (+3V3), pin 4 (SCL), pin 5 (SDA) and pin 6 (GND).

The light sensor board is optional. PowerBoardApp looks for the VEML7700 every 5 s, so it can be plugged in or out at any time. While it answers, the eyes dim in low light: their own brightness at 200 lx and above, 25 % of their light at 5 lx and below, with each change taking about 1 s. Without it, the eyes keep their brightness.

### 8.2 SPI to the fan and motor switches

U501 and U502 share one daisy chain: GPIO11 to U501, U501 to U502, U502 to GPIO13. GPIO12 is the clock and GPIO10 the chip select. Each chip answers only while its VM supply is on.

**Switch on +12V before using the chain.** The DRV81646 has no logic supply of its own: U501 runs from VM1, which is +12V with JP501 at its default (1–2), and it passes every frame on to U502. So with +12V off, U502 can't be reached either, and GPIO13 reads only its 2.2 kΩ pull-up. Wait until +12V reads 5 V or more before the first frame: the DRV81646 starts at 4.45 V at most.

### 8.3 GPIO map

| GPIO | Net | Use |
|---|---|---|
| 0 | ~INT | BOOT button, automatic programming |
| 1, 2 | SDA, SCL | I²C |
| 3 to 6 | IO3 to IO6 | J205 inputs |
| 7 | EN_12V | 12 V enable |
| 8 | ~USBC_PWR | Low = VBUS on |
| 9 | ~TEMP | TMP102 alert |
| 10 to 13 | CS, SDI, CLK, SDO | SPI to U501 and U502 |
| 14 | EN_36V | 36 V enable |
| 15 | EN_5V | 5 V enable |
| 16 | ~PWR_SW_FAULT | Output and current-monitor fault |
| 17, 18 | PG_36, PG_5V | 36 V and 5 V status |
| 19, 20 | USB D−, D+ | USB |
| 21 | PG_12 | 12 V fault; no pull-up (3.3) |
| 38 | ~INT2 | J202 interrupt |
| 39 to 42 | IO39 to IO42 | J204, through the level shifter |
| 43, 44 | U0TXD, U0RXD | Serial, J201 |
| 45 | FAN_PWM | Blower speed, inverted |
| 46 | STATUS_LED | D201, then J203 |
| 47 | FAN_TACH | Blower tach |
| 48 | ~INT3 | CYPD3177 interrupt |

GPIO35 to 37 are used by the PSRAM. No pins are free.

## 9. ESD and surge protection

| Connector | Lines | Protection |
|---|---|---|
| J101 | CC1, CC2 | In U102, ±8 kV contact. D104 is optional and not fitted |
| J101 | VBUS | D105 TDS2211P, and the 23 V lockout |
| J101 | D+, D− | U202 USBLC6-2SC6, ±8 kV contact |
| J201 | Signals | None. Add protection if the cable leaves the case |
| J201 | +5V | D206 SMAJ5.0A |
| J202 | Signals | U206 D3V3XA4B10LP, ±12 kV contact |
| J202 | +5V, +3V3 | D203 PJSD05TS, D202 PJSD03TS |
| J203 | Data | D208 TPD1E05U06, ±12 kV contact |
| J203 | EYE_5V | F201 and D205 PJSD05TS |
| J204 | Signals | U205 TPD4E05U06, ±12 kV contact |
| J204 | +5V | D204 PJSD05TS |
| J205 | IO3 to IO6, +3V3 | U207 D3V3XA4B10LP, D207 SMAJ3.3CA |
| J501 to J504, J301 | VM1 | D504, D505 ESDSBLC48VLB, ±30 kV |
| J505 to J508, J401 | VM2 | D502, D503 ESDSBLC48VLB, ±30 kV |
| J501 to J508 | Outputs | Clamp to VM and body diode in U501 and U502 |

J301 and J401 are protected by the VM diodes only while JP501 and JP502 are in their default positions.

## 10. Test points

Use TP304, TP404 or TP603 as the ground reference.

| TP | Net | mm | inches | Expected |
|---|---|---|---|---|
| TP101 | VUSB | (8.8, 27.6) | (0.35, 1.09) | 5 V, then the contract voltage |
| TP102 | VBUS | (27.6, 17.4) | (1.09, 0.69) | 0 V, then the contract voltage |
| TP103 | VBUS_FET_EN | (24.5, 14.8) | (0.96, 0.58) | 0 V = on |
| TP104 | FAULT | (7.4, 34.8) | (0.29, 1.37) | Low = contract made |
| TP201 | ~RESET | (57.7, 24.7) | (2.27, 0.97) | 3.3 V |
| TP301 | PG_12 | (58.6, 44.5) | (2.31, 1.75) | 3.3 V = no fault |
| TP302 | EN_12V | (36.0, 51.3) | (1.42, 2.02) | 3.3 V = on |
| TP303 | VOUT_12 | (50.3, 52.9) | (1.98, 2.08) | 12.0 V plus load current × 24 mΩ |
| TP304 | GND | (63.8, 44.5) | (2.51, 1.75) | 0 V |
| TP401 | PG_36 | (66.9, 54.4) | (2.63, 2.14) | 3.3 V = 36 V good |
| TP402 | +36V | (67.0, 57.6) | (2.64, 2.27) | 36 V (24.1 V without firmware) |
| TP403 | EN_36V | (38.8, 30.1) | (1.53, 1.18) | 3.3 V = on |
| TP404 | GND | (65.6, 51.6) | (2.58, 2.03) | 0 V |
| TP501 | ~PWR_SW_FAULT | (8.5, 61.8) | (0.33, 2.43) | 3.3 V = no fault |
| TP601 | PG_5V | (56.8, 40.5) | (2.24, 1.59) | 3.3 V = 5 V good |
| TP602 | EN_5V | (34.6, 41.6) | (1.36, 1.64) | 1.8 V or more = on |
| TP603 | GND | (14.4, 7.7) | (0.57, 0.30) | 0 V |

Measure +5V at J601 pin 1 and +3V3 at J205 pin 1.

## 11. Thermal

This board is meant to run as cool as possible. The heat goes down through the board into an aluminium plate, with air from the blower as a help.

**All heat and temperature figures here are estimates.** They come from datasheet formulas and curves and a simplified model of the board (`datasheet/thermal_model.py`); none has been measured. The PDF datasheet (`datasheet/build/Power-5v-12v-24v-small_Datasheet.pdf`, section 11) has the full maps and tables for every case; `datasheet/heatmaps.sh` draws them again.

### 11.1 Where the heat is made

| Part | Expected load | Maximum load |
|---|---|---|
| 12 V supply (U301 0.58 W, L301 0.25 W, R313 0.04 W) | 0.87 W | about 1.3 W |
| ESP32-S3 (U201) | 0.50 W | 0.60 W |
| 36 V MOSFET Q405 | 0.32 W | 1.45 W |
| 36 V inductor L401 | 0.24 W | 0.55 W |
| 5 V supply (U601, L601, R609) | 0.34 W | 2.0 W |
| 36 V controller U401 | 0.19 W | 0.35 W |
| 36 V MOSFET Q401 | 0.17 W | 0.96 W |
| VBUS switch U101 | 0.09 W | 0.75 W |
| 3.3 V supply (U203, L201) | 0.09 W | 0.1 W |
| Fan switch U501 | 0.06 W | 0.16 W |
| USB-C connector J101 | 0.05 W | 0.45 W |
| Motor switch U502 | 0.01 W | 0.17 W |
| **Board total** | **about 3.0 W** | **about 9 W** |

Expected load is seven 12 V fans (1.26 A), four 36 V motors (0.4 A), four eye LEDs and the Delta blower (0.35 A at 5 V) from a 20 V contract: about 35 W and 1.8 A from the charger. Maximum load is every rail at its limit.

The 12 V figure uses 95 % efficiency at 1 to 2 A, read from the TPS55289-Q1 datasheet (SLVSGT5, Figure 5-6: 12 V out, 20 V in) to about ±1.5 %, which is ±0.25 W. The MOSFETs are inside U301, so most of this heat is in one 3 × 5 mm (0.12 × 0.20 in) chip. How it splits between U301 and L301 is an estimate.

### 11.2 Estimated temperatures

Hottest board temperature at 25 °C (77 °F) ambient. "Plate" means the board on its 2 mm aluminium plate with the thermal pad; "case" means the lid on as well.

| Cooling | Expected load | Maximum load |
|---|---|---|
| Open air, no plate | 55 °C (131 °F), U301 | 120 °C (248 °F), Q405 |
| Case, no plate, no blower | 78 °C (172 °F), U301 | 189 °C (372 °F): don't |
| Plate, no lid | 46 °C (115 °F), U301 | 91 °C (196 °F), Q405 |
| Case on plate, blower off | 49 °C (120 °F), U301 | 102 °C (216 °F), Q405 |
| Case on plate, **Delta, full** (0.65 CFM) | 45 °C (113 °F), U301 | 87 °C (189 °F), Q405 |
| Case on plate, Delta, half (0.33 CFM) | 46 °C (115 °F), U301 | 90 °C (194 °F), Q405 |
| Case on plate, Wakefield, full (0.42 CFM) | 45 °C (113 °F), U301 | 89 °C (192 °F), Q405 |
| Case on plate, Wakefield, half (0.21 CFM) | 46 °C (115 °F), U301 | 93 °C (199 °F), Q405 |

![Expected load, case on the plate, Delta blower at full speed](images/heat_expected_plate_delta.png)

![Maximum load, case on the plate, Delta blower at full speed](images/heat_maximum_plate_delta.png)

The other maps are `images/heat_<load>_<cooling>.png`: `open`, `encl`, `plate_open`, `plate_encl`, `plate_delta`, `plate_delta_half`, `plate_wf` and `plate_wf_half`.

- **The limits are 65 °C (149 °F) for the air around the ESP32 module and 85 °C (185 °F) for the USB-C connector.** The ESP32-S3-WROOM-1-N16R8 has octal PSRAM, which limits it to −40 to 65 °C (−40 to 149 °F). Modules without it are rated to 85 °C (ESP32-S3-WROOM-1 datasheet v1.8, Tables 1-1 and 6-2). The model checks the board under the module against 85 °C, so its ambient limits for U201 are too high for the N16R8.
- **Expected load:** every case on the plate keeps the board under 50 °C (122 °F) at 25 °C ambient.
- **Maximum load:** with the Delta at full speed, the USB-C connector J101 reaches 79 °C (174 °F), so the highest ambient is about 31 °C (88 °F); 28 °C (82 °F) at half speed. With the blower off it is over the limits at 25 °C. Reduce the load in firmware when U209 gets warm.
- **Never run it closed in without the plate.**

### 11.3 Cooling built into the board

- **Solid ground layer:** In1, 0.1 mm (0.004 in) below the parts, spreads the heat over the whole board.
- **370 ground vias** carry heat and return current between the layers and to the back.
- **Vias in the cooling pads** of U102, U201, U302, U401, U501 and U502. Ordinary part pads have no vias, so they don't lose solder.
- **12 V supply (U301):** VBUS and VOUT_12 copper runs under the chip and down to pours on the back, about 7.7 × 4 mm (0.30 × 0.16 in) for VBUS and 52 mm² (0.08 in²) for VOUT_12.
- **36 V controller (U401):** its 12 cooling vias also join a ground area on In2.
- **Ground copper on both outer layers** is kept because it carries heat. Every sizeable ground area has at least 2 vias.

### 11.4 What you need to do

1. **Order 1 oz inner copper.** VBUS carries up to 5 A on In2. With 1 oz it warms by about 10 °C (18 °F); with 0.5 oz, by about 30 °C (54 °F).
2. **Put an electrically insulating thermal pad between the board and the plate.** There is 12 V, 36 V and VBUS copper on the back, and solder mask is not reliable insulation.
3. **Make the pad thick enough for the pins on the back,** and trim the connector pins. The parts with through-hole pins are J101, J201 to J205, J301, J401, J501 to J508 and J601.
4. **Press the board evenly** with the four M3 screws. The pad should cover the area under U301, U401, U501, U502, U601, Q401 and Q405.
5. **Let fresh air in on one side and out on the other,** without recirculating.
6. **Use a 15 to 20 V contract.** It lowers the input current, and with it the heat in the USB-C connector and the VBUS switch.

### 11.5 Firmware protection

- U209 sits 1.2 mm (0.05 in) from U301 and pulls GPIO9 low at 80 °C (176 °F), even without firmware setup.
- There is no temperature sensor near the 36 V MOSFETs. Measure them on the first board, at the expected load and then in steps up to the highest load you will use.
- Speed up the blower and lower the load as U209 warms. Switch off +36V and +12V if the blower's tach stops.
- The ESP32-S3 has a temperature sensor inside the chip, which needs no part on the board. It reads the chip itself, which runs warmer than the air around the module (ESP32-S3 datasheet v2.2, 4.2.2.2).

The PowerBoardApp firmware (`firmware/PowerBoardApp`) also does this with U302's three channels. Each has a warning on its average and a limit on a single 1.1 ms reading, and over the limit it switches that supply off. The defaults, which can be changed:

| Channel | Warning | Limit, supply off | Range |
|---|---|---|---|
| +12V (R313) | 1.5 A | 1.9 A | 0.1 to 1.95 A |
| +5V (R609) | 3.0 A | 3.6 A | 0.1 to 3.7 A |
| 36 V supply input (R402) | 2.5 A | 4.0 A | 0.1 to 6.0 A |

- The 36 V input limit is above the converter's own 3.0 A, so it only acts on what the converter can't limit.
- With the 36 V supply off, more than 0.3 A on channel 3 is reported as a load or a short on +36V or J401. If it goes over the limit, the motors are switched off and the board asks for USB-C to be unplugged (3.2).
- It also warns when the 36 V input is over the current the charger offers.
- It sends nothing on the SPI chain until +12V reads 5 V or more (8.2), and its watchdog and backup shutdown follow the same rule.

It also watches two temperatures, every 0.5 s:

| Sensor | Warning | Motors off (+36V) | Everything off (+12V and +36V) |
|---|---|---|---|
| Board, U209 | 50 °C (122 °F) | 65 °C (149 °F) | 75 °C (167 °F) |
| ESP32-S3 chip, its own sensor | 70 °C (158 °F), blower at full speed | 75 °C (167 °F) | – |

- The blower follows U209: it starts at 40 °C (104 °F) and is at full speed from 55 °C (131 °F). It also runs at full speed while the chip is over its warning.
- The chip limits assume the chip reads about 10 °C (18 °F) above the air around the module. Measure this on the first board (test plan, 8.12), then set them to 60 °C (140 °F) and 65 °C (149 °F) plus it.
- Only U209's alert pin reaches the backup shutdown (the ULP). The chip sensor works only while the firmware runs.

### 11.6 What the blower can do

The case blower is a **Delta KDB0305HA3-00** on J602 (spec KDB0305HA3-00C1J, rev 02). The Wakefield-Vette DB0300305H1A-BT0 chosen first fits the same case and is modelled for comparison.

| Item | Delta KDB0305HA3-00 | Wakefield DB0300305H1A-BT0 |
|---|---|---|
| Size | 30 × 30 × 3.5 mm max (1.18 × 1.18 × 0.14 in) | 30 × 30 × 3.2 mm (1.18 × 1.18 × 0.13 in) |
| Supply | 5 V, 0.35 A typical (1.75 W), 0.50 A max | 5 V, 0.10 A typical (0.5 W) |
| Free airflow | 0.95 CFM (0.45 l/s) | 0.70 CFM (0.33 l/s) |
| Highest static pressure | 24.0 mm H₂O (0.95 in H₂O) | 8.37 mm H₂O (0.33 in H₂O) |
| Speed, noise | 12,500 RPM, 42.0 dB(A) at 0.5 m (20 in) | 9500 RPM, 34.1 dB(A) |
| Estimated flow in the case | 0.65 CFM | 0.42 CFM (assumed) |
| Plug | 04SUR-32S, fits J602 | needs a 04SUR-32S plug |

How the model treats the blower, and what it gives:

- **Flow in the case:** the Wakefield was assumed to move 0.42 CFM. The case resistance that gives, 19 mm H₂O per CFM², crosses the Delta's curve at about 0.65 CFM. Half airflow is half speed, which takes 1/8 of the power (0.22 W for the Delta).
- **The air is a stream** from the outlet (x 31 mm, y 43.6 to 71.6 mm) to the slots in the right wall. It warms as it goes, and its heat transfer coefficient rises with the flow (40 W/m²K at 0.42 CFM). The blower's own power heats the air it draws in.
- **What it takes away:** at maximum load, 2.2 W with the Delta and 1.9 W with the Wakefield; the plate takes the rest. The Delta's extra airflow is mostly spent carrying away its own 1.75 W, so it is only 2 °C (4 °F) better than the Wakefield at maximum load and no better at the expected load.
- **So run it slowly** until the board warms up: at half speed it uses about 0.2 W, is much quieter and is nearly as good.
- **Where the air goes:** the outlet blows across C301, L301 and U301, then U401 and out through the slots beside C412 to C421. L401 is 8.3 mm (0.33 in) tall and shades Q405 behind it. U601, L601 and the ESP32 are outside the stream and rely on the plate.
- **Check on the first board:** Q405, U301 and the ESP32's shield with a thermocouple, in the closed case at the expected load, after 30 minutes; and the blower's flow (its tach shows the speed, not the flow).

## 12. Mechanical

| Item | Value |
|---|---|
| Outline | 76.2 × 88 mm (3.00 × 3.46 in) |
| Thickness | 1.6 mm (0.063 in) |
| Finish | ENIG |
| Mounting | four M3 holes, 3.2 mm (0.126 in) |
| Hole centres | (3.5, 3.5), (72.7, 3.5), (3.5, 84.5), (72.7, 84.5) mm |
| Hole centres, inches | (0.14, 0.14), (2.86, 0.14), (0.14, 3.33), (2.86, 3.33) in |
| Hole spacing | 69.2 × 81.0 mm (2.72 × 3.19 in) |
| Fiducials | (12.9, 4.7), (66.4, 17.8), (3.0, 77.5) mm; (0.51, 0.19), (2.61, 0.70), (0.12, 3.05) in |

| Layer | Use | Copper |
|---|---|---|
| F.Cu | Parts, power, signals, GND | 0.035 mm (1 oz) |
| In1.Cu | GND | 0.035 mm (1 oz) |
| In2.Cu | +3V3, VBUS, +36V, some GND | 0.035 mm (1 oz), select on the order |
| B.Cu | GND, signals, power pours | 0.035 mm (1 oz) |

The insulation is FR-4: 0.1 mm between F.Cu and In1, 1.24 mm between In1 and In2, and 0.1 mm between In2 and B.Cu. Keep metal, wires and the plate away from the ESP32's antenna at the top edge. Part heights are not listed here: take them from the 3D model before drawing a case.

## 13. Case and plate

The case for this board is in `enclosure/` (`make_case.py` draws it; see `enclosure/README.md`). It is a 3D-printed lid over a 2 mm (0.08 in) aluminium plate. No case has been printed or fitted yet.

- **Plate:** 111.2 × 103.0 mm (4.38 × 4.06 in), cut back under the antenna, with a tab at the left.
- **Thermal pad:** 64 × 47 mm (2.52 × 1.85 in), 3 to 67 mm from the board's left edge and 31 to 78 mm from its top edge, with no notch (J602 is surface mount). It must insulate: see 11.4.
- **Blower:** a Delta KDB0305HA3-00 under the lid at the left, 1 to 31 mm from the left edge and 42.6 to 72.6 mm from the top, held by two M1.6 × 6 mm screws at (7.4, 70.6) and (28.5, 44.6) mm. Its outlet faces right, at the 12 V supply. Its leads loop over J602 in a pocket in the lid.
- **Air out:** six slots in the right wall between J301 and J401, and lid slots above C412, C418, C420 and C421.
- **Openings:** J101, a slot for the five LEDs at the left edge (D201 is the lowest), and two pen holes for BOOT (SW202) and RESET (SW201) at (15.6, 29.6) and (22.2, 29.6) mm.
- **Low parts only under the blower** (2.6 mm, 0.10 in, free): U501 and U502 are the tallest at 1.6 mm (0.06 in), leaving 1.0 mm (0.04 in).
- **Tight spot:** the lid's screw post at the top left hole passes about 0.6 mm (0.02 in) from R112. Check it on the first print.
- **Serial port:** J201 and Q201 are not fitted, so the lid has no window over J201 (see 6.12 to add them).
- **Walls:** every wall of every printed part is at least 1.0 mm (0.039 in) thick, checked on the order files on 2026-12-22. Only the lid between the strokes of the engraved letters is thinner, 0.5 mm (0.020 in) or more. The letters are single lines 0.55 mm (0.022 in) wide and 0.8 mm (0.031 in) deep, capitals 2.8 mm (0.11 in) or taller, as print services ask; the LED names, BOOT/RST and ANALOG/EYES/I2C are too small for that and are left off (the board's silkscreen names them). `enclosure/order/cover_plain` is the cover without labels.
- **Status LEDs:** D101, D102, D103 and D501 each have a 1 mm (0.04 in) Dialight 515-1003F light pipe, pressed into the lid from inside. They end 0.5 mm (0.02 in) above the LEDs, and their tops sit 0.78 mm (0.03 in) below the lid's surface. Their holes are printed at 1.0 mm and drilled to 1.07 mm (#58) by hand; the pipes sit 0.42 mm to alternate sides of the LEDs so 1.05 mm of nylon is left between the holes. D201 (STATUS) has a 1.6 mm (0.06 in) round window until its pipe is chosen. Details: `enclosure/README.md`.

## 14. References

- `README.md`: full connector notes, firmware notes and links to the makers' datasheets
- `Power-5v-12v-24v-small_Schematic.pdf`: the schematic, beside this document
- `design-review/design-review.md`: layout review, DRC results and open items
- `test/TEST_PLAN.md`: board test plan
- `firmware/PowerBoardTest`: board test firmware
- `firmware/PowerBoardApp`: application firmware (web page, current and temperature limits, expressions); its `README.md` has the protection details

## 15. Revision history

| Revision | Date | Change |
|---|---|---|
| 1.1.0 | 2026-12-21 | Smaller board, 76.2 × 88 mm (was 76.2 × 114.3 mm). 12 V supply changed to the TPS55289-Q1. Larger back copper at U301 and more ground vias for cooling. First issue of this datasheet. |
| 1.1.0 | 2026-12-21 | Datasheet only: new positions of SW201, SW202, D201 and TP403; 12 V current limit range for the 24 mΩ sense resistor; 12 V heat for the TPS55289-Q1; blower data and cooling estimate (11.6); the case (13). |
| 1.1.0 | 2026-12-21 | Datasheet only: the schematic sheets in Appendix A, and close-ups in 3.2 and 6.12; the 36 V supply's input current (U302 channel 3 across R402); how to add the serial port (6.12); no pull-up on GPIO21 (3.3) and +12V before the SPI chain (8.2); PowerBoardApp's limits (11.5); the serial lid and the light pipes over the status LEDs (13); board views and copper layers drawn again from the current board. |
| 1.1.0 | 2026-12-22 | Datasheet only: the ESP32 module's limit is 65 °C (149 °F), not 85 °C (3.1, 11.2); PowerBoardApp's temperature limits, with the ESP32-S3's own sensor (11.5); the eyes dim in low light with the optional light sensor (8.1). |
| 1.1.0 | 2026-12-22 | J602 changed to a JST SUR 4-pin (SM04B-SURS-TF), pin 3 tach and pin 4 PWM (6.11). Case blower changed to the Delta KDB0305HA3-00 (6.11, 11.6, 13). Heat maps from the thermal model, with and without the plate, and with the Delta and the Wakefield at full and half airflow (11.2, 11.6). |
| 1.1.0 | 2026-12-22 | R616 (FAN_PWM_OUT pull-up) moved to (5.9, 67.6) mm, clear of the blower screw's nut. Case: every wall at least 1.0 mm, no window for J201 (13). |

## Appendix A: schematic

The six sheets of the KiCad schematic, revision 1.1.0. The same sheets are in `Power-5v-12v-24v-small_Schematic.pdf` beside this document.

### Sheet 1 of 6: USB-C input, USB PD and sheet overview

![Schematic sheet 1](images/sch-1.svg)

### Sheet 2 of 6: controller (ESP32-S3), 3.3 V supply, I/O and sensors

![Schematic sheet 2](images/sch-2.svg)

### Sheet 3 of 6: 12 V supply (TPS55289-Q1) and current monitor (INA3221)

![Schematic sheet 3](images/sch-3.svg)

### Sheet 4 of 6: 36 V supply (LM51261A-Q1)

![Schematic sheet 4](images/sch-4.svg)

### Sheet 5 of 6: fan and motor drivers (DRV81646)

![Schematic sheet 5](images/sch-5.svg)

### Sheet 6 of 6: 5 V supply (TPS552892-Q1) and blower connector

![Schematic sheet 6](images/sch-6.svg)

## Appendix B: copper layers

Layer 1, F.Cu:

![Layer 1, top copper](images/layer1-top.png)

Layer 2, In1.Cu, ground:

![Layer 2, ground](images/layer2-gnd.png)

Layer 3, In2.Cu, power:

![Layer 3, power](images/layer3-power.png)

Layer 4, B.Cu, seen from the top side:

![Layer 4, bottom copper](images/layer4-bottom.png)
