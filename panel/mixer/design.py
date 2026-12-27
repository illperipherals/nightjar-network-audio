"""Draws the mixer's pictures and writes its stylesheet. Needs Pillow only: python3 design.py

The colours come from Nightjar's logo: what goes out to the network is the sunset, what comes in is the blue of the name.
Everything stands on a dusk sky, which shows wherever there is no plug-in. Text is Maschine's, never in the pictures.
"""
import math, random
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter
here=Path(__file__).resolve().parent; pic=here/"pictures"; pic.mkdir(exist_ok=True)
Q=4                                  # drawn at four times the size
GOLD,CORAL,PINK=(255,190,76),(255,148,104),(250,104,168)
SKY,ICE=(0,163,228),(150,232,255)
WELL,EDGE,RED,GREY=(13,12,24),(6,6,14),(255,62,72),(96,96,116)
def mix(a,b,t): return tuple(round(x+(y-x)*t) for x,y in zip(a,b))
def ramp(stops,t):
    t=max(0,min(1,t))*(len(stops)-1); i=min(int(t),len(stops)-2); return mix(stops[i],stops[i+1],t-i)
OUT=[PINK,CORAL,GOLD]; IN=[(38,84,214),SKY,ICE]; OFF=[(52,52,66),(74,74,92),GREY]
LOOKS={"send":OUT,"receive":IN,"off":OFF}
def big(w,h): return Image.new("RGBA",(w*Q,h*Q))
def small(i): return i.resize((i.width//Q,i.height//Q),Image.LANCZOS)
def rr(g,x,y,w,h,r,fill=None,outline=None,width=1): g.rounded_rectangle([x*Q,y*Q,(x+w)*Q-1,(y+h)*Q-1],r*Q,fill=fill,outline=outline,width=round(width*Q))
def glow(i,box,c,r,a):
    h=Image.new("RGBA",i.size,c+(0,)); ImageDraw.Draw(h).rounded_rectangle([v*Q for v in box],r*Q,fill=c+(a,)); i.alpha_composite(h.filter(ImageFilter.GaussianBlur(r*Q)))
def strip(w,h,frames,draw):
    out=Image.new("RGBA",(w,h*frames))
    for n in range(frames): i=big(w,h); draw(i,n); out.paste(small(i),(0,h*n))
    return out

# the sky: one picture 960 wide, cut in two
W,H=960,237
sky=Image.new("RGB",(1,H))
for y in range(H): sky.putpixel((0,y),ramp([(12,12,34),(27,20,56),(62,29,78),(128,48,92),(206,84,96)],(y/H)**1.25))
sky=sky.resize((W,H)).convert("RGBA"); g=ImageDraw.Draw(sky); rnd=random.Random(7)
for _ in range(150):
    x,y=rnd.randrange(W),rnd.randrange(150); a=rnd.randrange(50,200)*(1-y/190); s=rnd.random()>.9
    st=Image.new("RGBA",(3,3)); ImageDraw.Draw(st).rectangle([0,0,1,1] if s else [0,0,0,0],fill=(255,240,220,round(a))); sky.alpha_composite(st,(min(x,W-3),y))
def hills(base,amp,seed,c):   # far and near ground, so that the bottom isn't empty
    r=random.Random(seed); p=[(r.uniform(.004,.02),r.uniform(0,6.3),r.uniform(.3,1)) for _ in range(4)]
    g.polygon([(0,H)]+[(x,base-amp*sum(k*math.sin(f*x+o) for f,o,k in p)/2) for x in range(0,W+1,2)]+[(W,H)],fill=c)
hills(207,9,3,(74,30,72,255)); hills(221,7,11,(30,16,42,255))
sky.crop((0,0,480,H)).convert("RGB").save(pic/"sky-left.png"); sky.crop((480,0,960,H)).convert("RGB").save(pic/"sky-right.png")
logo=Image.open(here.parent/"nightjar-logo.png").convert("RGBA"); logo=logo.crop(logo.getchannel("A").point(lambda v:255*(v>40)).getbbox())
logo.resize((250,round(250*logo.height/logo.width)),Image.LANCZOS).save(pic/"logo.png"); LOGO=(250,round(250*logo.height/logo.width))

# one plug-in's strip, 114 x 229
def plate(kind):
    c=LOOKS[kind]; i=big(114,229); g=ImageDraw.Draw(i)
    body=Image.new("RGBA",(1,229*Q))
    for y in range(229*Q): body.putpixel((0,y),mix((40,37,58),(24,22,38),y/(229*Q))+(255,))
    m=Image.new("L",i.size); ImageDraw.Draw(m).rounded_rectangle([0,0,i.width-1,i.height-1],7*Q,fill=255)
    i.paste(body.resize(i.size),(0,0),m); rr(g,0,0,114,229,7,outline=mix(c[1],(24,22,38),.45)+(255,),width=1.4)
    rr(g,3,1.4,108,29.2,4,fill=EDGE+(255,))                                             # behind the name
    rr(g,5,46,104,127,5,fill=WELL+(255,),outline=EDGE+(255,))                        # fader and meter
    for k in range(7):                                                              # scale between them, -60 to 0 dB
        y=50+4+k*(120-8)/6; g.line([50*Q,y*Q,(56 if k else 58)*Q,y*Q],fill=mix(c[2],WELL,.45)+(255,),width=Q)
    rr(g,5,196,104,28,5,fill=WELL+(255,),outline=mix(c[1],WELL,.6)+(255,))
    g.line([12*Q,226*Q,102*Q,226*Q],fill=c[1]+(255,),width=round(1.6*Q))
    return small(i)
for k in ("send","receive"): plate(k).save(pic/f"plate-{k}.png")

FW,FH,FN=40,120,64
def fader(look):
    c=LOOKS[look]
    def d(i,n):
        g=ImageDraw.Draw(i); y=12+(FH-24)*(1-n/(FN-1)); rr(g,17,8,6,FH-16,3,fill=(4,4,10,255),outline=(58,55,80,255),width=.8)
        for yy in range(round(y),FH-9): g.line([19*Q,yy*Q,21*Q,yy*Q],fill=ramp(c,1-(yy-12)/(FH-24))+(255,),width=Q)
        if look!="off": glow(i,(7,y-7,33,y+7),c[1],5,110)
        g=ImageDraw.Draw(i); rr(g,5,y-9,30,18,4,fill=(70,66,92,255) if look!="off" else (50,49,62,255),outline=(120,116,148,255) if look!="off" else (78,77,94,255),width=1)
        rr(g,5+3,y-6,24,3,1.5,fill=(104,100,130,255) if look!="off" else (62,61,76,255)); rr(g,7,y-1.5,26,3,1.5,fill=c[2]+(255,))
    return strip(FW,FH,FN,d)
MW,SEG=18,30
def meter(look):
    c=LOOKS[look]
    def d(i,n):
        g=ImageDraw.Draw(i)
        for s in range(SEG):
            y=FH-(s+1)*4; full=RED if s>=SEG-2 and look!="off" else ramp(c,s/(SEG-3)); on=s<n
            g.rectangle([1*Q,(y+.5)*Q,(MW-1)*Q-1,(y+3.5)*Q-1],fill=(full if on else mix(full,WELL,.84))+(255,))
    return strip(MW,FH,SEG+1,d)
for k in LOOKS: fader(k).save(pic/f"fader-{k}.png"); meter(k).save(pic/f"meter-{k}.png")

LAMP=[(58,56,76),(236,230,250),(120,232,120),(255,214,70),(255,140,50),(255,62,72)]   # off, waiting, good, warning, gaps, fault
def lamp(i,n):
    c=LAMP[n]
    if n: glow(i,(5,5,17,17),c,4,190)
    g=ImageDraw.Draw(i); g.ellipse([5*Q,5*Q,17*Q,17*Q],fill=c+(255,),outline=EDGE+(255,),width=Q)
    if n: g.ellipse([8*Q,7*Q,12*Q,10*Q],fill=mix(c,(255,255,255),.7)+(255,))
strip(22,22,6,lamp).save(pic/"lamp.png")
def flow(kind):   # arrows that run out to the network or in from it. Frame 0 rests
    c=LOOKS[kind]
    def d(i,n):
        g=ImageDraw.Draw(i)
        for k in range(4):
            j=k if kind=="send" else 3-k; near=(n-1-j)%4 if n else 9; f=(255,150,70,45)[near] if near<4 else 60
            x,s=5+k*10,3 if kind=="send" else -3; g.line([((x-s)*Q),3*Q,(x+s)*Q,7*Q,(x-s)*Q,11*Q],fill=mix(WELL,c[2],f/255)+(255,),width=round(2.2*Q),joint="curve")
    return strip(42,14,5,d)
for k in ("send","receive"): flow(k).save(pic/f"flow-{k}.png")

# the stylesheet
P="Maschine/HW/MH1071/Mods/nightjar-mixer/"
url=lambda n: f'image: url("{P}{n}.png")'
def rule(sel,*a): return sel+"\n{\n"+"".join(f"    {x};\n" for x in a)+"}\n"
def words(name,w,h,size,align,color,*more): return rule(f"Label.NightjarMixer{name}",f"width: {w}",f"height: {h}","font-name: $fontPragmatica",f"font-size: {size}",f"horizontal-alignment: {align}","vertical-alignment: center",color,*more)
fg=lambda c: "foreground-color: rgb(%d, %d, %d)"%c
S=["// Nightjar's network mixer (written by design.py)\n"]
for s in ("Left","Right"): S.append(rule(f"Label#NightjarMixerSky{s}","width: 480",f"height: {H}",url(f"sky-{s.lower()}")))
S.append(rule("Label.NightjarMixerLogo",f"width: {LOGO[0]}",f"height: {LOGO[1]}",url("logo")))
S.append(rule("Label.NightjarMixerPlate","width: 114","height: 229"))
S.append(rule("Label.NightjarMixerFader",f"width: {FW}",f"height: {FH}"))
S.append(rule("Label.NightjarMixerMeter",f"width: {MW}",f"height: {FH}"))
S.append(rule("Label.NightjarMixerFlow","width: 42","height: 14"))
S.append(rule("Label.NightjarMixerLamp","width: 22","height: 22",url("lamp"),"animations: 6"))
S.append(rule("Label.NightjarMixerBar","width: 106","height: 28","background-color-palette: 2"))
S.append(words("Name",102,28,13,"center","foreground-color: $colorBlack"))
S.append(words("NameLine",102,14,12,"center","foreground-color: $colorBlack"))
S.append(words("Where",56,14,11,"left",fg((196,190,220))))
S.append(words("Status",80,22,12,"left",fg((240,234,250))))
S.append(words("Value",100,24,15,"center",fg(GREY)))
S.append(words("Quiet",440,30,20,"center",fg(GOLD)))
S.append(words("Hint",440,24,14,"center",fg((226,214,236))))
for k in ("send","receive"): S.append(f"Label.NightjarMixerPlate[look={k}] {{ {url('plate-'+k)}; }}\nLabel.NightjarMixerFlow[look={k}] {{ {url('flow-'+k)}; animations: 5; }}\n")
for k in LOOKS: S.append(f"Label.NightjarMixerFader[look={k}] {{ {url('fader-'+k)}; animations: {FN}; }}\nLabel.NightjarMixerMeter[look={k}] {{ {url('meter-'+k)}; animations: {SEG+1}; }}\nLabel.NightjarMixerValue[look={k}] {{ {fg({'send':GOLD,'receive':ICE,'off':GREY}[k])}; }}\n")
S.append("// One rule per frame. Attribute values must be identifiers, hence f0 and on.")
for n,f in (("Fader",FN),("Meter",SEG+1),("Lamp",6),("Flow",5)): S+=[f"Label.NightjarMixer{n}[frame=f{i}] {{ animation-index: {i}; }}" for i in range(f)]
(here/"style.txt").write_text("\n".join(S)+"\n",encoding="utf-8")
