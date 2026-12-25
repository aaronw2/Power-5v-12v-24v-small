#!/usr/bin/env python3
"""Draw plate_aluminum.dxf with its sizes and holes, for the machine shop
and the datasheet. Run make_case.py first. Writes plate_drawing.pdf/.png
and order/aluminum_plate.zip."""
import os
import zipfile

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import Arc, Circle

D = os.path.dirname(os.path.abspath(__file__)) + "/"


def entities(path):
    lines = [s.strip() for s in open(path)]
    out = []
    for code, val in zip(lines[::2], lines[1::2]):
        if code == "0":
            out.append({"type": val})
        elif out:
            out[-1].setdefault(int(code), val)
    return [e for e in out if e["type"] in ("LINE", "ARC", "CIRCLE")]


ents = entities(D + "plate_aluminum.dxf")


def f(e, k):
    return float(e[k])


lines = [e for e in ents if e["type"] == "LINE"]
xs = [f(e, k) for e in lines for k in (10, 11)]
ys = [f(e, k) for e in lines for k in (20, 21)]
X0, Y0 = min(xs), min(ys)  # the datum: bottom left corner of the plate
W, H = max(xs) - X0, max(ys) - Y0

fig = plt.figure(figsize=(11.69, 8.27))
ax = fig.add_axes([0.02, 0.04, 0.62, 0.92])
ax.set_aspect("equal")
ax.axis("off")
holes = []
for e in ents:
    x, y = f(e, 10) - X0, f(e, 20) - Y0
    if e["type"] == "LINE":
        ax.plot([x, f(e, 11) - X0], [y, f(e, 21) - Y0], "k", lw=1.4)
    elif e["type"] == "ARC":
        r = f(e, 40)
        ax.add_patch(Arc((x, y), 2 * r, 2 * r, theta1=f(e, 50),
                         theta2=f(e, 51), color="k", lw=1.4))
    else:
        holes.append((f(e, 40) * 2, x, y))
csk = sorted((h for h in holes if h[0] > 3), key=lambda h: (-h[2], h[1]))
tap = sorted((h for h in holes if h[0] < 3), key=lambda h: (-h[2], h[1]))
assert len(csk) == 3 and len(tap) == 16  # M2: 5 + 5 + 2 + 4
rows = []
for names, group in (("A", csk), ("B", tap)):
    for i, (d, x, y) in enumerate(group, 1):
        n = f"{names}{i}"
        rows.append((n, x, y))
        ax.add_patch(Circle((x, y), d / 2, fill=False, color="k", lw=1))
        if names == "A":
            ax.add_patch(Circle((x, y), 3.2, fill=False, color="k", lw=0.7,
                                ls="--"))
        ax.plot([x - 3, x + 3], [y, y], "b", lw=0.4)
        ax.plot([x, x], [y - 3, y + 3], "b", lw=0.4)
        right = x < W - 8
        ax.text(x + (2.2 if right else -2.2), y + 2.2, n, fontsize=8,
                color="b", ha="left" if right else "right", va="bottom")


def dim(a, b, text, off, vert=False):
    """Dimension from a to b along x (or y), with its line at off."""
    p, q = ((off, a), (off, b)) if vert else ((a, off), (b, off))
    ax.annotate("", p, q, arrowprops=dict(arrowstyle="<->", lw=0.7))
    m = (a + b) / 2
    ax.text(*((off - 1, m) if vert else (m, off + 1)), text, fontsize=9,
            rotation=90 if vert else 0, ha="right" if vert else "center",
            va="center" if vert else "bottom")


def ext(x1, y1, x2, y2):
    ax.plot([x1, x2], [y1, y2], color="0.5", lw=0.4)


def mm(v):
    return f"{v:.1f} ({v / 25.4:.2f} in)"


tab = max(ys_ for x_, ys_ in zip(xs, ys) if abs(x_ - X0) < 1e-6) - Y0 + 5
main = -2.5 - X0  # left edge of the part below the case
dim(0, W, mm(W), -12)
dim(0, main, mm(main), -5)
dim(0, H, mm(H), -14, True)
TAB_LEN = 68.5 - 8.5  # TAB_Y in make_case.py
dim(tab - TAB_LEN, tab, mm(TAB_LEN), -5, True)
ext(0, tab - TAB_LEN, 0, -14)
ext(W, 6, W, -14)
ext(main, 6, main, -7)
ext(0, tab, -7, tab)
ext(0, tab - TAB_LEN, -7, tab - TAB_LEN)
ext(main + 6, 0, -16, 0)
ext(W - 4, H, -16, H)
ax.text(main + 33, H / 2 + 8, "View from above\n(the board's side)", ha="center",
        fontsize=10)
ax.set_xlim(-24, W + 8)
ax.set_ylim(-20, H + 6)

tx = fig.add_axes([0.65, 0.04, 0.33, 0.92])
tx.axis("off")
tx.text(0, 1, "Case base plate, 1 piece", fontsize=12, weight="bold",
        va="top")
tx.text(0, 0.955, (
    "Aluminum 6061 or 5052, 2.0 mm (0.08 in) thick\n"
    "Units: mm. Outline: plate_aluminum.step / .dxf\n"
    "Tolerance: ISO 2768-m\n"
    "A, 3 holes: Ø3.4 through, countersink 90° to Ø6.4\n"
    "    FROM BELOW (the far side)\n"
    "B, 16 holes: Ø1.6 drill, tap M2 × 0.4 through\n"
    "Break all outside edges 0.5 mm. No burrs."), fontsize=9, va="top",
    linespacing=1.5)
t = tx.table([[n, f"{x:.2f}", f"{y:.2f}"] for n, x, y in rows],
             colLabels=["Hole", "X, mm", "Y, mm"], bbox=[0, 0.03, 0.9, 0.70],
             cellLoc="center")
t.auto_set_font_size(False)
t.set_fontsize(9)
tx.text(0, 0, "X and Y are from the plate's left and bottom edges.",
        fontsize=8, va="bottom")
fig.savefig(D + "plate_drawing.pdf")
fig.savefig(D + "plate_drawing.png", dpi=170)
os.makedirs(D + "order", exist_ok=True)
with zipfile.ZipFile(D + "order/aluminum_plate.zip", "w",
                     zipfile.ZIP_DEFLATED) as z:
    for n in ("plate_aluminum.step", "plate_aluminum.dxf",
              "plate_drawing.pdf"):
        z.write(D + n, n)
print(f"plate {W:.1f} x {H:.1f} mm, {len(holes)} holes")
