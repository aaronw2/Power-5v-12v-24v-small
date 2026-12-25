# 3D models of the board (revision 1.1.0)

Sizes are in metres. The board is 76.2 × 88.0 mm (3.00 × 3.46 in).
Parts that are not fitted (J201, Q201) are left out.

| File | For | Triangles | Size |
|---|---|---|---|
| `Power-5v-12v-24v-small.glb` | Windows 3D Viewer, browsers, Blender | 896 k | 46 MB |
| `…_VRChat_PC.glb` / `.fbx` | VRChat on PC (Unity) | 30 k | 6 MB / 4 MB |
| `…_VRChat_Quest.glb` / `.fbx` | VRChat on Quest and Android | 13 k | 2 MB / 1.5 MB |

Each VRChat model has one mesh, one material and one texture
(`…_atlas.png`, 4096 or 2048 px). The FBX also contains the texture.
The board itself is a box with the KiCad 3D-viewer pictures of its top
and bottom. The parts are simplified models of the KiCad ones, coloured
from a small palette in the same texture. The Quest model shows each part
by its outer shape.

## Unity / VRChat

1. Drop the `.fbx` and the `_atlas.png` into the Unity project's Assets.
2. Under Materials in the Import Settings, choose Extract Textures,
   then Extract Materials.
3. For the shader, use VRChat/Mobile/Standard Lite on Quest. On PC,
   Standard works fine.
4. The board is life-size (8.8 cm). Change the Scale Factor to make it bigger.

## Rebuilding

The full model:

    kicad-cli pcb export glb --no-dnp --subst-models --include-tracks \
      --include-pads --include-zones --include-silkscreen \
      --include-soldermask -o Power-5v-12v-24v-small.glb \
      ../../Power-5v-12v-24v.kicad_pcb

The VRChat models are built by `make_vr.py` (Blender 5.3). It takes:

- a parts-only GLB (`--no-dnp --subst-models --no-board-body`),
- top and bottom pictures of the bare board from `kicad-cli pcb render`,
  cropped to the board edge.

See the script's header for its arguments. The PC model used
`30000 4096`, and the Quest model `10000 2048 1 hull`.
