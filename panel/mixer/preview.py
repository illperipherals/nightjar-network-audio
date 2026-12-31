"""Draws preview.png and the guide's mixer-live.png from the real page and stylesheet: python3 preview.py. The font and the row of buttons are stand-ins."""
import re, subprocess
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
here=Path(__file__).resolve().parent
PALETTE=[(255,255,255),(255,45,41),(255,101,46),(252,141,13),(255,217,0),(255,255,0),(153,255,0),(64,255,64),(0,232,153),(0,232,233),(0,201,255),(58,136,255),(119,99,255),(174,94,255),(219,78,255),(255,64,239),(255,51,114)]
rules=[]
for sel,body in re.findall(r"(Label[^\n{]*?)\s*\{([^}]*)\}",(here/"style.txt").read_text()):
    m=re.fullmatch(r"Label(?:\.(\w+)|#(\w+))(?:\[(\w+)=(\w+)\])?",sel.strip()); assert m,sel
    rules.append((m.groups(),dict(x.strip().split(":",1) for x in body.split(";") if x.strip())))
def style(cls,ident,look,frame):
    s={}
    for (c,i,a,v),d in rules:
        if (c==cls or i==ident) and (not a or {"look":look,"frame":frame}[a]==v): s.update({k:x.strip() for k,x in d.items()})
    return s
def rgb(t): return (0,0,0) if t=="$colorBlack" else tuple(map(int,re.findall(r"\d+",t)))
def font(z): return ImageFont.truetype("/usr/share/fonts/opentype/inter/Inter-Medium.otf",z)
def draw(which):
    out=Image.new("RGBA",(960,272),(0,0,0,255)); g=ImageDraw.Draw(out)
    lines=subprocess.run(["lua5.4","preview.lua",which],cwd=here,capture_output=True,text=True,check=True).stdout.splitlines()
    for l in lines:
        f=l.split("\t")
        if f[0]=="button":
            x=(int(f[1])-1)*120; g.rectangle([x+2,3,x+117,30],fill=(225,225,225) if f[3]=="1" else (52,52,52)); g.text((x+60,17),f[2],font=font(13),fill=(0,0,0) if f[3]=="1" else (210,210,210),anchor="mm"); continue
        side,x,y,cls,ident,look,frame,color,text=f; s=style(cls,ident,look,frame); w,h=int(s["width"]),int(s["height"]); x,y=int(x)+480*int(side),int(y)
        assert x-480*int(side)+w<=480 and y+h<=272,ident
        if "image" in s:
            i=Image.open(here/"pictures"/re.search(r"([\w-]+\.png)",s["image"])[1]).convert("RGBA"); n=int(s.get("animations",1)); assert i.size==(w,h*n),(ident,i.size)
            k=int(s.get("animation-index",0)); out.alpha_composite(i.crop((0,h*k,w,h*k+h)),(x,y))
        if "background-color-palette" in s: g.rectangle([x,y,x+w-1,y+h-1],fill=PALETTE[int(color)])
        if text:
            t=font(int(s["font-size"])); left=s["horizontal-alignment"]=="left"
            if t.getlength(text)>w: print("wide:",text,t.getlength(text),w)
            g.text((x if left else x+w/2,y+h/2),text,font=t,fill=rgb(s["foreground-color"]),anchor="lm" if left else "mm")
    return out
s=Image.new("RGB",(960,3*272+2*14),(0,0,0))
for n,k in enumerate(("full","few","none")): s.paste(draw(k).convert("RGB"),(0,n*286))
s.save(here/"preview.png")
both=Image.new("RGB",(960,2*272+14),(0,0,0))
for n,k in enumerate(("full","caught")): both.paste(draw(k).convert("RGB"),(0,n*286))
both.save(here.parents[1]/"docs/images/mixer-live.png")
