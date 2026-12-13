#!/usr/bin/env python3
"""Icône de l'appli BLE-Companion : écrit les VectorDrawable (premier plan, monochrome, notification) et un aperçu.
Usage : python3 tools/app_icon.py   (depuis la racine du dépôt ; nécessite cairosvg et Pillow pour l'aperçu)
"""
import os
import math, cairosvg, io
from PIL import Image, ImageDraw
RES="BLE-Companion/app/src/main/res/drawable"
BG="#0B131B"; TRACK="#1E2B38"; ACC="#19D3FF"; WHITE="#FFFFFF"
C=54; R=25
def pt(deg, r=R): a=math.radians(deg); return (C+r*math.cos(a), C+r*math.sin(a))
f=lambda p: f"{p[0]:.2f},{p[1]:.2f}"
a0=pt(135); a1=pt(45); aa=pt(330)
track=f"M{f(a0)} A{R},{R} 0 1,1 {f(a1)}"
active=f"M{f(a0)} A{R},{R} 0 1,1 {f(aa)}"
nd=pt(300,19)
needle=f"M{C},{C} L{f(nd)}"
hub=f"M{C-4.5},{C} a4.5,4.5 0 1,0 9,0 a4.5,4.5 0 1,0 -9,0"
bt="M49.8,69.6 L58.2,77 L54,80.8 L54,63.2 L58.2,67 L49.8,74.4"
# (path, fill, stroke, width)
fg=[(track,None,TRACK,6),(active,None,ACC,6),(needle,None,WHITE,4),(hub,WHITE,None,0),(bt,None,ACC,2.2)]

def svg(layers, bg=None, size=108):
    s=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 108 108" width="{size}" height="{size}">'
    if bg: s+=f'<rect width="108" height="108" fill="{bg}"/>'
    for d,fill,st,w in layers:
        s+=f'<path d="{d}" fill="{fill or "none"}"'+(f' stroke="{st}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"' if st else '')+'/>'
    return s+'</svg>'

def vd(layers, mono=False):
    x='<?xml version="1.0" encoding="utf-8"?>\n<!-- Icône BLE-Companion : compteur (arc, aiguille) et lien Bluetooth. Généré par tools/app_icon.py -->\n'
    x+='<vector xmlns:android="http://schemas.android.com/apk/res/android"\n    android:width="108dp" android:height="108dp"\n    android:viewportWidth="108" android:viewportHeight="108">\n'
    for d,fill,st,w in layers:
        if mono and st==TRACK: continue
        c=lambda v: "#FFFFFFFF" if mono else v
        x+=f'    <path android:pathData="{d}"'
        if fill: x+=f'\n        android:fillColor="{c(fill)}"'
        if st: x+=f'\n        android:strokeColor="{c(st)}" android:strokeWidth="{w}"\n        android:strokeLineCap="round" android:strokeLineJoin="round"'
        x+=' />\n'
    return x+'</vector>\n'

open(os.path.join(RES,"ic_launcher_foreground.xml"),"w").write(vd(fg))
open(os.path.join(RES,"ic_launcher_monochrome.xml"),"w").write(vd(fg,mono=True))
# notification 24dp : même dessin, blanc, recadré (viewport 30..78)
nv=vd(fg,mono=True).replace('android:width="108dp" android:height="108dp"','android:width="24dp" android:height="24dp"').replace('android:viewportWidth="108" android:viewportHeight="108"','android:viewportWidth="56" android:viewportHeight="56"')
nv=nv.replace('<vector','<vector').replace('    <path','    <group android:translateX="-26" android:translateY="-25">\n    <path',1).replace('</vector>','    </group>\n</vector>')
open(os.path.join(RES,"ic_stat_bike.xml"),"w").write(nv)

# aperçu : formes rond, squircle, carré arrondi, goutte + monochrome
S=432
full=Image.open(io.BytesIO(cairosvg.svg2png(bytestring=svg(fg,BG,S).encode()))).convert("RGBA")
mono=Image.open(io.BytesIO(cairosvg.svg2png(bytestring=svg([(d,"#DDE7FF" if fi else None,"#DDE7FF" if st else None,w) for d,fi,st,w in fg if st!=TRACK],"#2B3A55",S).encode()))).convert("RGBA")
def mask(kind):
    m=Image.new("L",(S,S),0); d=ImageDraw.Draw(m)
    inset=S*18/108; box=[inset,inset,S-inset,S-inset]
    if kind=="rond": d.ellipse(box,fill=255)
    elif kind=="carré": d.rounded_rectangle(box,radius=S*0.09,fill=255)
    elif kind=="squircle": d.rounded_rectangle(box,radius=S*0.22,fill=255)
    else:
        d.rounded_rectangle(box,radius=S*0.30,fill=255); d.rectangle([S/2,S/2,box[2],box[3]],fill=255)
    return m
out=Image.new("RGBA",(5*S+60,S+40),(240,242,245,255))
for i,k in enumerate(["rond","squircle","carré","goutte"]):
    t=Image.new("RGBA",(S,S),(0,0,0,0)); t.paste(full,(0,0),mask(k)); out.alpha_composite(t,(10+i*(S+10),20))
t=Image.new("RGBA",(S,S),(0,0,0,0)); t.paste(mono,(0,0),mask("rond")); out.alpha_composite(t,(10+4*(S+10),20))
out=out.resize((out.width//2,out.height//2),Image.LANCZOS); out.save("app_icon_preview.png")
