"""Draws light_pipes_section.png: plan sections of the cover through the
light-pipe block and the lid, with the LEDs, pipe heads and the webs
between the drilled holes. Run: FreeCADCmd light_pipes_section.py"""
import Part, FreeCAD as App, math
import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
from matplotlib.patches import Rectangle, Circle
E=__import__('os').path.dirname(__import__('os').path.abspath(__file__)) + '/'
src=open(E+'make_case.py').read(); src=src[:src.rindex('if SERIAL:')]
g={'__name__':'mc'}; exec(compile(src,'mc','exec'),g)
c=Part.read(E+'cover.step')
fig,axs=plt.subplots(1,2,figsize=(11,6.2))
for ax,(z,title) in zip(axs,((6.4,'block under the lid, z 6.4 mm'),(9.3,'lid, z 9.3 mm: the recess and the label lines'))):
    for w in c.slice(App.Vector(0,0,1),z):
        for e in w.Edges:
            pts=e.discretize(Deflection=0.01)
            xs=[p.x for p in pts]; ys=[-p.y for p in pts]
            if max(xs)<-1.5 or min(xs)>7 or max(ys)<28 or min(ys)>42: continue
            ax.plot(xs,ys,'k-',lw=1)
    for led,(x,y) in zip(('D101','D102','D103','D501'),((2.7,31.4),(2.7,33.1),(2.7,34.9),(2.7,36.6))):
        ax.add_patch(Rectangle((x-0.8,y-0.4),1.6,0.8,fc='orange',alpha=0.35,ec='orange'))
        ax.text(0.2,y,led,fontsize=7,va='center',color='darkorange')
    ax.add_patch(Rectangle((1.4,38.2),2.0,2.0,fc='orange',alpha=0.25,ec='orange')); ax.text(0.2,39.2,'D201',fontsize=7,color='darkorange')
    for (x,y) in g['PIPES']:
        ax.add_patch(Circle((x,y),1.07/2,fc='none',ec='b',lw=0.8,ls='--'))
        ax.add_patch(Circle((x,y),g['PIPE_HEAD']/2,fc='none',ec='g',lw=0.6))
    P=g['PIPES']
    for a,b in zip(P,P[1:]):
        d=math.dist(a,b)-1.07; m=((a[0]+b[0])/2,(a[1]+b[1])/2)
        ax.text(m[0]+0.9,m[1],'%.2f'%d,fontsize=7,color='b',va='center')
    ax.set_xlim(-1.5,7); ax.set_ylim(41.5,28.5); ax.set_aspect('equal'); ax.set_title(title,fontsize=10)
    ax.set_xlabel('x, mm (board)'); ax.set_ylabel('y, mm (board)')
fig.suptitle('Light pipes in the cover: holes drilled to 1.07 mm (blue, dashed) with webs in mm, pipe heads (green), LEDs (orange)',fontsize=9)
plt.tight_layout(); plt.savefig(E+'light_pipes_section.png',dpi=130)
print('ok')
