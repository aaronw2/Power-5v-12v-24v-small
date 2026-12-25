"""Low-poly, single-material model of the board for VRChat (Unity).
Usage: blender -b -P make_vr.py -- parts.glb board_top.png board_bottom.png
       OUTDIR NAME TARGET_TRIS ATLAS_PX [FLAT_DEG [hull]]
The board is a box with top/bottom pictures; the part models are
simplified and colored from a palette in the same texture."""
import bpy, bmesh, sys, os, math
from mathutils import Vector
a = sys.argv[sys.argv.index('--') + 1:]
parts, top_png, bot_png, outdir, name = a[:5]
target, apx = int(a[5]), int(a[6])
flat_deg = float(a[7]) if len(a) > 7 else 1.0
hull_mode = len(a) > 8 and a[8] == 'hull'
X0, X1, Y0, Y1, Z1 = 0.1, 0.1762, -0.128, -0.04, 0.00151   # board, metres
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=parts)
objs = [o for o in bpy.data.objects if o.type == 'MESH']

# --- atlas: top | bottom | palette ------------------------------------
H = apx // 2                     # atlas apx x H, board pictures H tall
bw = round(H * 76.2 / 88.0)
pal_x0 = 2 * bw + 8
cell = max(8, H // 64)
cols = (apx - pal_x0) // cell
img = bpy.data.images.new(name + '_atlas', apx, H, alpha=False)
pix = [0.08, 0.08, 0.08, 1.0] * (apx * H)

def paste(path, x0):
    src = bpy.data.images.load(path)
    src.scale(bw, H)
    sp = list(src.pixels)
    for y in range(H):
        row = sp[y * bw * 4:(y + 1) * bw * 4]
        pix[(y * apx + x0) * 4:(y * apx + x0 + bw) * 4] = row
    bpy.data.images.remove(src)

paste(top_png, 0)
paste(bot_png, bw)

def color_of(mat):
    if mat and mat.use_nodes:
        for n in mat.node_tree.nodes:
            if n.type == 'BSDF_PRINCIPLED':
                c = n.inputs['Base Color'].default_value
                m = n.inputs['Metallic'].default_value
                c = [c[0], c[1], c[2]]
                if m > 0.5:          # no metal shading in one material:
                    c = [min(1, v * 0.8 + 0.15) for v in c]
                return tuple(round(v, 3) for v in c)
    return (0.5, 0.5, 0.5)

palette = {}
def uv_for(col):
    if col not in palette:
        i = len(palette)
        cx, cy = pal_x0 + (i % cols) * cell, (i // cols) * cell
        for y in range(cy, cy + cell):
            for x in range(cx, cx + cell):
                pix[(y * apx + x) * 4:(y * apx + x) * 4 + 3] = col
        palette[col] = ((cx + cell / 2) / apx, (cy + cell / 2) / H)
    return palette[col]

# --- parts: clean, simplify, recolor ------------------------------------
dg = bpy.context.evaluated_depsgraph_get()
counts = {}
for o in objs:
    bpy.context.view_layer.objects.active = o
    o.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    o.select_set(False)
    bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-6)
    bm.to_mesh(o.data); bm.free()
    # flat faces first: keeps boxes (shields, bodies) exact
    m = o.modifiers.new('flat', 'DECIMATE')
    m.decimate_type = 'DISSOLVE'
    m.angle_limit = math.radians(flat_deg)
    m.delimit = {'MATERIAL'}
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.modifier_apply(modifier='flat')
    bm = bmesh.new(); bm.from_mesh(o.data)
    bmesh.ops.triangulate(bm, faces=bm.faces)
    bm.to_mesh(o.data); bm.free()
    counts[o] = len(o.data.polygons)
def main_colour(o):
    me = o.data
    area = {}
    for p in me.polygons:
        mat = me.materials[p.material_index] if me.materials else None
        c = color_of(mat)
        area[c] = area.get(c, 0) + p.area
    return max(area, key=area.get) if area else (0.5, 0.5, 0.5)

hull_colour = {}
if hull_mode:      # replace the most detailed parts by their hulls
    for o in sorted(counts, key=counts.get, reverse=True):
        if sum(counts.values()) <= target - 12:
            break
        hull_colour[o] = main_colour(o)
        bm = bmesh.new(); bm.from_mesh(o.data)
        res = bmesh.ops.convex_hull(bm, input=bm.verts)
        bmesh.ops.delete(bm, geom=[g for g in res['geom_interior'] +
                                   res['geom_unused']], context='VERTS')
        bmesh.ops.dissolve_limit(bm, angle_limit=math.radians(1.0),
                                 verts=bm.verts, edges=bm.edges)
        bmesh.ops.triangulate(bm, faces=bm.faces)
        bm.to_mesh(o.data); bm.free()
        counts[o] = len(o.data.polygons)
small = sum(n for n in counts.values() if n <= 48)
big = sum(n for n in counts.values() if n > 48)
ratio = min(1.0, max(0.02, (target - 12 - small) / max(1, big)))
for o, n in counts.items():
    if n > 48 and ratio < 1:
        m = o.modifiers.new('dec', 'DECIMATE')
        m.ratio = max(ratio, 24 / n)
        bpy.context.view_layer.objects.active = o
        bpy.ops.object.modifier_apply(modifier='dec')
for o in objs:
    me = o.data
    if not me.uv_layers:
        me.uv_layers.new(name='UVMap')
    uvl = me.uv_layers[0]
    for p in me.polygons:
        mat = me.materials[p.material_index] if me.materials else None
        u, v = uv_for(hull_colour.get(o) or color_of(mat))
        for li in p.loop_indices:
            uvl.data[li].uv = (u, v)
    me.materials.clear()

# --- board box with the pictures ----------------------------------------
bm = bmesh.new()
bmesh.ops.create_cube(bm, size=1.0)
for v in bm.verts:
    v.co = Vector((X0 if v.co.x < 0 else X1, Y0 if v.co.y < 0 else Y1,
                   0.0 if v.co.z < 0 else Z1))
uvl = bm.loops.layers.uv.new('UVMap')
edge_uv = uv_for((0.05, 0.2, 0.08))          # board edge colour
for f in bm.faces:
    nz = f.normal.z
    for l in f.loops:
        x, y = l.vert.co.x, l.vert.co.y
        fu, fv = (x - X0) / (X1 - X0), (y - Y0) / (Y1 - Y0)
        if nz > 0.5:
            l[uvl].uv = (fu * bw / apx, fv)
        elif nz < -0.5:                        # seen from below: mirrored
            l[uvl].uv = ((bw + (1 - fu) * bw) / apx, fv)
        else:
            l[uvl].uv = edge_uv
board = bpy.data.objects.new('board', bpy.data.meshes.new('board'))
bm.to_mesh(board.data); bm.free()
board.data.uv_layers[0].name = 'UVMap'
bpy.context.scene.collection.objects.link(board)

img.pixels = pix
img.filepath_raw = os.path.join(outdir, name + '_atlas.png')
img.file_format = 'PNG'
img.save()

mat = bpy.data.materials.new(name + '_mat')
mat.use_nodes = True
nt = mat.node_tree
bsdf = nt.nodes['Principled BSDF']
bsdf.inputs['Roughness'].default_value = 0.6
tex = nt.nodes.new('ShaderNodeTexImage'); tex.image = img
tex.interpolation = 'Linear'
nt.links.new(tex.outputs['Color'], bsdf.inputs['Base Color'])

# --- join, centre on the board, export --------------------------------
bpy.ops.object.select_all(action='DESELECT')
for o in objs + [board]:
    o.select_set(True)
bpy.context.view_layer.objects.active = board
bpy.ops.object.join()
ob = bpy.context.view_layer.objects.active
ob.name = name
ob.data.materials.clear(); ob.data.materials.append(mat)
for p in ob.data.polygons:
    p.material_index = 0
cx, cy = (X0 + X1) / 2, (Y0 + Y1) / 2
for v in ob.data.vertices:
    v.co.x -= cx; v.co.y -= cy
for e in [o for o in bpy.data.objects if o.type != 'MESH']:
    bpy.data.objects.remove(e)
for p in ob.data.polygons:
    p.use_smooth = False
ob.data.update()
ob.data.calc_loop_triangles()
tris = len(ob.data.loop_triangles)
bpy.ops.export_scene.gltf(filepath=os.path.join(outdir, name + '.glb'),
                          export_format='GLB', use_selection=True)
bpy.ops.export_scene.fbx(filepath=os.path.join(outdir, name + '.fbx'),
                         use_selection=True, path_mode='COPY',
                         embed_textures=True, apply_scale_options='FBX_SCALE_ALL',
                         axis_forward='-Z', axis_up='Y')
print('VRDONE', name, 'hulls', len(hull_colour), 'after flat', sum(counts.values()), 'tris', tris, 'colours', len(palette), 'ratio', round(ratio, 3))
