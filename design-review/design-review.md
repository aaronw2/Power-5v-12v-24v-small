# Design review: Power-5v-12v-24v

2026-12-22 · PowerLab KiCad Assistant · round 17, after the blower rework: the 3.3 V supply and the two buttons moved up, J602 is now a JST SUR header at the left edge, and the PWM pull-up R616 is new. The whole-board DRC, schematic parity, ERC, part spacing and routing check were repeated on the saved board. The fab files and the BOM are from before this change and must be exported again (N1). Round 16 was your rework of GND2 beside U401; round 11 added the VBUS current measurement.

## Summary
- **Board:** small version, 76.2 × 88 mm (3.00 × 3.46 in), 4 layers: F.Cu power and signal, In1.Cu GND, In2.Cu power (+3V3, VBUS, +36V), B.Cu GND and signal. Revision 1.1.0.
- **DRC** (kicad-cli, zones refilled, all track errors, schematic parity): 0 errors, 0 unconnected, 0 parity differences. 2 warnings: the excluded silkscreen pair U209 and R303, and J602 differing from its library footprint (it carries the project's 3D model; see "Warnings explained"). The same result without a refill, so the zone fills stored in the board file are current.
- **ERC:** 0 errors, 6 warnings and one excluded note, the same seven as before. None is on J602 or R616, and none changes a connection.
- **Part spacing:** J602, R616, FID103 and the moved 3.3 V parts and buttons have no pad closer than 0.3 mm to another part (J602, R616 and FID103: 0.5 mm), and no part stands in the plug's way in front of J602. The rest of the board was not measured again in this round.
- **Supplies:** all six checked against their datasheets and found right (see "Checked and fine").
- **Critical paths:** USB, analog inputs, I²C, eye LEDs, 12 V fans and 36 V motors are connected as the README says and sized for their currents.
- **Cooling:** the blower alone is not enough for the expected load. Blower, plate and thermal pad together are, by estimate. The maximum load is not covered.
- **Heat maps:** this project has none. The model was still set up for the old board and the old 12 V supply. It is corrected now, but it has to be run on your computer (N2).
- **Result:** in round 17 J602, R616 and FID103 were placed and routed, J602 then moved 1 mm in from the edge at your request, the "3.3V Power" label moved off two vias, and one 0.05 mm jog on VUSB was removed. The fab files and BOM are older than these changes. 9 items need you. Still open besides: 4 Medium, 5 Low, 2 Cosmetic.
- **BOM cost:** about $316 for 5 boards, parts only, estimated from LCSC catalogue prices; see `documents/bom-cost-5-boards.md`.
- **Verdict:** Ready to order after the items under "Needs you".

## Needs you
| # | Rule | Where | Finding | What to do |
|---|---|---|---|---|
| N1 | Fab files | `fab/`, `bom/` | **Out of date since round 17.** The Gerbers, drill files, PCBWay zip and position file are from 2026-12-21 23:43, before the 3.3 V supply, the buttons, J602, FID103 and R616 changed. The BOM is from round 14: it has no R616 and still lists the old PicoBlade header for J602. Stale files remain as well, which I may not delete: the 11 `.gbr` files in `fab/gerbers/`, `fab/old-2026-12-21-1313/`, `bom/_new_bom.csv` and `bom/Power-5v-12v-24v-small_centroid.csv`. | Do not order from these files. Tell me when the board is final and I'll export the Gerbers, drill files, position file and BOM again. Then open the zip in a Gerber viewer and compare it with the board. |
| N2 | THM | `datasheet/heatmaps.sh` | No heat maps exist for this board. The panel can't run Python. | Run `datasheet/heatmaps.sh` in a terminal. It writes 8 maps to `documents/images/`. Then tell me, and I'll put the maps and their temperatures into the datasheet (11.2) and the case notes. |
| N3 | PWR-001, STK | [VBUS pour on In2](kicad:net=VBUS) | Decided earlier: 1 oz inner copper. The ground layer must also be 0.1 mm below the top layer, as the board file says (checked again in round 16: 0.035 mm copper on all four layers, 0.1 mm prepreg, 1.24 mm core, 0.1 mm prepreg). Nothing on the board is open here; it is a note for the order. | On the order form select 1 oz inner copper and give the stackup: 0.1 mm, 1.24 mm, 0.1 mm. |
| N4 | THM, MEC | [VOUT_12 and VBUS on the back at U301](kicad:at=143.5,96.5) | The aluminium plate sits under solder mask over 12 V, 36 V and VBUS copper. Solder mask is not reliable insulation. | Use an electrically insulating thermal pad, 64 × 47 mm, and polyimide tape on the rest of the plate, as `enclosure/README.md` says. |
| N5 | THM-010 | [Q405 behind L401](kicad:refs=Q405,L401), [U301](kicad:refs=U301), [U201](kicad:refs=U201) | The cooling figures are estimates. Q405 has no temperature sensor near it and sits in the wind shadow of L401. | On the first board, in the closed case at the expected load, measure Q405, U301 and the ESP32's shield after 30 minutes. Limit is 85 °C (185 °F) at the ESP32. |
| N6 | Firmware | [PG_12 at U301](kicad:net=PG_12) | Two firmware rules follow from the hardware: no pull-up on GPIO21, and +12V on before the driver SPI chain is used. Neither has been tested. | Check both in PowerBoardTest. They are now in README §4.5. |
| N7 | DFA-001 | [J602](kicad:refs=J602) | New part, not yet checked against a real one. The footprint is KiCad's `JST_SUR_SM04B-SURS-TF_1x04-1MP_P0.80mm_Horizontal`; the pins are 1 +5 V, 2 GND, 3 tach, 4 PWM, taken from the Delta blower's plug in the earlier round. Pin 1 is the lower pin as the board lies in KiCad; the plug enters from the right. | With the blower in hand, check the wire order at its plug against these four pins, and that the plug's latch side fits a header lying this way round. Compare the footprint with the JST SUR drawing (land pattern, SM04B-SURS-TF) before ordering. |
| N8 | SLK-005 | [J602, R616](kicad:refs=J602,R616) | The reference and value texts of the two new parts are 1.0 mm high. The rest of the board uses 0.8 mm references and 0.25 mm values on F.Fab. The tools can move these texts but not resize them. "J602" stands in front of the header and is covered when the blower is plugged in. | In KiCad: select J602 and R616, Edit > Edit Text and Graphics Properties, set references to 0.8 mm and values to 0.25 mm for the selection. |
| N9 | MEC | `enclosure/make_case.py`, [J602](kicad:refs=J602), [SW201, SW202](kicad:refs=SW201,SW202) | The lid still has the old places: the two pen holes (the buttons are 1.7 mm higher now), J602's pocket and the cut-out below its pins (J602 is now at x 103.4, y 116.7, turned 90°). The blower also has to stay out of the 6.9 × 5.4 mm area in front of J602, where the plug and its wires go. | Tell me to update `make_case.py` for the new positions; it has to be run on your computer. Check with the blower in hand that its body and the plug do not meet. |

## Open findings
### Medium
| # | Rule | Where | Finding | Confidence | Fix |
|---|---|---|---|---|---|
| F1 | PLC-009 | [C301, C302](kicad:refs=C301,C302) | These two tall capacitors stand right at the blower's outlet, in the top 6 mm of the air stream. | Likely | Accept it. They need to stay near the 5 V and 12 V supplies. |
| F2 | THM-010 | [C301, C302 between U301 and U601](kicad:refs=C301,C302,U301,U601) | The capacitors sit between two supplies that get warm. | Needs verification | Measure their temperature on the first board. |
| F3 | DFA-004 | [Small parts around U301, U401 and U601](kicad:refs=U301,U401,U601) | The 0402 rows have about 0.4 mm between pads. The lab's target is 0.5 mm. | Certain | Accept it: the original board uses the same spacing. |
| F4 | THM-010 | [U301](kicad:refs=U301) | The new 12 V chip has its MOSFETs inside, so about 0.58 W (expected) to 0.84 W (2 A) is made in one 3 × 5 mm package. Before, this heat was spread over four MOSFETs. | Likely | Accept it: copper runs under the chip to pours on the back, and U209 watches it. See N5. |

### Low
| # | Rule | Where | Finding | Confidence | Fix |
|---|---|---|---|---|---|
| F6 | PWR | [PG_12 divider R301, R302](kicad:refs=R301,R302) | PG_12 is high at 2.74 to 2.85 V. The ESP32 needs 0.75 × 3.3 V = 2.48 V (ESP32-S3-WROOM-1 datasheet p. 27), so the margin is about 0.3 V. | Certain | Accept it. Don't add a pull-up (N6). |
| F8 | DFA | [J101 ground pins](kicad:refs=J101) | The In1 USB_GND area joins J101's ground pins solid, without thermal spokes. | Certain | Accept it for reflow. Hand soldering or rework needs extra heat. |
| F9 | §3.4 | [GND2 from U401 to R411](kicad:refs=U401,R411&net=GND2) | The ground return of the frequency resistor is 14.4 mm long for 7.5 mm apart. TI asks for short connections here (LM51261A-Q1 p. 70). | Needs verification | Accept it. Check that the 36 V switching frequency (259 kHz) is steady under load. |
| F14 | SMPS | [R402 sense pair](kicad:refs=R402,U401,U302) | U302's channel 3 shares R402's Kelvin tracks with U401's CSP and CSN, joined at the two sense vias before R412 and R413. The INA3221 inputs take about 10 µA each (SBOS576C p. 5), which is small against the 30 mV signal, but the LM51261A's side of this sharing was not checked in its datasheet. | Needs verification | On the first board, check that the 36 V input current limit is still 3.0 A, and compare channel 3's reading with a meter. |
| F16 | PWR | [U101](kicad:refs=U101) | A 20 V contract may be up to 21.5 V on VBUS (CYPD3177 datasheet p. 11, note 1). The NX20P5090's recommended maximum on VBUS, VINT and EN is 20 V; its absolute maximum is 29 V (NX20P5090 datasheet Rev. 1, p. 7 Table 6 and p. 8 Table 7). So the top of the 20 V tolerance is above the recommended range, with 7.5 V to the damage limit. | Certain | Accept it, or keep to 15 V contracts if a charger measures above 20 V. |

### Cosmetic
| # | Rule | Where | Finding | Confidence | Fix |
|---|---|---|---|---|---|
| F11 | §3.4 | [USB pair at J101](kicad:at=105.525,63.375) | Two 1.6 mm pieces of the USB pair at about 32°. 43 tracks end 0.2 to 0.7 mm off a pad's centre but on the pad, for example [U502 pad 10](kicad:refs=U502) and [U202 pad 5](kicad:refs=U202). New in round 17: the routing check counts 2 small jogs between two bends. I did not find where they are; they are not on the nets changed in this round (VUSB, +3V3, +5V, FB_33, SW_33, BOOT_33, the button nets, FAN_PWM_OUT, TACH_IN), which I checked one by one. | Certain | Accept it, or tidy them when you next route. None affects a connection. |
| F12 | SLK-005 | [U601](kicad:refs=U601), [U209, R303](kicad:refs=U209,R303) and the label groups at [R601 to C611](kicad:refs=R601,R603,R607,R608,C601,C602,C603,C607,C611) and [C415 to C416](kicad:refs=C415,R409,C411,R405,R406,R407,C416) | Labels touch outlines or sit 6 to 16 mm from their parts. | Certain | Accept it: there is no free room. Use the F.Fab drawing for assembly. |

## Fixed during the review
| Round | Rule | Where | Change |
|---|---|---|---|
| 17 | PLC | [J602](kicad:refs=J602) | The PicoBlade header is replaced by a JST SM04B-SURS-TF, turned 90° at the left edge at (103.4, 116.7), plug entering from the right. First placed with its pin pads 0.75 mm from the edge, then moved 1 mm in at your request: the pads are now 1.75 mm from the edge. The GND stitching via at (100.65, 116.65) was removed; it sat where the pins are now. |
| 17 | §3.4 | [J602 nets](kicad:area=101,110,118,119) | Each pin leaves straight towards the plug side. PWM (pin 4) and tach (pin 3) go to 0.6/0.3 mm vias under the housing at (103.5, 115.5) and (104.5, 116.3), then run on the back, 0.2 mm wide and 0.8 mm apart, to the existing vias at Q601 and C615. GND (pin 2) has its own via at (103.5, 117.1). +5 V (pin 1) runs 0.4 mm wide on the top to two vias at (106.8, 113.3) and (106.8, 114.2), where the 0.6 mm back track now ends; it was cut back from y 115.2 so the two signals can pass. The old tracks to the PicoBlade pads are deleted. |
| 17 | PLC | [R616](kicad:refs=R616) | New 1 kΩ pull-up from FAN_PWM_OUT to +3V3. Planned beside Q601, but there its courtyard overlapped Q601's and its pad lay under R615's label (1 DRC error, 7 warnings), and the +3V3 plane does not reach that spot on In2. It now stands above J602 at (105.9, 112.1), 3 mm of track from pin 4's via, with its own +3V3 via at (105.9, 110.7) into the In2 plane. It is outside the header's width, so the plug does not pass over it. |
| 17 | DFA-010 | [FID103](kicad:refs=FID103) | Moved from (103, 117.5), where J602 is now, to (109.6, 116.6). It is flat and lies in front of J602. |
| 17 | SLK-005 | ["3.3V Power" label](kicad:at=114.9,81) | Moved 0.2 mm right and 0.8 mm down to (110.7, 81.5). It was printed over the vias at (114.85, 79.43) and (117.0, 79.98); now it is clear of them and on one line with "Status". |
| 17 | §3.4 | [VUSB at the via left of U202](kicad:at=108.08,65.3) | A 0.045 mm diagonal jog in the 0.6 mm VUSB track is replaced by a straight piece into the track at the via. |
| 17 | 3D | [J602](kicad:refs=J602) | The project's hand-written model `3dmodels/JST_SUR_SM04B-SURS-TF_1x04-1MP_P0.80mm_Horizontal.wrl` is attached. Its first version showed as a 1 × 2 mm block in the render, so it is rewritten as plain boxes without nested transforms: housing 5.4 × 2.7 × 1.7 mm, four contacts, two solder tabs. It is simplified (no rib slots) and there is no STEP or FCStd yet: `3dmodels/_gen_jst_sur.py` makes them when run in FreeCAD. |
| 17 | Schematic | [J602](kicad:refs=J602) | The GND text below J602's MP pin sat on its own symbol; it is moved below it, and the value text moved clear of "MP". |
| 16 | §3.3 | [In2 beside U401](kicad:area=153.6,97.6,158.3,104.8) | Your fix; this was F13. The ground via at (156.0, 98.35) is removed. GND2 from C413 and C414 now runs 2.1 mm on the top layer, 0.2 mm wide, along y = 98.6 to a 0.5/0.2 mm via at [158.22, 98.72](kicad:at=158.22,98.72), on the GND2 track that was already on In2. With the via gone, the +3V3 copper on In2 fills the pocket through a neck of about 0.75 mm between the right sense via (154.65, 99.1) and the +12V via (156.25, 97.45): 1.75 mm between the vias, less 0.5 mm of clearance on each side (worked out from the positions; the In2 view agrees). No +3V3 pin or via is in the pocket, so the neck carries no current. The top track is 0.75 mm from the +12V vias above it. DRC: 0 violations, 0 unconnected. |
| 16 | §3.4 | [+5V and VOUT_5 at R609](kicad:at=150.1,71.9) | Your clean-up: the routing check no longer lists the two 0.07 mm jogs here (97 notes before, 95 now). I don't know what else changed: the other counts are the same as in round 14. |
| 16 | Fab files | `fab/` | Gerbers, drill files and position file exported at 23:43 and the PCBWay zip updated with the same 14 names. The plated drill file has 930 hole lines, where round 15 counted 932: one is the removed ground via, and I did not find where the other went. |
| 15 | VIA | [In2 at C602](kicad:area=146.5,78.9,150,82.8) | Your clean-up: some vias moved and one removed. I don't know the earlier positions, so this describes it as it is now. The four VBUS vias at (147.0 to 149.4, 79.4) sit in solid VBUS plane copper; the clearance of the PG_5V via at (149.5, 80.2) cuts the plane on the lower side of the rightmost one, 0.2 mm from it edge to edge. The narrowest plane copper is a neck of about 0.6 mm at (149.6, 82.2) between the ground vias of C602 and C614, with a 2.3 mm opening to its left (read off the render, ±0.1 mm). DRC: 0 violations. |
| 15 | Fab files | `fab/` | Gerbers and drill files plotted again at 23:06 and the PCBWay zip updated with the same 14 names. The plated drill file has 932 holes, where it had 933. The position file and BOM were not exported again: you said only vias changed. |
| 14 | §3.4 | [VBUS_S sense via](kicad:at=154.65,99.1) | Two zero-length VBUS_S track pieces (0.000004 mm, one on the top and one on the back) lay inside the via at (154.65, 99.1), left from moving it. I deleted both. The tracks still end in the via; DRC shows 0 unconnected. |
| 14 | VIA | [beside U401](kicad:area=153.2,96.8,157,99.6) | Your clean-up: the sense vias are at (153.9, 99.1) and (154.65, 99.1), where they were at (153.8 and 154.45, 99.1), and the ground via is at (156.0, 98.35). I only know the earlier positions from round 13's notes. DRC passes; the In2 pocket is as before (F13). |
| 14 | GND | [GND1 at U301 pin 17](kicad:at=139.9,95.4) | Your fix. I don't know what it looked like before, so this describes it as it is now: pin 17 (AGND) runs 0.75 mm on the top layer, 0.2 mm wide, to a 0.5/0.2 mm via at (140.0, 95.45), and from there on the 0.3 mm GND1 track on In2. The via is 0.36 mm from the VCC_12 via at (139.1, 95.3), and the In2 track 0.25 mm from the VOUT_12 via at (140.4, 96.9). DRC and the routing check find nothing on GND1. |
| 14 | Fab files | `fab/`, `bom/` | Gerbers, drill files, PCBWay zip, position file and PCBWay BOM exported from the saved board (see N1). The board's own plot settings give `.gbr` names, so the Gerbers were plotted with the layers named and Protel extensions, as in the earlier zip. |
| 13 | SLK-005 | [5V Power](kicad:at=135.5,71.6), [3.3V Power](kicad:at=114.5,81.7), [36V Power](kicad:at=173.5,92.5) | "5V Power" moved 0.6 mm left and 0.25 mm down, "3.3V Power" 1.5 mm left, "36V Power" 0.7 mm up, at your request. Each is now clear of the neighbouring reference: about 1.8 mm before "L201", 0.9 mm after "TP401", 0.55 mm from C605's pad (read off renders, ±0.1 mm). |
| 13 | SLK-005 | [TP403](kicad:refs=TP403,C605) | The "TP403" reference moved up 1.0 mm to (137.6, 67.2). It was about 0.1 mm from the "C605" reference; now about 0.35 mm, and 0.65 mm below the ESP32 module's pads. |
| 13 | SLK-005 | ["Status" label](kicad:refs=D201) | You moved it next to D201. This was F10. |
| 13 | VIA | [R413 pad 1](kicad:refs=R413) | You moved the VBUS_S via 0.2 mm left to (155.9, 101.2). Its edge is at 156.20 and the pad's at 156.32: 0.12 mm clear, where it overlapped by 0.08 mm. This was F15. The pours around it still had their old fill (3 clearance errors in a DRC without refill); zones refilled and saved, DRC back to 0. |
| 11 | Schematic | [U302](kicad:refs=U302), [R402](kicad:refs=R402) | U302's third channel was tied to GND. Now IN+3 (pin 2) is on VBUS and IN−3 (pin 1) on VBUS_S, the inductor side of R402. The label VBUS_S became global, so the board net `/Power Supply 36V/VBUS_S` is now `VBUS_S`. |
| 11 | §3.4 | [VBUS_S](kicad:net=VBUS_S) and VBUS sense pair, [U401 to U302](kicad:area=150,84.5,156.3,102.5) | New Kelvin pair, 0.2 mm wide, about 20 mm (VBUS_S) and 19 mm (VBUS). The assistant first ran it on In2 along the plane gap; you rerouted it, and this describes your route. It branches at the two sense vias beside R412 and R413 ([156.1, 101.2](kicad:at=156.1,101.2), moved 0.75 mm towards R413, and [155.95, 102.2](kicad:at=155.95,102.2)), so it shares R402's Kelvin taps ahead of the 1 Ω resistors. Top layer for 3 to 4 mm, two 0.5/0.2 mm vias at [153.8 and 154.45, 99.1](kicad:at=154.1,99.1), back layer inside the ground pour for 8 mm, two more 0.5/0.2 mm vias at [151.8, 91.55](kicad:at=151.8,91.55) and [152.31, 92.41](kicad:at=152.31,92.41), then In2 for the last 6 to 8 mm to the vias at [150.9, 86.275](kicad:at=150.9,86.275) and [150.85, 85.45](kicad:at=150.85,85.45) and into pins 2 and 1. Checked on every layer: neither track touches a VBUS or VBUS_S pour (ground pour with about 0.24 mm clearance on the back, clear copper on the top, and on In2 the VBUS track stays 0.3 mm outside the VBUS plane's outline). The back +12V pour is not cut. |
| 11 | Via | [left of U302](kicad:at=150.9,86.3) | The GND via at (150.9, 86.3) is removed. It grounded the unused inputs, and the pin 2 via needs its place. Pin 3 stays on the top ground pour and the exposed pad. |
| 11 | DRC | [C302 pad 2](kicad:refs=C302) | The assistant's first VBUS_S via, at (150.3, 85.625), sat inside C302's ground pad: 3 shorts and a mask bridge in DRC. Moved off the pad; in your route it is at (150.85, 85.45), 0.2 mm clear of the pad. DRC is back to 0. |
| 11 | Docs | `README.md`, board datasheet | The INA3221 entries now list channel 3: the 36 V boost's input current on VBUS across R402. |
| 10 | THM | `datasheet/loads.py` | The 12 V loss model was still the LM5176 with four MOSFETs (Q301 to Q304). Q301 and Q302 are now the small I²C switches, so heat was being put on the wrong parts. Now: U301 0.58 W, L301 0.25 W, R313 0.04 W at 1.26 A, which is 95 % (TPS55289-Q1 datasheet SLVSGT5, Figure 5-6, read to ±1.5 %). |
| 10 | THM | `datasheet/thermal_model.py` | Board height 88 mm instead of 114.3 mm. Plate, antenna notch, thermal pad (64 × 47 mm) and J602 notch now as in `enclosure/make_case.py`. |
| 10 | THM | `datasheet/temps.py`, `thermal_plot.py` | U301 is the TPS55289-Q1 (ψJB 7.2 °C/W, datasheet p. 6). Q301 removed, R313 added. |
| 10 | THM | `datasheet/heatmaps.sh` (new) | Runs only the heat maps. `build.sh` would also rebuild the old board's document. |
| 10 | Docs | Board datasheet | New positions of SW201, SW202, D201 and TP403. 12 V limit 1.9 to 2.2 A (was an LM5176 figure). 12 V heat. New 11.6 with the blower's data and what it can do. Section 13 said there was no case: it now describes the one in `enclosure/`. |
| 10 | Docs | `README.md` | The same positions and 12 V limit. PG_12's level and the GPIO21 pull-up rule. U501 needs +12V for SPI. The 36 V current limit sum now includes the 4 µA offset (the result, 3.0 A, was right). R313's part number added. |
| 10 | Docs | `enclosure/README.md` | Pad size 64 × 47 mm (was 64 × 73), its position, the J602 notch, and the plate's size and weight (111.2 × 103.0 mm, 51 g). |

## Warnings explained
- **Silkscreen overlap** of U209 and R303: excluded in KiCad, see F12.
- **ERC:** one loose wire end, one excluded pin-type note (U102 VDC_OUT to U101), three nets with two names (~USBC_PWR/IO8, EN_12V/IO7, EN_36V/UVLO_EN) and two local/global label notes (SDA, SCL).
- **J602 differs from its library footprint:** the footprint came from the library through your Update PCB from Schematic, and I then added the project's 3D model to it, which is a difference by itself. I did not compare the pads and outline line by line with the library file (N7).
- **Routing check, 97 notes (95 in round 16):** 47 long routes (I²C bus, PG_12, FAN_PWM, PG_5V, driver outputs and the analog grounds that go round to their one net tie), 2 off-angle pieces and 2 small jogs (F11), 43 pad entries (F11; not looked up one by one), and 3 solid ground areas kept on purpose (USB_GND on In1, the ground island under U401 and the strip at the top left on In2). The new J602 tracks give no note. R616 is 12.7 mm from Q601 on a 20 mm net: on purpose, the pull-up sits at the connector end of the line.
- **Overlapping bodies in the spacing check, 74:** mostly the ESP32's antenna area. The others share outline boxes only: the close-ups show pads and bodies clear at L301 (C318 to C320), L601 (C605, C606, R602, TP602), C610/C614 and C209/L201.

## Checked and fine
- **Accepted by you (round 13):** D201's 5 V data input driven from 3.3 V (was F5; 0.55 V of margin by the datasheet): you report it works on your other boards without issues. The 100 Ω resistors at the current-sense pins of U301 and U601 (was F7): you report TI's WEBENCH design shows them. I did not see the WEBENCH design myself.
- **USB switch EN pin (round 13):** EN is pulled up to VUSB. The pin is rated 29 V absolute and 0 to 20 V recommended (NX20P5090 datasheet Rev. 1, p. 7 Table 6 and p. 8 Table 7). See F16 for the last 1.5 V.
- **VBUS against the INA3221 (round 13):** the highest VBUS the PD specification allows is 21.5 V (CYPD3177 datasheet p. 11, note 1), below the INA3221's 26 V.
- **Silkscreen (round 13):** the four supply labels, "Status", "PROG", "RST" and the revision text are at their blocks and off the pads; see the front silkscreen view.
- **USB-C and PD:** CC1 and CC2 go to the CYPD3177. Its VBUS_FET_EN drives to 0 V on a good contract, and the NX20P5090's EN is active low (NX20P5090 datasheet p. 4 to 5), with R119 holding it off. VUSB has 9.5 µF in front of the switch.
- **3.3 V (TPS54202):** the 0.596 V reference (datasheet p. 5 and 10) with 100 kΩ and 22 kΩ gives 3.31 V. Fed from VUSB, so the ESP32 runs before any contract.
- **5 V (TPS552892-Q1, SLVSGT7):** pins match the table on p. 3 to 4. MODE to ground is auto PFM, EXTVCC high is the internal regulator. VREF 1.2 V (p. 6) with 100 kΩ and 31.6 kΩ gives 4.997 V. 50 mV (48 to 52) across 13 mΩ limits at 3.7 to 4.0 A (p. 7).
- **12 V (TPS55289-Q1, SLVSGT5):** pins match p. 3 to 4. Address 0x74. 395 kHz. The 4.7 µH inductor is above the 3.04 µH the datasheet asks for. Loop: crossover about 3 to 7 kHz with about 79° of phase margin (p. 40 to 41), on the safe side. Output off and 5 V after every enable, as the README says.
- **36 V (LM51261A-Q1, SNVSCO2):** pins match p. 3 to 4. 121 kΩ at RT gives 259 kHz (Equation 3). CFG at 0 Ω is address 0x60 with the 20 µA source on (Table 6-1). 40.2 kΩ at ATRK gives 24.1 V until firmware sets 36 V (Equation 10). 71.5 kΩ at ILIM gives 3.0 A average input current (Equation 18).
- **VM jumpers:** JP501 and JP502 are bridged to 12 V and 36 V by default and can't join the two rails.
- **USB data:** straight 17 mm pair on the top layer, 0.15 mm wide in its keep-out, solid ground 0.1 mm below, ESD part U202 passed straight through.
- **Analog inputs (J205):** GPIO3 to GPIO6 go direct to ADC1 channels 2 to 5, with U207 and D207 for protection.
- **I²C:** 2.2 kΩ pull-ups to 3.3 V. Addresses 0x08, 0x40, 0x48, 0x60 and 0x74 don't clash. Q301 and Q302 cut U301 off the bus while it is unpowered. J202 goes out through 33 Ω and U206.
- **Eye LEDs (J203):** GPIO46 to D201 (pin 3 in, pin 1 out, matching the datasheet), then 100 Ω to J203 at 5 V level. Power through F201.
- **Fans and motors:** each DRV81646 has 30 kΩ on ILIM, and the SPI chain runs GPIO11 to U501 to U502 to GPIO13. The longest motor output is 0.7 mm wide and 57 mm long, about 40 mΩ: fine for 1 A.
- **Blower (J602):** 5 V, open-drain PWM through Q601 with the new 1 kΩ pull-up R616 to 3.3 V, tach through 1 kΩ with 1 nF. Board nets at the pads: pin 1 +5V, pin 2 GND, pin 3 TACH_IN, pin 4 FAN_PWM_OUT, both solder tabs on GND (read from the board).
- **In front of J602 (round 17):** between the header's front and the track to J504, across the header's width, there is no part: only FID103, the +5 V track with its two tented vias, and the labels "J602" and "FID103". Measured with the spacing check on a 6.9 × 5.4 mm area.
- **Current monitor (INA3221):** channel 1 across R313, channel 2 across R609, channel 3 across R402, address 0x40. Channel 3: pin 2 is the supply side and pin 1 the load side (SBOS576C p. 3); 10 mΩ at the 3.0 A limit is 30 mV against a ±163.8 mV range (p. 5); the README's 20 V on VBUS is inside the 26 V rating. It reads the boost's input current, not the 36 V output.
- **Case:** pen holes and LED slot are at the new positions of SW201, SW202 and D201. The lid's screw post at H1 clears [R112](kicad:refs=R112) by about 0.6 mm.
- **Antenna:** at the top edge, with no copper under it on any layer (RF-002).
- **Ground:** In1 is unbroken under the whole board (GND-001). Ground vias as in round 9.
- **3D models:** U302 now has a body (this was F7 in round 9).

## Not checked
- Round 17 repeated the whole-board DRC, parity, ERC and routing check, and looked at two places: the corner round J602 (top, back, 3D) and the "3.3V Power" label. The moved 3.3 V supply and buttons were checked by DRC and the spacing check only; they were not looked at again close up in this round. The whole-board views (placement, top, back, 3D top) were rendered again but not gone through.
- J602's pin order, footprint and plug direction were not checked against the JST drawing or a real blower in this round (N7). The SUR header's current rating was not looked up against the blower's current.
- The 1 kΩ pull-up's rise time at the blower was estimated in the earlier round, not measured. On the first board, look at the PWM pin on a scope with the blower plugged in.
- Whether the schematic has its junction dot where R616 tees off was not checked; the netlist and the parity check show the connection is there.
- Round 16 repeated the measured checks and looked at one place only: In2 and the GND2 tracks beside U401. Your "other minor things" I can't list: there is no earlier copy of the board to compare with. Saving the board from the panel timed out, so the checks and the export used the file as you last saved it; it already holds the GND2 change. If KiCad still shows unsaved changes, save and tell me.
- The 233-rule handbook was walked in rounds 1 to 9. This round repeated the measured checks (DRC, ERC, spacing, routing), the views and the datasheet checks, not every rule one by one.
- Heat: no heat map has been run (N2). The temperatures in datasheet 11.2 and in `enclosure/README.md` (pocket tables, "66 °C without feet") still come from the larger board.
- Inductor saturation currents (L301, L401, L601) weren't checked again this round.
- About 175 µF sits on VBUS behind the soft-start switch. It wasn't compared with the USB PD limit for a sink's capacitance: that limit is in the USB PD specification, which I don't have. The switch ramps its output in 6.9 ms typical at 20 V with 100 µF and 100 Ω (NX20P5090 datasheet Rev. 1, p. 14 Table 11). If the ramp stays that fast with 175 µF, charging takes about 0.4 A, far below the 5 A switch rating; this is an estimate. On the first board, watch VUSB on a scope when the switch turns on.
- Round 14 repeated the measured checks and looked at two places only: In2 beside U401 and the GND1 connection at U301. What else your clean-up changed I can't tell: there is no earlier copy of the board to compare with, and the counts of the checks are the same as in round 13.
- The exported Gerbers were not opened in a viewer (N1). The other views below are from earlier rounds and were not rendered again.
- The BOM cost is an estimate from a copy of LCSC's prices; Digi-Key and Mouser could not be asked from the panel, and six lines are guesses (`documents/bom-cost-5-boards.md`).
- Round 13 repeated the measured checks and looked at the front silkscreen. The back silkscreen, the copper layers and the blocks were not looked at again.
- USB impedance: it depends on the fab's stackup. Full-speed USB over 17 mm doesn't need it controlled.
- Firmware wasn't compiled or run, and wasn't checked for reading INA3221 channel 3. Part stock wasn't checked.
- Round 11 looked only at the changed area (U302, the sense pair, R402 and U401's sense vias) plus the whole-board DRC, parity and ERC. The other blocks were not gone through again.
- `enclosure/make_case.py` line 127 still lists SW202 and D201 as parts under the blower. Only a comment.

## Double-checked against the datasheets
You confirmed these on 2026-12-21. I did not check them again myself.
- **Confirmed:** U301 pin 2 (MODE) high gives address 0x74, and pin 21 (EXTVCC) high selects the internal regulator.
- **Confirmed for R313:** R313 is the 24 mΩ part. R609 (13 mΩ) was not named in your answer; swapped, the limits would be 3.8 A on 12 V and 2.1 A on 5 V.
- **Confirmed:** U401: CSP (pin 6) on the VBUS side of R402 and CSN (pin 5) on the inductor side.
- **Confirmed:** D201's pin 1 mark: pin 1 is DO, pin 3 is DI.
- **Confirmed, read as U302:** U302 channel 3: IN+3 (pin 2) on the VBUS side of R402 and IN−3 (pin 1) on the inductor side, and R402 is 10 mΩ. Swapped pins would read negative current. You wrote "U402"; the board has no U402, so I took it as U302.

## Views
![Round 17: J602 at the left edge, R616 above it, FID103 in front; top copper, mask and silkscreen](images/18-j602-top.png)
![Round 17: the same corner on the back. PWM and tach run right from their vias under J602; the +5 V track ends at its two vias above them](images/19-j602-bottom.png)
![Round 17: J602 with its 3D model, opening to the right](images/20-j602-3d.png)
![Front silkscreen after round 13](images/14-front-silkscreen.png)
![Placement](images/01-placement.png)
![Top copper](images/02-top.png)
![Bottom copper](images/03-bottom.png)
![Inner layer 1, ground](images/04-in1-gnd.png)
![Inner layer 2, power](images/05-in2-power.png)
![Round 14: top layer (red) and In2 (magenta) at U301, with the GND1 via left of centre](images/15-gnd1-u301.png)
![Round 16: inner layer 2 beside U401. The pocket in the middle now has copper, reached from the top between the two +12V vias and the pair of sense vias](images/17-in2-u401-pocket.png)
![12 V supply close-up](images/08-u301-close.png)
![36 V supply close-up](images/10-36v-close.png)
![5 V supply close-up](images/11-5v-close.png)
![Fan and motor drivers close-up](images/12-drivers-close.png)
![3D top](images/06-3d-top.png)
![3D bottom](images/07-3d-bottom.png)
