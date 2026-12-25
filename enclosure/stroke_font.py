"""Single-line capitals for engraving: every stroke is drawn by a round pen
of one width, so no stroke is thinner than the pen. Print services ask for
engraved text at least 0.5 mm wide and 0.5 mm deep.

Glyphs are polylines in units of the cap height (x right, y up, baseline
at 0). layout() turns a string into polylines in mm; outline() into the
area to engrave (shapely). Used by make_case.py and by
check_labels_raster.py.
"""
import math

from shapely.geometry import LineString, Point
from shapely.ops import unary_union

PEN = 0.55  # stroke width, mm
SPACING = 0.65  # clear gap between letters, mm


def arc(cx, cy, rx, ry, a0, a1, n=None):
    n = n or max(4, int(abs(a1 - a0) / 15))
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / n)),
             cy + ry * math.sin(math.radians(a0 + (a1 - a0) * i / n)))
            for i in range(n + 1)]


def _p(w):  # P, and the top of R
    return [(0, 0), (0, 1), (w - 0.27, 1)] + \
        arc(w - 0.27, 0.72, 0.27, 0.28, 90, -90)[1:] + [(0, 0.44)]


# width, polylines
GLYPHS = {
    " ": (0.45, []),
    "-": (0.45, [[(0.03, 0.5), (0.42, 0.5)]]),
    "+": (0.6, [[(0, 0.5), (0.6, 0.5)], [(0.3, 0.2), (0.3, 0.8)]]),
    "/": (0.5, [[(0, 0), (0.5, 1)]]),
    "A": (0.74, [[(0, 0), (0.37, 1), (0.74, 0)], [(0.1, 0.27), (0.64, 0.27)]]),
    "B": (0.57, [[(0, 0.5), (0, 1), (0.3, 1)] +
                 arc(0.3, 0.75, 0.24, 0.25, 90, -90)[1:] + [(0, 0.5)],
                 [(0, 0.5), (0.31, 0.5)] +
                 arc(0.31, 0.25, 0.26, 0.25, 90, -90)[1:] + [(0, 0), (0, 0.5)]]),
    "C": (0.58, [arc(0.32, 0.5, 0.32, 0.5, 42, 318)]),
    "D": (0.6, [[(0.2, 0), (0, 0), (0, 1), (0.2, 1)] +
                arc(0.2, 0.5, 0.4, 0.5, 90, -90)[1:]]),
    "E": (0.5, [[(0.5, 1), (0, 1), (0, 0), (0.5, 0)], [(0, 0.5), (0.42, 0.5)]]),
    "F": (0.5, [[(0.5, 1), (0, 1), (0, 0)], [(0, 0.5), (0.42, 0.5)]]),
    # G: its counter is under 0.5 mm at 2.8 mm (not used on the lid)
    "G": (0.64, [arc(0.32, 0.5, 0.32, 0.5, 62, 360) + [(0.64, 0.42),
                                                        (0.36, 0.42)]]),
    "H": (0.58, [[(0, 0), (0, 1)], [(0.58, 0), (0.58, 1)],
                 [(0, 0.5), (0.58, 0.5)]]),
    "I": (0.0, [[(0, 0), (0, 1)]]),
    "J": (0.46, [[(0.46, 1), (0.46, 0.27)] +
                 arc(0.23, 0.27, 0.23, 0.27, 0, -180)[1:]]),
    "K": (0.58, [[(0, 0), (0, 1)], [(0.58, 1), (0, 0.38)],
                 [(0.2, 0.58), (0.58, 0)]]),
    "L": (0.46, [[(0, 1), (0, 0), (0.46, 0)]]),
    "M": (0.9, [[(0, 0), (0, 1), (0.45, 0.38), (0.9, 1), (0.9, 0)]]),
    "N": (0.66, [[(0, 0), (0, 1), (0.66, 0), (0.66, 1)]]),
    "O": (0.66, [arc(0.33, 0.5, 0.33, 0.5, 0, 360, 28)]),
    "P": (0.55, [_p(0.55)]),
    "Q": (0.66, [arc(0.33, 0.5, 0.33, 0.5, 0, 360, 28),
                 [(0.4, 0.22), (0.68, -0.06)]]),
    "R": (0.57, [_p(0.55), [(0.26, 0.44), (0.57, 0)]]),
    "S": (0.58, [arc(0.29, 0.75, 0.28, 0.25, 58, 270)[:-1] +
                 arc(0.29, 0.25, 0.29, 0.25, 90, -122)]),
    "T": (0.58, [[(0, 1), (0.58, 1)], [(0.29, 1), (0.29, 0)]]),
    "U": (0.58, [[(0, 1), (0, 0.3)] + arc(0.29, 0.3, 0.29, 0.3, 180, 360)[1:] +
                 [(0.58, 1)]]),
    "V": (0.64, [[(0, 1), (0.32, 0), (0.64, 1)]]),
    "W": (0.9, [[(0, 1), (0.21, 0), (0.45, 0.72), (0.69, 0), (0.9, 1)]]),
    "X": (0.62, [[(0, 0), (0.62, 1)], [(0, 1), (0.62, 0)]]),
    "Y": (0.64, [[(0, 1), (0.32, 0.48), (0.64, 1)], [(0.32, 0.48), (0.32, 0)]]),
    "Z": (0.56, [[(0, 1), (0.56, 1), (0, 0), (0.56, 0)]]),
    "0": (0.56, [arc(0.28, 0.5, 0.28, 0.5, 0, 360, 28)]),
    "1": (0.34, [[(0, 0.78), (0.34, 1), (0.34, 0)]]),
    "2": (0.56, [arc(0.28, 0.72, 0.27, 0.28, 165, -35) + [(0, 0), (0.56, 0)]]),
    "3": (0.56, [arc(0.27, 0.76, 0.25, 0.24, 135, -60) +
                 arc(0.27, 0.26, 0.29, 0.26, 60, -150)]),
    "4": (0.64, [[(0.38, 1), (0, 0.3), (0.64, 0.3)], [(0.48, 0.66), (0.48, 0)]]),
    "5": (0.56, [[(0.52, 1), (0.06, 1), (0.03, 0.52)] +
                 arc(0.26, 0.26, 0.3, 0.26, 110, -110)]),
    "6": (0.56, [arc(0.28, 0.3, 0.28, 0.3, 0, 360, 24),
                 [(0.47, 1), (0.13, 0.66), (0.01, 0.36)]]),
    "7": (0.56, [[(0, 1), (0.56, 1), (0.18, 0)]]),
    "8": (0.56, [arc(0.28, 0.74, 0.25, 0.26, -90, 270, 24),
                 arc(0.28, 0.24, 0.28, 0.24, 90, 450, 24)]),
    "9": (0.56, [arc(0.28, 0.7, 0.28, 0.3, 0, 360, 24),
                 [(0.09, 0), (0.43, 0.34), (0.55, 0.64)]]),
}


def width(s, cap, pen=PEN, spacing=SPACING):
    """Outer width of s in mm, pen included."""
    k = cap - pen
    return sum(GLYPHS[c][0] * k for c in s) + (len(s) - 1) * \
        (pen + spacing) + pen


def layout(s, cap, pen=PEN, spacing=SPACING):
    """Polylines in mm for s with capitals cap mm tall, pen included.
    Starts at x = 0 (the outer edge of the first stroke), baseline's outer
    edge at y = 0 (y up)."""
    k = cap - pen
    r = pen / 2
    x, out = r, []
    for c in s.upper():
        if c not in GLYPHS:
            raise KeyError("stroke_font has no glyph for %r" % c)
        w, lines = GLYPHS[c]
        out += [[(x + px * k, r + py * k) for px, py in ln] for ln in lines]
        x += w * k + pen + spacing
    return out


def outline(s, cap, ridge=0.5, pen=PEN, spacing=SPACING):
    """Area to engrave, a shapely (Multi)Polygon in mm, y up. Gaps narrower
    than ridge (the sharp inside corners) are filled: the area grows by
    ridge / 2 and shrinks back."""
    r = pen / 2
    parts = [LineString(ln).buffer(r, quad_segs=16) if len(ln) > 1
             else Point(ln[0]).buffer(r, quad_segs=16)
             for ln in layout(s, cap, pen, spacing)]
    a = unary_union(parts)
    a = a.buffer(ridge / 2, quad_segs=16).buffer(-ridge / 2, quad_segs=16)
    # Fewer points (each is an edge in the STEP file): within 5 um
    return a.simplify(0.005)
