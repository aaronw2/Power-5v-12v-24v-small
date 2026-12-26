# 3D-printed case

A printed cover on an aluminum base plate for the **small** Power-5v-12v-24v board
(76.2 × 88.0 mm = 3.00 × 3.46 in). Made on 2026-12-21 from the original board's case
(`../../Power-5v-12v-24v/enclosure/`); see "Changes from the original case" below.
It is **14.5 mm (0.57 in)** high, including 1 mm (0.04 in) bumps on top that keep fabric off the vents. It has not
been test-printed yet.

**Trim the connector pins first:** every through-hole pin below the board
must be 1.0 mm (0.04 in) or shorter. Untrimmed JST pins (1.8 mm /
0.071 in) would touch the aluminum plate.

| File                  | Part                                        |
|-----------------------|---------------------------------------------|
| `cover.stl`           | Cover with vents, windows, labels and bumps |
| `order/cover_plain.stl` | The same cover without the engraved labels (see [Wall thickness](#wall-thickness)) |
| `order/cover_jlc.step` | The cover for JLC3DP, with fewer, larger labels (see [JLC3DP](#jlc3dp)) |
| `labels.stl`          | Label inlays, for a second color (optional) |
| `plate_aluminum.dxf`  | 2 mm (0.08 in) aluminum base plate          |
| `base_frame.stl`      | Plastic spacer between cover and plate, and the strip below the antenna |
| `clamps_lower.stl`    | Lower halves of the 3 wire clamps and the USB-C hood |
| `case_preview.png`    | Top view of the cover, and the board with the blower |
| `light_pipes_section.png` | Sections through the light pipes, the block that holds them and the LEDs |
| `clamps_upper.stl`    | Upper halves of the same                    |
| `clamp_strips.stl`    | Shape of the silicone strips (cut them from sheet, don't print) |
| `base_vented.stl`     | Printed base, instead of frame and plate    |
| `make_case.py`        | Generates all of the above, and STEP files |
| `stroke_font.py`      | The single-line letters of the labels (0.55 mm pen) |
| `check_labels_raster.py` | Checks every label for strokes and gaps under 0.5 mm (`python3 check_labels_raster.py`) |
| `plate_drawing.py`    | Draws the plate with its hole table, as PDF |
| `light_pipes_section.py` | Draws `light_pipes_section.png` from the cover (`FreeCADCmd light_pipes_section.py`) |

`m2_screws`, `fan_model`, `light_pipes`, `thermal_pad` and `polyimide_tape`
files are only for checking the fit and for pictures. The clamps and the hood need
the aluminum plate; they don't fit the printed base.

The preview pictures come from `../datasheet/render_all.py`.

## Height

| Version                | Outside size, mm         | Outside size, inches   |
|------------------------|--------------------------|------------------------|
| Aluminum plate, with clamps and USB-C hood | 111.2 × 103.0 × **14.5** | 4.38 × 4.06 × **0.57** |
| Printed base (lowest)  | 81.2 × 93.0 × **13.5**   | 3.20 × 3.66 × **0.53** |

The bumps are 1.0 mm (0.04 in) of that. The cover alone is 81.2 × 93.0 mm
(3.20 × 3.66 in). The plate sticks out 10 mm (0.39 in) on the right and at
the bottom, and 20 mm (0.79 in) on the left below the USB-C plug.

The lid is 2 mm (0.079 in) thick, with pockets above the tall parts: it is
1.2 mm (0.047 in) thick above L401 and J602's wires, 1.6 mm (0.063 in) above C301, C302,
C501 and C502, and 1.7 mm (0.067 in) above C610. The base is 1.0 mm
(0.039 in) thick below the connector pins and 1.8 mm (0.071 in) elsewhere.

The inductor L401 is the tallest part. It reaches 7.8 mm (0.31 in) above
the bottom of the board, or 8.3 mm (0.33 in) with tolerances. That leaves
0.2 mm (0.008 in) below the lid, so don't use a taller part there.

**This height is only for the 5.8 mm (0.23 in) capacitors.** Boards with
the older 6.9 and 7.7 mm (0.27 and 0.30 in) ones don't fit.

## Screws, inserts and other hardware

All threads are metric; inch screws don't fit.

| Qty | Part | Where |
|-----|------|-------|
| 4 | **M3 heat-set insert**, brass, for a 4.0 mm (0.157 in) hole, at most 5.7 mm (0.224 in) long | Posts in the cover |
| 4 | **M3 × 10 mm** (0.39 in) countersunk (flat-head) screw, 90° | From below, through the plate and board into the inserts |
| 11 | **M2 × 10 mm** (0.39 in) pan-head screw | Fan and motor clamp (5), 36 V clamp (2), USB-C hood (4) |
| 5 | **M2 × 12 mm** (0.47 in) pan-head screw | Signal, 5 V and 12 V clamp |
| 2 | **M1.6 × 6 mm** (0.24 in) countersunk screw | Blower, from above |
| 2 | **M1.6 thin nut**, at most 1.0 mm (0.04 in) high | Blower, inside the cover |
| 1 | Silicone sheet, soft, **1 mm** (0.04 in) thick, 80 × 20 mm (3.2 × 0.8 in) | Strips in the clamps |
| 4 | **Dialight 515-1003F** light pipe, 1 mm (0.04 in), 6.02 mm (0.237 in) long | Over D101, D102, D103 and D501, pressed into the cover from inside |
| 1 | **#58 drill** (0.042 in, 1.07 mm) in a pin vise | Opens the light-pipe holes to their press fit |

- **Only the cover has inserts.** The M2 screws go into M2 × 0.4 threads
  cut in the aluminum plate. Use the exact lengths: 2 mm longer would stick
  out below the plate.
- **M2 heads** may be up to 4.0 mm (0.157 in) wide and 1.6 mm (0.063 in)
  high (ISO 7045). Socket heads are too high.
- **Vibration:** put a small drop of low-strength threadlocker on the M2
  and M3 threads, because the case moves when it is worn. Keep it off the
  printed parts.
- **Torque:** the M3 screw at the corner next to J205 presses on plastic,
  not aluminum. Only make it snug. The M2 threads are only 2 mm (0.08 in)
  deep, so tighten those gently too.
- **Insert posts:** the maker of the M30X226C asks for 8.0 mm (0.314 in)
  posts. Those in the cover are 7.0 mm (0.276 in) and joined to the walls, so
  press the inserts in slowly.
- Buy a few spares of the small screws.

**Where to buy:** the four kinds of screws and the nuts are at
[Accu](https://accu-components.com/us/), the inserts at DigiKey. Found
2026-12-20; check stock and price, and buy spares.

| Part | Supplier |
|------|----------|
| M3 × 10 | Accu [SIK-M3-10-A2](https://accu-components.com/us/phillips-countersunk-screws/65912-SIK-M3-10-A2), DIN 965, Phillips |
| M2 × 10 | Accu [SIP-M2-10-A2](https://accu-components.com/us/phillips-pan-head-screws/65366-SIP-M2-10-A2), DIN 7985, Phillips |
| M2 × 12 | Accu [SIP-M2-12-A2](https://accu-components.com/us/phillips-pan-head-screws/65367-SIP-M2-12-A2), DIN 7985, Phillips |
| M1.6 × 6 | Accu [SPK-M1.6-6-A2](https://accu-components.com/us/pozi-countersunk-screws/9487-SPK-M1-6-6-A2), DIN 965, Pozidriv |
| M1.6 thin nut | Accu [HFN-M1.6-A2](https://accu-components.com/us/hex-jam-nuts/73040-HFN-M1-6-A2), DIN 439, 1.0 mm (0.04 in) high; or McMaster-Carr [90710A145](https://www.mcmaster.com/90710A145/) |
| M3 insert | DigiKey [Tri-Star M30X226C](https://www.digikey.com/en/products/detail/tri-star-industries-inc/M30X226C/13535344), $0.28 each on 2026-12-19 |
| Light pipe | DigiKey, Dialight 515-1003F ([drawing C-17685](https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/18/515-1003F_Dwg_RevA_12-1-08.pdf)) |

DigiKey also has two of the screws: M3 × 10
([IO-M3X10/M3HN-50](https://www.digikey.com/en/products/detail/io-audio-technologies/IO-M3X10-M3HN-50/13959323),
50 for $10.57) and M2 × 12
([MPMS 002 0012 PH](https://www.digikey.com/en/products/detail/b-f-fastener-supply/MPMS-002-0012-PH/274951),
100 for $6.41). Its cheap Essentra `50M020040` M2 screws are nylon, too weak
for the clamps.

Other parts at DigiKey (checked 2026-12-19). It has no silicone sheet.

| Part | DigiKey |
|------|---------|
| Blower | Delta [KDB0305HA3-00](https://www.digikey.com/en/products/detail/delta-electronics/KDB0305HA3-00/7403226) (603-2069-ND), $18.20, 2,907 in stock (2026-12-22). It comes with its JST 04SUR-32S plug. |
| Thermal pad | [TG-AD30-150-150-2.0](https://www.digikey.com/en/products/detail/t-global-technology/TG-AD30-150-150-2-0/25843187), $28.60, only 4 in stock |

## Wire clamps and USB-C hood

The clamps hold the wires by their insulation, so a pull goes into the
plate and not into the crimps or the board.

| Clamp | Holds | Screws |
|-------|-------|--------|
| Bottom | Fans 1–4 and motors 1–4 | 5 × M2 × 10 |
| Right, upper | J205 analog, J203 eye LEDs, J202 I²C, J601 5 V, J301 12 V | 5 × M2 × 12 |
| Right, lower | J401 36 V (below the exhaust); both screws below its wires | 2 × M2 × 10 |
| Left: USB-C hood | USB-C plug and its cable | 4 × M2 × 10 |

- **Unplugging:** take the screws out from above and lift off both halves;
  the lower half is in the way of the plug.
- **Channels:** each connector's wires lie side by side in one flat
  channel, as high as one wire. Grooves for single wires would leave
  ridges of 0.1 to 0.7 mm between them, too thin to print. Some channels
  are up to 1.3 mm (0.05 in) to one side of their connector, so every
  screw hole has 1.08 mm (0.043 in) of wall: bend the wires a little.
- **Silicone strips:** one per channel, 3.4 mm (0.13 in) along the wires
  and as wide as the channel: 2.7 mm (0.11 in) for each JST PH pair
  (11 strips), 5.6 mm (0.22 in) for J205 and J202 and 2.9 mm (0.11 in)
  for J203; and 6.8 × 3.5 mm (0.27 × 0.14 in) for the hood.
  `clamp_strips.stl` has their shapes. Glue them into the slots of the
  upper halves.
- **Wire sizes:** the channels fit 1.3 mm (0.051 in) insulation (AWG 24)
  and 0.92 mm (0.036 in) for the PicoBlade wires, as measured. For other
  wire, change `PH_WIRE` and `PICO_WIRE` in `make_case.py`, then check
  the walls again (see [Wall thickness](#wall-thickness)).
- **J204** is in the middle of the lid, so its wires go over it and
  over the clamp. Tie them to the other wires just outside the clamp.
- **J201** (serial) and Q201 are not fitted (DNP), so the lid has no
  window for J201. (`SERIAL=1 FreeCADCmd make_case.py` still makes a lid
  with one, `cover_serial`, but it isn't checked for wall thickness.)
- **USB-C hood:** it covers the plug and grips the cable, so pressure or a
  pull doesn't reach J101. It is for a **right-angle** plug with the cable
  leaving toward the fan connectors.
- **Measure your USB-C cable before printing.** The plugs measured reach
  12.4 mm (0.49 in) past the end of J101; the hood has room for 15.0 mm
  (0.59 in). The other plug sizes are estimates from a picture. Inside there
  is room for a plug 30 mm (1.18 in) along the case, starting 7.4 mm
  (0.29 in) above the middle of J101, and 9.3 mm (0.37 in) high. The cable
  is 4.2 mm (0.165 in) thick, 8.5 mm (0.33 in) from the case. Change `HOOD`,
  `HOOD_IN`, `HOOD_TOP`, `USB_MID`, `CABLE_X`, `CABLE_D` and `RELIEF_D` to fit yours.

## Wearing it in a costume pocket

**A closed pocket is too hot.** The expected load makes about 2.9 W of heat,
and fabric or fur on both sides holds it in. Estimates for 35 °C (95 °F)
air in the suit, with the aluminum plate:

| In the pocket | Expected load: board | Expected load: plate | Maximum load: board |
|---------------|----------------------|----------------------|---------------------|
| Air moves freely on both sides | 52 °C (126 °F) | 46 °C (115 °F) | 86 °C (187 °F) |
| Snug fabric, no airflow | **80–99 °C (176–210 °F)** | **72–91 °C (162–196 °F)** | **over 165 °C (329 °F)** |

About 43 °C (109 °F) is the usual limit for long skin contact, so the plate
can burn the wearer. The blower doesn't help if it only stirs the same
air. Before wearing it:

1. **Use a mesh pocket** that is open at the top and the sides, and lead
   air through it from one of the suit's fans. Carrying away 2.9 W with a 10 °C
   (18 °F) rise takes about 0.5 CFM of fresh air; maximum load takes 1.6 CFM.
2. **Face the cover outward** and the plate toward the body, so the
   blower gets fresh air. That also keeps the antenna away from the body.
3. **Put spacer mesh between the plate and the wearer,** at least 10 mm
   (0.4 in) thick, and never wear the plate against skin.
4. **Run the blower all the time,** and stay well below maximum load.
5. **Let the firmware watch the temperature:** U209 (TMP102) can signal
   GPIO9. Reduce the loads at about 60 °C (140 °F) and switch the 5 V, 12 V and
   36 V supplies off at about 70 °C (158 °F). The test firmware doesn't do this yet.
6. **Keep sweat out:** a splash cover or a conformal coating, but not over
   the vents or connectors.
7. **Test it** in the closed suit, off the body, for an hour with a
   thermometer on the plate. Make sure the wearer can unplug the power quickly.

The plate's corners are rounded and its edges are broken by 0.5 mm
(0.02 in), so they don't cut fabric.

## Bumps

Rows of 2 × 2 mm (0.08 × 0.08 in) bumps, 1 mm (0.04 in) high, cover the top only.
The gaps are 3 mm (0.12 in) both ways, so the bumps repeat every 5 mm
(0.20 in). They hold fabric away from the vents and the blower's grille,
and air can flow between them. They leave out the labels, windows and
screw holes. The sizes are `FIN_H`, `FIN_W`, `FIN_L` and `FIN_GAP` in
`make_case.py`.

## Blower

The cover holds a **Delta KDB0305HA3-00** blower (spec KDB0305HA3-00C1J,
rev 02), 30 × 30 × 3.5 mm max (1.18 × 1.18 × 0.14 in), 5 V, 0.35 A. It fits
under the lid, so it adds no height. The Wakefield-Vette DB0300305H1A-BT0
chosen first (3.2 mm thick) fits the same lid: its ears are within 0.45 mm
of the Delta's.

- **Airflow:** it draws outside air in through the round grille in the
  lid at the left and blows to the **right, straight at the 12 V supply**
  (L301, U301, C303/C304), then across the 36 V supply (U401). The air leaves
  through six slots in the right wall between J301 and J401, and through
  the lid slots above C412, C418, C420 and C421. There are no other vents,
  so the air can't leave before it has crossed the 12 V supply. Keep the
  grille and the slots clear.
- **Position:** 1.0 to 31.0 mm (0.04 to 1.22 in) from the left edge of the
  board and 42.6 to 72.6 mm (1.68 to 2.86 in) from the top. The outlet faces
  right; its middle is at y 59.6 mm (2.35 in), level with the 12 V supply.
- **Mounting:** grille side against the lid, open edge to the right, wires
  at the lower left. Two M1.6 × 6 mm (0.24 in) countersunk screws from
  above, at (7.4, 70.6) and (28.5, 44.6) mm, with thin M1.6 nuts below.
  With the Delta's 3.5 mm ears the screw ends flush with the nut. The
  third ear, at the upper left, has no screw; that corner is held by the
  tabs in the lid. The ear positions are from Delta's drawing (spec page
  5); the hole size isn't given, so check that M1.6 screws pass.
- **Buttons and status LED:** SW202 (BOOT), SW201 (RESET) and D201 (status
  LED) were moved on the board out from under the blower (2026-12-21). BOOT
  and RST have pen holes below the ESP32, at (15.6, 27.9) and
  (22.2, 27.9) mm; D201 shows through its own round window as STATUS
  (see [Status LEDs and light pipes](#status-leds-and-light-pipes)).
- **Connector:** J602 on the board is a JST SUR 4-pin (SM04B-SURS-TF),
  side entry, at the left edge just below the blower, its mouth facing
  right. The Delta's 30 ± 5 mm (1.2 ± 0.2 in) leads end in a 04SUR-32S
  plug that fits as delivered: loop them from the blower's corner over
  the plug.

| J602 pin | Signal | Delta wire   |
|----------|--------|--------------|
| 1        | +5V    | Red          |
| 2        | GND    | Black        |
| 3        | Tach   | Blue (FG)    |
| 4        | PWM    | Yellow (PWM) |

The Delta draws 0.35 A typical and up to 0.50 A (its label); J602 is rated
0.5 A. It runs at full speed when the PWM wire is open and needs 30 % duty
or more to start. Noise: 42.0 dB(A), 46.0 max, at 0.5 m (20 in).

**Room for parts on the board**

- Below the blower there is 2.6 mm (0.10 in) of air above the board; the
  tallest parts there, U501 and U502, are 1.6 mm (0.06 in), which leaves
  1.0 mm. Keep parts there under 2.0 mm (0.08 in). Near the screws the
  nuts reach 1.6 mm (0.063 in) above the board.
- The wires leave at the lower left corner of the blower, (1, 72.6) mm, right
  next to J602 (x 1.2 to 5.6 mm, y 73.1 to 80.3 mm).
- J602 with its plug is only 1.75 mm (0.07 in) high and 3.9 mm deep (JST
  catalogue). The pocket in the lid at x 4.5 to 15.5 mm, y 73.2 to 79.4 mm
  gives the looped leads 6.9 mm (0.27 in); the lid is 1.2 mm (0.047 in)
  thick there. Lay the extra wire flat below the blower's lower edge, not in
  front of its outlet.
- Checked against the board's 3D models (2026-12-22, J602 included, the
  blower at its 3.5 mm maximum): no part touches the blower or the cover.

## Status LEDs and light pipes

D101 (USB IN), D102 (POWER), D103 (PD FAULT) and D501 (DRV FAULT) are
0603 LEDs only 1.7 to 1.8 mm (0.07 in) apart, at x 2.7 mm. Each has a
Dialight **515-1003F** light pipe, 1 mm (0.04 in) across, so each LED
gets its own dot: D103 and D501 are both red. The lid doesn't name them
(the names would be too small to print); the board's silkscreen does.

- **Holder:** a block under the lid, joined to the left wall, from 5.1 to
  7.7 mm above the bottom of the board. The pipes press up into it from
  inside until their taper seats against its underside.
- **Height:** the pipe's input (its wider end, 1.47 mm / 0.058 in) is
  0.5 mm (0.02 in) above the tallest an 0603 LED can be (0.8 mm), so the
  lid never presses on the LEDs. The diffused output sits 0.78 mm
  (0.03 in) below the top, in a shallow recess, below the bumps.
- **Offset:** the pipes sit 0.42 mm (0.017 in) to alternate sides of the
  LEDs, along their length (x 2.28 and 3.12 mm), and the outer two
  0.33 mm further out (y 31.07, 33.02, 34.98 and 36.93 mm). The holes are
  2.12 mm apart, which leaves 1.05 mm (0.041 in) of nylon between them
  once drilled, and 0.65 mm between the pipes' heads. Each head (1.47 mm)
  still covers the middle of its LED, at most 0.53 mm off it.
- **Holes:** printed at 1.0 mm (0.039 in), because MJF can't hold the
  press fit (1.07 +0.05/−0 mm). Open them with the #58 drill by hand.
- **D201 (STATUS, WS2812C):** a 1.6 mm (0.063 in) round window until its
  light pipe is chosen, 0.25 mm below the LED's middle, so 1.0 mm is
  left to the pipes' recess. A larger window or pipe would leave a thinner
  web. The window's size is `D201_HOLE` in `make_case.py`.
- **Picture:** `light_pipes_section.png` shows them in section.
- **Brightness:** D101 and D102 run at about 0.2 mA from 5 V USB (10 kΩ,
  R101 and R102), so their dots are dim. Lower those resistors if they
  are too dim.

## Printing

- **Material:** MJF nylon (PA12) from a print service, or PETG or ASA at
  home. PLA softens at about 55 °C (131 °F), too close to the board's temperature.
- **Cover:** MJF needs no supports, so a print service is the easy way. At
  home, the bumps mean it can't lie flat on its lid: print it lid down
  with supports between the bumps, in 0.2 mm (0.008 in) layers.
- **Labels:** they are cut 0.8 mm (0.031 in) deep, and never over a
  pocket, so the lid is at least 1.2 mm (0.047 in) thick under them.
  Print services ask for engraved text at least 0.5 mm (0.020 in) wide
  and deep (PCBWay rejected the first version, whose letters were down to
  0.2 mm). The letters are single lines drawn by a round 0.55 mm
  (0.022 in) pen (`stroke_font.py`), with capitals 2.8 to 3.2 mm (0.11 to
  0.13 in) tall, so every stroke is 0.55 mm and every gap between strokes
  at least 0.5 mm; inside corners narrower than that are cut away.
  `check_labels_raster.py` checks this. Labels that can't be 2.8 mm tall
  where they are are left off: the LED names, BOOT and RST, ANALOG, EYES
  and I2C. The board's silkscreen names them. For
  a one-color print, order only the cover and leave the labels cut in, or
  fill them with paint. For two colors, print `labels.stl` in the same
  position.

### Wall thickness

Every wall, web, floor and lid of every printed part is at least
1.0 mm (0.039 in) thick (`MIN_WALL` in `make_case.py`), with one
exception: the lid between the strokes of the engraved letters, 0.5 mm
(0.020 in) or more, which is the print services' limit for engraved
text. It is 0.8 mm (0.031 in) deep surface detail, not a wall. If a
service still refuses it, order `order/cover_plain.step` instead: the
same cover without the labels, 1.0 mm or more everywhere.

Checked 2026-12-22 by casting a ray inward from every facet of each STL
in `order/`. The thinnest walls are exactly 1.0 mm: the post between the
J504 and J503 windows, and the step between the hood's plug room and its
cable strip. What was changed for it:

- **Right wall:** one window for J601 and J301; the post between their
  two windows was 0.7 mm.
- **Light pipes:** the holes are further apart (above); the webs were
  0.73 mm.
- **Labels:** the outputs on the right say only "5V", "12V" and "36V",
  and the fan and motor numbers moved down 0.9 mm, so none is over the
  pockets of C610 and L401. The lid under "5V OUT" was 0.9 mm and under
  "36V OUT" 0.4 mm.
- **J602's pocket** starts 0.4 mm further from the blower screw's
  countersink (0.86 mm before).
- **Bumps on the blower's grille** are 1.0 mm wide (0.9 before).
- **Clamps:** flat channels instead of grooves; bars 7.4 mm (0.29 in)
  wide; tops rounded 0.5 mm instead of 1.0 mm, so the counterbores don't
  cut through the rounding; screws 3.7 mm or more from the ends.
- **USB-C hood:** screws 3.7 mm from its edges, 1.05 mm from the plug's
  room and below the cable's strip; the hood is 1.5 mm longer at the top
  and 4.8 mm at the bottom, and the plate's tab is 60 mm (2.36 in) long
  instead of 54 mm to carry it.
- **Base and frame:** print flat, as they are. Both can be made in MJF.

## Ordering

Run `make_case.py`, then `plate_drawing.py`. They write two packages into
`order/`, and one file per printed part:

- **`print_parts.zip`:** cover, base frame, and the lower and upper clamp
  halves. Order one of each in **MJF PA12 nylon, black or gray**. Each clamp
  file holds four separate parts; say so in the order, so none gets lost.
  The engraved letters are 0.5 mm or wider. If the service still rejects
  them, send `order/cover_plain.step` in place of the cover
  (see [Wall thickness](#wall-thickness)).
- **`aluminum_plate.zip`:** STEP, DXF and a drawing (`plate_drawing.pdf`)
  for laser-cutting the plate from 2 mm (0.08 in) aluminum sheet (6061-T6
  or 5052-H32), ordered as **sheet metal**: PCBWay's CNC review rejects
  this flat plate. Upload the drawing too: the STEP file doesn't show the
  threads. Bead blast and black anodize it (see `PCBWay_ORDER.md`).

Also get the 2 mm thermal pad, polyimide tape and the
[hardware](#screws-inserts-and-other-hardware).

**PCBWay's automatic prices on 2026-12-19,** for one case, before its
engineers' review and without duty:

| Part | Price |
|------|-------|
| Cover | $14.30 |
| Base frame | $12.45 |
| Clamps, lower halves (one file) | $12.45 |
| Clamps, upper halves (one file) | $12.45 |
| Plate, 6061, **without** the 17 threads (16 now) | $38.24 |
| **Total** | **$89.89** |

DHL to the US was $26.55 for each of the two quotes. $12.45 is the minimum
per file, so the ten parts as separate files would cost about $126 instead
of $51.65. PCBWay may ask for that if it doesn't accept grouped parts.

### JLC3DP

Send `order/jlc3dp_parts.zip`: ten STEP files, one part each, because
JLC3DP wants one model per file. Order one of each in **MJF PA12-HP nylon**
(black, or natural gray). Their
[design rules](https://jlc3dp.com/help/article/3d-printing-design-guideline)
on 2026-12-25, against this case:

| Rule | This case |
|------|-----------|
| Engraving 0.8 mm (0.031 in) wide and deep | `cover_jlc`: 0.8 mm strokes, and 0.8 mm or more of lid between them. The normal cover has 0.55 mm strokes: don't send it |
| Wall 1.0 mm (0.039 in) minimum; more than 1.2 mm (0.047 in) advised, and 1.5 to 2 mm for large walls | Outer walls and lid 2.0 mm, 1.2 mm above L401 and J602. The thinnest are short webs of 1.0 to 1.1 mm: between the fan and motor windows, beside the screw holes and in the USB-C hood. They may ask you to accept these |
| Holes 1.5 mm (0.059 in) or larger | The four light-pipe holes are 1.0 mm and can come out closed. They are drilled by hand anyway |
| Tolerance ±0.3 mm (0.012 in) | Allowed for by the 0.5 mm (0.02 in) gap around the board |

The capitals of `cover_jlc` are 4.2 mm (0.165 in) tall, so the fan and motor
numbers don't fit. Both groups run 4, 3, 2, 1 from left to right.
"MOTORS" is "MOTOR".

**JLC3DP's automatic price on 2026-12-25,** for one case in black, before its
engineers' review: $17.37 (cover $7.35, the nine small parts $10.02), printed
in 3 days, plus an estimated $3.12 for the slowest shipping. The aluminum plate
is not included.

**The plate at JLCCNC** (same company, separate order pages). Upload
`order/plate_aluminum.step` and attach `order/plate_drawing.pdf` under
"Threads". Automatic prices on 2026-12-25 for one plate, anodized matte black,
before manual review and without shipping. Neither price changed when the threads
were selected, so the review may add to it:

| Service | Material | Price | Build time |
|---------|----------|-------|------------|
| [Sheet metal](https://jlccnc.com/sheet-metal-quote) | 5052, listed as temper O (soft) | $8.02 | 4 days |
| [CNC](https://jlccnc.com/cnc-machining-quote), bead blasted | 6061-T6 | $19.34 | 6 days |

6061-T6 is the better choice: the 16 M2 threads are only 2 mm (0.08 in) deep and
strip more easily in soft 5052.

**Plate:** It is 111.2 × 103.0 mm (4.38 × 4.06 in) and weighs about 51 g (1.8 oz).
Without the plate, order `base_vented.stl` instead of
the frame. The walls are 1.0 mm (0.039 in) or more, the usual minimum.

| Company | Offers |
|---------|--------|
| [JLC3DP](https://jlc3dp.com) (JLCPCB) | MJF nylon |
| [PCBWay](https://www.pcbway.com/rapid-prototyping/) | MJF nylon, and sheet-metal aluminum for the plate |

The flat lid could warp slightly in MJF. Ask the service to check the
1.0 mm (0.039 in) floor and 1.2 mm (0.047 in) lid areas before printing.
Fit the heat-set inserts yourself: the posts have 1.5 mm (0.059 in)
walls, and JLC3DP's insert service asks for 3 mm (0.118 in).

The STL files are in millimeters. If a service or slicer asks for the
unit, choose **mm**, not inches.

## Assembly

1. Press four M3 heat-set inserts (4.0 mm / 0.157 in hole, up to 5.7 mm /
   0.224 in long) into
   the posts in the cover.
2. Open the four light-pipe holes in the block under the lid, at its
   left edge, with a #58 drill (0.042 in, 1.07 mm) in a pin vise, all the
   way through. Blow the dust out.
3. Press the four 515-1003F light pipes up into them from inside, wide
   end last, until the taper seats against the block. The diffused end
   then sits 0.8 mm below the top. If one is loose, add a tiny drop of
   UV-curing glue in the recess. Don't use superglue: its fumes fog
   polycarbonate.
4. Trim all pins below the board to 1.0 mm (0.04 in) or less.
5. Set the board into the cover from below. The USB-C connector drops
   into its slot.
6. Put the tape and the pad on the plate (see below). Add the frame and
   then the plate, or the printed base alone.
7. Fasten the plate from below with four **M3 countersunk (flat-head)** screws:
   **10 mm (0.39 in)** long. M3 is a metric thread, so inch screws don't fit. The
   heads sit flush. Tighten them evenly so the pad doesn't bend the
   board.
8. Plug in the cables. Screw on the lower and upper halves of the clamps
   and the hood together, with the wires side by side in their channels.
9. On a table, add stick-on feet at least 5 mm (0.2 in) high so air can
   reach the bottom. Without feet, treat the case as a closed enclosure:
   about 66 °C (151 °F) at the expected load. In a costume, see
   [above](#wearing-it-in-a-costume-pocket).

The PicoBlade plugs fit through the windows in the lid. The cables of
J202, J203 and J205 can leave sideways through the wall, below the lid.
Those of J204 go over the lid. The dot next to each window marks
pin 1. Use tweezers or a pen for RESET, BOOT and the DIP switch.

## Aluminum plate, pad and tape

- **Pad:** 2 mm (0.08 in) thick, 3 W/mK, very soft, for example the
  t-Global TG-AD30-150-150-2.0. Cut it to **64 × 47 mm (2.52 × 1.85 in)**. The gap is 1.8 mm
  (0.071 in), so the pad is pressed by 10 %.
- **Pad position:** 3 to 67 mm (0.12 to 2.64 in) from the left edge of the
  board and 31 to 78 mm (1.22 to 3.07 in) from the top. It stops short
  of the fan and motor connectors' pins. J602 is surface mount now, so
  the pad has no notch.
- **Polyimide tape:** cover the rest of the plate's inside face, which
  includes everything below the connectors. Don't put tape under the pad, because it
  slows the heat. With 1.0 mm pins about 0.7 mm (0.03 in) of air is left
  above the tape. The tape is only the backup, so don't rely on it to
  insulate a pin that touches it.
- **Antenna:** the plate leaves out the area below the ESP32 antenna,
  because metal there blocks Wi-Fi. A printed strip on the frame fills it.
  The nearest metal beside the antenna is 22.6 mm (0.89 in) away on the
  USB-C side and 31 mm (1.22 in) on the other side, apart from one M3
  screw at 23 mm (0.9 in). The module needs 15 mm (0.59 in).
- **Antenna, right side:** the module's feed point is on the right.
  [Espressif](https://docs.espressif.com/projects/esp-hardware-design-guidelines/en/latest/esp32s3/pcb-layout-design.html)
  asks for 15 mm (0.59 in) clear on the left, and for the board to end within
  2 mm (0.08 in) of the module on the right. Board 1.1.1 has 15.1 mm (0.59 in)
  without copper on the left, and no copper on the right out to the board edge.
  But the bare board goes on for 28 mm (1.1 in) there, and the antenna is level
  with the board edge instead of past it, so expect somewhat less range.
  Keep wires, batteries and other metal away from the top edge of the case,
  above all its right corner, and lead the right-hand wires down.
- **With an iPhone:** the ESP32-S3 has Bluetooth LE only, so the iPhone needs an
  app that uses it, and 2.4 GHz Wi-Fi only. To join the hotspot of an iPhone 12
  or later, turn on "Maximize Compatibility" there. The range in the case
  hasn't been measured: test it with the phone where it will be used and the
  costume on, because the body blocks the signal too.

## Estimated temperatures

Hottest board temperature under the listed parts at 25 °C (77 °F) ambient,
from the datasheet's thermal model (`datasheet/`, section 11). Estimates,
not measurements. The case is on its aluminum plate with the thermal pad;
for a pocket, see [above](#wearing-it-in-a-costume-pocket).

| Load     | Blower off | Delta, full (0.65 CFM) | Delta, half (0.33 CFM) | Wakefield, full (0.42 CFM) |
|----------|------------|------------------------|------------------------|----------------------------|
| Expected | 49 °C (120 °F), U301 | 45 °C (113 °F), U301 | 46 °C (115 °F), U301 | 45 °C (113 °F), U301 |
| Maximum  | **102 °C (216 °F)**, Q405 | 87 °C (189 °F), Q405 | 90 °C (194 °F), Q405 | 89 °C (192 °F), Q405 |

- **Limits:** the ESP32 module and the USB-C connector are limited to
  85 °C (185 °F) in the model. At maximum load with the Delta at full
  speed they reach 79 °C (174 °F), so the highest ambient is about
  31 °C (88 °F), set by J101; with the blower off, maximum load is over
  the limits even at 25 °C. At the expected load the ambient can reach
  about 65 °C (149 °F) with either blower.
- **The ESP32-S3-WROOM-1-N16R8** (octal PSRAM) is specified for 65 °C
  (149 °F) **ambient** around the module, lower than the 85 °C the
  model uses as its limit. PowerBoardApp reads the ESP32's own temperature
  sensor, runs the blower at full speed and then switches the motors off
  as it nears that limit.
- **The blowers:** the model assumes the Wakefield moves 0.42 CFM in the
  case (0.70 CFM in free air); the Delta's higher pressure gives about
  0.65 CFM in the same case. Both are estimates: measure the temperature
  before you rely on them, above all at maximum load. The Delta's own
  1.75 W heats the air it moves, so it is only 2 °C better than the
  Wakefield at maximum load and no better at the expected load. At half
  speed it uses about 0.2 W and is nearly as good.

## Changes from the original case

- Board 88.0 mm long instead of 114.3 mm (3.46 instead of 4.50 in); lower holes at y 84.5 mm.
- Blower moved to the left, outlet turned to face right at the 12 V supply; wall vents only on the right.
- 2026-12-22: blower changed to the Delta KDB0305HA3-00 (3.5 mm thick, its ear positions); J602 is a
  JST SUR now, so the thermal pad has no notch and the plate needs no tape below J602.
- New pockets for L401, C301, C302, C501, C502, C610 and J602 at their new places.
- J205, J203 and J202 touch, so they share one window; their names stand on end beside it.
- BOOT and RST pen holes below the ESP32, and a fifth LED (STATUS) in the LED window, after
  SW201, SW202 and D201 were moved on the board. The LED labels are 1.6 mm (0.06 in) tall
  instead of 2.3 mm, to clear the BOOT hole.
- The J301/J401 clamp is split: J301 joins the upper right clamp, J401 has its own below the exhaust.
- The bottom row has numbers with + and − on one line and "FANS 12V" / "MOTORS 36V" below them,
  because L401's pocket leaves no room above them.
- The aluminum plate on the right now starts at y 1.0 mm, to hold the upper right clamp's first screw.
- J201's window is gone from the cover (J201 and Q201 are DNP).
- Light pipes (Dialight 515-1003F) for D101, D102, D103 and D501 instead of the open LED slot, and a
  round window for D201. The LED labels' lines start 1.05 mm (0.04 in) from the pipes' recess.
- 2026-12-22: every wall at least 1.0 mm (see [Wall thickness](#wall-thickness)): one window for
  J601 and J301, light pipes further apart, labels off the pockets, flat wire channels in the clamps,
  the hood's screws moved and the plate's tab 60 mm long; `order/cover_plain` without labels.
  The frame no longer has its flange below J205's pins, which would have pressed into it.
- 2026-12-22: labels redrawn in a single-line font with a 0.55 mm pen, capitals 2.8 mm or
  more, after PCBWay asked for engraved text at least 0.5 mm wide. The LED names, BOOT/RST
  and ANALOG/EYES/I2C are left off, with the lines to the LEDs; "5V OUT", "12V OUT" and
  "36V OUT" became "5V", "12V" and "36V". The pin-1 dots stay.
