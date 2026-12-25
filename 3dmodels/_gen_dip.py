import FreeCAD, Part, Import, json
from FreeCAD import Vector as V
OUT="/fast2/aaronw/kicad/Projects/Power-5v-12v-24v-small/3dmodels/"
def box(x0,y0,z0,x1,y1,z1): return Part.makeBox(x1-x0,y1-y0,z1-z0,V(x0,y0,z0))
BLACK=(0.1,0.1,0.1); WHITE=(0.95,0.95,0.95); TIN=(0.82,0.82,0.84); MARK=(0.9,0.9,0.9)
BX,BY,H=2.70,5.88,2.30
body=box(-BX,-BY,0.15,BX,BY,H)
acts=[]
for i in range(8):
    y=4.445-1.27*i                       # model y = -footprint y; pin1 row at fp y=-4.445 -> model +4.445
    body=body.cut(box(-1.6,y-0.32,H-0.5,1.6,y+0.32,H+0.1))
    acts.append((box(-1.3,y-0.28,H-0.5,-0.3,y+0.28,H-0.12),WHITE))   # actuator in OFF/left position
parts=[(body,BLACK)]+acts
for i in range(8):
    y=4.445-1.27*i
    for sgn in (-1,1):
        foot=box(sgn*3.175 if sgn>0 else -4.175, y-0.2, 0, 4.175 if sgn>0 else -3.175, y+0.2, 0.15)
        riser=box(sgn*2.95 if sgn>0 else -3.175, y-0.2, 0, 3.175 if sgn>0 else -2.95, y+0.2, 0.9)
        arm=box(BX if sgn>0 else -3.175, y-0.2, 0.75, 3.175 if sgn>0 else -BX, y+0.2, 0.9)
        parts += [(foot.fuse(riser).fuse(arm),TIN)]
parts.append((Part.makeCylinder(0.25,0.01,V(-2.1,5.3,H)),MARK))
d=FreeCAD.newDocument("dip"); comp=d.addObject("Part::Feature","model"); comp.Shape=Part.makeCompound([p for p,c in parts])
Import.export([comp],OUT+"SW_DIP_SPSTx08_Slide_XKB_DSHP08TS-S.step")
json.dump({"SW_DIP_SPSTx08_Slide_XKB_DSHP08TS-S":[c for p,c in parts]},open(OUT+"_colors_dip.json","w")); print("DONE",len(parts))
