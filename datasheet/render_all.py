"""Render the board with KiCad, Blender (Cycles) and POV-Ray, the
connected-board picture, and the case pictures.

Run from anywhere:
    blender-5.3 -b -P datasheet/render_all.py
Add e.g. "-- blender connected" to run only those stages (see STAGES).
Writes everything to datasheet/build/render/ and a log, render.log.
Each stage runs on its own; a failed stage is logged and skipped.
Nothing is written outside build/render/ unless asked: set CASE_PICS to a
folder for the case pictures (e.g. ../enclosure), and run the "case"
stage to rebuild the case with make_case.py and "install" to copy
board_connected.png to the project folder.
"""
import json
import math
import os
import re
import shutil
import subprocess
import sys
import time
import traceback
import zipfile

import bmesh
import bpy
from mathutils import Matrix, Vector
from mathutils.geometry import interpolate_bezier

HERE = os.path.dirname(os.path.abspath(__file__))
PROJ = os.path.dirname(HERE)
NAME = "Power-5v-12v-24v"
OUT = os.environ.get("RENDER_DIR", os.path.join(HERE, "build", "render"))
ENC = os.environ.get("CASE_DIR", os.path.join(PROJ, "enclosure"))
# Where the case pictures go; build/render/ by default
PICS = os.environ.get("CASE_PICS", OUT)
os.makedirs(OUT, exist_ok=True)
LOG = open(os.path.join(OUT, "render.log"), "w")
BW, BH, BT = 76.2, 88.0, 1.6  # board, mm
PAGE = (100.0, 40.0)  # board top-left on the KiCad page, mm
W, H = 1600, 1200  # picture size
SAMPLES = 96


def log(*a):
    s = time.strftime("%H:%M:%S ") + " ".join(str(x) for x in a)
    print(s)
    LOG.write(s + "\n")
    LOG.flush()


def run(cmd, cwd=None, env=None, timeout=3600):
    log("$", " ".join(cmd))
    t0 = time.time()
    p = subprocess.run(cmd, cwd=cwd, env=env, timeout=timeout,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       text=True)
    log("   %s took %.1f s" % (os.path.basename(cmd[0]), time.time() - t0))
    TIMES.append((os.path.basename(cmd[0]) + " " + " ".join(cmd[1:3]),
                  time.time() - t0))
    tail = p.stdout[-3000:]
    if tail.strip():
        LOG.write(tail + "\n")
    if p.returncode:
        raise RuntimeError(f"{cmd[0]} exited {p.returncode}")


def which(*names):
    for n in names:
        p = shutil.which(n)
        if p:
            return p
    raise RuntimeError("not found: " + ", ".join(names))


STATUS = {}
TIMES = []


def stage(name):
    def wrap(fn):
        def go():
            t = time.time()
            log("==== " + name)
            try:
                fn()
                STATUS[name] = "ok (%.0f s)" % (time.time() - t)
            except Exception:
                LOG.write(traceback.format_exc())
                STATUS[name] = "FAILED, see render.log"
            log("==== " + name + ": " + STATUS[name])
        return go
    return wrap


PCB = os.path.join(OUT, "board.kicad_pcb")
GLB = os.path.join(OUT, "board.glb")
CONN = os.path.join(OUT, "connectors.json")
COPPER = os.path.join(OUT, "copper.png")

# ---------------------------------------------------------------- KiCad


@stage("board copy, zone fill, connector list")
def prepare():
    shutil.copy(os.path.join(PROJ, NAME + ".kicad_pcb"), PCB)
    shutil.copy(os.path.join(PROJ, NAME + ".kicad_pro"),
                os.path.join(OUT, "board.kicad_pro"))
    link = os.path.join(OUT, "3dmodels")
    if not os.path.exists(link):
        os.symlink(os.path.join(PROJ, "3dmodels"), link)
    env = dict(os.environ,
               PYTHONPATH="/usr/lib/kicad/lib/python3/dist-packages")
    code = r"""
import json, sys, pcbnew
b = pcbnew.LoadBoard(sys.argv[1])
pcbnew.ZONE_FILLER(b).Fill(b.Zones())
b.Save(sys.argv[1])
out = []
for f in b.GetFootprints():
    r = f.GetReference()
    if not r.startswith("J"):
        continue
    pads = sorted(((p.GetNumber(), pcbnew.ToMM(p.GetPosition().x),
                    pcbnew.ToMM(p.GetPosition().y)) for p in f.Pads()
                   if p.GetNumber()), key=lambda q: (len(q[0]), q[0]))
    out.append(dict(ref=r, fp=f.GetFPIDAsString(), pads=pads,
                    x=pcbnew.ToMM(f.GetPosition().x),
                    y=pcbnew.ToMM(f.GetPosition().y)))
json.dump(out, open(sys.argv[2], "w"), indent=1)
"""
    run(["/usr/bin/python3", "-c", code, PCB, CONN], env=env)


@stage("KiCad GLB export")
def export_glb():
    run([which("kicad-cli"), "pcb", "export", "glb", "--force",
         "--subst-models", "--include-tracks", "--include-pads",
         "--include-zones", "--include-silkscreen", "--include-soldermask",
         "-o", GLB, PCB])


@stage("copper map for the solder mask")
def copper():
    """Top copper as a picture of the board, white on black: the mask is
    lighter and higher over copper. Blurred, as the mask flows over edges."""
    pdf = os.path.join(OUT, "copper.pdf")
    run([which("kicad-cli"), "pcb", "export", "pdf", "--mode-single",
         "--black-and-white", "-l", "F.Cu", "-o", pdf, PCB])
    dpi = 1200
    k = dpi / 25.4
    run([which("pdftoppm"), "-r", str(dpi), "-x", str(round(PAGE[0] * k)),
         "-y", str(round(PAGE[1] * k)), "-W", str(round(BW * k)),
         "-H", str(round(BH * k)), "-gray", "-singlefile", pdf,
         os.path.join(OUT, "copper")])
    run([which("magick"), os.path.join(OUT, "copper.pgm"), "-negate",
         "-blur", "0x2", COPPER])


@stage("KiCad render (kicad-cli)")
def kicad_render():
    cli = which("kicad-cli")
    run([cli, "pcb", "render", "--use-board-stackup-colors",
         "--quality", "high", "--perspective",
         "--rotate", "-40,0,30", "--zoom", "0.9", "--width", str(W),
         "--height", str(H), "-o", os.path.join(OUT, "kicad_iso.png"), PCB])
    run([cli, "pcb", "render", "--use-board-stackup-colors",
         "--quality", "high", "--side", "top",
         "--zoom", "0.9", "--width", "1300", "--height", "1950",
         "-o", os.path.join(OUT, "kicad_top.png"), PCB])

# ---------------------------------------------------------------- Blender


def bpt(x, y, z=0.0):
    """Board mm (from the top-left corner, y down, z up from the board's
    bottom) to Blender metres, as the KiCad GLB lands after import."""
    return Vector(((PAGE[0] + x) / 1000, -(PAGE[1] + y) / 1000, z / 1000))


def material(name, rgb, rough=0.5, metal=0.0, emit=0.0):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    try:
        m.use_nodes = True  # always on (and read-only) in Blender 5
    except Exception:
        pass
    b = m.node_tree.nodes.get("Principled BSDF")
    b.inputs["Base Color"].default_value = (*rgb, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if emit:
        k = "Emission Color" if "Emission Color" in b.inputs else "Emission"
        b.inputs[k].default_value = (*rgb, 1)
        b.inputs["Emission Strength"].default_value = emit
    return m


def box(name, x0, x1, y0, y1, z0, z1, mat):
    """Box in board mm."""
    bpy.ops.mesh.primitive_cube_add(size=1)
    o = bpy.context.active_object
    o.name = name
    a, b = bpt(x0, y0, z0), bpt(x1, y1, z1)
    o.location = (a + b) / 2
    o.scale = (abs(b.x - a.x), abs(b.y - a.y), abs(b.z - a.z))
    o.data.materials.append(mat)
    return o


def wire(name, pts, r, mat):
    """Round wire through board-mm points, radius r mm. It is built as an
    evenly sampled tube, so it keeps its thickness, and the UV map counts
    in wire circumferences, so a pattern on it keeps its size."""
    cu = bpy.data.curves.new(name, "CURVE")
    cu.dimensions = "3D"
    sp = cu.splines.new("BEZIER")
    sp.bezier_points.add(len(pts) - 1)
    for bp, p in zip(sp.bezier_points, pts):
        bp.co = bpt(*p) * 1000
        bp.handle_left_type = bp.handle_right_type = "AUTO"
    tmp = bpy.data.objects.new(name, cu)
    bpy.context.collection.objects.link(tmp)
    bpy.context.view_layer.update()  # computes the handles
    low = min(b.co.z for b in sp.bezier_points)
    path = []
    for a, b in zip(sp.bezier_points[:-1], sp.bezier_points[1:]):
        h1, h2 = a.handle_right.copy(), b.handle_left.copy()
        # Level at the lowest points, so it can't dip into the table
        if a.co.z - low < 0.01:
            h1.z = a.co.z
        if b.co.z - low < 0.01:
            h2.z = b.co.z
        path += interpolate_bezier(a.co, h1, h2, b.co, 64)[bool(path):]
    bpy.data.objects.remove(tmp)
    bpy.data.curves.remove(cu)
    # Even steps along the path
    at = [0.0]
    for a, b in zip(path[:-1], path[1:]):
        at.append(at[-1] + (b - a).length)
    n, sides = max(8, int(at[-1] / max(0.35 * r, 0.25))), 24
    even, k = [], 0
    for i in range(n + 1):
        d = at[-1] * i / n
        while k < len(at) - 2 and at[k + 1] < d:
            k += 1
        even.append(path[k].lerp(path[k + 1], min(1, (d - at[k]) / max(
            at[k + 1] - at[k], 1e-9))))
    verts, faces, uvs = [], [], []
    side = None
    for i, p in enumerate(even):
        t = (even[min(i + 1, n)] - even[max(i - 1, 0)]).normalized()
        if side is None:
            side = t.orthogonal()
        side = (side - t * side.dot(t)).normalized()  # no twist
        up = t.cross(side)
        for j in range(sides):
            g = 2 * math.pi * j / sides
            verts.append((p + r * (math.cos(g) * side + math.sin(g) * up))
                         / 1000)
    step = at[-1] / n / (2 * math.pi * r)
    for i in range(n):
        for j in range(sides):
            j2 = (j + 1) % sides
            faces.append((i * sides + j, i * sides + j2,
                          (i + 1) * sides + j2, (i + 1) * sides + j))
            uvs += [(i * step, j / sides), (i * step, (j + 1) / sides),
                    ((i + 1) * step, (j + 1) / sides),
                    ((i + 1) * step, j / sides)]
    faces += [tuple(range(sides))[::-1],
              tuple(n * sides + j for j in range(sides))]
    uvs += [(0, 0)] * (2 * sides)
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts, [], faces)
    lay = me.uv_layers.new(name="UVMap")
    for q, uv in zip(lay.data, uvs):
        q.uv = uv
    for q in me.polygons:
        q.use_smooth = len(q.vertices) == 4
    me.materials.append(mat)
    o = bpy.data.objects.new(name, me)
    bpy.context.collection.objects.link(o)
    return o


def new_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    s = bpy.context.scene
    s.render.engine = "CYCLES"
    s.cycles.samples = SAMPLES
    try:
        s.cycles.use_denoising = True
    except Exception:
        pass
    s.render.resolution_x, s.render.resolution_y = W, H
    s.render.film_transparent = False
    try:
        s.view_settings.view_transform = "AgX"
    except TypeError:
        s.view_settings.view_transform = "Filmic"
    try:
        s.view_settings.look = "AgX - Medium High Contrast"
    except TypeError:
        pass
    s.view_settings.exposure = -0.8
    w = bpy.data.worlds.new("world")
    try:
        w.use_nodes = True
    except Exception:
        pass
    bg = w.node_tree.nodes["Background"]
    bg.inputs[0].default_value = (0.62, 0.63, 0.65, 1)
    bg.inputs[1].default_value = 0.35
    s.world = w
    return s


def import_board():
    bpy.ops.import_scene.gltf(filepath=GLB)
    zs = [(o.matrix_world @ Vector(c)).z for o in bpy.data.objects
          if o.type == "MESH" for c in o.bound_box]
    log("board import: %d objects, z %.4f..%.4f m" % (
        len(bpy.data.objects), min(zs), max(zs)))
    steel_covers()
    board_colors()


# Steel covers: part, sRGB grey of the cover in its model, new material
STEEL = {"U201": (0.70, "steel_matte", (0.56, 0.56, 0.55), 0.42),
         "J101": (0.86, "steel_polished", (0.40, 0.38, 0.34), 0.16),
         "SW201": (0.86, "steel_polished", (0.40, 0.38, 0.34), 0.16),
         "SW202": (0.86, "steel_polished", (0.40, 0.38, 0.34), 0.16)}


def steel_covers():
    """STEP models carry only colors, so make the metal parts metal."""
    done = set()
    for o in list(bpy.data.objects):
        up = o
        while up and up.name not in STEEL:
            up = up.parent
        ref = up.name if up else ""
        if o.type != "MESH" or ref not in STEEL:
            continue
        grey, name, rgb, rough = STEEL[ref]
        if ref == "J101":  # the maker's stamp on the shell
            label("GCT", 1.2, 23.38, 5.1, 1.6,
                  material("stamp", (0.22, 0.21, 0.19), 0.5, 1.0))
        linear = ((grey + 0.055) / 1.055) ** 2.4
        o.data = o.data.copy()
        for i, m in enumerate(o.data.materials):
            c = m.node_tree.nodes["Principled BSDF"] \
                .inputs["Base Color"].default_value
            if max(abs(v - linear) for v in c[:3]) < 0.03:
                o.data.materials[i] = material(name, rgb, rough, 1.0)
                done.add(ref)
    if done != set(STEEL):
        log("WARNING: no steel cover found on", sorted(set(STEEL) - done))


# Colors in the GLB (linear) that stand for metal: new color, roughness
GOLD = ((0.72, 0.53, 0.27), 0.3)
TIN = ((0.66, 0.66, 0.65), 0.35)
# Ceramic capacitor bodies: brown in the models, tan on a real board
MLCC = ((0.12, 0.06, 0.04), (0.44, 0.23, 0.11))
METALS = {(0.65, 0.64, 0.57): TIN, (0.64, 0.64, 0.57): TIN,
          (0.64, 0.64, 0.67): TIN, (0.71, 0.50, 0.21): GOLD,
          (0.69, 0.45, 0.07): GOLD, (0.66, 0.41, 0.02): GOLD}


# PCBWay green solder mask, from a photo of a real board (linear RGB):
# over copper, over bare laminate; glossy
MASK_CU, MASK_FR4 = (0.004, 0.088, 0.050), (0.0015, 0.040, 0.023)
MASK_ROUGH = 0.22


def mask_relief(o, m):
    """Show the copper under the top mask: lighter and 35 um higher."""
    if not os.path.exists(COPPER):
        log("no copper.png (stage copper), mask left plain")
        return
    uv = o.data.uv_layers.get("board") or o.data.uv_layers.new(name="board")
    for lp, d in zip(o.data.loops, uv.data):
        p = o.matrix_world @ o.data.vertices[lp.vertex_index].co * 1000
        d.uv = ((p.x - PAGE[0]) / BW, 1 + (p.y + PAGE[1]) / BH)
    m["copper"] = True
    t = m.node_tree
    b = t.nodes["Principled BSDF"]
    at = t.nodes.new("ShaderNodeUVMap")
    at.uv_map = "board"
    im = t.nodes.new("ShaderNodeTexImage")
    im.image = bpy.data.images.load(COPPER, check_existing=True)
    im.image.colorspace_settings.name = "Non-Color"
    im.extension = "EXTEND"
    ramp = t.nodes.new("ShaderNodeValToRGB")
    ramp.color_ramp.elements[0].color = (*MASK_FR4, 1)
    ramp.color_ramp.elements[1].color = (*MASK_CU, 1)
    bump = t.nodes.new("ShaderNodeBump")
    bump.inputs["Distance"].default_value = 0.000035
    t.links.new(at.outputs["UV"], im.inputs["Vector"])
    t.links.new(im.outputs["Color"], ramp.inputs["Fac"])
    t.links.new(ramp.outputs["Color"], b.inputs["Base Color"])
    t.links.new(im.outputs["Color"], bump.inputs["Height"])
    t.links.new(bump.outputs["Normal"], b.inputs["Normal"])


def board_colors():
    """Gold (ENIG) pads, copper that shows through a green mask, and
    metal leads, as in KiCad's own 3D view."""
    for m in bpy.data.materials:
        b = m.node_tree and m.node_tree.nodes.get("Principled BSDF")
        if not b:
            continue
        c = tuple(b.inputs["Base Color"].default_value)[:3]
        for old, (rgb, rough) in METALS.items():
            if max(abs(p - q) for p, q in zip(c, old)) < 0.012:
                material(m.name, rgb, rough, 1.0)
                break
        else:
            # The GLB marks plastic and ceramic parts as metal
            if max(abs(p - q) for p, q in zip(c, MLCC[0])) < 0.012:
                c = MLCC[1]
            material(m.name, c, 0.5)
    # JST PH headers: ivory nylon, as on a real board
    ivory = material("ivory", (0.72, 0.65, 0.54), 0.45)
    for o in bpy.data.objects:
        up = o
        while up and not re.fullmatch(r"J([34]01|50\d|601)", up.name):
            up = up.parent
        if o.type == "MESH" and up:
            o.data = o.data.copy()
            for i, m in enumerate(o.data.materials):
                c = m.node_tree.nodes["Principled BSDF"] \
                    .inputs["Base Color"].default_value
                if c[0] > 0.75 and c[2] > 0.5:
                    o.data.materials[i] = ivory
    for o in bpy.data.objects:
        if o.type != "MESH" or min(o.dimensions.x, o.dimensions.y) < 0.07:
            continue
        for m in o.data.materials:  # board-sized sheets
            b = m.node_tree.nodes["Principled BSDF"]
            c = b.inputs["Base Color"].default_value
            if c[0] > 0.6 and c[1] > 0.5 and c[2] < 0.1:  # copper
                material(m.name, (0.50, 0.33, 0.10), 0.5, 0.3)
            elif max(abs(v - 0.5) for v in c[:3]) < 0.03:  # pads
                material(m.name, *GOLD, 1.0)
            elif c[1] > 2 * c[0]:  # mask
                material(m.name, MASK_CU, MASK_ROUGH)
                b.inputs["Alpha"].default_value = 1
                if (o.matrix_world @ Vector(o.bound_box[0])).z > 0.001:
                    mask_relief(o, m)


def floor_and_lights(s, floor_z):
    """Grey floor, a key and a fill light, the scene camera."""
    c = bpt(BW / 2, BH / 2)
    bpy.ops.mesh.primitive_plane_add(size=3, location=(c.x, c.y,
                                                      floor_z / 1000))
    bpy.context.active_object.data.materials.append(
        material("floor", (0.30, 0.31, 0.33), 0.6))
    for nm, off, en, size in (("key", (-0.25, -0.30, 0.45), 5.0, 0.35),
                              ("fill", (0.35, 0.10, 0.30), 1.5, 0.5),
                              # seen in the steel covers
                              ("back", (0.13, 0.36, 0.32), 0.35, 0.4)):
        L = bpy.data.lights.new(nm, "AREA")
        L.energy, L.size = en, size
        o = bpy.data.objects.new(nm, L)
        o.location = c + Vector(off)
        o.rotation_euler = (c - o.location).to_track_quat("-Z", "Y") \
            .to_euler()
        s.collection.objects.link(o)


def camera(s, eye, target, lens=50):
    cam = bpy.data.cameras.new("cam")
    cam.lens = lens
    o = bpy.data.objects.new("cam", cam)
    o.location = eye
    o.rotation_euler = (target - eye).to_track_quat("-Z", "Y").to_euler()
    s.collection.objects.link(o)
    s.camera = o
    return o


def iso_camera(s, lens=50, shift=0):
    """View from the front left and above, like the board pictures."""
    t = bpt(BW / 2 + shift, BH / 2 + 4)
    return camera(s, t + Vector((-0.11, -0.29, 0.25)), t, lens)


def standoffs(z0):
    m = material("standoff", (0.78, 0.78, 0.8), 0.3, 1.0)
    for x, y in ((3.5, 3.5), (72.7, 3.5), (3.5, 84.5), (72.7, 84.5)):
        bpy.ops.mesh.primitive_cylinder_add(
            radius=0.0025, depth=-z0 / 1000,
            location=bpt(x, y, z0 / 2))
        bpy.context.active_object.data.materials.append(m)


@stage("Blender render (Cycles)")
def blender_render():
    s = new_scene()
    import_board()
    floor_and_lights(s, -0.05)
    iso_camera(s, 90)
    s.render.filepath = os.path.join(OUT, "blender_iso.png")
    t0 = time.time()
    bpy.ops.render.render(write_still=True)
    TIMES.append(("Blender Cycles render, board", time.time() - t0))
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(OUT, "board.blend"))

# ---------------------------------------------- connected board (cables)


RAINBOW = [(0.02, 0.02, 0.02), (0.35, 0.18, 0.08), (0.75, 0.05, 0.04),
           (0.95, 0.42, 0.04), (0.95, 0.8, 0.05), (0.08, 0.55, 0.12)]
RED, BLACK = (0.75, 0.04, 0.03), (0.02, 0.02, 0.02)
WIRE_COLORS = {"J602": [RED, BLACK, (0.05, 0.15, 0.7), (0.95, 0.8, 0.05)]}


def edge_dir(x, y):
    """Direction to the nearest board edge, as (dx, dy) and the distance."""
    d = {(-1, 0): x, (1, 0): BW - x, (0, -1): y, (0, 1): BH - y}
    k = min(d, key=d.get)
    return k, d[k]


def phr2_stl():
    """JST's PHR-2 housing as STL, or None. The model may not be passed
    on, so it is not in git: put JST's PHR_2.zip in Datasheets/."""
    stl = os.path.join(OUT, "phr2_open.stl")
    src = os.path.join(PROJ, "Datasheets", "PHR_2.zip")
    if not os.path.exists(stl) and os.path.exists(src):
        step = os.path.join(OUT, "phr2.step")
        with zipfile.ZipFile(src) as z:
            with open(step, "wb") as f:
                f.write(z.read("PHR-2.STEP"))
        script = os.path.join(OUT, "phr2.py")
        with open(script, "w") as f:
            # JST's model has a solid wall behind the wire openings; the real
            # housing has a rectangular cavity for each wire
            f.write("import MeshPart, Part\nfrom FreeCAD import Vector\n"
                    "s = Part.read(%r)\n"
                    "for x in (-2.71, -0.71):\n"
                    "    s = s.cut(Part.makeBox(1.42, 1.98, 3, "
                    "Vector(x, -1.5, 3.8)))\n"
                    "MeshPart.meshFromShape(Shape=s, "
                    "LinearDeflection=0.01, AngularDeflection=0.2)"
                    ".write(%r)\n" % (step, stl))
        run([which("FreeCADCmd", "freecadcmd"), script])
    return stl if os.path.exists(stl) else None


def ph_plug(cx, cy, dx, dy, mats):
    """JST PHR-2 housing in a side-entry S2B-PH-K header. Sizes from the
    JST data sheet: 5.8 x 4.5 x 6.85 mm, 2.0 mm out of the header."""
    white, metal, hole = mats
    mouth = BW - 0.05 if dx else BH - 0.05
    stl = phr2_stl()
    if stl:
        # In the model x runs along the row (middle at -1), the key rib is
        # at +y and the wires leave at z = 6.25
        bpy.ops.wm.stl_import(filepath=stl)
        o = bpy.context.active_object
        o.data.materials.clear()
        o.data.materials.append(white)
        out, up = Vector((dx, -dy, 0)), Vector((0, 0, 1))
        row = up.cross(out)
        m = Matrix((row, up, out)).transposed().to_4x4()
        at = (bpt(mouth + 2.0, cy, 4.7) if dx else
              bpt(cx, mouth + 2.0, 4.7)) + (row - 6.25 * out) / 1000
        o.matrix_world = Matrix.Translation(at) @ m @ Matrix.Scale(0.001, 4)
        return mouth + 2.0

    def part(a0, a1, w0, w1, z0, z1, mat, radius=None):
        c = cy if dx else cx
        lim = ((mouth + a0, mouth + a1, c + w0, c + w1) if dx else
               (c + w0, c + w1, mouth + a0, mouth + a1))
        if radius:
            return soft_box("ph", *lim, z0, z1, mat, radius=radius)
        return box("ph", *lim, z0, z1, mat)

    part(-4.85, 0.9, -2.35, 2.35, 1.95, 5.95, white, 0.15)  # body
    part(0.2, 0.8, -2.6, 2.6, 1.85, 6.05, white, 0.2)  # step to the lip
    part(0.7, 2.0, -2.9, 2.9, 1.75, 6.25, white, 0.2)  # lip, wire end
    for w in (-1, 1):
        part(-3.6, -0.6, w - 0.5, w + 0.5, 5.9, 5.97, hole)  # window
        part(-3.3, -0.9, w - 0.35, w + 0.35, 5.9, 6.0, metal)  # crimp
        part(1.9, 2.02, w - 0.85, w + 0.85, 3.2, 5.1, hole)
    return mouth + 2.0


PICO_TOP = BT + 4.8  # top of a mated PicoBlade plug


def pico_plug(pads, white, hole):
    """Molex 51021 housing in its header, from the Molex drawing: length
    3.0 mm + pitch, 3.2 mm wide, a 0.6 mm rim on top of the header.
    Returns the wire positions: the housing is 0.45 mm off the pins."""
    (x0, y0), (x1, y1) = pads[0], pads[-1]
    row_x = abs(x1 - x0) > abs(y1 - y0)
    ox, oy = (0, -0.45) if row_x else (0.45, 0)
    at = [(x + ox, y + oy) for x, y in pads]
    cx, cy = (x0 + x1) / 2 + ox, (y0 + y1) / 2 + oy
    pitch = math.hypot(x1 - x0, y1 - y0)

    def part(x, y, a, b, z0, z1, mat, radius=0):
        """Box at x, y: a along the row, b across it."""
        w, h = (a, b) if row_x else (b, a)
        lim = (x - w / 2, x + w / 2, y - h / 2, y + h / 2, z0, z1, mat)
        if radius:
            soft_box("pico", *lim, radius=radius)
        else:
            box("pico", *lim)

    part(cx, cy, pitch + 1.75, 2.3, PICO_TOP - 3.9, PICO_TOP - 0.5, white)
    part(cx, cy, pitch + 3.0, 3.2, PICO_TOP - 0.6, PICO_TOP, white, 0.12)
    for x, y in at:
        part(x, y, 1.0, 1.5, PICO_TOP - 0.3, PICO_TOP + 0.02, hole)
    return at


@stage("Blender render, connected board")
def connected():
    s = new_scene()
    import_board()
    z_floor = -6.0  # board resting on 6 mm standoffs
    standoffs(z_floor)
    floor_and_lights(s, z_floor)
    cables(z_floor)
    blower()
    iso_camera(s, 66, -6)
    s.render.filepath = os.path.join(OUT, "board_connected.png")
    t0 = time.time()
    bpy.ops.render.render(write_still=True)
    TIMES.append(("Blender Cycles render, connected", time.time() - t0))
    bpy.ops.wm.save_as_mainfile(
        filepath=os.path.join(OUT, "board_connected.blend"))


def soft_box(*a, radius=1.0):
    """box() with rounded edges, radius in mm."""
    o = box(*a)
    bpy.ops.object.transform_apply(location=False, rotation=False,
                                   scale=True)
    b = o.modifiers.new("round", "BEVEL")
    b.width, b.segments = radius / 1000, 4
    bpy.ops.object.shade_smooth_by_angle()
    return o


def label(text, x, y, z, size, mat):
    """Text lying flat on top of a part, reading along the board's y."""
    cu = bpy.data.curves.new(text, "FONT")
    cu.body, cu.size = text, size / 1000
    cu.align_x = cu.align_y = "CENTER"
    o = bpy.data.objects.new(text, cu)
    o.location = bpt(x, y, z)
    o.rotation_euler = (0, 0, -math.pi / 2)
    cu.materials.append(mat)
    bpy.context.collection.objects.link(o)


def braid():
    """Black braid with a grey fleck, along the cable's UV map."""
    m = material("braid", (0.015, 0.015, 0.017), 0.6)
    t = m.node_tree
    if t.nodes.get("Checker Texture"):
        return m
    uv = t.nodes.new("ShaderNodeTexCoord")
    sep = t.nodes.new("ShaderNodeSeparateXYZ")
    mp = t.nodes.new("ShaderNodeCombineXYZ")
    ck = t.nodes.new("ShaderNodeTexChecker")
    t.links.new(uv.outputs["UV"], sep.inputs["Vector"])
    for axis, sign in (("X", 8), ("Y", -8)):  # 8 strands each way
        a = t.nodes.new("ShaderNodeMath")
        a.operation = "MULTIPLY"
        a.inputs[1].default_value = 14
        b = t.nodes.new("ShaderNodeMath")
        b.operation = "MULTIPLY_ADD"
        b.inputs[1].default_value = sign
        t.links.new(sep.outputs["X"], a.inputs[0])
        t.links.new(sep.outputs["Y"], b.inputs[0])
        t.links.new(a.outputs[0], b.inputs[2])
        t.links.new(b.outputs[0], mp.inputs[axis])
    ck.inputs["Scale"].default_value = 1
    ck.inputs["Color1"].default_value = (0.012, 0.012, 0.014, 1)
    ck.inputs["Color2"].default_value = (0.06, 0.06, 0.066, 1)
    t.links.new(mp.outputs["Vector"], ck.inputs["Vector"])
    t.links.new(ck.outputs["Color"],
                t.nodes["Principled BSDF"].inputs["Base Color"])
    return m


def usb_extension(cy, z_floor, clamped=False):
    """Right-angle USB-C extension cable (Amazon B0CPLYTXKH): plug in
    J101, cable along the left board edge. Sizes estimated from its
    picture."""
    alu = material("usb_alu", (0.20, 0.22, 0.25), 0.38, 0.9)
    black = material("usb_black", (0.02, 0.02, 0.022), 0.45)
    steel = material("steel_polished", (0.40, 0.38, 0.34), 0.16, 1.0)
    ink = material("usb_ink", (0.01, 0.01, 0.01), 0.5)
    z = 3.2  # middle of the receptacle
    soft_box("usb_shell", -5, 0, cy - 4.1, cy + 4.1, z - 1.2, z + 1.2,
             steel, radius=1.15)
    soft_box("usb_neck", -5.6, -2.9, cy - 5.2, cy + 5.2, z - 2.7, z + 2.7,
             black, radius=1.0)
    soft_box("usb_plug", -16.5, -5.4, cy - 6, cy + 21, z - 3.2, z + 3.2,
             alu, radius=1.2)
    label("100W PD", -11, cy + 7.5, z + 3.22, 4.2, ink)
    zl = z_floor + 3.2  # the far end lies on the table
    y1, y2 = cy + 21, 62  # cable leaves the plug; end of the socket
    for x, y, zz, d in ((-11, y1, z, 1), (-52, y2 + 25, zl, 1)):
        for k in range(5):  # strain relief
            bpy.ops.mesh.primitive_cylinder_add(
                radius=(3.0 - 0.12 * k) / 1000, depth=0.0016,
                location=bpt(x, y + d * (1 + 2.2 * k), zz),
                rotation=(math.pi / 2, 0, 0))
            bpy.context.active_object.data.materials.append(black)
        wire("usb_relief", [(x, y - 1, zz), (x, y + 11, zz)], 2.4, black)
    # Through the hood's grip, when the case has one
    start = ([(-11, y1 + 9, z), (-11, y1 + 14, z), (-11, y1 + 20, z),
              (-12, y1 + 40, zl - 0.6)] if clamped else
             [(-11, y1 + 9, z), (-11, y1 + 14, z - 0.3),
              (-12, y1 + 34, zl - 0.6)])
    wire("usb_cable", start + [
                       (-31, y2 + 68, zl - 0.6), (-50, y2 + 50, zl - 0.3),
                       (-52, y2 + 39, zl), (-52, y2 + 34, zl)], 2.1, braid())
    soft_box("usb_socket", -57.5, -46.5, y2, y2 + 25, zl - 3.2, zl + 3.2,
             alu, radius=1.5)
    soft_box("usb_mouth", -56.5, -47.5, y2 - 0.2, y2 + 1, zl - 1.9,
             zl + 1.9, steel, radius=1.8)
    soft_box("usb_hole", -56.1, -47.9, y2 - 0.3, y2 + 1, zl - 1.5,
             zl + 1.5, ink, radius=1.4)
    label("SS 10Gbps", -52, y2 + 13, zl + 3.22, 3.4, ink)


def cables(z_floor, clamped=False):
    """Plugs and wires for every connector; z_floor is the table, mm.
    clamped: the wires run through the clamps of the case."""
    white = material("plug", (0.93, 0.92, 0.86), 0.45)
    metal = material("tin", (0.75, 0.75, 0.76), 0.25, 1.0)
    hole = material("hole", (0.02, 0.02, 0.02), 0.8)
    mats = {}
    con = json.load(open(CONN))

    def wm(rgb):
        if rgb not in mats:
            mats[rgb] = material("wire%d" % len(mats), rgb, 0.35)
        return mats[rgb]

    for c in con:
        if not re.fullmatch(r"J\d+", c["ref"]):
            continue  # JPxxx are solder jumpers, not connectors
        pads = [(n, x - PAGE[0], y - PAGE[1]) for n, x, y in c["pads"]]
        if not pads:
            continue
        cx = sum(p[1] for p in pads) / len(pads)
        cy = sum(p[2] for p in pads) / len(pads)
        (dx, dy), dist = edge_dir(cx, cy)
        fp = c["fp"]
        if c["ref"] == "J101" or "USB" in fp:
            usb_extension(cy, z_floor, clamped)
            continue
        if c["ref"] == "J602":  # the blower, inside the case
            sur_leads([p[1:] for p in pads if str(p[0]).isdigit()])
            continue
        n = len(pads)
        cols = WIRE_COLORS.get(c["ref"]) or (
            [RED, BLACK] if n == 2 else RAINBOW[:n])
        horiz = "Horizontal" in fp
        r = 0.65 if horiz else 0.46  # AWG 24 in PH; 0.92 mm in PicoBlade
        if horiz:
            end = ph_plug(cx, cy, dx, dy, (white, metal, hole))
        else:
            at = pico_plug([p[1:] for p in pads], white, hole)
            pads = [(p[0], *q) for p, q in zip(pads, at)]
        for i, (num, px, py) in enumerate(pads):
            col = wm(cols[i % len(cols)])
            k = i - (n - 1) / 2
            if horiz:  # straight out of the plug, then down to the table
                pts = []
                path = ((-2, 4.15, 0), (4, 4.15, 0), (16, 2.7, 0.1),
                        (42, z_floor + r, 0.8), (97, z_floor + r, 1.5))
                if clamped:  # straight through the clamp
                    path = ((-2, 4.15, 0), (0.6, 4.15, 0), (3.2, 4.15, 0),
                            (6, 4.15, 0), (9.6, 4.15, 0), (13, 3.9, 0.02),
                            (22, 1.2, 0.1), (40, z_floor + r, 0.5),
                            (97, z_floor + r, 1.5))
                for a, zz, spread in path:
                    pts.append((end + a, py + spread * (py - cy), zz) if dx
                               else (px + spread * (px - cx), end + a, zz))
            else:
                # Vertical header: wires go up, then over the nearest edge
                top = PICO_TOP - 0.2
                ex = (BW + 6 if dx > 0 else -6) if dx else px
                ey = (BH + 6 if dy > 0 else -6) if dy else py
                pts = [(px, py, top), (px, py, top + 5),
                       (px + 0.4 * (ex - px), py + 0.4 * (ey - py),
                        top + 9),
                       (ex, ey, top + 4),
                       (ex + 30 * dx, ey + 30 * dy, z_floor + r),
                       (ex + 90 * dx + 6 * k * dy, ey + 90 * dy + 6 * k * dx,
                        z_floor + r)]
                if clamped and c["ref"] in ("J201", "J204"):
                    q = cy + 1.0 * k  # over the lid, side by side
                    pts = [(px, py, top), (px, py, top + 4),
                           (cx + 8, q, 11.6), (BW, q, 11.6),
                           (BW + 12, q, 11.2), (BW + 24, q + 0.3 * k, 5),
                           (BW + 38, q + k, z_floor + r),
                           (BW + 95, q + 4 * k, z_floor + r)]
                elif clamped:
                    pts = [(px, py, top), (px + 0.3, py, top + 1.6),
                           (px + 3, py, 8.4), (78.5, py, 7.4),
                           (81.3, py, 6.9), (84.5, py, 6.9), (87.7, py, 6.9),
                           (91, py, 6.6), (101, py + 0.3 * k, 2),
                           (115, py + k, z_floor + r),
                           (170, py + 4 * k, z_floor + r)]
                if c["ref"] == "J602":
                    pts = [(px, py, top), (px, py, top + 1)] + FAN_LEADS(i)
            wire(f"{c['ref']}_{num}", pts, 0.18 if c["ref"] == "J602"
                 else r, col)


def blower(dz=0):
    """The case's blower model (enclosure/fan_model.stl), where it sits
    under the lid: case mm, y negative down the board, z from its bottom."""
    stl = os.path.join(ENC, "fan_model.stl")
    if not os.path.exists(stl):
        log("no fan_model.stl, blower left out")
        return
    # 0.05 mm lower: touching the lid, the two surfaces would flicker
    o = stl_part("fan_model", dz - 0.05, material(
        "fan_black", (0.018, 0.018, 0.02), 0.65))
    # The top plate is steel: the upper 0.5 mm, outside the 20 mm inlet
    o.data.materials.append(material("fan_steel", (0.62, 0.62, 0.62), 0.28,
                                     1.0))
    bm = bmesh.new()
    bm.from_mesh(o.data)
    xs, ys, zs = zip(*(v.co for v in bm.verts))
    top, cx, cy = max(zs), min(xs) + 15, max(ys) - 15
    bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:],
                           plane_co=(0, 0, top - 0.5), plane_no=(0, 0, 1))
    for q in bm.faces:
        if all(v.co.z > top - 0.51 and
               math.hypot(v.co.x - cx, v.co.y - cy) > 9.8 for v in q.verts):
            q.material_index = 1
        q.smooth = False
    bm.to_mesh(o.data)
    bm.free()
    # The imported normals no longer fit the cut mesh
    if "custom_normal" in o.data.attributes:
        o.data.attributes.remove(o.data.attributes["custom_normal"])


def stl_part(name, dz, mat):
    """A part from enclosure/, lifted by dz mm."""
    before = set(bpy.data.objects)
    bpy.ops.wm.stl_import(filepath=os.path.join(ENC, name + ".stl"))
    o = (set(bpy.data.objects) - before).pop()
    o.scale = (0.001, 0.001, 0.001)
    o.location = (PAGE[0] / 1000, -PAGE[1] / 1000, dz / 1000)
    o.data.materials.clear()
    o.data.materials.append(mat)
    bpy.context.view_layer.objects.active = o
    o.select_set(True)
    bpy.ops.object.shade_smooth_by_angle(angle=math.radians(30))
    o.select_set(False)
    return o


# ---------------------------------------------------------------- POV-Ray


def pov_v(v):
    return "<%.6f,%.6f,%.6f>" % (v.x, v.z, v.y)  # Blender z-up to POV y-up


@stage("POV-Ray render")
def povray():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(OUT, "board.blend"))
    pov_scene("board", "pov_iso", W, H)


def pov_scene(name, png, w, h, sky=(0.62, 0.63, 0.65)):
    """Write the open scene as name.pov and render it as png.png."""
    s = bpy.context.scene
    dg = bpy.context.evaluated_depsgraph_get()
    path = os.path.join(OUT, name + ".pov")
    t0 = time.time()
    f = open(path, "w")
    f.write("#version 3.7;\nglobal_settings { assumed_gamma 1.0 "
            "max_trace_level 8 }\nbackground { rgb <%.2f,%.2f,%.2f> }\n" % sky)
    cam = s.camera
    fov = cam.data.angle_x
    fwd = cam.matrix_world.to_quaternion() @ Vector((0, 0, -1))
    if cam.data.type == "ORTHO":
        big = cam.data.ortho_scale  # covers the longer side
        a = big * min(1, w / h)
        # right is negative: POV-Ray is left-handed, like pov_v()
        m = cam.matrix_world.to_3x3()
        f.write("camera { orthographic location %s right %s up %s "
                "direction %s }\n" % (
                    pov_v(cam.location), pov_v(m.col[0] * a),
                    pov_v(m.col[1] * a * h / w), pov_v(fwd)))
    else:
        f.write("camera { perspective location %s look_at %s angle %.4f "
                "right x*%.5f }\n" % (pov_v(cam.location),
                                      pov_v(cam.location + fwd),
                                      math.degrees(fov), w / h))
    for o in s.objects:
        if o.type == "LIGHT":
            sz = o.data.size if o.data.type == "AREA" else 0.05
            f.write("light_source { %s color rgb %.3f area_light "
                    "<%.3f,0,0>, <0,0,%.3f>, 4, 4 adaptive 1 jitter "
                    "circular orient }\n" % (
                        pov_v(o.location),
                        0.9 if o.name.startswith(("key", "light")) and
                        "." not in o.name else 0.45, sz, sz))
    f.write("light_source { <0,4,0> color rgb 0.25 shadowless }\n")
    tris = 0
    for o in s.objects:
        if o.type not in ("MESH", "CURVE", "FONT"):
            continue
        ev = o.evaluated_get(dg)
        me = ev.to_mesh()
        me.calc_loop_triangles()
        mw = o.matrix_world
        nm = mw.to_3x3().inverted().transposed()
        # One point per vertex and normal, so sharp edges stay sharp
        verts, norms, seen, groups = [], [], {}, {}
        cn = me.corner_normals
        for t in me.loop_triangles:
            tri = []
            for v, c in zip(t.vertices, t.loops):
                q = cn[c].vector
                key = (v, round(q.x, 3), round(q.y, 3), round(q.z, 3))
                if key not in seen:
                    seen[key] = len(verts)
                    verts.append(mw @ me.vertices[v].co)
                    norms.append((nm @ q).normalized())
                tri.append(seen[key])
            groups.setdefault(t.material_index, []).append(tri)
        for mi, faces in groups.items():
            col, rough, metal = (0.6, 0.6, 0.6), 0.5, 0.0
            relief = False
            if mi < len(o.material_slots) and o.material_slots[mi].material:
                m = o.material_slots[mi].material
                bsdf = m.node_tree.nodes.get("Principled BSDF") \
                    if m.node_tree else None
                relief = bool(m.get("copper"))
                if bsdf:
                    col = tuple(bsdf.inputs["Base Color"].default_value)[:3]
                    rough = bsdf.inputs["Roughness"].default_value
                    metal = bsdf.inputs["Metallic"].default_value
                else:
                    col = tuple(m.diffuse_color)[:3]
            used = sorted({i for fc in faces for i in fc})
            idx = {v: k for k, v in enumerate(used)}
            f.write("mesh2 { vertex_vectors { %d,\n" % len(used))
            f.write(",".join(pov_v(verts[i]) for i in used))
            f.write("}\nnormal_vectors { %d,\n" % len(used))
            f.write(",".join(pov_v(norms[i]) for i in used))
            if relief:  # one uv per vertex: the board is flat
                f.write("}\nuv_vectors { %d,\n" % len(used))
                f.write(",".join("<%.6f,%.6f>" % (
                    (q.x * 1000 - PAGE[0]) / BW,
                    1 + (q.y * 1000 + PAGE[1]) / BH)
                    for q in (verts[i] for i in used)))
            f.write("}\nface_indices { %d,\n" % len(faces))
            f.write(",".join("<%d,%d,%d>" % tuple(idx[i] for i in fc)
                             for fc in faces))
            if relief:
                cu = '{ png "%s" gamma 1.0 interpolate 2' % COPPER
                f.write("}\ntexture { uv_mapping pigment { image_pattern %s }"
                        " color_map { [0 rgb <%.4f,%.4f,%.4f>] "
                        "[1 rgb <%.4f,%.4f,%.4f>] } } normal { bump_map %s "
                        "bump_size 3 } } finish { ambient 0 diffuse 0.75 "
                        "specular 0.35 roughness 0.008 reflection { 0.01, "
                        "0.15 falloff 3 } } } }\n" % (
                            cu, *MASK_FR4, *MASK_CU, cu))
                tris += len(faces)
                continue
            spec = 0.6 * (1 - rough) if metal > 0.5 else 0.12
            f.write("}\ntexture { pigment { rgb <%.4f,%.4f,%.4f> } "
                    "finish { ambient 0 diffuse %.2f specular %.3f "
                    "roughness %.4f %s } } }\n" % (
                        *col, 0.55 if metal > 0.5 else 0.75, spec,
                        max(0.001, rough * 0.05),
                        "metallic reflection 0.25" if metal > 0.5 else ""))
            tris += len(faces)
        ev.to_mesh_clear()
    f.close()
    TIMES.append(("POV-Ray scene export (Python)", time.time() - t0))
    log("POV scene: %d triangles, %.0f MB" % (
        tris, os.path.getsize(path) / 1e6))
    run([which("povray"), "+I" + path,
         "+O" + os.path.join(OUT, png + ".png"), "+W%d" % w, "+H%d" % h,
         "+A0.3", "+AM2", "+Q9", "-D", "+FN"], cwd=OUT,
        timeout=7200)

# ------------------------------------------------------------------ case


@stage("case: FreeCAD model and pictures")
def case():
    env = dict(os.environ, CASE_DIR=ENC + "/")
    run([which("FreeCADCmd", "freecadcmd", "FreeCADCmd.AppImage"),
         os.path.join(PROJ, "enclosure", "make_case.py")], cwd=ENC, env=env)


CASE_BOTTOM = -3.8  # of the aluminum plate, mm
# name: cover lift, base, board?, cables?, eye, target, half height (mm),
# picture size, up. Case coordinates: board mm, y negative.
SHOTS = {
    "top": (0, "plate", 1, 0, (33, -50, 400), (33, -50, 4), 57,
            (1500, 1600), (0, 1, 0)),
    "in_use": (0, "plate", 1, 1, (-95, -304, 290), (24, -60, 0), 76,
               (1800, 1400), (0, 0, 1)),
    "left": (0, "plate", 1, 0, (-230, -246, 230), (33, -48, 4), 58,
             (1800, 1400), (0, 0, 1)),
    "exploded": (78, "exploded", 1, 0, (238, -316, 190), (33, -48, 10),
                 102, (1700, 2000), (0, 0, 1)),
    "bottom": (0, "plate", 1, 1, (33, -50, -400), (33, -50, 4), 58,
               (1500, 1600), (0, 1, 0)),
    "right": (0, "plate", 1, 1, (238, -316, 260), (40, -54, 0), 74,
              (1800, 1400), (0, 0, 1)),
    "clamps": (0, "plate", 1, 1, (190, -316, 200), (62, -70, 8), 42,
               (1800, 1400), (0, 0, 1)),
    "usb_hood": (0, "plate", 1, 1, (-190, -290, 230), (0, -40, 3), 38,
                 (1800, 1400), (0, 0, 1)),
    "fan_below": (0, None, 0, 0, (-60, -176, -330), (20, -57, 4), 40,
                  (1300, 1700), (0, 1, 0)),
    "fan_inside": (0, "plate", 1, 0, (33, -186, 330), (33, -48, 4), 57,
                   (1600, 1700), (0, 1, 0)),
}


def case_mm(v):
    return Vector(((PAGE[0] + v[0]) / 1000, (v[1] - PAGE[1]) / 1000,
                   v[2] / 1000))


def case_shot(name, lift, base, board, wires, eye, target, half, size, up):
    s = new_scene()
    if board:
        import_board()
    if lift is not None:
        clear = name == "fan_inside"
        cov = material("cover", (0.03, 0.04, 0.054), 0.6)
        cov.node_tree.nodes["Principled BSDF"].inputs["Alpha"] \
            .default_value = 0.2 if clear else 1
        stl_part("cover", lift, cov)
        if not clear:
            stl_part("labels", lift + 0.02,
                     material("labels", (0.85, 0.85, 0.82), 0.6))
        blower(38 if lift else 0)
    if base:
        apart = base == "exploded"
        stl_part("base_frame", -30 if apart else 0, material(
            "frame", (0.75, 0.2, 0.02) if apart else (0.03, 0.04, 0.054),
            0.6))
        stl_part("thermal_pad", -18 if apart else 0,
                 material("pad", (0.15, 0.35, 0.6), 0.8))
        stl_part("polyimide_tape", -42 if apart else 0,
                 material("tape", (0.55, 0.20, 0.01), 0.25))
        clamp = material("clamp", (0.10, 0.12, 0.15), 0.6)
        up1, up2, up3 = ((-40, -26, -8) if apart else
                         (0, 13, 25) if name == "clamps" else (0, 0, 0))
        stl_part("clamps_lower", up1, clamp)
        stl_part("clamps_upper", up2, clamp)
        stl_part("clamp_strips", up2, material(
            "silicone", (0.5, 0.09, 0.05), 0.7))
        stl_part("m2_screws", up3, material(
            "screws", (0.6, 0.6, 0.6), 0.25, 1.0))
        stl_part("plate_aluminum", -55 if apart else 0,
                 material("plate", (0.6, 0.61, 0.62), 0.35, 1.0))
    if wires:
        cables(CASE_BOTTOM, True)
    elif name.startswith("fan_"):
        fan_leads()
    # Camera, and lights that move with it
    e, t, u = case_mm(eye), case_mm(target), Vector(up)
    back = (e - t).normalized()
    right = u.cross(back).normalized()
    u = back.cross(right)
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    w, h = size
    cam.ortho_scale = 2 * half / 1000 * max(1, w / h)
    o = bpy.data.objects.new("cam", cam)
    m = Matrix((right, u, back)).transposed().to_4x4()
    m.translation = t + back * 0.6
    o.matrix_world = m
    s.collection.objects.link(o)
    s.camera = o
    # From below, a key light from the top would glare on the flat blower
    key = -0.35 if name == "fan_below" else 0.35
    for (a, b, c), watts, big in (((-0.35, key, 0.45), 5.5, 0.3),
                                  ((0.45, 0.0, 0.35), 2.5, 0.5),
                                  ((0.1, 0.5, 0.05), 1.5, 0.4)):
        L = bpy.data.lights.new("light", "AREA")
        L.energy, L.size = watts, big
        q = bpy.data.objects.new("light", L)
        q.location = t + right * a + u * b + back * c
        q.rotation_euler = (t - q.location).to_track_quat("-Z", "Y") \
            .to_euler()
        s.collection.objects.link(q)
    s.world.node_tree.nodes["Background"].inputs[1].default_value = 0.7
    s.render.resolution_x, s.render.resolution_y = w, h
    s.render.film_transparent = True
    if os.environ.get("CASE_POV", "1") == "1":
        bpy.context.view_layer.update()
        pov_scene("case", "case_" + name, w, h)
        if PICS != OUT:
            shutil.copy(os.path.join(OUT, "case_" + name + ".png"),
                        os.path.join(PICS, name + ".png"))
        return
    png = os.path.join(OUT, "case_" + name + ".png")
    s.render.filepath = png
    t0 = time.time()
    bpy.ops.render.render(write_still=True)
    TIMES.append(("Blender Cycles render, case " + name, time.time() - t0))
    run([which("magick"), png, "-background", "white", "-flatten",
         os.path.join(PICS, ("" if PICS != OUT else "case_") + name
                      + ".png")])


# J602 (JST SM04B-SURS-TF, side entry): the header is 2.7 deep, its face at
# x 4.7 mm; mated with the 04SUR-32S it is 3.9 deep and 1.75 high
# (eSUR.pdf pages 1 and 3), so the plug stands 1.2 mm out of the face.
SUR_FACE, SUR_OUT = 4.7, 1.2


def FAN_LEADS(i):
    """Path of blower wire i from the back of its plug in J602 to the
    blower's lower left corner (1, 72.6), where the Delta KDB0305HA3-00C1J's
    leads leave. J602's mouth faces right (+x), so the 30 mm leads loop
    back over the plug, under the lid's pocket at x 4.5-15.5, y 72.8-79.4
    (make_case.py). The exact exit point on the blower is estimated."""
    k = 0.45 * i
    return [(9.5 + k, 77.9 - 0.8 * i, BT + 2.6),
            (10.0 + k, 76.0 - 0.4 * i, BT + 4.8),
            (6.5 + k, 73.6, 6.9), (2.0 + 0.5 * i, 72.6, 6.3)]


def sur_leads(pads):
    """JST 04SUR-32S plug in J602 (4.0 wide, 1.65 high: eSUR.pdf page 2),
    and the blower's 32 AWG leads (Delta: red +5V, black GND, blue tach,
    yellow PWM, pins 1 to 4) from its back to the blower."""
    white = material("plug", (0.93, 0.92, 0.86), 0.45)
    ys = [y for _, y in pads]
    y0, y1 = (min(ys) + max(ys)) / 2 - 2.0, (min(ys) + max(ys)) / 2 + 2.0
    box("sur_plug", SUR_FACE, SUR_FACE + SUR_OUT, y0, y1, BT + 0.05,
        BT + 1.7, white)
    for i, (_, y) in enumerate(sorted(pads, key=lambda p: -p[1])):
        wire("lead%d" % i, [(SUR_FACE + SUR_OUT - 0.3, y, BT + 0.85),
                            (SUR_FACE + 3.5, y, BT + 0.9), *FAN_LEADS(i)],
             0.18, material("lead%d" % i, WIRE_COLORS["J602"][i], 0.35))


def fan_leads():
    """The blower's wires to J602, and the plug."""
    for c in json.load(open(CONN)):
        if c["ref"] == "J602":
            sur_leads([(x - PAGE[0], y - PAGE[1]) for n, x, y in c["pads"]
                       if str(n).isdigit()])


@stage("Blender renders, case")
def case_pictures():
    pick = os.environ.get("CASE_SHOTS", ",".join(SHOTS)).split(",")
    for name in pick:
        case_shot(name, *SHOTS[name])


@stage("comparison sheet")
def compare():
    pics = [("KiCad (kicad-cli)", "kicad_iso.png"),
            ("Blender Cycles", "blender_iso.png"),
            ("POV-Ray", "pov_iso.png")]
    args = [which("magick"), "montage"]
    for label, p in pics:
        if os.path.exists(os.path.join(OUT, p)):
            args += ["-label", label, p]
    args += ["-tile", "x1", "-geometry", "800x600+12+12", "-pointsize",
             "26", "compare.png"]
    run(args, cwd=OUT)


@stage("copy into place")
def install():
    src = os.path.join(OUT, "board_connected.png")
    if os.path.exists(src):
        dst = os.path.join(PROJ, "board_connected.png")
        if os.path.exists(dst):
            shutil.copy(dst, os.path.join(OUT, "board_connected_old.png"))
        shutil.copy(src, dst)


STAGES = dict(prepare=prepare, glb=export_glb, copper=copper, kicad=kicad_render,
              case=case, case_pictures=case_pictures,
              blender=blender_render, connected=connected, povray=povray,
              compare=compare, install=install)
# "case" and "install" write outside build/render/: only when named
only = (sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else
        [k for k in STAGES if k not in ("case", "install")])
for key in only:
    STAGES[key]()
log("SUMMARY " + json.dumps(STATUS, indent=1))
log("TIMES (s):\n" + "\n".join("%8.1f  %s" % (t, n) for n, t in TIMES))
LOG.close()
