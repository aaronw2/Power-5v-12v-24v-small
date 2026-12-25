#!/usr/bin/env python3
"""Block plan for the smaller board: writes block-plan.json and block-plan.png and checks room per block.
Run: PYTHONPATH=/usr/lib/kicad/lib/python3/dist-packages python3 block_plan.py"""
import json, os, re, pcbnew
from shapely.geometry import Polygon
import matplotlib; matplotlib.use("Agg"); import matplotlib.pyplot as plt
D = os.path.dirname(os.path.abspath(__file__)); W, H, OX, OY, H0 = 76.2, 88.0, 100.0, 40.0, 114.3
b = pcbnew.LoadBoard(D + "/../Power-5v-12v-24v.kicad_pcb")
A, S = {}, {}
for f in b.GetFootprints():
    r = f.GetReference(); A[r] = f.GetCourtyard(pcbnew.B_CrtYd if f.IsFlipped() else pcbnew.F_CrtYd).Area() / 1e12
    S[r] = (f.GetSheetname() or "/").strip("/")
A["U201"] = 18 * 25.5
R = lambda x0, y0, x1, y1: [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
sh = lambda n: {r for r, s in S.items() if s == n}
def L(s):
    o = set()
    for t in s.split():
        m = re.match(r"([A-Z]+)(\d+)-(\d+)$", t)
        o |= {m[1] + str(i) for i in range(int(m[2]), int(m[3]) + 1)} & set(S) if m else {t}
    return o
edge = L("J301 J401 J601 C305 C412"); holes = L("H1-4 FID101-103")
leds = L("D101-103 D501 R101 R102 R113 R511 SW201 SW202 D201 C214")
v33 = L("U203 L201 C208-210 C219 C221 R208 R209")
fan = L("J602 Q601 U209 C220 R612-615 C615 TP403")
io2 = L("J202 D202 D203 F201 C203-205 R205-207 U206 TP602")
esp = L("U201 C201 C202 C206 C207 R204 R103 R202 R203 R211")
conn = L("J501-508")
usb = sh("") - holes - leds - esp
io = sh("Controller") - leds - v33 - fan - io2 - esp
P = [("esp", "ESP32-S3", "antenna at the top edge", "mcu", esp, R(27, 0, 49.5, 27)),
 ("usb", "USB-C + PD", "J101, SW101, U101, U102", "power", usb, R(0, 7, 27, 27.5)),
 ("io", "Signal connectors", "J201, J203-J205", "connector", io, R(49.5, 7, 76.2, 34)),
 ("leds", "LEDs, buttons", "", "other", leds, R(0, 28, 6.8, 53.5)),
 ("v33", "3.3 V", "U203, L201", "supply", v33, R(7, 28, 27.5, 38.5)),
 ("v12", "12 V", "one TPS552892, L301", "supply", None, R(28, 28, 47, 63.5)),
 ("fan", "Case fan, temp", "J602, U209", "connector", fan, R(47.5, 34.5, 63.5, 44)),
 ("io2", "I2C, eye LED power", "J202, D203", "connector", io2, R(64, 34.5, 76.2, 52.5)),
 ("v5", "5 V", "U601, L601", "supply", sh("Power Supply 5V") - edge - fan - io2, [(47.5, 44.5), (63.8, 44.5), (63.8, 53), (66.5, 53), (66.5, 63.5), (47.5, 63.5)]),
 ("v36", "36 V", "U401, L401, Q401, Q405", "supply", sh("Power Supply 36V") - edge - fan, [(7, 39), (27.5, 39), (27.5, 77), (0, 77), (0, 54), (7, 54)]),
 ("edge", "Outputs", "J601, J301, J401", "connector", edge, R(67, 53, 76.2, 77)),
 ("drv", "Fan + motor drivers", "U501, U502", "power", sh("Power Drivers") - conn - leds, R(28, 64, 66.5, 77)),
 ("conn", "Fan and motor connectors", "J501-J508", "connector", conn, R(7.5, 77.3, 68.7, 88))]
v12old = sh("Power Supply 12V") - edge
v12new = 295 + 54  # like the present 5 V block (no connectors) plus one input bulk capacitor
polys = [(p[0], Polygon(p[5])) for p in P]
for i, (a, x) in enumerate(polys):
    for c, y in polys[i + 1:]:
        assert x.intersection(y).area < .01, (a, c)
used = set(); tot = 0
for i, n, d, k, refs, pg in P:
    a = v12new if refs is None else sum(A[r] for r in refs); used |= refs or v12old; tot += a
    print("%-6s parts %3s  need %4.0f mm2  room %4.0f mm2  fill %3.0f%%" % (i, len(refs) if refs else "~31", a, Polygon(pg).area, 100 * a / Polygon(pg).area))
print("not in a block:", sorted(set(S) - used - holes)); old12 = sum(A[r] for r in v12old)
hol = sum(A[r] for r in holes)
print("new 12 V: %d + bulk; old 12 V block %.0f mm2, %d parts" % (295, old12, len(v12old)))
strip = 0  # same method for every size
now = tot - v12new + old12 + hol
for t, a, h in (("now", now, H0), ("same schematic", now, 94), ("one-chip 12 V", tot + hol, H)):
    print("%-15s %.1f x %.1f mm  %.0f mm2 (%+.0f%%)  fill %.0f%%" % (t, W, h, W * h, 100 * (h / H0 - 1), 100 * a / (W * h)))
holesxy = [(3.5, 3.5), (72.7, 3.5), (3.5, 84.5), (72.7, 84.5)]
blocks = [{"id": i, "name": n, "detail": d, "side": "top", "kind": k, "refs": sorted(refs or v12old), "polygon": [[OX + x, OY + y] for x, y in pg]} for i, n, d, k, refs, pg in P]
json.dump({"title": "Smaller board, 76.2 x 88 mm: block plan (not approved)", "outline": {"rect": {"center": [OX + W / 2, OY + H / 2], "size": [W, H]}},
 "holes": [{"circle": {"center": [OX + x, OY + y], "diameter": 3.2}} for x, y in holesxy],
 "keepouts": [{"name": "Antenna", "sides": ["top", "bottom"], "rect": {"center": [OX + 39.1, OY + 3.2], "size": [48, 6.5]}}], "blocks": blocks,
 "links": [{"from": "v36", "to": "drv", "label": "+36V", "kind": "power"}, {"from": "v12", "to": "drv", "label": "+12V", "kind": "power"}, {"from": "usb", "to": "v36", "label": "VBUS", "kind": "power"}, {"from": "usb", "to": "v12", "label": "VBUS", "kind": "power"}],
 "notes": ["Width stays 76.2 mm: eight fan and motor connectors and two holes fill the bottom edge.", "The 12 V supply becomes a second TPS552892, as used for 5 V.", "Block refs of 12 V are the present parts; the new circuit has about 25 fewer."]},
 open(D + "/block-plan.json", "w"), indent=1)
C = dict(power="#f4a261", mcu="#8ecae6", supply="#e76f51", connector="#a3b18a", other="#d9d9d9")
fig, ax = plt.subplots(figsize=(8.5, 12)); ax.add_patch(plt.Rectangle((0, 0), W, H0, fill=False, ls="--", ec="#888")); ax.text(W / 2, H0 - 12, "area saved: 26 mm (1.04 in)", ha="center", color="#666", fontsize=13)
ax.add_patch(plt.Rectangle((0, 0), W, H, fc="#0b5d3b", ec="k", lw=2)); ax.add_patch(plt.Rectangle((-2.9, 15.6), 9, 9.2, fc="#bbb", ec="k"))
for i, n, d, k, refs, pg in P:
    q = Polygon(pg); ax.add_patch(plt.Polygon(pg, fc=C[k], ec="k", alpha=.93)); c = q.representative_point() if i == "v36" else q.centroid; v = i in ("leds",)
    ax.text(c.x, c.y, n + ("\n" + d if d and not v else ""), ha="center", va="center", fontsize=9, rotation=90 if v else 0)
ax.add_patch(plt.Rectangle((15.1, 0), 48, 6.5, fc="none", ec="yellow", hatch="//"))
for x, y in holesxy: ax.add_patch(plt.Circle((x, y), 3.5, fc="#ddd", ec="k")); ax.add_patch(plt.Circle((x, y), 1.6, fc="w", ec="k"))
ax.set_xlim(-6, 80); ax.set_ylim(H0 + 2, -8); ax.set_aspect("equal"); ax.set_xlabel("mm"); ax.set_ylabel("mm")
ax.set_title("Smaller board: 76.2 × 88 mm (3.00 × 3.46 in)\nDashed: present board, 76.2 × 114.3 mm (3.00 × 4.50 in)", fontsize=12); fig.tight_layout(); fig.savefig(D + "/block-plan.png", dpi=110)
