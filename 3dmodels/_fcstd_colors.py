# Pass 2 (plain Python): write GuiDocument.xml + ShapeAppearance entries (FreeCAD 1.1 format) into each FCStd
import zipfile, json, struct, re, os, sys
D=os.path.dirname(os.path.abspath(__file__))+"/"
cols={}; cols.update(json.load(open(D+"_colors.json"))); cols.update(json.load(open(D+"_colors_dip.json")))
pk=lambda r,g,b:(round(r*255)<<24)|(round(g*255)<<16)|(round(b*255)<<8)|0xff
for name,clist in sorted(cols.items()):
    fn=D+name+".FCStd"; z=zipfile.ZipFile(fn); files={n:z.read(n) for n in z.namelist() if not n.startswith('ShapeAppearance') and n!='GuiDocument.xml'}; z.close()
    objs=re.findall(r'<Object type="Part::Feature" name="([^"]+)"',files['Document.xml'].decode())
    assert len(objs)==len(clist),(name,len(objs),len(clist))
    vps=[]
    for i,(o,c) in enumerate(zip(objs,clist)):
        shiny=o.startswith(('metal','gold'))
        files['ShapeAppearance%s'%(i or '')]=struct.pack('<IIIIIffIII',1,pk(.2,.2,.2),pk(*c),pk(.6,.6,.6) if shiny else pk(0,0,0),pk(0,0,0),0.6 if shiny else 0.2,0.0,0,0,0)
        vps.append('''        <ViewProvider name="%s" expanded="0" treeRank="%d">
            <Properties Count="1" TransientCount="0">
                <Property name="ShapeAppearance" type="App::PropertyMaterialList" status="1">
                    <MaterialList file="ShapeAppearance%s" version="3"/>
                </Property>
            </Properties>
        </ViewProvider>'''%(o,i,i or ''))
    files['GuiDocument.xml']=('''<?xml version='1.0' encoding='utf-8'?>
<Document SchemaVersion="1" HasExpansion="0">
    <ViewProviderData Count="%d">
%s
    </ViewProviderData>
    <Camera settings=""/>
</Document>
'''%(len(vps),'\n'.join(vps))).encode()
    tmp=fn+'.tmp'; z=zipfile.ZipFile(tmp,'w',zipfile.ZIP_DEFLATED)
    z.writestr('Document.xml',files.pop('Document.xml'))
    for n,d in files.items(): z.writestr(n,d)
    z.close(); os.replace(tmp,fn); print(name,len(objs),'objects coloured')
