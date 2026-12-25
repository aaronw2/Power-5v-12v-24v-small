# Hand-routing plan (2026-12-21)

## Status (2026-12-21)

- Routing is finished: DRC shows 0 errors and 0 open connections.
- SPI bus on B.Cu: x 130.5-131.7 (pitch 0.4), then west at y 93.75-95.45.
- R212/R213 (33 ohm, I2C at J202) are placed and routed.
- SCL and SDA reach U209 on B.Cu, round the south side of U301.
- See `design-review/design-review.md` for the review and part moves.

## Plan

Coordinates are board mm.
Widths are for 1 oz copper and a 10 °C rise. Order the board with 1 oz inner
copper (decided 2026-12-21): on 0.5 oz the In2 pours run warmer.

## Power paths

| Rail | Max | Path |
|---|---|---|
| VBUS | 5 A | In2 pour from U101, 7 mm or wider, around L201, L601 and L301 |
| +12V | 2 A | F.Cu pour R313-C312-C306-J301; vias near y 89.9; B.Cu band y 88.6-91.6, then x 118-122 down to JP501/JP502 |
| +36V | 1.5 A | F.Cu comb over C402-C421 plus B.Cu pour below; B.Cu band y 103.6-106.3 to JP502 |
| +5V | 3.85 A | F.Cu pour R609-C610, over the top of C610, down to D206/J601 |
| VM1, VM2 | 2 A | In2 strips under J501-J504 and J505-J508, y 119.5-126 |
| VUSB to U203 | about 1.5 A | F.Cu, 1.0 mm wide, 28.7 mm long, from TP101 below L201 to C209 |

VBUS In2 outline: (119.1,59.5) (127.1,59.5) (127.1,65.0) (133.8,71.7)
(133.8,80.9) (141.6,80.9) (141.6,76.9) (153,76.9) (153,80.5) (150.8,82.7)
(150.8,92) (153,94.2) (153,107.3) (139.2,107.3) (139.2,105.2) (140,104.4)
(140,92.2) (127.2,92.2) (127.2,81) (124.5,78.3) (124.5,72) (119.1,66.6)

The +3V3 plane then reaches the south by the west side, and the east by the
north side. U209/C220 need a +3V3 via near (137.6,104.0).

## From the datasheets

- **TPS552892 / TPS55289 (p. 28-29):** vias under the chip at VIN and VOUT; ISP
  and ISN as a Kelvin pair from the shunt; VCC capacitor ground with 3-4 vias.
- **LM51261A (p. 69-71):** HO and SW as a pair; no thermal reliefs in the power
  path, VCC or boot capacitor; AGND and PGND straight to the exposed pad.
- **DRV81646 (p. 31):** wide outputs, capacitors at the VM pins, bottom ground
  under the chip as unbroken as possible.
- **TPS54202 (p. 20):** separate VOUT track to the feedback resistor; short, wide SW.

## Tight spots

- **HO gate (R401 to Q401 pin 4):** crosses the SW_36 copper; use B.Cu.
- **CSP/CSN at R402:** take both from the inner pad edges; the pair needs one
  crossing between R412/R413 and R402.
- **U401 BIAS (pin 18):** VBUS on a short In2 track at y 103.2.
- **Outputs to J505-J508:** two on F.Cu and two on B.Cu, between C501/C502 and
  the connectors.
- **C611 (5 V sense):** no room for a 0.6 mm via; needs 0.5/0.2 mm.
