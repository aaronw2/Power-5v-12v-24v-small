"""Plot a thermal_model.py result.

Usage: thermal_plot.py in.npz board.kicad_pcb out.png title cooling loads
"""
import numpy as np, matplotlib, pcbnew, sys, textwrap

matplotlib.use('Agg')
import matplotlib.pyplot as plt, matplotlib.patheffects as pe
from matplotlib.colors import LinearSegmentedColormap

d = np.load(sys.argv[1])
dT = d['dT']
ext = d['ext']
amb = 25.0
T = dT + amb
# One fixed scale for every map, so a colour is the same temperature on
# all of them: blue near ambient, yellow where it is warm to the touch,
# orange, then red where it can burn. Hotter than T_MAX: darkest red.
T_MIN, T_MAX = 25.0, 125.0
stops = [(25, '#2c4f9e'), (33, '#5b9bd5'), (39, '#bfe3ef'), (45, '#fee08b'),
         (60, '#fdae61'),
         (80, '#e8452c'), (100, '#b2182b'), (125, '#67001f')]
cm = LinearSegmentedColormap.from_list(
    'temp', [((t - T_MIN) / (T_MAX - T_MIN), c) for t, c in stops])
cm.set_bad('white')
cm.set_over('#3d0010')
b = pcbnew.LoadBoard(sys.argv[2])
mm = pcbnew.ToMM
INK, MUTED = '#1f1f1f', '#6b6b6b'
fig, ax = plt.subplots(figsize=(8.0, 8.6))
fig.patch.set_facecolor('white')
im = ax.imshow(T,
               extent=[ext[0], ext[1], ext[3], ext[2]],
               cmap=cm,
               interpolation='bilinear',
               vmin=T_MIN,
               vmax=T_MAX)
for f in b.GetFootprints():
    c = f.GetCourtyard(pcbnew.F_CrtYd)
    for i in range(c.OutlineCount()):
        o = c.Outline(i)
        p = np.array([(mm(o.CPoint(k).x), mm(o.CPoint(k).y))
                      for k in range(o.PointCount())])
        if len(p):
            ax.fill(p[:, 0],
                    p[:, 1],
                    fill=False,
                    ec=INK,
                    lw=0.4,
                    alpha=0.3)
ol = pcbnew.SHAPE_POLY_SET()
b.GetBoardPolygonOutlines(ol, True)
o = ol.Outline(0)
p = np.array([(mm(o.CPoint(k).x), mm(o.CPoint(k).y))
              for k in range(o.PointCount())] +
             [(mm(o.CPoint(0).x), mm(o.CPoint(0).y))])
ax.plot(p[:, 0], p[:, 1], color=INK, lw=1)
if 'flow' in d.files and float(d['flow']) > 0:  # the blower's air stream
    s = d['stream']
    ax.fill(s[:, 0], s[:, 1], fill=False, ec=INK, lw=1, ls=(0, (4, 3)))
    ax.annotate('', xy=(s[2, 0] - 2, s[2, 1] - 2.2),
                xytext=(s[3, 0] + 2, s[3, 1] - 2.0),
                arrowprops=dict(arrowstyle='-|>', color=INK, lw=1.2,
                                alpha=0.6))
    t = ax.text(s[0, 0] + 1, s[0, 1] + 1.5,
                'blower air, %.2f CFM' % float(d['flow']),
                fontsize=7.5, color=INK, va='top')
    t.set_path_effects([pe.withStroke(linewidth=2.5, foreground='white')])


def tat(x, y):
    j = int((x - ext[0]) / (ext[1] - ext[0]) * T.shape[1])
    i = int((y - ext[2]) / (ext[3] - ext[2]) * T.shape[0])
    return T[i, j]


labels = {
    'U601': '5 V converter',
    'L601': None,
    'U401': '36 V boost',
    'Q401': None,
    'Q405': '36 V MOSFET',
    'L401': None,
    'U301': '12 V converter',
    'L301': None,
    'U201': 'ESP32-S3',
    'U101': 'USB power switch',
    'R609': None,
    'U501': 'Fan and motor drivers',
    'U502': None,
    'J101': 'USB-C'
}
for ref, name in labels.items():
    if not name: continue
    f = b.FindFootprintByReference(ref)
    x, y = mm(f.GetPosition().x), mm(f.GetPosition().y)
    t = ax.text(x,
                y,
                '%s\n%s  %.0f °C / %.0f °F' %
                (name, ref, tat(x, y), tat(x, y) * 9 / 5 + 32),
                ha='center',
                va='center',
                fontsize=7.5,
                color=INK)
    t.set_path_effects([pe.withStroke(linewidth=2.5, foreground='white')])
ax.set_xlim(ext[0] - 1, ext[1] + 1)
ax.set_ylim(ext[3] + 1, ext[2] - 1)
ax.set_aspect('equal')
ax.axis('off')
cb = fig.colorbar(im, ax=ax, fraction=0.04, pad=0.16, extend='max',
                  ticks=np.arange(T_MIN, T_MAX + 1, 10))
cb.set_label('Board temperature, °C', color=INK, fontsize=9)
cb.ax.tick_params(labelsize=8, colors=MUTED)
cb.outline.set_visible(False)
fa = cb.ax.secondary_yaxis('left',
                           functions=(lambda c: c * 9 / 5 + 32, lambda f:
                                      (f - 32) * 5 / 9))
fa.set_ylabel('Board temperature, °F', color=INK, fontsize=9)
fa.tick_params(labelsize=8, colors=MUTED)
# The description wraps to as many lines as it needs; the title sits above
# it (with wrap=True, a third line ran into the title)
desc = textwrap.fill(
    'ESTIMATED from a simplified model, not measured. '
    '25 °C (77 °F) ambient, %s. Loads: %s' % (sys.argv[5], sys.argv[6]),
    118)
ax.text(0, 1.01, desc, transform=ax.transAxes, fontsize=7, color=MUTED,
        va='bottom')
ax.set_title(sys.argv[4], fontsize=11, color=INK, loc='left',
             pad=8 + 9 * (desc.count('\n') + 1))
fig.savefig(sys.argv[3], dpi=150, bbox_inches='tight')
