"""Makes the logo with a sun of one solid colour, for the interfaces: python3 flat_logo.py. Needs Pillow.

nightjar-logo.png, the original with its sunset, stays as it is. Its two colours have red 255 (sun) and red 0 (name), so red
says how much of the sun is in a pixel, also at the edges.
"""
from pathlib import Path
from PIL import Image
here=Path(__file__).resolve().parent
SUN,NAME=(255,184,77),(0,163,228)          # SUN as --sun in drop/web/style.css
logo=Image.open(here/"nightjar-logo.png").convert("RGBA"); red,_,_,alpha=logo.split()
flat=Image.composite(Image.new("RGB",logo.size,SUN),Image.new("RGB",logo.size,NAME),red)
flat.putalpha(alpha); flat.save(here/"nightjar-logo-flat.png",optimize=True)
