#!/usr/bin/env python3
"""Make the component temperature table (temps.json).

Usage: temps.py <build dir>   (run by build.sh)

Tj = hottest board temperature under the part + loss * psi.
"""
import json
import sys

import numpy as np
import pcbnew

AMBIENT = 25.0
# psi (K/W) is the datasheet psiJB for the ICs. The 2.0 for the MOSFETs
# is an assumption. None: no value, so Tj is shown as the board
# temperature. The last column is the limit in deg C.
PARTS = [
    ("U601", "TPS552892-Q1 5 V", 7.2, 150),
    ("L601", "5 V inductor", None, 125),
    ("R609", "5 V sense 13 mΩ", None, 155),
    ("U301", "TPS55289-Q1 12 V", 7.2, 150),
    ("L301", "12 V inductor", None, 125),
    ("R313", "12 V sense 24 mΩ", None, 155),
    ("U401", "LM51261A 36 V ctrl", 14.0, 150),
    ("Q401", "36 V sync FET", 2.0, 175),
    ("Q405", "36 V low-side FET", 2.0, 175),
    ("L401", "36 V inductor", None, 125),
    ("U501", "DRV81646 fans", 10.5, 150),
    ("U502", "DRV81646 motors", 10.5, 150),
    ("U203", "TPS54202 3.3 V", 33.7, 150),
    ("U101", "NX20P5090 switch", None, 125),
    ("U201", "ESP32-S3 module", None, 85),
    ("J101", "USB-C", None, 85),
]

# Temperature columns: load case and cooling.
COLUMNS = [
    ("expected", "open"),
    ("expected", "encl"),
    ("expected", "plate_open"),
    ("expected", "plate_encl"),
    ("expected", "plate_wf"),
    ("expected", "plate_wf_half"),
    ("expected", "plate_delta"),
    ("expected", "plate_delta_half"),
    ("maximum", "open"),
    ("maximum", "encl"),
    ("maximum", "plate_open"),
    ("maximum", "plate_encl"),
    ("maximum", "plate_wf"),
    ("maximum", "plate_wf_half"),
    ("maximum", "plate_delta"),
    ("maximum", "plate_delta_half"),
]

build = sys.argv[1]
loads = {
    c: json.load(open(f"{build}/loads_{c}.json"))
    for c in ("expected", "maximum", "expected_wakefield")
}


def load_case(case, cooling):
    """The loads a column was run with (as in build.sh)."""
    if case == "expected" and cooling.startswith("plate_wf"):
        return "expected_wakefield"
    return case
board = pcbnew.LoadBoard(f"{build}/board.kicad_pcb")


def board_temp(case, ref):
    """Hottest board temperature under a part, in deg C."""
    d = np.load(f"{build}/{case}.npz")
    t = d["dT"] + AMBIENT
    x0, x1, y0, y1 = d["ext"]
    ny, nx = t.shape
    f = board.FindFootprintByReference(ref)
    bb = f.GetBoundingBox(False)
    if ref == "U201":  # the shielded part, not the antenna end
        bb = pcbnew.BOX2I()
        for p in f.Pads():
            bb.Merge(p.GetBoundingBox())
    mm = pcbnew.ToMM
    j0 = int((mm(bb.GetLeft()) - x0) / (x1 - x0) * nx)
    j1 = int((mm(bb.GetRight()) - x0) / (x1 - x0) * nx)
    i0 = int((mm(bb.GetTop()) - y0) / (y1 - y0) * ny)
    i1 = int((mm(bb.GetBottom()) - y0) / (y1 - y0) * ny)
    area = t[max(i0, 0) : i1 + 1, max(j0, 0) : j1 + 1]
    return float(np.nanmax(area))


rows = []
for ref, name, psi, limit in PARTS:
    temps = []
    for case, cooling in COLUMNS:
        t = board_temp(f"{case}_{cooling}", ref)
        tj = t + loads[load_case(case, cooling)].get(ref, 0) * (psi or 0)
        temps.append([round(t), round(tj)])
    rows.append({
        "ref": ref,
        "name": name,
        "loss": [loads[c].get(ref, 0) for c in ("expected", "maximum")],
        "temps": temps,
        "limit": limit,
    })
with open(f"{build}/temps.json", "w") as f:
    json.dump(rows, f)
