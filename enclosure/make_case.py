"""Generate the 3D-printed case for the small board (76.2 x 88.0 mm).
Run: FreeCADCmd make_case.py

The blower blows left to right: in through the lid at the left, out of
its outlet straight at the 12 V supply (L301, U301), across the 36 V
supply, and out of the right wall between J301 and J401.

Coordinates are the board's: origin at the top-left corner, x right,
y down (as in KiCad), z = 0 at the bottom of the board. Units are mm.
Writes STL, STEP and FCStd files, and a DXF of the aluminum plate.
"""
import math
import os
import sys
import zipfile

import FreeCAD as App
import MeshPart
import Part
from FreeCAD import Vector as V

try:
    HERE = os.path.dirname(os.path.abspath(__file__))
except NameError:
    HERE = os.getcwd()
sys.path.insert(0, HERE)
from stroke_font import outline  # noqa: E402

OUT = os.path.join(os.environ.get("CASE_DIR", os.getcwd()), "")

BW, BH, BT = 76.2, 88.0, 1.6  # board
HOLES = [(3.5, 3.5), (72.7, 3.5), (3.5, 84.5), (72.7, 84.5)]
CLR = 0.5  # board edge to wall
WALL = 2.0
# Board to plate (2 mm pad, pressed 10 %) or to the printed base below the
# pins. All connector pins are trimmed to 1.0 mm or less.
GAP = 1.8
BASE = 1.0  # printed base below the pins
RISE = 0.8  # the base is this much thicker away from the pins
PLATE = 2.0
TAPE = 0.06  # polyimide tape on the plate, below the connectors
TOP = 9.7  # with plate and bumps, the case is 14.5 mm high
LID_IN = TOP - 2.0  # underside of the lid
CUT = 0.8  # label depth
RIDGE = 0.5  # narrowest engraved stroke and lid between strokes
JLC = 0.8  # the same limit at JLC3DP, for cover_jlc
VENT_TOP = LID_IN - 0.7  # upper end of the slots in the side walls
INSERT = 6.4  # depth of the holes for the 5.7 mm long M3 inserts
MIN_WALL = 1.0  # print services ask for 1 mm walls everywhere
SOFT = 0.5  # rounding of the top edges of the clamps and the hood
# Pockets in the lid above the tall parts: x, y (center), size in x and y,
# height of the pocket. The comments give the part's top with tolerances.
TALL = [
    (52.9, 73.05, 15.6, 14.4, 8.5),  # L401: 8.3, the lid is 1.2 mm thick here
    (36.35, 46.25, 8.4, 8.4, 8.1),  # C301: 7.9
    (45.95, 46.25, 8.4, 8.4, 8.1),  # C302: 7.9
    (34.7, 73.9, 8.4, 8.4, 8.1),  # C501: 7.9
    (41.9, 73.9, 8.4, 8.4, 8.1),  # C502: 7.9
    (55.85, 35.05, 7.2, 7.2, 8.0),  # C610: 7.8
    # J602 (JST SUR, side entry, mouth to the right): the plug and the
    # blower's leads looping back over it, below the blower. The lid is
    # 1.2 mm thick here. It starts at y 73.2, 1.0 mm from the countersink
    # of the blower screw at (7.4, 70.6).
    (10.0, 76.3, 11.0, 6.2, 8.5),
]
X0, X1 = -CLR - WALL, BW + CLR + WALL
Y0, Y1 = -CLR - WALL, BH + CLR + WALL

# Thermal pad, and the plate notch below the ESP32 antenna
PAD = (3, 67, 31, 78)
PAD_CUT = None  # J602 is surface mount now: no pins below the pad
# The plate has no metal between these x and above this y
NOTCH = (7.5, X1 + 0.5, 9.5)

# The plate is larger than the cover: on the right and at the bottom for
# the wire clamps, and on the left below the USB-C plug
PX, PY = X1 + 10, Y1 + 10
TOP_R = 1.0  # top edge of the plate, right of the cover
TAB_Y = (8.5, 68.5)
UX = -22.5

# USB-C shell: y 18.9-27.8, z 1.9-5.0, sticks out 2.4 mm
USB_Y = (18.5, 28.25)
USB_Z = (1.5, 5.4)

# Side-entry JST PH headers: centers and function
FANS = [(12.3, "4"), (19.6, "3"), (27.0, "2"), (34.4, "1")]
MOTORS = [(41.8, "4"), (49.2, "3"), (56.6, "2"), (64.0, "1")]
RIGHT = [(37.95, "5V OUT"), (44.95, "12V OUT"), (77.5, "36V OUT")]
PH_W, PH_Z = 6.3, (1.2, 6.9)
# J601 and J301 are 7.0 mm apart: one window for both, so no 0.7 mm post
# is left between them
RIGHT_WINDOWS = [(37.95 - PH_W / 2, 44.95 + PH_W / 2),
                 (77.5 - PH_W / 2, 77.5 + PH_W / 2)]

# Wire clamps. Both halves are held by the same M2 screws, from above into
# threads in the plate. Each has: axis, from, to, sections (from, to, wire
# height, top, wire groups, wire diameter), screws, screw length. Each
# group is one connector's wires, side by side in one flat channel:
# (center, wires). Single grooves would leave ridges far thinner than
# 1 mm between the wires. The channels are moved up to 1.3 mm from their
# connectors so that every screw hole has 1.08 mm of wall.
BAR_A, BAR_B = 2.0, 9.4  # distance from the cover
TIP = -GAP - PLATE + 0.2  # end of the M2 screws
# Insulation diameters: AWG 24, and the PicoBlade wire as measured
PH_WIRE, PICO_WIRE = 1.3, 0.92
WEB = 1.08  # wall between a channel and a screw hole
CLAMPS = [
    ("x", 1.5, 74.7, [(1.5, 74.7, 4.15, 8.2,
                       [(c, 2) for c, _ in FANS + MOTORS], PH_WIRE)],
     [5.5, 23.3, 38.1, 52.9, 70.7], 10),
    # Right, above the exhaust: J205, J203 and J202 (PicoBlade), then
    # J601 and J301 (PH) one step lower
    ("y", 2.2, 50.2, [(2.2, 35.6, 6.3, 10.7,
                       [(10.94, 6), (19.64, 3), (28.34, 6)], PICO_WIRE),
                      (35.6, 50.2, 4.15, 10.7, [(38.53, 2), (45.69, 2)],
                       PH_WIRE)],
     [5.9, 15.98, 23.3, 33.38, 42.11], 12),
    # Right, below the exhaust: J401 alone, both screws below its wires
    ("y", 73.0, 90.2, [(73.0, 90.2, 4.15, 8.2, [(77.5, 2)], PH_WIRE)],
     [81.1, 86.5], 10),
]
# USB-C hood, for a right-angle plug whose cable leaves downward. The plug's
# length out is measured: the plug reaches 12.4 mm past J101, and the hood
# has room for 15.0 mm. The other sizes are estimates. Outside x0, x1, y0, y1:
HOOD = (-20.4, -3.0, 9.0, 67.3)
HOOD_IN = (16.0, 46.0)  # room for the plug, y
HOOD_TOP = 7.5  # inside height
USB_MID = 3.2  # middle of the plug and cable
CABLE_X, CABLE_D, RELIEF_D = -11.0, 4.2, 7.0
SQUEEZE = 0.4  # the 1 mm silicone strip is pressed this much on the cable
GRIP_Y = 56.0  # below this the cable is gripped
# 3.7 mm from the edges (counterbore, 1.05 mm wall and the rounded top),
# 1.05 mm from the plug's room, and below the cable's silicone strip
HOOD_SCREWS = [(-16.7, 12.7), (-6.7, 12.7), (-16.7, 63.6), (-6.7, 63.6)]
STRIP_END = 60.5  # end of the cable's silicone strip, y

# PicoBlade windows: x0, x1, y0, y1
PICO = {
    # J201 (serial) is not fitted: no window, label or pin 1 dot, unless
    # SERIAL=1 (below).
    # J205, J203 and J202 touch: one window
    "J205-J202": (69.4, 76.2, 7.3, 34.8),
    "J204": (57.8, 64.7, 11.7, 23.7),
}
# SERIAL=1: the lid for a board with J201 and Q201 fitted. Only the cover
# and labels are made, as cover_serial and labels_serial (and in order/);
# every other part is the same. The window runs down to C610's pocket
# (y 31.45), so no thin sliver is left between the two.
SERIAL = os.environ.get("SERIAL") == "1"
if SERIAL:
    PICO["J201"] = (51.3, 63.3, 24.8, 31.45)

# Light pipes over D101, D102, D103 and D501: Dialight 515-1003F (drawing
# C-17685). Each is 6.02 mm long: a 1.47 mm head, 1.63 mm long, at the
# input, a taper (20 degrees from the axis) and a 0.99 mm body with three
# press-fit ribs (1.12 mm) for a 1.07 mm hole. They are pressed up from
# below into a block under the lid until the taper seats at the hole's
# edge. The input then ends 0.5 mm above the tallest 0603 LED (0.8 mm),
# and the diffused output 0.78 mm below the top, in a shallow recess.
# The LEDs are only 1.7 to 1.8 mm apart, so the pipes sit 0.42 mm to
# alternate sides of them along the LEDs' length, and the outer ones
# 0.33 mm further out: the holes are 2.12 mm apart, which leaves webs of
# 1.05 mm when they are drilled to 1.07 mm. Every pipe head (1.47 mm)
# still covers the middle of its LED.
PIPE_L, PIPE_HEAD, PIPE_HEAD_L = 6.02, 1.47, 1.63
PIPE_BODY, PIPE_TAPER = 0.99, 0.66
PIPE_HOLE = 1.0  # as printed: drill to 1.07 mm (#58) for the press fit
PIPE_IN = BT + 0.8 + 0.5  # input end
PIPE_OUT = PIPE_IN + PIPE_L  # output end
# Underside of the block: the taper meets the edge of the 1.07 mm hole
# 0.11 mm before the body starts
PIPE_SEAT = PIPE_IN + PIPE_HEAD_L + PIPE_TAPER - 0.11
PIPES = [(2.28, 31.07), (3.12, 33.02), (2.28, 34.98), (3.12, 36.93)]
PIPE_BLOCK = (-CLR - 0.5, 4.7, 29.5, 38.6)  # joined to the left wall
PIPE_RECESS = (1.55, 3.85, 30.37, 37.63)
# D201 (status, WS2812C 2020): a round window until its pipe is chosen,
# 0.25 mm below the LED's middle so 1 mm is left to the pipes' recess
D201 = (2.4, 39.45)
D201_HOLE = 1.6

# Blower: Delta KDB0305HA3-00C1J, 30.0 +/- 0.5 x 30.0 x 3.5 (max) mm, under
# the lid at the left. The inlet faces up and the outlet faces right, at
# the 12 V supply. The screw ears are from Delta's drawing (spec rev 02,
# page 5: 26.0 and 25.0 +/- 0.3 between the ears, 21.1 to the third one),
# seen from the inlet and turned so the outlet is on the right; the wires
# leave at the lower left corner, beside J602. The Wakefield-Vette
# DB0300305H1A-BT0 (3.2 mm) fits the same lid: its ears are within
# 0.45 mm of these.
# Only low parts are below it (2.6 mm free): U501, U502.
FX, FY, FS = 1.0, 42.6, 30.0  # left, top and size
FC = (FX + FS / 2, FY + FS / 2)
FAN_T, INLET = 3.5, 20.0
FAN_HOLES = [(FX + 6.4, FY + 28.0), (FX + 2.5, FY + 2.0),
             (FX + 27.5, FY + 2.0)]
# Screws through the lid: not at the ear above SW202, which has no room
# for a nut. That corner is held by the tabs.
FAN_SCREWS = [FAN_HOLES[0], FAN_HOLES[2]]
# Fins on the lid keep fabric off it: rows of bumps along y
FIN_H, FIN_W, FIN_GAP = 1.0, 2.0, 3.0  # height, width, gap in x and y
FIN_L = float(os.environ.get("FIN_L", 2.0))  # bump length, along y
# Vent slots in the lid, 2 mm wide every 4 mm: x range, y range
# Only near the exhaust (above C412, C418, C420, C421), so all the air
# crosses the 12 V supply first
LID_VENTS = [(65.5, 75.5, 50.6, 72.4)]
# Exhaust slots in the right wall, between J301 and J401: y of each
EXHAUST = [50.6 + 3.7 * i for i in range(6)]
EXHAUST_W = 2.4

# Through-hole pins below the board: x0, x1, y0, y1
PINS = [(-0.3, 9, 17, 29.5), (8.5, 68, 78.7, 84.7), (67, 73, 33.9, 49.0),
        (67, 73, 73.5, 81.5), (52, 62.8, 26.3, 30.7), (70.1, 74.7, 6.9, 34.7),
        (58.6, 63, 12.4, 23.1)]


def box(x0, x1, y0, y1, z0, z1):
    return Part.makeBox(x1 - x0, y1 - y0, z1 - z0, V(x0, -y1, z0))


def cyl(x, y, d, z0, z1):
    return Part.makeCylinder(d / 2, z1 - z0, V(x, -y, z0))


def rounded(x0, x1, y0, y1, z0, z1, r):
    s = box(x0, x1, y0, y1, z0, z1)
    e = [k for k in s.Edges if abs(k.tangentAt(k.FirstParameter).z) > 0.9]
    return s.makeFillet(r, e)


def slot(x0, x1, y0, y1, z0, z1):
    """Slot along y with round ends."""
    r = (x1 - x0) / 2
    return rounded(x0, x1, y0, y1, z0, z1, r * 0.98)


def text(s, x, y, cap, align="c", rot=0, font=()):
    """Label solid, cut into the lid. x, y: anchor and vertical center.
    rot=90: reads from bottom to top, centered on x, y.
    Single-line letters drawn by a round PEN (stroke_font.py), so no
    stroke is under 0.5 mm. Gaps under 0.5 mm (the sharp inside corners)
    are cut away too: the outline grows by 0.25 mm and shrinks back."""
    solids = []
    g = outline(s, cap, *(font or (RIDGE,)))
    for poly in getattr(g, "geoms", [g]):
        wires = [Part.makePolygon([V(x, y, 0) for x, y in ring.coords])
                 for ring in [poly.exterior] + list(poly.interiors)]
        f = Part.Face(wires, "Part::FaceMakerBullseye")
        solids.append(f.extrude(V(0, 0, CUT)))
    c = Part.makeCompound(solids)
    b = c.BoundBox
    dx = {"l": -b.XMin, "r": -b.XMax, "c": -(b.XMin + b.XMax) / 2}[align]
    if rot:
        c.translate(V(-(b.XMin + b.XMax) / 2, -cap / 2, 0))
        c.rotate(V(0, 0, 0), V(0, 0, 1), rot)
        c.translate(V(x, -y, TOP - CUT))
        return c
    c.translate(V(x + dx, -y - cap / 2, TOP - CUT))
    return c


def line(x0, y0, x1, y1, w=0.6):
    d = V(x1 - x0, -(y1 - y0), 0)
    s = Part.makeBox(d.Length, w, CUT, V(0, -w / 2, 0))
    s.rotate(V(0, 0, 0), V(0, 0, 1), App.Rotation(V(1, 0, 0), d).toEuler()[0])
    s.translate(V(x0, -y0, TOP - CUT))
    return s


def labels():
    # Capitals at least 2.8 mm: with a 0.55 mm pen, that leaves 0.5 mm
    # between the bars of E, B and S. The LED names, BOOT/RST and
    # ANALOG/EYES/I2C don't fit at that size and are left off; the board's
    # silkscreen names them.
    t = [
        text("USB-C", 0.6, 23.4, 2.8, "l"),
        text("PD", 15.2, 11.2, 2.8, "l"),
        text("SETUP", 15.2, 14.8, 2.8, "l"),
        text("POWER", 34.0, 28.8, 3.2),
        text("5V  12V  36V", 34.0, 33.6, 2.9),
        text("5V I/O", 58.8, 9.0, 2.8),
        text("FANS 12V", 23.3, 86.9, 2.8),
        text("MOTORS 36V", 52.9, 86.9, 2.8),
    ]
    # Numbers with + and - on one row, 1.15 mm clear of L401's pocket; the
    # group names below them
    for cx, n in FANS + MOTORS:
        t += [text(n, cx, 83.0, 3.2)]
        t += plus(cx - 2.5, 83.0, 0.8) + minus(cx + 2.5, 83.0, 0.8)
    # The outputs on the right: "5V OUT" at 2.8 mm would reach C610's
    # pocket, so only the voltage
    for cy, n in RIGHT:
        t += [text(n.split()[0], 72.6, cy, 2.8, "r")]
        t += plus(75.6, cy + 1.6) + minus(75.6, cy - 1.6)
    check_labels(t)
    # Dots at pin 1 of the PicoBlade headers
    dots = [(68.4, 26.15), (68.4, 19.5), (56.6, 14.6), (68.4, 9.1)]
    if SERIAL:  # J201: name below its window (over C610's pocket, which
        # leaves 0.9 mm under the label), dot above pin 1
        t.append(text("SERIAL", 57.3, 33.5, 2.8))
        dots.append((54.2, 23.7))
    for x, y in dots:
        t.append(cyl(x, y, 1.3, TOP - CUT, TOP))
    return Part.makeCompound(t)


def labels_jlc():
    """The labels for JLC3DP, which asks for engraving 0.8 mm wide and
    deep: a 0.8 mm pen and 0.8 mm of lid between strokes. That needs
    capitals of 4.2 mm, so the fan and motor numbers don't fit (they run
    4, 3, 2, 1 from left to right in both groups)."""
    f = (JLC, JLC, JLC + 0.05)  # ridge, pen, gap between letters

    def tx(s, x, y, align="c"):
        return text(s, x, y, 4.2, align, 0, f)

    t = [
        tx("USB-C", 0.6, 23.4, "l"),
        tx("PD", 15.2, 10.3, "l"),
        tx("SETUP", 15.2, 15.4, "l"),
        tx("POWER", 34.5, 28.4),
        tx("5V 12V 36V", 34.0, 34.1),
        tx("5V I/O", 57.0, 8.5),
        tx("FANS 12V", 20.2, 87.1),
        tx("MOTOR 36V", 53.9, 87.1),
    ]
    for cx, _ in FANS + MOTORS:
        t += plus(cx - 2.0, 82.75, 1.1, JLC) + minus(cx + 2.0, 82.75, 1.1, JLC)
    for cy, n in RIGHT:
        t += [tx(n.split()[0], 72.6, cy, "r")]
        t += plus(75.6, cy + 1.6, 1.0, JLC) + minus(75.6, cy - 1.6, 1.0, JLC)
    check_labels(t)
    # Pin 1 dots, 0.85 mm from their windows
    for x, y in ((67.9, 26.15), (67.9, 19.5), (56.3, 14.6), (67.9, 9.1)):
        t.append(cyl(x, y, 1.3, TOP - CUT, TOP))
    return Part.makeCompound(t)


def check_labels(t):
    """No label within MIN_WALL of a pocket: the lid under a label is
    only TOP - CUT - pocket height thick."""
    for lab in t:
        b = lab.BoundBox
        for x, y, w, h, z in TALL:
            if TOP - CUT - z >= MIN_WALL:
                continue
            gx = max(x - w / 2 - b.XMax, b.XMin - x - w / 2)
            gy = max(y - h / 2 + b.YMin, -b.YMax - y - h / 2)
            if max(gx, gy) < MIN_WALL:
                print("LABEL over pocket at (%.1f, %.1f): %.2f mm"
                      % (x, y, max(gx, gy)))


def plus(x, y, r=1.0, w=0.6):
    v = box(x - w / 2, x + w / 2, y - r, y + r, TOP - CUT, TOP)
    return [v.fuse(minus(x, y, r, w)[0]).removeSplitter()]


def minus(x, y, r=1.0, w=0.6):
    return [box(x - r, x + r, y - w / 2, y + w / 2, TOP - CUT, TOP)]


def slots_x(xa, xb):
    """Left edges of the slots in a lid vent."""
    n = int((xb - xa - 2) // 4)
    return [(xa + xb) / 2 - 2 * n - 1 + 4 * i for i in range(n + 1)]


def vents():
    c = []
    for xa, xb, ya, yb in LID_VENTS:
        for x in slots_x(xa, xb):
            c.append(slot(x, x + 2, ya, yb, LID_IN - 1, TOP + 1))
    # Exhaust in the right wall. No other wall vents: every other opening
    # would let air out before it reaches the 12 V supply.
    for y in EXHAUST:
        c.append(box(BW, X1 + 1, y, y + EXHAUST_W, 1, VENT_TOP))
    return c


def fan_mount(s):
    """Inlet grille, locating tabs and screw holes for the blower."""
    z = LID_IN
    e = FS + 0.6  # opening between the tabs
    x, y = FC[0] - e / 2, FC[1] - e / 2
    # Top (clear of the RESET hole), bottom (clear of J602) and left; the
    # outlet is on the right
    for t in ((x + 12, x + 22, y - 1.2, y), (x + 16, x + 26, y + e, y + e + 1.2),
              (x - 1.2, x, y + 8, y + 24)):
        s = s.fuse(box(*t, z - 2.5, z + 0.1))
    # Keep the bars away from the rotor
    s = s.cut(cyl(*FC, INLET + 0.6, z - 1, z + 0.6))
    disc = cyl(*FC, INLET, z - 1, TOP + 1)
    for i in range(-3, 4):
        c = FC[0] + 3.4 * i
        s = s.cut(disc.common(box(c - 1.1, c + 1.1, FC[1] - 15, FC[1] + 15,
                                  z - 1, TOP + 1)))
    # M1.6 x 6 countersunk screws, heads 0.5 mm below the surface, with
    # thin nuts (1.0 mm)
    for hx, hy in FAN_SCREWS:
        s = s.cut(cyl(hx, hy, 1.8, z - 1, TOP + 1))
        s = s.cut(cyl(hx, hy, 3.4, TOP - 0.5, TOP + 1))
        s = s.cut(Part.makeCone(0.9, 1.7, 0.8, V(hx, -hy, TOP - 1.3)))
    return s


def light_pipes():
    """The four 515-1003F light pipes, seated, without their ribs: for
    pictures and fit checks."""
    out = []
    for x, y in PIPES:
        z = PIPE_IN + PIPE_HEAD_L
        p = cyl(x, y, PIPE_HEAD, PIPE_IN, z)
        p = p.fuse(Part.makeCone(PIPE_HEAD / 2, PIPE_BODY / 2, PIPE_TAPER,
                                 V(x, -y, z)))
        p = p.fuse(cyl(x, y, PIPE_BODY, z + PIPE_TAPER, PIPE_OUT))
        out.append(p.removeSplitter())
    return Part.makeCompound(out)


def check_pipes(lid, pipes):
    """The pipes in the lid, with its holes drilled to 1.07 mm: overlap,
    webs and gaps."""
    lid = lid.cut(Part.makeCompound(
        [cyl(x, y, 1.07, PIPE_SEAT - 1, PIPE_OUT + 0.1) for x, y in PIPES]))
    v = lid.common(pipes).Volume
    print("light pipes: overlap with the lid, holes drilled to 1.07 mm:"
          " %.3f mm3" % v)
    d = min(math.dist(a, b) for i, a in enumerate(PIPES)
            for b in PIPES[i + 1:])
    print("light pipes: webs %.2f mm between the 1.07 mm holes, heads %.2f"
          " mm apart" % (d - 1.07, d - PIPE_HEAD))
    print("light pipes: input %.2f mm above the 0603 LEDs (0.7 +/- 0.1),"
          " output %.2f mm below the top, block %.2f to %.2f"
          % (PIPE_IN - BT - 0.8, TOP - PIPE_OUT, PIPE_SEAT, LID_IN))
    if v > 0.01:
        print("OVERLAP light pipes and the lid")


def blower():
    """Simple model of the blower, for pictures and fit checks."""
    z1, z0 = LID_IN, LID_IN - FAN_T
    s = box(FX, FX + FS, FY, FY + FS, z0, z1)
    s = s.cut(cyl(*FC, INLET, z0 + 0.4, z1 + 1))
    s = s.cut(box(FC[0], FX + FS + 1, FY + 1, FY + FS - 1, z0 + 0.5, z1 - 0.5))
    for hx, hy in FAN_HOLES:
        s = s.fuse(cyl(hx, hy, 3.2, z0, z1)).cut(cyl(hx, hy, 1.7, 0, 20))
    rotor = cyl(*FC, 11, z0 + 0.4, z1 - 0.4)
    for i in range(26):
        b = Part.makeBox(5.2, 0.35, FAN_T - 1.2, V(4.4, 0, z0 + 0.6))
        b.rotate(V(5, 0, 0), V(0, 0, 1), 35)
        b.rotate(V(0, 0, 0), V(0, 0, 1), 360 * i / 26)
        b.translate(V(FC[0], -FC[1], 0))
        rotor = rotor.fuse(b)
    return s.fuse(rotor)


def steps(a, b, size):
    """Centers of bumps from a to b, with FIN_GAP between them."""
    n = int((b - a - size) // (size + FIN_GAP))
    return [(a + b) / 2 + (size + FIN_GAP) * (i - n / 2)
            for i in range(n + 1)]


def fins(lid, lab):
    """Bumps on the lid, where it is solid and has no label. Narrower
    ones sit on the bars of the vents and of the blower's grille."""
    ys = steps(Y0 + 1.5, Y1 - 1.5, FIN_L)
    want = []
    for xa, xb, ya, yb in LID_VENTS:
        for x in slots_x(xa, xb)[:-1]:
            want += [(x + 3, y, 1.6) for y in ys if ya < y < yb]
    for i in range(-3, 3):
        want += [(FC[0] + 3.4 * i + 1.7, y, MIN_WALL) for y in ys
                 if math.hypot(3.4 * i + 1.7, abs(y - FC[1]) + FIN_L / 2)
                 < INLET / 2]
    want += [(x, y, FIN_W) for x in steps(X0 + 1.5, X1 - 1.5, FIN_W)
             for y in ys]
    skin = lid.common(box(X0, X1, Y0, Y1, TOP - 0.1, TOP))
    avoid = [b.BoundBox for b in lab.SubShapes]
    done = []
    for x, y, w in want:
        a = (x - w / 2, x + w / 2, y - FIN_L / 2, y + FIN_L / 2)
        if any(a[0] < b.XMax + 0.7 and a[1] > b.XMin - 0.7 and
               a[2] < -b.YMin + 0.7 and a[3] > -b.YMax - 0.7 for b in avoid):
            continue
        if any(a[0] < q[1] + 1 and a[1] > q[0] - 1 and
               a[2] < q[3] + 1 and a[3] > q[2] - 1 for q in done):
            continue
        # With a margin, so no bump shares an edge with a slot
        p = box(a[0] - 0.08, a[1] + 0.08, a[2] - 0.08, a[3] + 0.08,
                TOP - 0.1, TOP)
        if skin.common(p).Volume > 0.999 * p.Volume:
            done.append(a)
    print("fins:", len(done), "bumps")
    return [box(*a, TOP - 0.3, TOP + FIN_H) for a in done]


def cover(lab):
    s = rounded(X0, X1, Y0, Y1, -GAP, TOP, 3)
    s = s.cut(box(-CLR, BW + CLR, -CLR, BH + CLR, -GAP - 1, LID_IN))
    for x, y, w, h, z in TALL:
        s = s.cut(box(x - w / 2, x + w / 2, y - h / 2, y + h / 2,
                      LID_IN - 1, z))
    # Screw posts for M3 heat-set inserts, joined to the corner walls
    for hx, hy in HOLES:
        p = cyl(hx, hy, 7, BT + 0.1, LID_IN + 0.5)
        ex = (-CLR - 0.5, hx) if hx < BW / 2 else (hx, BW + CLR + 0.5)
        ey = (-CLR - 0.5, hy) if hy < BH / 2 else (hy, BH + CLR + 0.5)
        p = p.fuse(box(*ex, *ey, BT + 0.1, LID_IN + 0.5))
        s = s.fuse(p)
    for hx, hy in HOLES:
        s = s.cut(cyl(hx, hy, 4.0, BT, BT + INSERT))
    s = s.fuse(box(*PIPE_BLOCK, PIPE_SEAT, LID_IN + 0.5))
    c = vents()
    # USB-C: open at the bottom so the connector drops in
    c.append(box(X0 - 1, 0, *USB_Y, -GAP - 1, USB_Z[1]))
    for cx, _ in FANS + MOTORS:
        c.append(box(cx - PH_W / 2, cx + PH_W / 2, BH, Y1 + 1, *PH_Z))
    for ya, yb in RIGHT_WINDOWS:
        c.append(box(BW, X1 + 1, ya, yb, *PH_Z))
    for ref, w in PICO.items():
        c.append(rounded(*w, LID_IN - 1, TOP + 1, 0.8))
        if w[1] == BW:  # at the edge: the wires can leave sideways
            # down to 5.7: the wires are at z 6.3 in the clamp
            c.append(box(BW - 2, X1 + 1, w[2], w[3], 5.7, TOP + 1))
    c.append(rounded(0.6, 13.6, 8.2, 17.6, LID_IN - 1, TOP + 1, 0.8))  # SW101
    # LEDs: light pipes in a shallow recess, and a window for D201
    c.append(slot(*PIPE_RECESS, PIPE_OUT, TOP + 1))
    for x, y in PIPES:
        c.append(cyl(x, y, PIPE_HOLE, PIPE_SEAT - 1, PIPE_OUT + 0.1))
    c.append(cyl(*D201, D201_HOLE, LID_IN - 1, TOP + 1))
    # BOOT (SW202) and RESET (SW201): press with a pen
    for x in (15.6, 22.2):
        c.append(cyl(x, 27.9, 2.6, LID_IN - 1, TOP + 1))
    s = fan_mount(s.cut(Part.makeCompound(c)))
    return s.multiFuse(fins(s, lab)).cut(lab).removeSplitter()


def usb_tab(z0):
    return box(X0, -CLR, USB_Y[0] + 0.2, USB_Y[1] - 0.2, z0, USB_Z[0])


def posts(s, z0):
    for hx, hy in HOLES:
        s = s.fuse(cyl(hx, hy, 7, z0, 0))
    for hx, hy in HOLES:
        s = s.cut(cyl(hx, hy, 3.4, -10, 1))
    return s


def countersink(s, z0):
    """90 degree countersinks for M3 flat-head screws, from below."""
    for hx, hy in HOLES:
        s = s.cut(Part.makeCone(3.2, 1.5, 1.7, V(hx, -hy, z0)))
    return s


def base_vented():
    g = 0.25
    s = rounded(X0, X1, Y0, Y1, -GAP - BASE, -GAP, 3)
    r = box(-CLR + g, BW + CLR - g, -CLR + g, BH + CLR - g, -GAP - 0.1,
            -GAP + RISE)
    for p in PINS:
        r = r.cut(box(*p, -GAP, 1))
    s = posts(s.fuse(r).fuse(usb_tab(-GAP - 0.1)), -GAP - 0.5)
    c = []
    for ya, yb in ((14, 36), (40, 58), (62, 76)):
        for i in range(14):
            x = 11 + 4 * i
            c.append(slot(x, x + 2, ya, yb, -GAP - BASE - 1, 0.5))
    s = s.cut(Part.makeCompound(c))
    return countersink(s, -GAP - BASE).removeSplitter()


def frame():
    """Spacer ring between the board and the aluminum plate. Along the top
    it replaces the plate, so there is no metal below the antenna."""
    g = 0.25
    x0, x1, y0, y1 = -CLR + g, BW + CLR - g, -CLR + g, BH + CLR - g
    s = box(x0, x1, y0, y1, -GAP, -0.2)
    s = s.cut(box(x0 + 1.2, x1 - 1.2, y0 + 1.2, y1 - 1.2, -GAP - 1, 1))
    # The strip is level with the plate, with a 1.3 mm skin below an air
    # space at the antenna. Its flange lies on the edge of the plate.
    xa, yb = NOTCH[0] + 0.3, NOTCH[2] - 0.3
    strip = rounded(xa, X1, Y0, yb, -GAP - PLATE, -GAP, 2.9)
    strip = strip.fuse(box(xa + 2, x1, yb - 1.5, NOTCH[2] + 2, -GAP, -0.5))
    strip = strip.fuse(box(xa + 2, x1, yb - 1.5, yb, -GAP - 1, -0.5))
    strip = strip.cut(box(xa + 2.5, 67.5, y0 + 1.2, yb - 1.5,
                          -GAP - PLATE + 1.3, 1))
    # No flange below J205's pins (they reach 1.0 mm below the board),
    # up to the 1.2 mm edge ring, so no thin piece is left
    strip = strip.cut(box(PINS[5][0], x1 - 1.2, yb - 2.5, NOTCH[2] + 3,
                          -GAP, 1))
    s = s.fuse(strip)
    s = s.fuse(usb_tab(-GAP)).fuse(box(X0 + 1, x0 + 1, USB_Y[0] + 0.2,
                                       USB_Y[1] - 0.2, -GAP, -0.7))
    s = posts(s, -GAP)
    hx, hy = HOLES[1]
    s = s.cut(cyl(hx, hy, 3.4, -10, 1))
    s = s.cut(Part.makeCone(3.2, 1.5, 1.7, V(hx, -hy, -GAP - PLATE)))
    return s.removeSplitter()


def pad():
    pad = box(*PAD, -GAP, 0)
    return pad.cut(box(*PAD_CUT, -GAP - 1, 1)) if PAD_CUT else pad


def tape():
    """Polyimide tape: the plate inside the frame, except below the pad."""
    s = box(0.95, BW - 0.95, NOTCH[2] + 2, BH - 0.95, -GAP, -GAP + TAPE)
    for hx, hy in HOLES:
        s = s.cut(cyl(hx, hy, 7, -GAP - 1, 0))
    return s.cut(pad())


def plate(edges=True):
    """Aluminum plate. edges: break the sharp edges by 0.5 mm."""
    z = (-GAP - PLATE, -GAP)
    s = box(X0, PX, NOTCH[2], PY, *z)
    s = s.fuse(box(X0, NOTCH[0], Y0, NOTCH[2] + 1, *z))  # screw ear
    s = s.fuse(box(NOTCH[1], PX, TOP_R, NOTCH[2] + 1, *z))
    s = s.fuse(box(UX, X0 + 1, *TAB_Y, *z)).removeSplitter()
    # Corner: x, y, radius
    for x, y, r in ((X0, Y0, 3), (NOTCH[0], Y0, 3), (NOTCH[0], NOTCH[2], 2),
                    (NOTCH[1], NOTCH[2], 1.5), (NOTCH[1], TOP_R, 2),
                    (PX, TOP_R, 4), (PX, PY, 6), (X0, PY, 6),
                    (X0, TAB_Y[1], 3), (UX, TAB_Y[1], 5), (UX, TAB_Y[0], 5),
                    (X0, TAB_Y[0], 3)):
        e = [k for k in s.Edges if len(k.Vertexes) == 2 and all(
            abs(v.X - x) < 0.01 and abs(v.Y + y) < 0.01 for v in k.Vertexes)]
        assert len(e) == 1, (x, y)
        s = s.makeFillet(r, e)
    if edges:
        s = s.makeChamfer(0.5, [e for e in s.Edges
                                if e.BoundBox.ZLength < 0.01])
    for i, (hx, hy) in enumerate(HOLES):
        if i != 1:  # that one is in the printed frame
            s = s.cut(cyl(hx, hy, 3.4, -10, 0))
            s = s.cut(Part.makeCone(3.2, 1.5, 1.7, V(hx, -hy, z[0])))
    for x, y, _ in m2_screws():  # tapping drill for M2
        s = s.cut(cyl(x, y, 1.6, -10, 0))
    return s


# ------------------------------------------------ wire clamps, USB-C hood


def at(ax, u, v):
    """Point u along a clamp and v away from the case wall."""
    return (u, Y1 + v) if ax == "x" else (X1 + v, u)


def bar(ax, u0, u1, z0, z1, r=2.0, v=(BAR_A, BAR_B)):
    a, b = at(ax, u0, v[0]), at(ax, u1, v[1])
    k = (a[0], b[0], a[1], b[1], z0, z1)
    return rounded(*k, r) if r else box(*k)


def m2_screws():
    """x, y and length of the M2 pan-head screws, all from above."""
    s = []
    for ax, _, _, _, screws, length in CLAMPS:
        s += [(*at(ax, u, (BAR_A + BAR_B) / 2), length) for u in screws]
    return s + [(*p, 10) for p in HOOD_SCREWS]


def drill(s, top):
    """Holes for the M2 screws. The heads are below the surface and the
    tips end 0.2 mm above the bottom of the plate."""
    for x, y, n in m2_screws():
        s = s.cut(cyl(x, y, 2.3, -10, 20))
        if top:
            s = s.cut(cyl(x, y, 4.3, TIP + n, 20))
    return s


def soft_top(s, r):
    z = s.BoundBox.ZMax
    return s.makeFillet(r, [e for e in s.Edges if e.BoundBox.ZMin > z - 0.01])


def channel(ax, ua, ub, zw, d, fl=0.3):
    """Flat channel across a clamp for wires side by side, from u ua to
    ub, d high around zw. Its ends flare by fl, so no edge cuts a wire."""
    def rect(v, f):
        pts = []
        for u, z in ((ua - f, zw - d / 2 - f), (ub + f, zw - d / 2 - f),
                     (ub + f, zw + d / 2 + f), (ua - f, zw + d / 2 + f)):
            x, y = at(ax, u, v)
            pts.append(V(x, -y, z))
        return Part.makePolygon(pts + pts[:1])
    s = bar(ax, ua, ub, zw - d / 2, zw + d / 2, 0, (BAR_A - 1, BAR_B + 1))
    for face, sg in ((BAR_A, 1), (BAR_B, -1)):
        s = s.fuse(Part.makeLoft([rect(face - sg, fl), rect(face, fl),
                                  rect(face + sg * 0.8, 0)], True, True))
    return s.removeSplitter()


def clamps():
    """Lower halves, upper halves and silicone strips."""
    low, cap, rub = [], [], []
    for ax, u0, u1, parts, _, _ in CLAMPS:
        top = max(p[3] for p in parts)
        lo = bar(ax, u0, u1, -GAP, parts[0][2])
        hi = soft_top(bar(ax, u0, u1, parts[0][2], top), SOFT)
        strips = []
        for a, b, zw, _, groups, d in parts:
            if zw != parts[0][2]:  # lower step of a two-level clamp
                lo = lo.cut(bar(ax, a, b + 1, zw, 20, 0, (0, 12)))
                hi = hi.fuse(bar(ax, a + 0.2, b, zw, parts[0][2] + 1, 0)
                             .common(bar(ax, u0, b, zw, 20)))
            for uc, n in groups:
                w = n * d + 0.1
                ch = channel(ax, uc - w / 2, uc + w / 2, zw, d)
                # 1 mm silicone strip above the wires, as wide as them
                ru = bar(ax, uc - w / 2, uc + w / 2, zw, zw + 1, 0,
                         (BAR_A + 2, BAR_B - 2))
                hi = hi.cut(ru)
                lo, hi = lo.cut(ch), hi.cut(ch)
                strips.append(ru.cut(ch))
        rub += strips
        low.append(lo.removeSplitter())
        cap.append(hi.removeSplitter())
    lo, hi, ru = hood()
    return low + [lo], cap + [hi], rub + [ru]


def hood():
    """Guard over the USB-C plug; its lower end grips the cable."""
    x0, x1, y0, y1 = HOOD
    c = box(x0 + 3, x1 + 1, *HOOD_IN, -GAP - 1, HOOD_TOP)
    for d, ya, yb in ((RELIEF_D, HOOD_IN[1] - 1, GRIP_Y),
                      (CABLE_D, GRIP_Y - 1, y1 + 1)):
        c = c.fuse(Part.makeCylinder(d / 2, yb - ya,
                                     V(CABLE_X, -ya, USB_MID), V(0, -1, 0)))
    c = c.fuse(Part.makeCone(CABLE_D / 2 + 1, CABLE_D / 2, 1.5,
                             V(CABLE_X, -y1, USB_MID), V(0, 1, 0)))
    lo = rounded(x0, x1, y0, y1, -GAP, USB_MID, 2.9).cut(c)
    hi = soft_top(rounded(x0, x1, y0, y1, USB_MID, TOP, 2.9), SOFT)
    ru = box(CABLE_X - 3.4, CABLE_X + 3.4, GRIP_Y + 1, STRIP_END, USB_MID,
             USB_MID + CABLE_D / 2 + 1 - SQUEEZE).cut(c)
    return lo, hi.cut(c).cut(ru.fuse(c)), ru


def m2_models():
    """Simple M2 pan-head screws, for pictures."""
    out = []
    for x, y, n in m2_screws():
        s = cyl(x, y, 1.95, TIP, TIP + n).fuse(
            cyl(x, y, 4.0, TIP + n, TIP + n + 1.6))
        s = soft_top(s, 0.7)
        z = TIP + n + 0.8
        for a, b in ((1.1, 0.28), (0.28, 1.1)):
            s = s.cut(box(x - a, x + a, y - b, y + b, z, z + 2))
        out.append(s)
    return out


def dxf(path, shape):
    """Outline of the top face as R12 DXF (LINE, ARC, CIRCLE)."""
    f = max(shape.Faces, key=lambda k: (round(k.CenterOfMass.z, 3), k.Area))
    o = ["0", "SECTION", "2", "ENTITIES"]
    for e in f.Edges:
        a, b = (e.valueAt(p) for p in (e.FirstParameter, e.LastParameter))
        if isinstance(e.Curve, Part.Circle):
            c, r = e.Curve.Center, e.Curve.Radius
            head = ["8", "0", "10", c.x, "20", c.y, "40", r]
            if len(e.Vertexes) == 1:
                o += ["0", "CIRCLE"] + head
                continue
            m = e.valueAt((e.FirstParameter + e.LastParameter) / 2)
            g = [math.degrees(math.atan2(p.y - c.y, p.x - c.x)) % 360
                 for p in (a, m, b)]
            if (g[1] - g[0]) % 360 > (g[2] - g[0]) % 360:
                g.reverse()
            o += ["0", "ARC"] + head + ["50", g[0], "51", g[2]]
        else:
            o += ["0", "LINE", "8", "0", "10", a.x, "20", a.y, "11", b.x,
                  "21", b.y]
    o += ["0", "ENDSEC", "0", "EOF"]
    with open(path, "w") as h:
        h.write("\n".join(str(k) for k in o) + "\n")


def check(parts, low, cap):
    """Report parts that overlap, and clearance to the antenna."""
    solid = {k: parts[k] for k in ("cover", "base_frame", "plate_aluminum")}
    solid.update({"lower %d" % i: s for i, s in enumerate(low)})
    solid.update({"upper %d" % i: s for i, s in enumerate(cap)})
    n = list(solid)
    for i, a in enumerate(n):
        assert len(solid[a].Solids) == 1, a
        for b in n[i + 1:]:
            v = solid[a].common(solid[b]).Volume
            if v > 0.01:
                print("OVERLAP", a, b, "%.2f mm3" % v)
    ant = box(30.1, 48.1, 0.05, 6.05, -GAP - PLATE, -GAP)
    print("antenna to plate: %.1f mm"
          % ant.distToShape(parts["plate_aluminum"])[0])
    print("plate: %.0f g" % (parts["plate_aluminum"].Volume * 2.7e-3))


def order_files(parts, low, cap):
    """One file per part in order/, and print_parts.zip with the clamps
    grouped. plate_drawing.py adds aluminum_plate.zip."""
    d = os.path.join(OUT, "order")
    os.makedirs(d, exist_ok=True)
    prints = {"cover": parts["cover"], "cover_plain": parts["cover_plain"],
              "cover_jlc": parts["cover_jlc"],
              "base_frame": parts["base_frame"]}
    for n, a, b in zip(("clamp_bottom", "clamp_signals_5V_12V",
                        "clamp_36V", "usb_hood"), low, cap):
        prints[n + "_lower"], prints[n + "_upper"] = a, b
    for n, s in prints.items():
        s = s.copy()
        s.translate(V(0, 0, -s.BoundBox.ZMin))
        for q in (0.05, 0.04, 0.06, 0.03):
            m = MeshPart.meshFromShape(Shape=s, LinearDeflection=q,
                                       AngularDeflection=0.3)
            if m.isSolid():
                break
        m.write(os.path.join(d, n + ".stl"))
        s.exportStep(os.path.join(d, n + ".step"))
        b = s.BoundBox
        print("order: %-24s %5.1f x %5.1f x %4.1f mm %5.1f cm3 closed %s" % (
            n, b.XLength, b.YLength, b.ZLength, s.Volume / 1000, m.isSolid()))
    # One file per part costs more: services have a minimum price per file
    with zipfile.ZipFile(os.path.join(d, "print_parts.zip"), "w",
                         zipfile.ZIP_DEFLATED) as z:
        z.write(os.path.join(d, "cover.step"), "cover.step")
        for n in ("base_frame.stl", "clamps_lower.stl", "clamps_upper.stl"):
            z.write(os.path.join(OUT, n), n)
    # JLC3DP: no such minimum, so one file per part
    with zipfile.ZipFile(os.path.join(d, "jlc3dp_parts.zip"), "w",
                         zipfile.ZIP_DEFLATED) as z:
        for n in prints:
            if n not in ("cover", "cover_plain"):
                z.write(os.path.join(d, n + ".step"), n + ".step")


def save(s, path):
    """STEP and a closed STL mesh."""
    s.exportStep(path + ".step")
    for d in (0.05, 0.04, 0.06, 0.03):  # until the mesh is closed
        m = MeshPart.meshFromShape(Shape=s.copy(), LinearDeflection=d,
                                   AngularDeflection=0.3)
        if m.isSolid():
            break
    m.write(path + ".stl")
    return m.isSolid()


def main_serial():
    """SERIAL=1: the lid with J201's window, and its labels."""
    lab = labels()
    s = cover(lab)
    for name, other in (("base_frame", frame()), ("plate", plate())):
        v = s.common(other).Volume
        if v > 0.01:
            print("OVERLAP cover_serial", name, "%.2f mm3" % v)
    assert len(s.Solids) == 1, "cover_serial"
    check_pipes(s, light_pipes())
    for name, p in (("cover_serial", s), ("labels_serial", lab)):
        print(name, "valid", p.isValid(), "solids", len(p.Solids),
              "%.1f cm3" % (p.Volume / 1000), p.BoundBox)
        print("   mesh solid", save(p, OUT + name))
    d = os.path.join(OUT, "order")
    os.makedirs(d, exist_ok=True)
    p = s.copy()
    p.translate(V(0, 0, -p.BoundBox.ZMin))
    print("order: cover_serial closed", save(p, os.path.join(d, "cover_serial")))


def main():
    doc = App.newDocument("case")
    lab = labels()
    low, cap, rub = clamps()
    screws = m2_models()
    low = [drill(s, False) for s in low]
    cap = [drill(s, True) for s in cap]
    rub = [drill(s, False) for s in rub]
    for i, a in enumerate(screws):
        for b in low + cap + rub:
            assert a.common(b).Volume < 0.01, ("screw", i)
    parts = {
        "cover": cover(lab),
        # The same lid without the engraved labels: the gaps between the
        # letters are the only parts of the case thinner than MIN_WALL
        "cover_plain": cover(Part.makeCompound(
            [box(-50, -49, -50, -49, TOP - CUT, TOP)])),
        # Wider labels, for JLC3DP
        "cover_jlc": cover(labels_jlc()),
        "labels": lab,
        "base_vented": base_vented(),
        "base_frame": frame(),
        "plate_aluminum": plate(),
        "fan_model": blower(),
        "light_pipes": light_pipes(),
        "thermal_pad": pad(),
        "polyimide_tape": tape(),
        "clamps_lower": Part.makeCompound(low),
        "clamps_upper": Part.makeCompound(cap),
        "clamp_strips": Part.makeCompound(rub),
        "m2_screws": Part.makeCompound(screws),
    }
    for name, s in parts.items():
        doc.addObject("Part::Feature", name).Shape = s
        print(name, "valid", s.isValid(), "solids", len(s.Solids),
              "%.1f cm3" % (s.Volume / 1000), s.BoundBox)
        s.exportStep(OUT + name + ".step")
        for d in (0.05, 0.04, 0.06, 0.03):  # until the mesh is closed
            m = MeshPart.meshFromShape(Shape=s.copy(), LinearDeflection=d,
                                       AngularDeflection=0.3)
            if m.isSolid():
                break
        m.write(OUT + name + ".stl")
        print("   mesh solid", m.isSolid())
    dxf(OUT + "plate_aluminum.dxf", plate(False))
    check(parts, low, cap)
    check_pipes(parts["cover"], parts["light_pipes"])
    assert len(parts["cover_jlc"].Solids) == 1, "cover_jlc"
    order_files(parts, low, cap)
    doc.recompute()
    doc.saveAs(OUT + "case.FCStd")


if SERIAL:
    main_serial()
else:
    main()
