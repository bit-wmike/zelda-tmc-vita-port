#!/usr/bin/env python3
"""Writes the version number onto the LiveArea images (startup.png and
bg.png) so that it is visible on the Vita's LiveArea, like the other Vita ports.
Usage: stamp_version.py <in.png> <out.png> <version> <corner>
corner: 'br' (bottom right) or 'bl'.
Small light text on a translucent dark pill. A palette input keeps its palette (the key art from
make_keyart.py is quantized carefully once; re-quantizing the whole picture would band it again)."""
import sys
from PIL import Image, ImageDraw, ImageFont

src, dst, version, corner = sys.argv[1:5]
orig = Image.open(src)
im = orig.convert("RGBA")
w, h = im.size
size = max(12, h // 26)
try:
    font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", size)
except OSError:
    font = ImageFont.load_default()
text = "v" + version
layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
d = ImageDraw.Draw(layer)
tw = d.textlength(text, font=font)
pad_x, pad_y = size * 0.55, size * 0.28
m = max(4, size // 2)
bw, bh = tw + 2 * pad_x, size + 2 * pad_y
x0 = w - m - bw if corner == "br" else m
y0 = h - m - bh
d.rounded_rectangle((x0, y0, x0 + bw, y0 + bh), radius=bh / 2, fill=(16, 14, 22, 150))
d.text((x0 + pad_x, y0 + pad_y - size * 0.08), text, font=font, fill=(255, 246, 225, 255))
im.alpha_composite(layer)
rgb = im.convert("RGB")
# the Vita's LiveArea shows only 8-bit palette PNGs (a 32-bit bg.png comes out as a grey page)
if orig.mode == "P":
    out = rgb.quantize(palette=orig, dither=Image.Dither.NONE)
else:
    out = rgb.quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)
out.save(dst, optimize=True)
