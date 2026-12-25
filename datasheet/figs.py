"""Crop the board renders; draw the locator and block diagram.

Usage: figs.py <build dir>   (run by build.sh)
"""
import sys
from PIL import Image
import numpy as np, matplotlib

matplotlib.use('Agg')
import matplotlib.pyplot as plt, matplotlib.patches as mp

sys.path.insert(0, '/usr/lib/kicad/lib/python3/dist-packages')
import pcbnew

D = sys.argv[1].rstrip('/') + '/'
top = Image.open(D + 'top.png').convert('RGBA')
bg = Image.new('RGBA', top.size, 'white')
topw = Image.alpha_composite(bg, top).convert('RGB')
# Board edges in the top render, found from the picture: the columns and
# rows where most pixels are opaque are the board; parts that overhang
# the edge (J101, the side-entry headers) cover only a few.
BW, BH = 76.2, 88.0  # board, mm
_a = np.array(top)[:, :, 3] > 128
_cols = np.where(_a.sum(axis=0) > 0.6 * _a.sum(axis=0).max())[0]
_rows = np.where(_a.sum(axis=1) > 0.6 * _a.sum(axis=1).max())[0]
OX, OY = int(_cols[0]), int(_rows[0])
S = (_cols[-1] - _cols[0] + 1) / BW
print('board in top.png: x %d-%d, y %d-%d px, %.2f px/mm, aspect %.3f '
      '(board %.3f)' % (_cols[0], _cols[-1], _rows[0], _rows[-1], S,
                        (_rows[-1] - _rows[0] + 1) / (_cols[-1] - _cols[0] + 1),
                        BH / BW))


def crop(name, x0, y0, x1, y1, w=1400):
    im = topw.crop((int(OX + x0 * S), int(OY + y0 * S), int(OX + x1 * S),
                    int(OY + y1 * S)))
    if im.width > w:
        im = im.resize((w, int(im.height * w / im.width)), Image.LANCZOS)
    im.save(D + f'crop_{name}.png')


# Crop areas in mm from the top-left corner: x0, y0, x1, y1
crop('usb', 0, 3, 31, 36)  # J101, SW101, U101, U102, U202
crop('esp32', 14, 0, BW, 36)  # U201, U204, J201-J205
crop('3v3', 12, 31, 34, 44)  # U203, L201
crop('5v', 31, 27, 62, 44)  # U601, L601, R609, C610
crop('12v', 26, 41, 68, 66)  # U301, L301, R313, U302, U209
crop('36v', 35, 53, BW, 81)  # U401, Q401, Q405, L401, R402
crop('drv', 0, 54, 32, 80)  # U501, U502, J602
crop('bottom', 0, 74, BW, BH)
crop('top', 0, 0, BW, BH, 1500)
Image.alpha_composite(
    Image.new('RGBA',
              Image.open(D + 'bottom.png').size, 'white'),
    Image.open(D + 'bottom.png').convert('RGBA')).convert('RGB').resize(
        (1300,
         int(1300 * Image.open(D + 'bottom.png').height /
             Image.open(D + 'bottom.png').width))).save(D + 'bottom_w.png')
Image.alpha_composite(
    Image.new('RGBA',
              Image.open(D + 'iso.png').size, 'white'),
    Image.open(D + 'iso.png').convert('RGBA')).convert('RGB').save(D +
                                                                   'iso_w.png')
# connector locator
b = pcbnew.LoadBoard(D + 'board.kicad_pcb')
mm = pcbnew.ToMM
INK, MUT = '#1f1f1f', '#6b6b6b'
fig, ax = plt.subplots(figsize=(7.4, 7.6))
ol = pcbnew.SHAPE_POLY_SET()
b.GetBoardPolygonOutlines(ol, True)
o = ol.Outline(0)
p = np.array([(mm(o.CPoint(k).x) - 100, mm(o.CPoint(k).y) - 40)
              for k in range(o.PointCount())])
ax.add_patch(mp.Polygon(p, closed=True, fc='#eef3ea', ec=INK, lw=1.2))
col = {
    'J1': '#2a6fdb',
    'J2': '#2a6fdb',
    'J3': '#c0392b',
    'J4': '#c0392b',
    'J5': '#8e44ad',
    'J6': '#c0392b'
}
for f in b.GetFootprints():
    r = f.GetReference()
    if r.startswith('H'):
        c = f.GetPosition()
        ax.add_patch(
            mp.Circle((mm(c.x) - 100, mm(c.y) - 40),
                      1.6,
                      fc='white',
                      ec=INK,
                      lw=0.8))
        continue
    if not (r.startswith('J') or r.startswith('SW')) or r in ('JP101', 'JP102'):
        continue
    bb = f.GetCourtyard(pcbnew.F_CrtYd).BBox() if f.GetCourtyard(
        pcbnew.F_CrtYd).OutlineCount() else f.GetBoundingBox(False)
    x0, y0, x1, y1 = mm(bb.GetLeft()) - 100, mm(bb.GetTop()) - 40, mm(
        bb.GetRight()) - 100, mm(bb.GetBottom()) - 40
    c = '#2a6fdb' if r == 'J602' else col.get(
        r[:2], '#555555') if r.startswith('J') else '#e67e22'
    ax.add_patch(
        mp.Rectangle((x0, y0), x1 - x0, y1 - y0, fc=c, alpha=0.18, ec=c, lw=1))
    for pd in f.Pads():
        q = pd.GetPosition()
        n = pd.GetNumber()
        if n in ('1', 'A1') and r.startswith('J'):
            ax.plot(mm(q.x) - 100, mm(q.y) - 40, 's', ms=4, color=c)
    lbl = {
        'J101': 'J101 USB-C',
        'J201': 'J201 serial',
        'J202': 'J202 I²C',
        'J203': 'J203 eye LEDs',
        'J204': 'J204 5 V I/O',
        'J205': 'J205 inputs',
        'J601': 'J601 +5V',
        'J602': 'J602 blower',
        'J301': 'J301 +12V',
        'J401': 'J401 +36V',
        'SW101': 'SW101 PD DIP',
        'SW201': 'SW201\nRESET',
        'SW202': 'SW202\nBOOT'
    }.get(r, r)
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    if r.startswith('J5'):
        ax.text(cx,
                y1 + 1.2,
                r,
                ha='center',
                va='top',
                fontsize=6.5,
                color=INK,
                rotation=90)
    elif r in ('J205', 'J203', 'J202'):  # right edge: label outside
        ax.text(BW + 1.0, cy, lbl, ha='left', va='center', fontsize=7,
                color=INK)
    elif r in ('SW101', 'J204', 'JP501', 'JP502'):
        ax.text(cx,
                y0 - 0.6,
                lbl,
                ha='center',
                va='bottom',
                fontsize=7,
                color=INK)
    elif r in ('J601', 'J301', 'J401'):
        ax.text(x0 - 0.8,
                cy,
                lbl,
                ha='right',
                va='center',
                fontsize=7,
                color=INK)
    elif False:  # was SW201/SW202 to the right; now below them
        ax.text(x1 + 0.8,
                cy,
                lbl,
                ha='left',
                va='center',
                fontsize=6.5,
                color=INK)
    else:
        ax.text(cx, y1 + 0.6, lbl, ha='center', va='top', fontsize=7, color=INK)
ax.text(22.5, BH + 9.7, '12 V fans (VM1)', ha='center', fontsize=7.5, color=INK)
ax.text(52, BH + 9.7, '36 V motors (VM2)', ha='center', fontsize=7.5, color=INK)
ax.plot([9, 36], [BH + 6.7, BH + 6.7], color=INK, lw=0.8)
ax.plot([38.5, 65.5], [BH + 6.7, BH + 6.7], color=INK, lw=0.8)
ax.plot([], [], 's', color=INK, ms=4, label='pin 1')
ax.legend(loc='upper center',
          bbox_to_anchor=(0.5, -0.06),
          frameon=False,
          fontsize=7.5)
ax.set_xlim(-4, 95)  # room for the right-edge labels
ax.set_ylim(BH + 12, -3)
ax.set_aspect('equal')
ax.set_xticks(range(0, 81, 10))
ax.set_yticks(range(0, int(BH) + 1, 10))
ax.tick_params(labelsize=7, colors=MUT)
ax.set_xlabel('mm from left edge', fontsize=8, color=MUT)
ax.set_ylabel('mm from top edge', fontsize=8, color=MUT)
TO_IN = (lambda v: v / 25.4, lambda v: v * 25.4)
for sec, label in ((ax.secondary_xaxis('top', functions=TO_IN), 'left'),
                   (ax.secondary_yaxis('right', functions=TO_IN), 'top')):
    put = sec.set_xlabel if label == 'left' else sec.set_ylabel
    put(f'inches from {label} edge', fontsize=8, color=MUT)
    sec.set_ticks(range(0, 4))
    sec.tick_params(labelsize=7, colors=MUT)
    for side in sec.spines.values():
        side.set_visible(False)
for s in ax.spines.values():
    s.set_visible(False)
ax.grid(color='#dddddd', lw=0.4)
fig.savefig(D + 'locator.png', dpi=170, bbox_inches='tight')
plt.close(fig)

# Pinout of every connector, in the orientation seen on the board
BLUE, RED, PURPLE = '#2a6fdb', '#c0392b', '#8e44ad'
fig, ax = plt.subplots(figsize=(7.4, 8.2))


def pin(x, y, n, c):
    if n == 1:
        ax.add_patch(mp.Rectangle((x - 1.1, y - 1.1), 2.2, 2.2, fc=c, ec=c))
    else:
        ax.add_patch(mp.Circle((x, y), 1.2, fc='white', ec=c, lw=1))
    ax.text(x, y, str(n), ha='center', va='center_baseline', fontsize=6,
            color='white' if n == 1 else INK)


def column(x, y, ref, title, pins, c, up=False):
    """Vertical connector. up: pin 1 is at the bottom."""
    k = len(pins)
    ax.add_patch(mp.Rectangle((x - 2, y - 2), 4, 3.2 * (k - 1) + 4,
                              fc=c, alpha=0.15, ec=c, lw=1))
    ax.text(x - 2, y - 5, ref, fontsize=8, weight='bold', color=INK)
    ax.text(x - 2, y - 2.7, title, fontsize=6.5, color=MUT)
    for i, t in enumerate(pins):
        yy = y + 3.2 * (k - 1 - i if up else i)
        pin(x, yy, i + 1, c)
        ax.text(x + 3, yy, t, va='center', fontsize=6.5, color=INK)


column(4, 7, 'J205', 'Analog / buttons', [
    '+3V3 out', 'IO3  input 1', 'IO4  input 2', 'IO5  input 3',
    'IO6  input 4', 'GND  buttons'], BLUE)
column(29, 7, 'J204', '5 V I/O', [
    '+5V out', 'IO41  5 V I/O 1', 'IO42  5 V I/O 2', 'IO39  5 V I/O 3',
    'IO40  5 V I/O 4', 'GND'], BLUE)
column(54, 7, 'J202', 'I²C sensors', [
    '+5V out (F201)', '+3V3 out', '~INT2 interrupt in', 'SCL  clock',
    'SDA  data', 'GND'], BLUE)
column(80, 7, 'J203', 'Eye LEDs', ['Data out (5 V)', '+5V (F201)', 'GND'], BLUE)

# J201 lies flat, pin 1 on the left
ax.add_patch(mp.Rectangle((2, 39), 34, 4, fc=BLUE, alpha=0.15, ec=BLUE, lw=1))
ax.text(2, 35.8, 'J201', fontsize=8, weight='bold', color=INK)
ax.text(2, 38.2, 'Serial, 3.3 V', fontsize=6.5, color=MUT)
for i, t in enumerate(['DTR\nin', 'RTS\nin', 'TXD0\nin', 'RXD0\nout', 'GND',
                       '+5V\nout']):
    pin(4 + 6 * i, 41, i + 1, BLUE)
    ax.text(4 + 6 * i, 44, t, ha='center', va='top', fontsize=6, color=INK)
column(48, 41, 'J601', '5 V output', ['+5V', 'GND'], RED, up=True)
column(65, 41, 'J301', '12 V output', ['+12V', 'GND'], RED, up=True)
column(82, 41, 'J401', '36 V output', ['+36V', 'GND'], RED, up=True)

# J602 drawn in a row, pin 1 on the left (on the board pin 1 is the
# lowest of the column at the left edge)
ax.add_patch(mp.Rectangle((2, 56), 22, 4, fc=BLUE, alpha=0.15, ec=BLUE, lw=1))
ax.text(2, 52.8, 'J602', fontsize=8, weight='bold', color=INK)
ax.text(2, 55.2, '5 V case blower, JST SUR 0.8 mm (Delta KDB0305HA3-00 '
        'wire colors)', fontsize=6.5, color=MUT)
for i, t in enumerate(['+5V\nred', 'GND\nblack', 'Tach\nblue',
                       'PWM\nyellow']):
    pin(4 + 6 * i, 58, i + 1, BLUE)
    ax.text(4 + 6 * i, 61, t, ha='center', va='top', fontsize=6, color=INK)

DY = 17  # offset of the J501-J508 group
ax.text(2, 54 + DY, 'J501–J508', fontsize=8, weight='bold', color=INK)
ax.text(2, 56.3 + DY, 'Switched outputs, in board order from left to right',
        fontsize=6.5, color=MUT)
for i, ref in enumerate(['J504', 'J503', 'J502', 'J501', 'J508', 'J507',
                         'J506', 'J505']):
    x = 2 + 12.3 * i
    fan = i < 4
    ax.add_patch(mp.Rectangle((x, 60 + DY), 10, 4, fc=PURPLE, alpha=0.15,
                              ec=PURPLE, lw=1))
    ax.text(x + 5, 59.4 + DY, ref, ha='center', fontsize=7, weight='bold',
            color=INK)
    pin(x + 2.4, 62 + DY, 1, PURPLE)
    pin(x + 7.6, 62 + DY, 2, PURPLE)
    ax.text(x + 2.4, 65 + DY, '+12V' if fan else '+36V', ha='center', va='top',
            fontsize=6, color=INK)
    ax.text(x + 7.6, 65 + DY, f'OUT{4 - i % 4}', ha='center', va='top',
            fontsize=6, color=INK)
for x, t in ((2, '12 V fans: pin 1 to fan +, pin 2 to fan −'),
             (51.2, '36 V motors: pin 1 to motor +, pin 2 to motor −')):
    ax.plot([x, x + 46.9], [68.6 + DY, 68.6 + DY], color=INK, lw=0.8)
    ax.text(x + 23.4, 69.4 + DY, t, ha='center', va='top', fontsize=6.5, color=INK)
ax.set_xlim(0, 101)
ax.set_ylim(72 + DY, 0)
ax.set_aspect('equal')
ax.axis('off')
fig.savefig(D + 'pinout.png', dpi=200, bbox_inches='tight')
plt.close(fig)

# block diagram
fig, ax = plt.subplots(figsize=(7.4, 4.4))
ax.set_xlim(0, 100)
ax.set_ylim(2, 62)
ax.axis('off')


def box(x, y, w, h, t, c='#e8f0fb', ec='#2a6fdb'):
    ax.add_patch(
        mp.FancyBboxPatch((x, y),
                          w,
                          h,
                          boxstyle='round,pad=0.4,rounding_size=1.2',
                          fc=c,
                          ec=ec,
                          lw=1))
    ax.text(x + w / 2,
            y + h / 2,
            t,
            ha='center',
            va='center',
            fontsize=7,
            color=INK)


def arr(x0, y0, x1, y1, t=None, tx=0, ty=1.2):
    ax.annotate('',
                xy=(x1, y1),
                xytext=(x0, y0),
                arrowprops=dict(arrowstyle='->', color=INK, lw=0.9))
    if t:
        ax.text((x0 + x1) / 2 + tx, (y0 + y1) / 2 + ty,
                t,
                ha='center',
                fontsize=6.3,
                color=MUT)


G = ('#fdf1e3', '#e67e22')
P = ('#eaf6ec', '#27ae60')
V = ('#f4ecf8', '#8e44ad')
box(1, 40, 12, 10, 'USB-C\nJ101\n5–20 V', *G)
box(18, 50, 16, 9, 'CYPD3177\nPD sink\n(SW101 DIP)', *G)
box(18, 31, 16, 9, 'NX20P5090\n5 A VBUS switch\nOVLO 23 V', *G)
box(18, 6, 16, 9, 'TPS54202\n3.3 V buck\n(ESP32, logic)', *P)
box(41, 50, 15, 9, 'ESP32-S3\nWROOM-1-N16R8\n(+3.3 V)')
box(41, 33, 15, 8, 'TPS552892-Q1\n+5 V, ≤3.85 A', *P)
box(41, 21, 15, 8, 'TPS55289-Q1\n+12 V (I²C), ≤2 A', *P)
box(41, 9, 15, 8, 'LM51261A\n+36 V boost\n≤3 A input', *P)
box(66, 21, 16, 8, 'DRV81646 U501\n4 low-side switches', *V)
box(66, 9, 16, 8, 'DRV81646 U502\n4 low-side switches', *V)
box(86, 21, 13, 8, 'J501–J504\n12 V fans', *V)
box(86, 9, 13, 8, 'J505–J508\n36 V motors', *V)
box(66, 33, 33, 8, 'J601 +5V out; J201–J204 (+5V pins)\nJ602 5 V case fan')
box(
    66, 49, 33, 11,
    'I²C: CYPD3177 0x08, INA3221 0x40,\n'
    'TMP102 0x48, LM51261A 0x60,\n'
    'TPS55289 0x74, J202 sensors\nSPI: DRV81646 chain'
)
arr(13, 47, 18, 54.5, 'CC', tx=-1, ty=1.5)
arr(13, 45, 18, 35.5, 'VUSB', tx=2.5, ty=-1.5)
arr(13, 42, 18, 10.5, 'VUSB', tx=-3, ty=-4)
arr(26, 50, 26, 40, 'enable', tx=4, ty=0)
ax.plot([37, 37], [13, 37], color=INK, lw=0.9)
ax.plot([34, 37], [35.5, 35.5], color=INK, lw=0.9)
ax.text(35.5, 38, 'VBUS', ha='center', fontsize=6.3, color=MUT)
arr(37, 37, 41, 37)
arr(37, 25, 41, 25)
arr(37, 13, 41, 13)
arr(56, 54.5, 66, 54.5)
arr(56, 37, 66, 37)
arr(56, 25, 66, 25, 'VM1, J301', ty=1.3)
arr(56, 13, 66, 13, 'VM2, J401', ty=1.3)
arr(82, 25, 86, 25)
arr(82, 13, 86, 13)
fig.savefig(D + 'block.png', dpi=190, bbox_inches='tight')
print('ok')
