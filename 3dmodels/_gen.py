import FreeCAD, Part, Import, json
from FreeCAD import Vector as V
OUT="/fast2/aaronw/kicad/Projects/Power-5v-12v-24v-small/3dmodels/"
BODY=(0.15,0.15,0.15); METAL=(0.8,0.8,0.82); WHITE=(0.95,0.95,0.92); MARK=(0.85,0.85,0.85); LENS=(0.98,0.95,0.70); IND=(0.22,0.22,0.24); BEIGE=(0.93,0.90,0.80); GOLD=(0.85,0.70,0.30)
def box(x0,y0,z0,x1,y1,z1): return Part.makeBox(x1-x0,y1-y0,z1-z0,V(x0,y0,z0))
def cyl(x,y,z0,r,h): return Part.makeCylinder(r,h,V(x,y,z0))
colors={}
def save(name,parts):
    d=FreeCAD.newDocument(name.replace('-','_').replace('.','_'))
    objs=[]
    for i,(s,c) in enumerate(parts):
        o=d.addObject("Part::Feature","p%d"%i); o.Shape=s; objs.append(o)
    comp=d.addObject("Part::Feature","model"); comp.Shape=Part.makeCompound([o.Shape for o in objs])
    Import.export([comp],OUT+name+".step")
    colors[name]=[c for s,c in parts]
def qfn(name,L,W,H,pins,pin1,ep=None):
    # pins: list of (x,y,dx,dy) model coords
    parts=[(box(-L/2,-W/2,0.02,L/2,W/2,H),BODY)]
    for (x,y,dx,dy) in pins: parts.append((box(x-dx/2,y-dy/2,0,x+dx/2,y+dy/2,0.2),METAL))
    if ep: parts.append((box(-ep[0]/2,-ep[1]/2,0,ep[0]/2,ep[1]/2,0.02),METAL))
    parts.append((cyl(pin1[0],pin1[1],H,0.15,0.01),MARK))
    save(name,parts)
# LED_WS2812_2020 is built by ~/kicad/library/aaron/scripts/worldsemi/gen_model_led_ws2812-2020.py
# SOT-762-1 DHVQFN-14 2.5x3.0x0.85, center model (0,0.05); pins: footprint coords -> model (x,-y)
fp={1:(-1.45,0.25),14:(-1.45,-0.25),7:(1.45,0.25),8:(1.45,-0.25)}
for i,x in zip(range(2,7),(-1.0,-0.5,0,0.5,1.0)): fp[i]=(x,1.2)
for i,x in zip(range(9,14),(1.0,0.5,0,-0.5,-1.0)): fp[i]=(x,-1.3)
pins=[]
for n,(x,y) in fp.items():
    my=-y
    if n in (1,14,7,8): pins.append((x+(0.15 if x>0 else -0.15)*0+ (0.0),my,0.4,0.24))
    else: pins.append((x,my,0.24,0.4))
# body centered at model y=+0.05
pp=[]
for (x,y,dx,dy) in pins:
    if dx>dy: x=1.5-0.2 if x>0 else -1.5+0.2
    else: y=(0.05+1.25-0.2) if y>0.05 else (0.05-1.25+0.2)
    pp.append((x,y,dx,dy))
parts=[(box(-1.5,0.05-1.25,0.02,1.5,0.05+1.25,0.85),BODY)]+[(box(x-dx/2,y-dy/2,0,x+dx/2,y+dy/2,0.2),METAL) for x,y,dx,dy in pp]+[(box(-0.7,0.05-0.45,0,0.7,0.05+0.45,0.02),METAL),(cyl(-1.05,-0.75,0.85,0.15,0.01),MARK)]
save("SOT-762-1_DHVQFN-14_2.5x3mm",parts)
# TI RYQ0021B VQFN-HR 3x5x1.0 ; footprint pads -> model
fpp=[(-2.4,-0.75,.6,.25),(-2.4,-0.25,.6,.25),(-2.4,0.25,.6,.25),(-2.4,0.75,.6,.25),(2.4,0.75,.6,.25),(2.4,0.25,.6,.25),(2.4,-0.25,.6,.25),(2.4,-0.75,.6,.25),
     (-2.04,1.375,.25,.65),(-1.54,1.4,.25,.6),(1.54,1.4,.25,.6),(2.04,1.375,.25,.65),(2.04,-1.375,.25,.65),(1.54,-1.4,.25,.6),(-1.54,-1.4,.25,.6),(-2.04,-1.375,.25,.65),
     (-1.04,0,.25,3.4),(-0.54,0,.25,3.4),(0,0,.25,3.4),(0.54,0,.25,3.4),(1.04,0,.25,3.4)]
parts=[(box(-2.5,-1.5,0.02,2.5,1.5,1.0),BODY)]
for x,y,dx,dy in fpp:
    if dy>3: parts.append((box(x-dx/2+0.02,-1.4,0,x+dx/2-0.02,1.4,0.02),METAL)); continue
    my=-y
    if dx>dy: x0,x1=(2.5-0.45,2.5) if x>0 else (-2.5,-2.5+0.45); parts.append((box(x0,my-dy/2,0,x1,my+dy/2,0.2),METAL))
    else: y0,y1=(1.5-0.45,1.5) if my>0 else (-1.5,-1.5+0.45); parts.append((box(x-dx/2,y0,0,x+dx/2,y1,0.2),METAL))
parts.append((cyl(-2.0,0.95,1.0,0.15,0.01),MARK))
save("Texas_RYQ0021B_VQFN-HR-21_3x5mm_P0.5mm",parts)
# PicoBlade 53047 vertical: housing x[-1.55,(n-1)*1.25+1.55], model y[-1.2,2.1], h 4.2 ; pins 0.32 sq, z -2.8..3.6
for n,pn in ((3,"0310"),(6,"0610")):
    x1=(n-1)*1.25+1.55
    h=box(-1.55,-1.2,0,x1,2.1,4.2).cut(box(-1.15,-0.8,0.8,x1-0.4,1.7,4.3))
    parts=[(h,BEIGE)]
    for i in range(n): parts.append((box(i*1.25-0.16,-0.16,-2.8,i*1.25+0.16,0.16,3.6),GOLD))
    save("Molex_PicoBlade_53047-%s_1x%02d_P1.25mm_Vertical"%(pn,n),parts)
# D_0402: 1.0x0.5x0.35, cathode (pad1) at -x
save("D_0402_1005Metric",[(box(-0.3,-0.25,0,0.3,0.25,0.35),BODY),(box(-0.5,-0.25,0,-0.3,0.25,0.35),METAL),(box(0.3,-0.25,0,0.5,0.25,0.35),METAL),(box(-0.25,-0.25,0.35,-0.12,0.25,0.36),MARK)])
# Bourns SRP7028A 7.3x6.6x2.8, terminals at +-x
save("L_Bourns_SRP7028A_7.3x6.6mm",[(box(-3.65,-3.3,0.05,3.65,3.3,2.8),IND),(box(-3.75,-1.6,0,-1.6,1.6,0.05),METAL),(box(1.6,-1.6,0,3.75,1.6,0.05),METAL),(box(-3.75,-1.6,0,-3.65,1.6,1.2),METAL),(box(3.65,-1.6,0,3.75,1.6,1.2),METAL)])
# TI DPY0002A X1SON 1.0x0.6x0.45 (drawing 4224561), pads 0.25x0.5 at x +-0.325, pin 1 at -x
save("Texas_DPY0002A_X1SON-2_1x0.6mm_P0.65mm",[(box(-0.5,-0.3,0.02,0.5,0.3,0.45),BODY),(box(-0.45,-0.25,0,-0.2,0.25,0.02),METAL),(box(0.2,-0.25,0,0.45,0.25,0.02),METAL),(box(-0.40,-0.2,0.45,-0.32,0.2,0.455),MARK)])
# Semtech DFN-6 1.6x1.6x0.55 (TDS2211P datasheet rev 2.6 p.8), leads 0.25x0.35 at 0.5 pitch, pin 1 at -x +y
save("DFN-6_Semtech_1.6x1.6mm_P0.5mm",[(box(-0.8,-0.8,0.02,0.8,0.8,0.55),BODY)]+[(box(x,y-0.125,0,x+0.35,y+0.125,0.02),METAL) for x in (-0.8,0.45) for y in (-0.5,0,0.5)]+[(cyl(-0.55,0.55,0.55,0.1,0.005),MARK)])
# TI RGV0016A VQFN-16 4.0x4.0x0.9 (U302 INA3221, drawing 4219037/A), leads 0.55x0.3 at 0.65 pitch, EP 2.16, pin 1 at -x +y
_l=[-0.975,-0.325,0.325,0.975]
save("Texas_RGV0016A_VQFN-16-1EP_4x4mm_P0.65mm_EP2.1x2.1mm",[(box(-2,-2,0.02,2,2,0.9),BODY)]
     +[(box(min(sx*1.45,sx*2.01),y-0.15,0,max(sx*1.45,sx*2.01),y+0.15,0.2),METAL) for sx in (-1,1) for y in _l]
     +[(box(x-0.15,min(sy*1.45,sy*2.01),0,x+0.15,max(sy*1.45,sy*2.01),0.2),METAL) for sy in (-1,1) for x in _l]
     +[(box(-1.08,-1.08,0,1.08,1.08,0.02),METAL),(cyl(-1.5,1.5,0.9,0.2,0.005),MARK)])
json.dump(colors,open(OUT+"_colors.json","w"))
print("DONE",list(colors))
