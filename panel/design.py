"""Draws the panels, knob strips, thumbnails and names. Needs Pillow and rsvg-convert.

Brass is what you can change, and the network. Cream is a reading, and the local sound. Green, yellow and red are
for lamps and the meter only. make_overlay.py has the same two colours for the value texts.
"""
import io, math, subprocess
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter
here=Path(__file__).resolve().parent; F="Avenir Next"
BODY,PLATE,WELL,EDGE,LIGHT="#292b26","#30332d","#171b17","#11120f","#5a5d50"
CREAM,LABEL,BRASS,MUTED="#f1e7cc","#c1c3ad","#ffc36a","#8f927f"
rgb=lambda h: tuple(int(h[i:i+2],16) for i in (1,3,5))
P={"send":dict(name="SEND",sub="SOUND TO NETWORK",labels=["ENABLE","LEVEL","STATUS","SIGNAL","CHANNEL NAME","DEVICES","LINK TEMPO","SKIPPED"],
     notes={5:("Connected","over Link"),6:("BPM of the","Link session"),7:("Blocks not sent,","last minute")}),
   "send-stems":dict(name="SEND",sub="STEMS TO SD CARD",labels=["RECORD STEMS","STEMS","LENGTH","SOUND NAME"],page=2,
     notes={2:("Of this","recording")}),
   "receive":dict(name="RECEIVE",sub="NETWORK TO SOUND",labels=["ENABLE","LEVEL","CHANNEL","DELAY","ALIGN","STATUS","SUGGESTED","SIGNAL"],
     notes={6:("Turn to set","Delay to this")}),
   "receive-details":dict(name="RECEIVE",sub="DETAILS",labels=["DEVICES","LINK TEMPO","LOST","GAPS","RESERVE","STREAM RATE","LEFT OUT","MEMORY"],page=2,
     notes={0:("Connected","over Link"),1:("BPM of the","Link session"),2:("Packets lost or","late, last minute"),3:("Dropouts,","last minute"),4:("Audio in hand,","lowest"),5:("Sample rate of","the sender"),6:("Skipped by the","sender, last min."),7:("Audio that Catch","can loop")}),
   "receive-catch":dict(name="RECEIVE",sub="CATCH",labels=["CATCH","LENGTH","PADS","LOOP"],page=3,
     notes={3:("What the","pads play")})}
def svg(w,h,body,scale=1):
    s=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}">{body}</svg>'
    return Image.open(io.BytesIO(subprocess.run(["rsvg-convert","-w",str(int(w*scale))],input=s.encode(),capture_output=True,check=True).stdout)).convert("RGBA")
def text(x,y,t,size,fill,w=600,ls=0,a="start"): return f'<text x="{x}" y="{y}" font-family="{F}" font-weight="{w}" font-size="{size}" letter-spacing="{ls}" text-anchor="{a}" fill="{fill}">{t}</text>'
def box(x,y,w,h,fill,r=5): return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="{fill}" stroke="{EDGE}" stroke-width="1.5"/><path d="M{x+r} {y+h-.5}H{x+w-r}" stroke="{LIGHT}" stroke-width="1"/>'
def head(x,y,c): return f'<path d="M{x-8} {y-5}L{x} {y}L{x-8} {y+5}Z" fill="{c}"/>'
def line(d,c): return f'<path d="{d}" fill="none" stroke="{c}" stroke-width="2"/>'
def route(key):   # where the sound goes
    send=key=="send"
    if key=="send-stems": return (text(618,36,"EVERY SEND",10.5,LABEL,600,.8)+line("M700 32H776",BRASS)+head(782,32,BRASS)+text(790,36,"SD CARD",10.5,BRASS,600,.8))
    if send: return (text(618,27,"SOUND",10.5,LABEL,600,.8)+line("M664 23H766",CREAM)+head(772,23,CREAM)+text(780,27,"OUTPUT",10.5,LABEL,600,.8)
        +f'<circle cx="706" cy="23" r="3.5" fill="{BRASS}"/>'+line("M706 23V42H766",BRASS)+head(772,42,BRASS)+text(780,46,"NETWORK",10.5,BRASS,600,.8))
    return (text(618,36,"NETWORK",10.5,BRASS,600,.8)+line("M680 32H702",BRASS)+box(702,21,56,22,WELL,4)+text(730.4,36,"DELAY",10,LABEL,600,.8,"middle")
        +line("M759 32H780",CREAM)+head(786,32,CREAM)+text(793,36,"SOUND",10.5,LABEL,600,.8))
def arrow(x,y,c,out,s):
    d=1 if out else -1
    return f'<path d="M{x-d*s*1.6} {y}H{x+d*s}M{x+d*s*.2} {y-s*.8}L{x+d*s} {y}L{x+d*s*.2} {y+s*.8}" fill="none" stroke="{c}" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>'
BADGE=Image.open(here/"ableton-link-badge-black.png")   # Ableton's own badge: only ever scaled, black version on dark
def badge(img,x,y,w):
    b=BADGE.resize((w,round(w*BADGE.height/BADGE.width)),Image.LANCZOS); img.alpha_composite(b,(x,round(y-b.height/2)))
NIGHTJAR=Image.open(here/"nightjar-logo.png").convert("RGBA"); NIGHTJAR=NIGHTJAR.crop(NIGHTJAR.getchannel("A").point(lambda v:255*(v>40)).getbbox())   # Nightjar's logo, only ever scaled
def nightjar(img,right,y,h):
    n=NIGHTJAR.resize((round(h*NIGHTJAR.width/NIGHTJAR.height),h),Image.LANCZOS); img.alpha_composite(n,(right-n.width,y)); return n.width
def panel(key):
    p=P[key]; W,H=960,237
    b=f'<rect width="{W}" height="{H}" fill="{BODY}"/>'
    # left: title, where the plug-in is and the CPU load (NightjarPanelPage.lua writes them), what it does and the page
    b+=box(6,4,466,54,PLATE)+f'<rect x="6" y="4" width="5" height="54" rx="1" fill="{BRASS}"/>'
    b+=text(22,24,"NIGHTJAR",11.5,BRASS,700,2.6)+text(22,47,p["name"],22,CREAM,700,2.6)+box(226,11,240,32,WELL)
    b+=box(6,62,466,25,WELL)+text(22,79,p["sub"],11,LABEL,600,1.8)
    # right: badge, route and logo, and below them the meter in a window of its own
    b+=box(488,4,466,54,PLATE)+route(key)+box(488,62,466,25,WELL)
    for i,l in enumerate(p["labels"]):
        x=120*i+60
        if i in p["notes"]: b+="".join(text(x,121+17*k,n,12.5,LABEL,500,0,"middle") for k,n in enumerate(p["notes"][i]))
        b+=text(x,180,l,12,LABEL,600,1,"middle")+box(x-55,189,110,30,WELL)
    i=svg(W,H,b); badge(i,496,31,104); nightjar(i,948,8,46)
    return i
Q=4
def strip(draw):
    out=Image.new("RGBA",(66,66*64))
    for n in range(64):
        i=Image.new("RGBA",(66*Q,66*Q)); draw(i,n); out.paste(i.resize((66,66),Image.LANCZOS),(0,66*n))
    return out
def ray(g,a,r1,r2,fill,w): c=33*Q; g.line([c+r1*Q*math.cos(a),c+r1*Q*math.sin(a),c+r2*Q*math.cos(a),c+r2*Q*math.sin(a)],fill=fill,width=round(w*Q))
def knob(i,n):
    g=ImageDraw.Draw(i); c=33*Q; v=n/63
    for k in range(25): ray(g,math.radians(135+270*k/24),26,31,rgb(BRASS)+(255,) if n and k/24<=v+.001 else (94,97,84,255),2)
    for r in range(21*Q,0,-2): s=1-r/(21*Q); g.ellipse([c-r,c-r,c+r,c+r],fill=(round(46+16*s),round(49+16*s),round(43+15*s),255))
    g.ellipse([c-21*Q,c-21*Q,c+21*Q,c+21*Q],outline=(122,125,110,255),width=round(1.5*Q))
    ray(g,math.radians(135+270*v),8,18,rgb(BRASS)+(255,),3.5)
def switch(i,n):
    on=n>=32; g=ImageDraw.Draw(i); c=rgb(BRASS) if on else (143,146,127)
    g.rounded_rectangle([5*Q,20*Q,61*Q,46*Q],5*Q,fill=rgb(WELL)+(255,),outline=rgb(LIGHT)+(255,),width=Q)
    x=34 if on else 8; g.rounded_rectangle([x*Q,23*Q,(x+24)*Q,43*Q],3*Q,fill=(138,90,38,255) if on else (62,65,57,255),outline=c+(255,),width=Q)
    for y in (29,33,37): g.line([(x+6)*Q,y*Q,(x+18)*Q,y*Q],fill=c+(255,),width=round(1.4*Q))
OFF,PALE,YELLOW,GREEN,ORANGE,RED=(58,61,53),(232,232,220),(255,210,60),(134,214,96),(255,138,40),(240,76,64)
LAMPS={"send-lamp":[OFF,PALE,GREEN,YELLOW,RED],                          # Off, Waiting, Sending, Tempo differs, In use
       "stems-lamp":[PALE,RED,YELLOW,GREEN,ORANGE,ORANGE,ORANGE],         # Ready, Recording, Saving, Saved, No card, Can't write, Card full
       "receive-lamp":[OFF,PALE,YELLOW,GREEN,ORANGE,RED,YELLOW],         # Off, Searching, Connecting, Receiving, Gaps, In use, Tempo differs
       "signal":[OFF,PALE,GREEN,RED]}                                    # None, Low, Good, Clipping
def lamp(LAMP):
    def d(i,n):
        s=round(n/63*(len(LAMP)-1)); c=LAMP[s]; m=33*Q
        if s:
            h=Image.new("RGBA",i.size); ImageDraw.Draw(h).ellipse([m-21*Q,m-21*Q,m+21*Q,m+21*Q],fill=c+(120,)); i.alpha_composite(h.filter(ImageFilter.GaussianBlur(4*Q)))
        g=ImageDraw.Draw(i); g.ellipse([m-17*Q,m-17*Q,m+17*Q,m+17*Q],fill=rgb(WELL)+(255,),outline=(122,125,110,255),width=round(1.5*Q)); g.ellipse([m-11*Q,m-11*Q,m+11*Q,m+11*Q],fill=c+(255,))
        if s: g.ellipse([m-6*Q,m-8*Q,m+1*Q,m-3*Q],fill=tuple(min(255,v+70) for v in c)+(255,))
    return strip(d)
METER=(330,15)
def meter():   # 64 frames: -60 to 0 dB in 33 segments
    out=Image.new("RGBA",(METER[0],METER[1]*64)); g=ImageDraw.Draw(out)
    for n in range(64):
        for s in range(33):
            c=(GREEN if s<26 else YELLOW if s<31 else RED) if s<round(n/63*33) else (44,48,41)
            g.rectangle([s*10,n*METER[1],s*10+7,n*METER[1]+METER[1]-1],fill=c+(255,))
    return out
pic=here/"pictures"
for key,p in P.items():
    a=panel(key); a.crop((0,0,480,237)).convert("RGB").save(pic/f"link-{key}-left.png"); a.crop((480,0,960,237)).convert("RGB").save(pic/f"link-{key}-right.png")
    if p.get("page"): continue
    out=key=="send"
    t=svg(190,70,f'<rect x=".75" y=".75" width="188.5" height="68.5" rx="4" fill="{PLATE}" stroke="{LIGHT}" stroke-width="1.5"/><rect x="1" y="1" width="5" height="68" fill="{BRASS}"/>'+arrow(160,35,BRASS,out,12))
    nightjar(t,124,7,56); t.save(pic/f"link-{key}-icon.png")   # our own logo: the badge must not stand for the plug-in
    t=svg(240,196,text(121,146,p["name"],25,CREAM,700,2.6,"middle")); nightjar(t,round(120+.5*86*NIGHTJAR.width/NIGHTJAR.height),28,86); t.save(pic/f"link-{key}-logo.png")
strips={"knob":strip(knob),"switch":strip(switch),"none":Image.new("RGBA",(66,66*64)),"meter":meter(),**{k:lamp(v) for k,v in LAMPS.items()}}
for k,v in strips.items(): v.save(pic/f"link-{k}.png",optimize=True)
# previews
def preview(key,vals,texts,turn,where):
    c=Image.new("RGBA",(960,272),(0,0,0,255)); c.paste(Image.open(pic/f"link-{key}-left.png"),(0,35)); c.paste(Image.open(pic/f"link-{key}-right.png"),(480,35))
    for i,(s,v) in enumerate(vals):
        f=round(v*63); c.alpha_composite(strips[s].crop((0,66*f,66,66*f+66)),(120*i+27,35+124-33))
    c.alpha_composite(strips["meter"].crop((0,46*METER[1],METER[0],47*METER[1])),(616,35+67))
    b="".join(text(120*i+60,35+209,t,14,BRASS if i in turn else CREAM,600,0,"middle") for i,t in enumerate(texts))
    b+=f'<rect x="230" y="50" width="24" height="24" fill="#ffb000"/>'+text(242,67,where[0],13,"#000",600,0,"middle")+text(260,68,where[1],14,"#ffb000",600)+text(430,68,"37%",14,"#fff",600,0,"end")+text(461,68,"CPU",11,"#8a8a8a",600,0,"end")
    b+=text(462,114,"PAGE %d/%d"%(P[key].get("page",1),2 if key.startswith("send") else 3),11,LABEL,600,0,"end")
    c.alpha_composite(svg(960,272,b+text(500,114,"GROUP OUTPUT" if where[0][0]>"9" else "SOUND OUTPUT",11,LABEL,600)))
    return c
A=preview("send",[("switch",1),("knob",1),("send-lamp",.5),("signal",.67),("knob",.05)],["On","0.0 dB","Sending","Good","Drums","2","120.0","0"],{0,1,4},("B1","Adder Kit"))
B=preview("receive",[("switch",1),("knob",.8),("knob",.13),("knob",.5),("knob",0),("receive-lamp",1),("none",0),("signal",.34)],["On","-3.9 dB","Main - Live","200 ms","Time","Tempo differs","240 ms","Low"],{0,1,2,3,4,6},("16","From Live"))
C=preview("receive-details",[],["2","120.0","3","0","140 ms","44.1k","60 ms","21 s"],(),("16","From Live"))
D=preview("receive-catch",[("switch",1),("knob",.67),("switch",1)],["On","4 bars","Slices","Slice 5"],{0,1,2},("16","From Live"))
E=preview("send-stems",[("switch",1),("stems-lamp",1/6),("none",0),("knob",1/47)],["On","Recording","2:35","Kick"],{0,3},("B1","Adder Kit"))
s=Image.new("RGBA",(960,1626),(0,0,0,255))
for n,i in enumerate((A,E,B,C,D)): s.paste(i,(0,282*n))
for j,key in enumerate(("send","receive")):
    for f,x in (("icon",10),("logo",210)): i=Image.open(pic/f"link-{key}-{f}.png"); s.alpha_composite(i,(x+480*j,1416))
s.convert("RGB").save(here/"preview.png")
