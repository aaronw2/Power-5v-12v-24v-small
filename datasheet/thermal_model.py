"""Steady-state board temperature estimate.

Usage: thermal_model.py board.kicad_pcb out.npz h loads.json [h_plate
       [cfm [fan_w]]]
h is W/m2K per face; the board zones must already be filled. With
h_plate, the board sits 1.8 mm above the 2 mm aluminum plate of the 3D
printed case (enclosure/), with a 3 W/mK gap pad in the middle and air
around it. h then applies to the top of the board, and h_plate to the
plate's exposed faces. There is no metal below the ESP32 antenna.
With cfm (> 0), the case blower runs: see BLOWER below.
"""
# Rough steady-state board thermal model: lumped-thickness plate,
# in-plane conduction from
# rasterized copper on each layer + FR4, convection+radiation from both faces.
import pcbnew, sys, numpy as np, json
from PIL import Image, ImageDraw
import scipy.sparse as sp, scipy.sparse.linalg as spl

pcb = sys.argv[1]
out = sys.argv[2]
b = pcbnew.LoadBoard(pcb)
mm = pcbnew.ToMM
X0, Y0, X1, Y1 = 100.0, 40.0, 176.2, 128.0  # board: 76.2 x 88 mm
R = 0.1
NX = int(round((X1 - X0) / R))
NY = int(round((Y1 - Y0) / R))
C = 5  # raster 0.1 mm, cells 0.5 mm


def px(x, y):
    return ((mm(x) - X0) / R, (mm(y) - Y0) / R)


def draw_polyset(ps, draw):
    for i in range(ps.OutlineCount()):
        o = ps.Outline(i)
        draw.polygon(
            [px(o.CPoint(k).x,
                o.CPoint(k).y) for k in range(o.PointCount())],
            fill=1)
        for h in range(ps.HoleCount(i)):
            hh = ps.Hole(i, h)
            draw.polygon([
                px(hh.CPoint(k).x,
                   hh.CPoint(k).y) for k in range(hh.PointCount())
            ],
                         fill=0)


def layer_cov(L):
    img = Image.new('L', (NX, NY), 0)
    d = ImageDraw.Draw(img)
    for z in b.Zones():
        if not z.GetIsRuleArea() and z.IsOnLayer(L):
            draw_polyset(z.GetFilledPolysList(L), d)
    ps = pcbnew.SHAPE_POLY_SET()
    for t in b.GetTracks():
        if t.IsOnLayer(L):
            t.TransformShapeToPolygon(ps, L, 0, pcbnew.FromMM(0.01),
                                      pcbnew.ERROR_INSIDE)
    for p in b.GetPads():
        if p.IsOnLayer(L):
            p.TransformShapeToPolygon(ps, L, 0, pcbnew.FromMM(0.01),
                                      pcbnew.ERROR_INSIDE)
    ps.Simplify()
    draw_polyset(ps, d)
    a = np.array(img, dtype=float)
    return a.reshape(NY // C, C, NX // C, C).mean(axis=(1, 3))


NX, NY = (NX // C) * C, (NY // C) * C
cov = {
    b.GetLayerName(L): layer_cov(L)
    for L in (pcbnew.F_Cu, pcbnew.In1_Cu, pcbnew.In2_Cu, pcbnew.B_Cu)
}
# board mask
ol = pcbnew.SHAPE_POLY_SET()
b.GetBoardPolygonOutlines(ol, True)
img = Image.new('L', (NX, NY), 0)
draw_polyset(ol, ImageDraw.Draw(img))
mask = np.array(img, dtype=float).reshape(NY // C, C, NX // C,
                                          C).mean(axis=(1, 3)) > 0.5
ny, nx = mask.shape
h = C * R * 1e-3
kcu, tcu, kfr, tfr = 385.0, 35e-6, 0.3, 1.6e-3
G = kfr * tfr + sum(kcu * tcu * cov[k]
                    for k in cov)  # W/K sheet conductance per cell
HCONV = float(sys.argv[3]) if len(
    sys.argv) > 3 else 10.0  # W/m2K per face (conv+rad)
# Parts whose heat is placed over their pads, not their courtyard: the
# ESP32 module's courtyard includes the antenna end and its keep-out,
# but the heat comes from the chip under the shield.
PAD_AREA = ("U201",)


def pad_box(f):
    bb = pcbnew.BOX2I()
    for p in f.Pads():
        bb.Merge(p.GetBoundingBox())
    return bb


# heat sources (W): assumptions documented in the report
P = json.load(open(sys.argv[4]))
q = np.zeros((ny, nx))
placed = {}
for ref, w in P.items():
    f = b.FindFootprintByReference(ref)
    if f is None:
        print('missing', ref)
        continue
    bb = f.GetBoundingBox(False) if not f.GetCourtyard(
        pcbnew.F_CrtYd).OutlineCount() else f.GetCourtyard(
            pcbnew.F_CrtYd).BBox()
    if ref in PAD_AREA:
        bb = pad_box(f)
    i0, i1 = int((mm(bb.GetTop()) - Y0) / (C * R)), int(
        np.ceil((mm(bb.GetBottom()) - Y0) / (C * R)))
    j0, j1 = int((mm(bb.GetLeft()) - X0) / (C * R)), int(
        np.ceil((mm(bb.GetRight()) - X0) / (C * R)))
    sl = (slice(max(i0 + 1, 0), max(i1 - 1, i0 + 2)),
          slice(max(j0 + 1, 0), max(j1 - 1, j0 + 2)))  # shrink courtyard margin
    m = mask[sl]
    n = m.sum()
    q[sl][m] += w / n
    placed[ref] = sl
H_PLATE = float(sys.argv[5]) if len(sys.argv) > 5 else None
# The plate's area (x0, x1, y0, y1), and the parts of it without metal, in
# mm from the board corner, as in make_case.py
# (UX, PX, Y0, PY; no metal beside the tab at TAB_Y, in the antenna
# notch NOTCH, and above TOP_R at the right)
PLATE = (-22.5, 88.7, -2.5, 100.5)
NO_METAL = [(-22.5, -2.5, -2.5, 9.5), (-22.5, -2.5, 63.5, 100.5),
            (7.5, 79.2, -2.5, 9.5), (79.2, 88.7, -2.5, 1.0)]
KPL, TPL = 167.0, 2e-3  # aluminum plate
KPAD, TPAD = 3.0, 1.8e-3  # gap pad, 2 mm pressed to 1.8 mm
HAIR = 20.0  # air gap beside the pad, conduction + radiation, W/m2K
PAD = (3, 67, 31, 78)
PAD_CUT = None  # J602 is surface mount now: the pad is whole
KZ, TZ = 0.3, 0.8e-3  # half the FR4, through the board
A2 = h * h
NB = int(mask.sum())
bidx = -np.ones((ny, nx), int)
bidx[mask] = np.arange(NB)
# Plate cells left of and above the board, and the size of the plate
MX, MY = (int(round(-v / (C * R))) for v in (PLATE[0], PLATE[2]))
pnx, pny = (int(round((b - a) / (C * R)))
            for a, b in (PLATE[:2], PLATE[2:]))
N = NB + (pny * pnx if H_PLATE else 0)


def region(r, mx=0, my=0):
    """Cell slices of a rectangle given in mm."""
    x0, x1, y0, y1 = (int(round(v / (C * R))) for v in r)
    x0, x1, y0, y1 = x0 + mx, x1 + mx, y0 + my, y1 + my
    return slice(max(y0, 0), y1), slice(max(x0, 0), x1)


metal = np.ones((pny, pnx), bool)
if H_PLATE:
    for r in NO_METAL:
        metal[region(r, MX, MY)] = False
rows, cols, vals = [], [], []
diag = np.zeros(N)


def link(i, j, g):
    """Join nodes i and j with conductance g (W/K)."""
    rows.extend([i, j])
    cols.extend([j, i])
    vals.extend([-g, -g])
    np.add.at(diag, i, g)
    np.add.at(diag, j, g)


for di, dj in ((0, 1), (1, 0)):
    a = mask[:ny - di, :nx - dj] & mask[di:, dj:]
    g = 2 / (1 / G[:ny - di, :nx - dj][a] + 1 / G[di:, dj:][a]
             )  # square cells: conductance = sheet G
    link(bidx[:ny - di, :nx - dj][a], bidx[di:, dj:][a], g)
if H_PLATE:
    pidx = np.arange(pny * pnx).reshape(pny, pnx) + NB
    for di, dj in ((0, 1), (1, 0)):
        a = metal[:pny - di, :pnx - dj] & metal[di:, dj:]
        i = pidx[:pny - di, :pnx - dj][a]
        link(i, pidx[di:, dj:][a], np.full(i.size, KPL * TPL))
    inner = (slice(MY, MY + ny), slice(MX, MX + nx))
    over = mask & metal[inner]  # board cells above the plate
    rgap = np.full((ny, nx), 1 / HAIR)
    rgap[region(PAD)] = TPAD / KPAD
    if PAD_CUT:
        rgap[region(PAD_CUT)] = 1 / HAIR
    link(bidx[over], pidx[inner][over], A2 / (TZ / KZ + rgap[over]))
    # Above the notch the bottom of the board cools like the top
    bsink = np.where(over, 1, 2)[mask] * HCONV * A2
    diag[:NB] += bsink
    covered = np.zeros((pny, pnx), bool)
    covered[inner] = mask
    out_g = np.where(covered, 1, 2) * H_PLATE * A2 * metal
    diag[NB:] += np.where(metal, out_g, 1).ravel()
    sink = np.concatenate([bsink, out_g.ravel()])
else:
    diag += 2 * HCONV * A2
    sink = np.full(NB, 2 * HCONV * A2)
# The case blower (enclosure/make_case.py: FX, FY, FS, EXHAUST). Air
# leaves its outlet at x = 31 mm, y 43.6-71.6 mm, crosses the 12 V and
# 36 V supplies to the right and leaves through the wall slots at
# y 50.6-72.4 mm. The stream is modelled as one air node per 0.5 mm
# column, mixed across its width and warming as it goes (energy balance),
# with forced convection H_FLOW from the top of the board below it in
# place of HCONV. Elsewhere the top still has HCONV to ambient.
#   H_FLOW: an assumption, not measured. At Q0 the air moves about
#   0.9 m/s through the ~28 x 8 mm channel between the parts and the lid
#   (h about 26 W/m2K on a flat plate); the parts' sides roughly double
#   the area, which gives 40 W/m2K over the board area. It scales with
#   the square root of the flow (laminar).
#   The blower's own power, fan_w (default: 0.5 W at Q0, with the cube of
#   the speed), warms the air before it reaches the board.
FLOW = float(sys.argv[6]) if len(sys.argv) > 6 else 0.0  # CFM
Q0, H0, PFAN0 = 0.42, 40.0, 0.5
OUT_X, OUT_Y0, OUT_Y1 = 31.0, 43.6, 71.6
EXH_X, EXH_Y0, EXH_Y1 = 76.2, 50.6, 72.4
air_out = 0.0
if FLOW > 0:
    mcp = 1.18 * FLOW * 4.719e-4 * 1006  # W/K, air at 25 deg C
    hflow = max(H0 * (FLOW / Q0)**0.5, HCONV)
    pfan = (float(sys.argv[7]) if len(sys.argv) > 7 else
            PFAN0 * (FLOW / Q0)**3)
    xs = (np.arange(nx) + 0.5) * C * R
    ys = (np.arange(ny) + 0.5) * C * R
    f = np.clip((xs - OUT_X) / (EXH_X - OUT_X), 0, 1)
    top = OUT_Y0 + f * (EXH_Y0 - OUT_Y0)
    bot = OUT_Y1 + f * (EXH_Y1 - OUT_Y1)
    stream = ((xs[None, :] >= OUT_X) & (ys[:, None] >= top[None, :])
              & (ys[:, None] <= bot[None, :]) & mask)
    jcols = np.where(stream.any(axis=0))[0]
    NA = len(jcols)
    aidx = {j: N + k for k, j in enumerate(jcols)}
    diag = np.concatenate([diag, np.zeros(NA)])
    sink = np.concatenate([sink, np.zeros(NA)])
    cells = bidx[stream]
    diag[cells] -= HCONV * A2  # top face: forced, not natural
    sink[cells] -= HCONV * A2
    acol = np.array([aidx[j] for j in np.where(stream)[1]])
    link(cells, acol, np.full(cells.size, hflow * A2))
    for k, j in enumerate(jcols):  # upwind: air comes from the left
        diag[N + k] += mcp
        if k:
            rows.append(N + k)
            cols.append(N + k - 1)
            vals.append(np.array([-mcp]))
    N += NA
n = np.arange(N)
rows = [np.atleast_1d(np.asarray(r)) for r in rows]
cols = [np.atleast_1d(np.asarray(c)) for c in cols]
vals = [np.atleast_1d(np.asarray(v)) for v in vals]
A = sp.csr_matrix((np.concatenate(vals + [diag]),
                   (np.concatenate(rows + [n]), np.concatenate(cols + [n]))),
                  shape=(N, N))
rhs = np.zeros(N)
rhs[:NB] = q[mask]
if FLOW > 0:
    rhs[N - NA] += pfan  # inlet air warmed by the blower
T = spl.spsolve(A, rhs)
if FLOW > 0:
    air_out = mcp * T[N - 1] - pfan  # heat the air takes from the board
dT = np.full((ny, nx), np.nan)
dT[mask] = T[:NB]
np.savez(out,
         dT=dT,
         mask=mask,
         G=G,
         ext=np.array([X0, X0 + nx * C * R, Y0, Y0 + ny * C * R]),
         flow=FLOW,
         fan_w=pfan if FLOW > 0 else 0.0,
         air=np.array([air_out, T[N - 1] if FLOW > 0 else 0.0,
                       hflow if FLOW > 0 else 0.0]),
         stream=np.array([(OUT_X, OUT_Y0), (EXH_X, EXH_Y0), (EXH_X, EXH_Y1),
                          (OUT_X, OUT_Y1)]) + (X0, Y0))
print('total %.2f W, mean rise %.1f K, max %.1f K, heat out %.2f W' %
      (q.sum(), np.nanmean(dT), np.nanmax(dT), (sink * T).sum() + air_out))
if FLOW > 0:
    print('blower %.2f CFM: h %.0f W/m2K, %.3f W/K, fan %.2f W, air out '
          '+%.1f K, takes %.2f W from the board' %
          (FLOW, hflow, mcp, pfan, T[N - 1], air_out))
if H_PLATE:
    tp = T[NB:NB + pny * pnx][metal.ravel()]
    print('plate: mean rise %.1f K, max %.1f K' % (tp.mean(), tp.max()))
for ref, sl in placed.items():
    print('%-6s %.2f W  board under part: +%.1f K (max)' %
          (ref, P[ref], np.nanmax(dT[sl])))
print('copper coverage:', {
    k: round(float(v[mask].mean()), 2)
    for k, v in cov.items()
})
