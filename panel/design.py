"""Draws the Link panels, knob strips, thumbnails and names. Needs Pillow and rsvg-convert."""
import io, math, random, subprocess
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter
here=Path(__file__).resolve().parent; F="Avenir Next"
P={"send":dict(name="SEND",sub="SOUND TO NETWORK",c="#ffb04a",rgb=(255,176,74),labels=["ENABLE","LEVEL","STATUS","SIGNAL","CHANNEL NAME","DEVICES","LINK TEMPO","SKIPPED"],out=True,
     notes={5:("Connected","over Link"),6:("BPM of the","Link session"),7:("Blocks not sent,","last minute")}),
   "receive":dict(name="RECEIVE",sub="NETWORK TO SOUND",c="#3dbdf5",rgb=(61,189,245),labels=["ENABLE","LEVEL","CHANNEL","DELAY","ALIGN","STATUS","SUGGESTED","SIGNAL"],out=False,
     notes={6:("Turn to set","Delay to this")}),
   "receive-details":dict(name="RECEIVE",sub="DETAILS",c="#3dbdf5",rgb=(61,189,245),labels=["DEVICES","LINK TEMPO","LOST","GAPS","RESERVE","STREAM RATE","LEFT OUT"],out=False,page=2,
     notes={0:("Connected","over Link"),1:("BPM of the","Link session"),2:("Packets lost or","late, last minute"),3:("Dropouts,","last minute"),4:("Audio in hand,","lowest"),5:("Sample rate of","the sender"),6:("Skipped by the","sender, last min.")})}
def svg(w,h,body,scale=1):
    s=f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}">{body}</svg>'
    return Image.open(io.BytesIO(subprocess.run(["rsvg-convert","-w",str(int(w*scale))],input=s.encode(),capture_output=True,check=True).stdout)).convert("RGBA")
def text(x,y,t,size,fill,w=600,ls=0,a="start"): return f'<text x="{x}" y="{y}" font-family="{F}" font-weight="{w}" font-size="{size}" letter-spacing="{ls}" text-anchor="{a}" fill="{fill}">{t}</text>'
def moon(x,y,r,fill):  # crescent: outer arc, inner arc
    return f'<path d="M{x+r*.35} {y-r*.94} A{r} {r} 0 1 0 {x+r*.94} {y+r*.35} A{r*.78} {r*.78} 0 0 1 {x+r*.35} {y-r*.94}Z" fill="{fill}"/>'
def waves(x,y,rs,c,out,width=2.5):
    s=""
    for i,r in enumerate(rs):
        k=i/(len(rs)-1 or 1); o=(1-.8*k) if out else (.95-.75*k); a=math.radians(38); X=r*math.cos(a); Y=r*math.sin(a)
        s+=f'<path d="M{x+X} {y-Y} A{r} {r} 0 0 1 {x+X} {y+Y}" fill="none" stroke="{c}" stroke-width="{width}" stroke-linecap="round" opacity="{o:.2f}"/>'
    return s
def arrow(x,y,c,out,s=9):
    d=1 if out else -1
    return f'<path d="M{x-d*s*1.6} {y}H{x+d*s}M{x+d*s*.2} {y-s*.8}L{x+d*s} {y}L{x+d*s*.2} {y+s*.8}" fill="none" stroke="{c}" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>'
BADGE=Image.open(here/"ableton-link-badge-black.png")   # Ableton's own badge: only ever scaled, black version on dark
def badge(img,x,y,w):
    b=BADGE.resize((w,round(w*BADGE.height/BADGE.width)),Image.LANCZOS); img.alpha_composite(b,(x,round(y-b.height/2)))
BG='<defs><linearGradient id="g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="#0b1024"/><stop offset="1" stop-color="#241d45"/></linearGradient></defs>'
NIGHTJAR=Image.open(here/"nightjar-logo.png").convert("RGBA"); NIGHTJAR=NIGHTJAR.crop(NIGHTJAR.getchannel("A").point(lambda v:255*(v>40)).getbbox())   # Nightjar's logo, only ever scaled
def nightjar(img,right,y,h):
    n=NIGHTJAR.resize((round(h*NIGHTJAR.width/NIGHTJAR.height),h),Image.LANCZOS); img.alpha_composite(n,(right-n.width,y)); return n.width
def panel(key):
    p=P[key]; W,H=960,237; send=key=="send"
    b=BG+f'<rect width="{W}" height="{H}" fill="url(#g)"/><rect x="0" y="0" width="{W}" height="3" fill="{p["c"]}"/>'
    b+=text(16,36,p["name"],25,"#ffffff",700,2.5)+text(16,54,p["sub"],11,p["c"],600,1.8)
    for i,l in enumerate(p["labels"]):
        x=120*i+60
        if i in p["notes"]: b+="".join(text(x,125+17*k,n,12.5,"#c4c2de",500,0,"middle") for k,n in enumerate(p["notes"][i]))
        else: b+=f'<ellipse cx="{x}" cy="128" rx="31" ry="31" fill="#04070f" opacity=".45"/>'
        b+=text(x,180,l,12,"#e6ecfa",600,1.2,"middle")+f'<rect x="{x-55}" y="190" width="110" height="28" rx="5" fill="#050913" stroke="#4a4678"/>'
    b+=arrow(640,36,p["c"],send,9)
    i=svg(W,H,b); badge(i,496,36,118)
    nightjar(i,944,8,56)
    return i
Q=4
def strip(draw):
    out=Image.new("RGBA",(66,66*64))
    for n in range(64):
        i=Image.new("RGBA",(66*Q,66*Q)); draw(i,n); out.paste(i.resize((66,66),Image.LANCZOS),(0,66*n))
    return out
def knob(rgb):
    def d(i,n):
        g=ImageDraw.Draw(i); c=33*Q; v=n/63; box=[2*Q,2*Q,64*Q,64*Q]
        g.arc(box,135,405,(58,72,108,255),4*Q)
        if n: g.arc(box,135,135+270*v,rgb+(255,),4*Q)
        for k in range(22*Q,0,-2): s=int(38+26*(1-k/(22*Q))); g.ellipse([c-k,c-k,c+k,c+k],fill=(s,s+8,s+26,255))
        g.ellipse([c-22*Q,c-22*Q,c+22*Q,c+22*Q],outline=(112,128,168,255),width=Q)
        a=math.radians(135+270*v); g.line([c+9*Q*math.cos(a),c+9*Q*math.sin(a),c+19*Q*math.cos(a),c+19*Q*math.sin(a)],fill=(255,255,255,255),width=3*Q)
    return strip(d)
def switch(rgb):
    def d(i,n):
        on=n>=32; g=ImageDraw.Draw(i)
        g.rounded_rectangle([7*Q,19*Q,59*Q,47*Q],14*Q,fill=(rgb if on else (30,39,64))+(255,),outline=(112,128,168,255) if not on else rgb+(255,),width=Q)
        x=45 if on else 21; g.ellipse([(x-11)*Q,22*Q,(x+11)*Q,44*Q],fill=(255,255,255,255) if on else (140,152,184,255))
    return strip(d)
OFF,BLUE,YELLOW,GREEN,ORANGE,RED=(66,78,108),(120,160,255),(255,214,74),(70,224,120),(255,140,40),(255,70,80)
LAMPS={"send-lamp":[OFF,BLUE,GREEN,YELLOW,RED],                          # Off, Waiting, Sending, Tempo differs, In use
       "receive-lamp":[OFF,BLUE,YELLOW,GREEN,ORANGE,RED,YELLOW],         # Off, Searching, Connecting, Receiving, Gaps, In use, Tempo differs
       "signal":[OFF,BLUE,GREEN,RED]}                                    # None, Low, Good, Clipping
def lamp(LAMP):
    def d(i,n):
        s=round(n/63*(len(LAMP)-1)); c=LAMP[s]; m=33*Q
        if s:
            h=Image.new("RGBA",i.size); ImageDraw.Draw(h).ellipse([m-22*Q,m-22*Q,m+22*Q,m+22*Q],fill=c+(150,)); i.alpha_composite(h.filter(ImageFilter.GaussianBlur(5*Q)))
        g=ImageDraw.Draw(i); g.ellipse([m-18*Q,m-18*Q,m+18*Q,m+18*Q],fill=(8,12,24,255),outline=(112,128,168,255),width=Q); g.ellipse([m-14*Q,m-14*Q,m+14*Q,m+14*Q],fill=c+(255,))
        if s: g.ellipse([m-8*Q,m-10*Q,m+1*Q,m-3*Q],fill=tuple(min(255,v+90) for v in c)+(255,))
    return strip(d)
pic=here/"pictures"; strips={}
for key,p in P.items():
    a=panel(key); a.crop((0,0,480,237)).convert("RGB").save(pic/f"link-{key}-left.png"); a.crop((480,0,960,237)).convert("RGB").save(pic/f"link-{key}-right.png")
    if p.get("page"): continue
    strips[key+"-knob"]=knob(p["rgb"]); strips[key+"-switch"]=switch(p["rgb"])
    c=p["c"]
    t=svg(190,70,BG+'<rect x=".5" y=".5" width="189" height="69" rx="3" fill="url(#g)" stroke="#5a5488"/>'+arrow(161,35,c,p["out"],12))
    nightjar(t,122,7,56); t.save(pic/f"link-{key}-icon.png")   # our own logo: the badge must not stand for the plug-in
    t=svg(240,196,text(120,146,p["name"],25,"#ffffff",700,2,"middle")); nightjar(t,round(120+.5*86*NIGHTJAR.width/NIGHTJAR.height),28,86); t.save(pic/f"link-{key}-logo.png")
strips.update({k:lamp(v) for k,v in LAMPS.items()}); strips["none"]=Image.new("RGBA",(66,66*64))
def meter():   # 64 frames of 264 x 14: -60 to 0 dB in 33 segments
    out=Image.new("RGBA",(264,14*64))
    for n in range(64):
        g=ImageDraw.Draw(out)
        for s in range(33):
            c=(GREEN if s<26 else YELLOW if s<31 else RED) if s<round(n/63*33) else (38,42,72)
            g.rectangle([s*8,n*14,s*8+6,n*14+13],fill=c+(255,))
    return out
strips["meter"]=meter()
for k,v in strips.items(): v.save(pic/f"link-{k}.png",optimize=True)
# previews
def preview(key,vals,texts,where):
    c=Image.new("RGBA",(960,272),(0,0,0,255)); c.paste(Image.open(pic/f"link-{key}-left.png"),(0,35)); c.paste(Image.open(pic/f"link-{key}-right.png"),(480,35))
    for i,(s,v) in enumerate(vals):
        f=round(v*63); k=strips[s].crop((0,66*f,66,66*f+66)); c.alpha_composite(k,(120*i+27,35+124-33))
    c.alpha_composite(Image.open(pic/"link-meter.png").crop((0,46*14,264,47*14)),(680,35+72))
    c.alpha_composite(svg(960,272,"".join(text(120*i+60,35+209,t,14,P[key]["c"],600,0,"middle") for i,t in enumerate(texts))+f'<rect x="234" y="50" width="24" height="24" fill="#ffb000"/>'+text(246,67,where[0],13,"#000",600,0,"middle")+text(264,68,where[1],14,"#ffb000",600)+text(432,68,"37%",14,"#fff",600,0,"end")+(text(176,90,"PAGE %d/2"%P[key].get("page",1),11,"#8a8a96",600) if key!="send" else "")+text(680,100,"GROUP OUTPUT" if where[0][0]>"9" else "SOUND OUTPUT",11,"#c4c2de",600)+text(464,68,"CPU",11,"#8a8a96",600,0,"end")))
    return c
A=preview("send",[("send-switch",1),("send-knob",1),("send-lamp",.5),("signal",.67),("send-knob",.05)],["On","0.0 dB","Sending","Good","Drums","2","120.0","0"],("B1","Adder Kit"))
B=preview("receive",[("receive-switch",1),("receive-knob",.8),("receive-knob",.13),("receive-knob",.5),("receive-knob",0),("receive-lamp",1),("none",0),("signal",.34)],["On","-3.9 dB","Main - Live","200 ms","Time","Tempo differs","240 ms","Low"],("16","From Live"))
C=preview("receive-details",[],["2","120.0","3","0","140 ms","44.1k","60 ms"],("16","From Live"))
s=Image.new("RGBA",(960,1062),(0,0,0,255)); s.paste(A,(0,0)); s.paste(B,(0,282)); s.paste(C,(0,564))
for j,key in enumerate(("send","receive")):
    for f,x in (("icon",10),("logo",210)): i=Image.open(pic/f"link-{key}-{f}.png"); s.alpha_composite(i,(x+480*j,852))
s.convert("RGB").save(here/"preview.png")
