# BOM cost estimate: Power-5v-12v-24v-small, 5 boards

2026-12-21 · revision 1.1.0 · from `bom/Power-5v-12v-24v-small_BOM_PCBWay.csv` (84 bought lines, J201 and Q201 left out as DNP)

## Result

- **About $316 for 5 boards, or about $63 per board**, parts only.
- $268 of it is priced from the LCSC catalogue, $48 is estimated (six lines the catalogue doesn't list).
- Take it as $300 to $340: the six estimates and LCSC's minimum pack sizes are the open part.

## How it was priced

- Quantity is 5 times the board quantity, at the price break for that quantity. No spares.
- Prices are LCSC catalogue prices in USD, read through jlcsearch on 2026-12-21. It is a copy of LCSC's prices, not live.
- The Digi-Key and Mouser lookups have no API keys in this panel, so the 35 lines whose supplier number is a Digi-Key number are priced at LCSC as well. Digi-Key will come out higher on those, mostly on the connectors and the small diodes.
- Not included: the PCB, assembly, stencil, shipping, tax and tariffs, and LCSC's minimum order quantities on the small passives (a few dollars).
- Stock was not checked.

## By group

| Group | Lines | Parts on 5 boards | Cost (USD) |
|---|---|---|---|
| ICs and the ESP32 module | 14 | 80 | 182.69 |
| Capacitors | 21 | 445 | 48.70 |
| Connectors | 5 | 85 | 21.35 |
| Resistors, including the three current-sense parts | 25 | 375 | 16.57 |
| LEDs, protection diodes and the fuse | 12 | 90 | 17.36 |
| Inductors | 3 | 20 | 12.61 |
| Switches | 2 | 15 | 11.85 |
| MOSFETs | 2 | 25 | 4.98 |
| **Total** | **84** | **1135** | **316.11** |

## The lines that cost most

| Parts | Part number | On 5 boards | Each (USD) | Cost (USD) |
|---|---|---|---|---|
| U601 | TPS552892QWRYQRQ1 | 5 | 6.25 | 31.23 |
| U301 | TPS55289QWRYQRQ1 | 5 | 6.22 | 31.10 |
| U201 | ESP32-S3-WROOM-1-N16R8 | 5 | 5.42 | 27.10 |
| U401 | LM51261AQRHBRQ1 | 5 | 5.00 (estimate) | 25.00 |
| U501, U502 | DRV81646PWPR | 10 | 2.30 | 22.98 |
| C103 and ten more | CL32B106KBJNNNE, 10 µF 50 V 1210 | 55 | 0.23 | 12.58 |
| U302 | INA3221AIRGVR | 5 | 2.35 | 11.77 |
| U102 | CYPD3177-24LQXQT | 5 | 2.15 | 10.77 |
| C101 and nine more | FS32X475K101EGG, 4.7 µF 100 V 1210 | 50 | 0.19 | 9.34 |
| U101 | NX20P5090UKAZ | 5 | 1.61 | 8.08 |
| SW201, SW202 | KMR211NG LFS | 10 | 0.76 | 7.64 |
| J101 | USB4085-GF-A | 5 | 1.41 | 7.07 |
| R609 | PRL1632-R013-F-T1 | 5 | 1.41 | 7.03 |

## Estimated lines

These six are not in the LCSC catalogue copy. Check them at Digi-Key before ordering.

| Parts | Part number | On 5 boards | Each (USD) | Cost (USD) | Where the figure comes from |
|---|---|---|---|---|---|
| U401 | LM51261AQRHBRQ1 | 5 | 5.00 | 25.00 | My guess, no source |
| J202, J204, J205 | Molex 0530470660 | 15 | 0.55 | 8.25 | Scaled from the 3-pin part (0.35) |
| R313 | PRL1632-R024-F-T1 | 5 | 1.41 | 7.03 | Price of R609, same series |
| D105 | TDS2211P.C | 5 | 1.00 | 5.00 | My guess, no source |
| J602 | Molex 0530470460 | 5 | 0.42 | 2.10 | Scaled from the 3-pin part (0.35) |
| R402 | CSR1206FK10L0 | 5 | 0.20 | 1.00 | My guess, no source |

The 22 lines of 0402 thick-film resistors (360 parts) are not looked up one by one: two were (10 kΩ Uniroyal at $0.0033, 121 kΩ Yageo at $0.0015), and the group is put at $1.50.
