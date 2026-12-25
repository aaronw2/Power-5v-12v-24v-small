# Pass 1 (freecadcmd): STEP -> per-solid FCStd + colored VRML (KiCad units: 1 = 2.54 mm)
import FreeCAD, Part, json, os
D="/fast2/aaronw/kicad/Projects/Power-5v-12v-24v-small/3dmodels/"
cols={}; cols.update(json.load(open(D+"_colors.json"))); cols.update(json.load(open(D+"_colors_dip.json")))
NAMES={"WHITE":0}
def label(c):
    if c[0]>0.7 and c[2]<0.45: return "gold"
    if abs(c[0]-c[1])<0.06 and abs(c[1]-c[2])<0.06:
        return "body" if c[0]<0.3 else ("metal" if c[0]<0.84 else "white")
    return "part"
report=[]
for name,clist in sorted(cols.items()):
    shp=Part.read(D+name+".step"); sol=shp.Solids
    if len(sol)!=len(clist): report.append("%s: %d solids vs %d colors - SKIPPED"%(name,len(sol),len(clist))); continue
    # VRML
    out=["#VRML V2.0 utf8","# %s - generated from %s.step (FreeCAD), units 1 = 2.54 mm"%(name,name)]
    for s,c in zip(sol,clist):
        pts,tris=s.tessellate(0.005)
        shiny=label(c) in ("metal","gold")
        out.append("Shape { appearance Appearance { material Material { diffuseColor %.3f %.3f %.3f specularColor %s ambientIntensity 0.3 shininess %s } }"%(c[0],c[1],c[2],"0.6 0.6 0.6" if shiny else "0.1 0.1 0.1","0.6" if shiny else "0.1"))
        out.append(" geometry IndexedFaceSet { solid TRUE creaseAngle 0.5 coord Coordinate { point [")
        out.append(",\n".join("%.5f %.5f %.5f"%(p.x/2.54,p.y/2.54,p.z/2.54) for p in pts))
        out.append("] } coordIndex [")
        out.append(",\n".join("%d,%d,%d,-1"%t for t in tris))
        out.append("] } }")
    open(D+name+".wrl","w").write("\n".join(out)+"\n")
    # FCStd (one object per solid, named by role; colours added in GUI pass)
    doc=FreeCAD.newDocument("m")
    cnt={}
    for s,c in zip(sol,clist):
        l=label(c); cnt[l]=cnt.get(l,0)+1
        o=doc.addObject("Part::Feature","%s%03d"%(l,cnt[l])); o.Shape=s
    doc.saveAs(D+name+".FCStd"); FreeCAD.closeDocument(doc.Name)
    report.append("%s: %d solids OK"%(name,len(sol)))
open(D+"_pass1.log","w").write("\n".join(report)+"\n")
