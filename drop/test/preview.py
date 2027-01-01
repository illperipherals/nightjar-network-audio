"""Draws the guide's pictures from the real page and stylesheet: python3 preview.py. The font and the buttons are stand-ins."""
import os, re, subprocess, sys, tempfile
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

drop = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(drop))
import server
rules = []
for selector, body in re.findall(r"(Label[^\n{]*?)\s*\{([^}]*)\}", (drop / "style.txt").read_text()):
    match = re.fullmatch(r"Label(?:\.(\w+)|#(\w+))(?:\[look=(\w+)\])?", selector.strip())
    rules.append((match.groups(), dict(x.strip().split(":", 1) for x in body.split(";") if x.strip())))


def style(cls, ident, look):
    found = {}
    for (c, i, wanted), body in rules:
        if (c == cls or i == ident) and wanted in (None, look):
            found.update({k: v.strip() for k, v in body.items()})
    return found


def rgb(text):
    return (0, 0, 0) if text == "$colorBlack" else tuple(map(int, re.findall(r"\d+", text)))


def font(size):
    return ImageFont.truetype("/usr/share/fonts/opentype/inter/Inter-Medium.otf", size)


def draw(view, url="http://192.168.8.50:3030"):
    out = Image.new("RGBA", (960, 272), (0, 0, 0, 255))
    pen = ImageDraw.Draw(out)
    with tempfile.TemporaryDirectory() as scratch:
        os.makedirs(scratch + "/state")
        rows = server.make_qr(url)
        Path(scratch, "code").write_text("\t".join(["code", url, str(len(rows)), " ".join(server.qr_shapes(rows))]))
        lines = subprocess.run(["lua5.4", drop / "test/preview.lua", drop, scratch, view], capture_output=True, text=True, check=True)
    for line in lines.stdout.splitlines():
        field = line.split("\t")
        if field[0] == "button":
            if field[2]:
                x, lit = (int(field[1]) - 1) * 120, field[3] == "1"
                pen.rectangle([x + 2, 3, x + 117, 30], fill=(225, 225, 225) if lit else (52, 52, 52))
                pen.text((x + 60, 17), field[2], font=font(13), fill=(0, 0, 0) if lit else (210, 210, 210), anchor="mm")
            continue
        side, x, y, cls, ident, look, text = field
        s = style(cls, ident, look)
        x, y, w, h = int(x) + 480 * int(side), int(y), int(s["width"]), int(s["height"])
        if "image" in s:
            picture = Image.open(drop / "pictures" / re.search(r"([\w-]+\.png)", s["image"])[1]).convert("RGBA")
            out.alpha_composite(picture.crop((0, 0, w, h)), (x, y))
        if "background-color" in s:
            pen.rectangle([x, y, x + w - 1, y + h - 1], fill=rgb(s["background-color"]))
        if text:
            letters, align = font(int(s["font-size"])), s["horizontal-alignment"]
            if letters.getlength(text) > w:
                print("wide:", text, round(letters.getlength(text)), w)
            at = {"left": x, "center": x + w / 2, "right": x + w}[align]
            pen.text((at, y + h / 2), text, font=letters, fill=rgb(s["foreground-color"]), anchor={"left": "l", "center": "m", "right": "r"}[align] + "m")
    return out.convert("RGB")


if len(sys.argv) > 1:           # one view, for a look: preview.py <view> <address> <picture>
    draw(*sys.argv[1:3]).save(sys.argv[3])
    sys.exit()
images = drop.parent / "docs/images"
draw("sounds").save(images / "drop-page.png")
both = Image.new("RGB", (960, 4 * 272 + 3 * 14))
for index, view in enumerate(("crowd", "send", "call", "chop")):
    both.paste(draw(view), (0, index * 286))
both.save(images / "drop-call-page.png")
