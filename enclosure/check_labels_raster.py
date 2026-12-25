"""Check the engraved labels against the print services' 0.5 mm rule.
Run: python3 check_labels_raster.py [preview.png]

Each label is drawn at 40 pixels per mm. A morphological opening with a
0.5 mm disc removes any stroke narrower than 0.5 mm; the same on the
background finds ridges of lid between strokes that are narrower than
0.5 mm. The area drawn is the one make_case.py engraves
(stroke_font.outline). The disc is one pixel smaller than
0.5 mm, so that the jagged edges of the drawing don't count.
"""
import sys

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

from stroke_font import outline, width

PX = 40
RULE = 0.5
# Text and cap height of every engraved label (as in make_case.py)
LABELS = [("USB-C", 2.8), ("PD", 2.8), ("SETUP", 2.8), ("POWER", 3.2),
          ("5V  12V  36V", 2.9), ("5V I/O", 2.8), ("FANS 12V", 2.8),
          ("MOTORS 36V", 2.8), ("1234", 3.2), ("5V", 2.8), ("12V", 2.8),
          ("36V", 2.8)]


def draw(s, cap):
    """The engraved area of make_case.py, as pixels."""
    w, m = width(s, cap), 1.0
    im = Image.new("L", (int((w + 2 * m) * PX), int((cap + 2 * m) * PX)), 0)
    d = ImageDraw.Draw(im)
    g = outline(s, cap, RULE)
    for poly in getattr(g, "geoms", [g]):
        pix = [[((x + m) * PX, im.height - (y + m) * PX) for x, y in ring.coords]
               for ring in [poly.exterior] + list(poly.interiors)]
        d.polygon(pix[0], fill=255)
        for h in pix[1:]:
            d.polygon(h, fill=0)
    return np.array(im) > 127


def disc(d):
    r = d * PX / 2
    y, x = np.ogrid[-int(r) - 1:int(r) + 2, -int(r) - 1:int(r) + 2]
    return x * x + y * y <= r * r


def thin(mask):
    r = (RULE * PX - 1) / 2
    y, x = np.ogrid[-int(r) - 1:int(r) + 2, -int(r) - 1:int(r) + 2]
    o = ndimage.binary_opening(mask, structure=x * x + y * y <= r * r)
    return mask & ~o


def main():
    bad, rows = False, []
    for s, cap in LABELS:
        a = draw(s, cap)
        ts = thin(a).sum() / a.sum()
        tg = thin(~a)[PX // 2:-PX // 2, PX // 2:-PX // 2].sum() / a.sum()
        # Strokes can't be thinner than the pen (0.55 mm): what is left is
        # pixel noise at joints, as on a straight line drawn the same way
        ok = ts < 0.01 and tg < 0.005
        bad |= not ok
        print("%-14s cap %.1f  width %5.1f mm  thin strokes %4.1f %%  "
              "thin ridges %4.1f %%  %s" % (s, cap, width(s, cap), ts * 100,
                                            tg * 100, "ok" if ok else "FAIL"))
        rows.append(a)
    if len(sys.argv) > 1:
        w = max(r.shape[1] for r in rows)
        img = np.vstack([np.pad(r, ((0, 0), (0, w - r.shape[1]))) for r in rows])
        Image.fromarray((~img * 255).astype(np.uint8)).save(sys.argv[1])
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
