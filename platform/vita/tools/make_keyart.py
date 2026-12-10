#!/usr/bin/env python3
"""LiveArea key art for The Minish Cap (bg.png 840x500, startup.png 280x158, icon0.png 128x128).

Same principle as the FSE and Formz ports: the scenes are rendered with the port's own engine (headless host
build, Full View 400x240, HUD hidden), graded here and combined with a self-drawn logo (font Cinzel Decorative,
SIL OFL, tools/fonts/). The pictures contain the game's graphics (Nintendo), so they must never be committed:
everything goes to platform/vita/sce_sys_local/ (git-ignored), which the VPK build prefers over the
placeholders in sce_sys/. The VPK build stamps the version onto bg.png/startup.png (tools/stamp_version.py).

  make TARGET=host -j8
  python3 tools/make_keyart.py --rom <your EU rom.gba> [--variant A|B|C|all] [--use A] [--sheets <dir>]

Each variant is written as a full set to sce_sys_local/variants/<V>/; --use copies one to sce_sys_local/.
Renders are cached in --cache (default build-host/keyart); delete it to re-render."""
import argparse
import math
import os
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))     # platform/vita
FONT = os.path.join(ROOT, "tools/fonts/CinzelDecorative-Black.ttf")
LABEL_FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
TEMPLATE = os.path.join(ROOT, "sce_sys/livearea/contents/template.xml")

# ---------------------------------------------------------------- shots ----
# boot target (TMC_BOOT, hex), story stage, input script (Link turns to face the camera), dump frame.
FACE = "530 80\n534 0\n"
SHOTS = {
    "woods": dict(boot="0,0,268,1a0", story=1, script=FACE),
    "village": dict(boot="1,0,27c,1d0", story=1, script=FACE),
    "clouds": dict(boot="8,0,200,200", story=1, script=FACE),
}
FRAME = 560
INI = "widescreen=1\nfull_view=1\nscreen_aspect=wide\nhide_top_hud=1\n"


def render(name, host, rom, cache):
    """Returns (400x240 RGB frame, Link's screen position)."""
    s = SHOTS[name]
    work = os.path.join(cache, name)
    png = os.path.join(cache, name + ".png")
    pos = os.path.join(cache, name + ".pos")
    if not (os.path.exists(png) and os.path.exists(pos)):
        os.makedirs(os.path.join(work, "out"), exist_ok=True)
        with open(os.path.join(work, "tmcvita.ini"), "w") as f:
            f.write(INI)
        with open(os.path.join(work, "input.txt"), "w") as f:
            f.write(s["script"])
        env = dict(os.environ, TMC_BOOT=s["boot"], TMC_BOOT_STORY=str(s["story"]), TMC_DUMP=str(FRAME),
                   TMC_PLAYER_LOG=str(FRAME))
        r = subprocess.run([os.path.abspath(host), os.path.abspath(rom), str(FRAME + 2), "out", "input.txt"],
                           cwd=work, env=env, stderr=subprocess.PIPE, stdout=subprocess.DEVNULL, text=True)
        line = [l for l in r.stderr.splitlines() if l.startswith("[player] f=%d " % FRAME)]
        if not line:
            sys.exit("render %s failed (no player line)" % name)
        x, y = line[0].split("scr=")[1].split(",")
        Image.open(os.path.join(work, "out/frame_%05d.ppm" % FRAME)).convert("RGB").save(png)
        with open(pos, "w") as f:
            f.write("%s %s\n" % (x, y))
    x, y = open(pos).read().split()
    return Image.open(png).convert("RGB"), (int(x), int(y))


def pixel_up(im, k):
    return im.resize((im.width * k, im.height * k), Image.NEAREST)


def grade(im, shadow=(0.0, 0.0, 0.0), high=(0.0, 0.0, 0.0), contrast=1.15, sat=1.2, vignette=0.45,
          bloom=0.3, light=None, exposure=1.0, dof=None):
    """Grade on an RGB image: exposure, split toning (tint added to shadows / highlights), saturation,
    S-curve, optional soft light pool (x, y, radius, strength, colour), bloom on highlights, vignette.
    dof=(y0, r): foreground blur that ramps in from y0 (fraction) to the bottom edge (radius r in px)."""
    if dof:
        y0, r = dof
        bl = im.filter(ImageFilter.GaussianBlur(r))
        ramp = np.clip((np.linspace(0, 1, im.height) - y0) / (1 - y0), 0, 1) ** 1.3
        m = Image.fromarray(np.repeat((ramp * 255).astype(np.uint8)[:, None], im.width, 1))
        im = Image.composite(bl, im, m)
    a = np.asarray(im).astype(np.float32) / 255.0 * exposure
    h, w = a.shape[:2]
    Y = np.array([0.299, 0.587, 0.114], np.float32)
    lum = (a @ Y)[..., None]
    a = a + (1 - lum) ** 2 * np.array(shadow, np.float32) + lum ** 2 * np.array(high, np.float32)
    lum = (a @ Y)[..., None]
    a = lum + (a - lum) * sat
    a = np.clip(a, 0, 1)
    a = np.clip(0.5 + (a - 0.5) * contrast, 0, 1)
    a = a * a * (3 - 2 * a) * 0.4 + a * 0.6
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    if light:
        lx, ly, lr, ls, lc = light
        d = ((xx - lx * w) ** 2 + (yy - ly * h) ** 2) / (lr * w) ** 2
        g = np.exp(-d)[..., None] * ls
        a = 1 - (1 - a) * (1 - g * np.array(lc, np.float32))
    if bloom > 0:
        lum = a @ Y
        hi = np.clip((lum - 0.72) / 0.28, 0, 1)[..., None] * a
        him = Image.fromarray((hi * 255).astype(np.uint8))
        b1 = np.asarray(him.filter(ImageFilter.GaussianBlur(w / 150))).astype(np.float32) / 255
        b2 = np.asarray(him.filter(ImageFilter.GaussianBlur(w / 45))).astype(np.float32) / 255
        b = (b1 * 0.7 + b2 * 0.5) * bloom
        a = 1 - (1 - a) * (1 - b)
    d = (xx / w - 0.5) ** 2 + (yy / h - 0.5) ** 2 * 1.2
    v = 1 - vignette * np.clip(d * 2.2, 0, 1) ** 1.5
    a = a * v[..., None]
    return Image.fromarray(np.clip(a * 255 + 0.5, 0, 255).astype(np.uint8))


def fit(im, w, h, cx=0.5, cy=0.5, zoom=1.0):
    """Crop im to the aspect w:h around (cx, cy) (fractions), zoom >= 1 crops tighter, then resize."""
    W, H = im.size
    s = min(W / w, H / h) / zoom
    cw, ch = w * s, h * s
    x0 = min(max(cx * W - cw / 2, 0), W - cw)
    y0 = min(max(cy * H - ch / 2, 0), H - ch)
    return im.resize((w, h), Image.LANCZOS, box=(x0, y0, x0 + cw, y0 + ch))


def sharpen(im, amount=60):
    return im.filter(ImageFilter.UnsharpMask(radius=1.2, percent=amount, threshold=2))


# ----------------------------------------------------------------- logo ----
def round_mask(m, r):
    """Rounds the corners of a mask: blur, then threshold (chunky 'soft' letters)."""
    if r <= 0:
        return m
    b = m.filter(ImageFilter.GaussianBlur(r))
    return b.point(lambda v: 255 if v >= 128 else (0 if v < 96 else (v - 96) * 8))


def grow(m, r):
    b = m.filter(ImageFilter.GaussianBlur(r))
    return b.point(lambda v: min(255, v * 6))


def text_mask(text, size, track=0.0):
    font = ImageFont.truetype(FONT, size)
    x = 0
    widths = []
    for ch in text:
        widths.append(font.getlength(ch))
    total = int(sum(widths) + track * size * (len(text) - 1)) + size
    m = Image.new("L", (total, int(size * 1.4)), 0)
    d = ImageDraw.Draw(m)
    for ch, cw in zip(text, widths):
        d.text((x + size // 2, int(size * 0.1)), ch, font=font, fill=255)
        x += cw + track * size
    return m.crop(m.getbbox())


def vgradient(w, h, stops):
    """stops: [(pos 0..1, (r,g,b)), ...]"""
    t = np.linspace(0, 1, h, dtype=np.float32)[:, None]
    out = np.zeros((h, 1, 3), np.float32)
    for i in range(len(stops) - 1):
        p0, c0 = stops[i]
        p1, c1 = stops[i + 1]
        k = np.clip((t - p0) / max(1e-6, p1 - p0), 0, 1)[..., None]
        seg = (t >= p0)[..., None] & (t <= p1)[..., None]
        col = np.array(c0, np.float32) * (1 - k) + np.array(c1, np.float32) * k
        out = np.where(seg, col, out)
    return Image.fromarray(np.repeat(out, w, axis=1).astype(np.uint8))


def sparkle(size, color=(255, 255, 255)):
    """Four-point star with glow, RGBA."""
    s = size
    im = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    m = Image.new("L", (s, s), 0)
    d = ImageDraw.Draw(m)
    c = s / 2
    pts = []
    for i in range(8):
        ang = i * math.pi / 4
        r = c * (0.98 if i % 2 == 0 else 0.16)
        pts.append((c + r * math.sin(ang), c - r * math.cos(ang)))
    d.polygon(pts, fill=255)
    glow = m.filter(ImageFilter.GaussianBlur(s / 10)).point(lambda v: min(255, int(v * 1.6)))
    im.paste(Image.new("RGBA", (s, s), color + (255,)), (0, 0), ImageChops.lighter(m, glow.point(lambda v: v // 2)))
    return im




def place(base, overlay, x, y):
    base.alpha_composite(overlay, (int(x), int(y)))


def accents(img, spots):
    """spots: [(x, y, size)] sparkles"""
    for x, y, s in spots:
        place(img, sparkle(s, (255, 250, 220)), x - s / 2, y - s / 2)


def make_logo(width, style, tilt=0.0):
    """'The' small above 'MINISH CAP', ribbon 'VITA' below. RGBA, about `width` px wide."""
    k = 4
    W = width * k
    fs = int(W * 0.2)
    big = text_mask("MINISH CAP", fs, track=0.02)
    big = big.resize((int(W * 0.9), int(big.height * W * 0.9 / big.width)), Image.LANCZOS)
    the = text_mask("The", int(fs * 0.62), track=0.04)
    gap = int(fs * 0.10)
    sub_m = text_mask("VITA", int(fs * 0.30), track=0.40)
    plate_h = int(sub_m.height * 1.7)
    pad = int(W * 0.10)
    H = the.height + gap + big.height + gap * 2 + plate_h
    CW, CH = W + pad * 2, H + pad * 2
    letters = Image.new("L", (CW, CH), 0)
    rows = []
    y = pad
    letters.paste(the, (pad + (W - the.width) // 2, y), the)
    rows.append((y, the.height))
    y += the.height + gap
    letters.paste(big, (pad + (W - big.width) // 2, y), big)
    rows.append((y, big.height))
    y += big.height + gap
    letters = round_mask(letters, fs * 0.01)
    plate = Image.new("L", (CW, CH), 0)
    pw = int(sub_m.width + plate_h * 1.8)
    px0 = pad + (W - pw) // 2
    py0 = y + int(gap * 0.6)
    d = ImageDraw.Draw(plate)
    # ribbon with notched ends
    n = plate_h // 2
    d.polygon([(px0 - n, py0), (px0 + pw + n, py0), (px0 + pw + n // 2, py0 + plate_h // 2), (px0 + pw + n, py0 + plate_h),
               (px0 - n, py0 + plate_h), (px0 - n // 2, py0 + plate_h // 2)], fill=255)
    subl = Image.new("L", (CW, CH), 0)
    subl.paste(sub_m, (px0 + (pw - sub_m.width) // 2, py0 + (plate_h - sub_m.height) // 2), sub_m)

    ow = fs * style.get("outline_w", 0.07)
    body = ImageChops.lighter(letters, plate)
    outline = round_mask(grow(body, ow * 0.45), ow * 0.3)
    rim = grow(outline, ow * 0.3)
    out = Image.new("RGBA", (CW, CH), (0, 0, 0, 0))
    sh = rim.filter(ImageFilter.GaussianBlur(fs * 0.06))
    shadow = Image.new("RGBA", (CW, CH), style.get("shadow", (10, 20, 10)) + (0,))
    shadow.putalpha(sh.point(lambda v: int(v * style.get("shadow_a", 0.8))))
    out.alpha_composite(shadow, (int(fs * 0.03), int(fs * 0.09)))
    out.paste(Image.new("RGBA", (CW, CH), style["rim"] + (255,)), (0, 0), rim)
    dark = style["outline"]
    depth = int(fs * 0.06)
    for dy in range(depth, 0, -max(1, depth // 8)):
        layer = Image.new("RGBA", (CW, CH), (0, 0, 0, 0))
        layer.paste(Image.new("RGBA", (CW, CH), tuple(int(c * 0.65) for c in dark) + (255,)), (0, 0), outline)
        out.alpha_composite(layer, (0, dy))
    out.paste(Image.new("RGBA", (CW, CH), dark + (255,)), (0, 0), outline)
    fill = Image.new("RGB", (CW, CH))
    for ry, rh in rows:
        fill.paste(vgradient(CW, rh + gap, [(0.0, style["fill"][0]), (0.55, style["fill"][1]), (1.0, style["fill"][2])]),
                   (0, ry - gap // 2))
    out.paste(fill, (0, 0), letters)
    gloss = Image.new("L", (CW, CH), 0)
    gd = ImageDraw.Draw(gloss)
    for ry, rh in rows:
        gd.rectangle((0, ry - gap, CW, ry + int(rh * 0.40)), fill=255)
    gloss = ImageChops.multiply(gloss.filter(ImageFilter.GaussianBlur(fs * 0.02)), letters.filter(ImageFilter.MinFilter(7)))
    out.paste(Image.new("RGBA", (CW, CH), (255, 255, 255, 255)), (0, 0), gloss.point(lambda v: int(v * style.get("gloss", 0.35))))
    pfill = Image.new("RGB", (CW, CH))
    pfill.paste(vgradient(CW, plate_h, [(0, style["plate"][0]), (1, style["plate"][1])]), (0, py0))
    out.paste(pfill, (0, 0), plate)
    out.paste(Image.new("RGBA", (CW, CH), style["sub"] + (255,)), (0, 0), subl)
    out = out.crop(out.getbbox())
    if tilt:
        out = out.rotate(tilt, resample=Image.BICUBIC, expand=True)
    out = out.resize((width, int(out.height * width / out.width)), Image.LANCZOS)
    return out.crop(out.getbbox())


def link_icon(frame, pos, k, look, ring):
    """Link close-up: pixel-doubled crop around him, graded, with a soft coloured ring for the bubble."""
    n = (128 + k - 1) // k
    x, y = pos[0], pos[1] - 9
    crop = frame.crop((x - n // 2, y - n // 2, x - n // 2 + n, y - n // 2 + n))
    im = pixel_up(crop, k).crop((0, 0, 128, 128))
    im = grade(im, **dict(look, bloom=0.0, light=None, vignette=0.25)).convert("RGBA")
    yy, xx = np.mgrid[0:128, 0:128]
    d = np.hypot(xx - 63.5, yy - 63.5) / 64.0
    a = (np.clip((d - 0.80) / 0.2, 0, 1) * 200).astype(np.uint8)
    glow = Image.new("RGBA", (128, 128), ring + (255,))
    glow.putalpha(Image.fromarray(a))
    im.alpha_composite(glow)
    return im


# ------------------------------------------------------------- variants ----
STYLES = {
    "gold": dict(fill=[(255, 248, 200), (250, 206, 70), (196, 120, 20)], outline=(22, 52, 28), rim=(255, 246, 214),
                 plate=[(60, 160, 70), (24, 100, 44)], sub=(255, 246, 214), shadow=(8, 24, 10), gloss=0.45),
    "leaf": dict(fill=[(240, 255, 200), (150, 220, 70), (60, 150, 40)], outline=(58, 34, 16), rim=(255, 240, 200),
                 plate=[(230, 90, 150), (170, 40, 100)], sub=(255, 245, 235), shadow=(30, 16, 8), gloss=0.4),
    "sky": dict(fill=[(255, 255, 255), (220, 240, 255), (130, 190, 250)], outline=(24, 40, 96), rim=(255, 255, 255),
                plate=[(255, 214, 80), (230, 150, 30)], sub=(40, 30, 60), shadow=(10, 20, 60), gloss=0.5),
}


def hero(frame, look, w, h, cx=0.5, cy=0.5, zoom=1.0):
    """Pixel-double first (crisp pixel art), then the smooth fit, then grade."""
    return grade(fit(pixel_up(frame, 4), w, h, cx, cy, zoom), **look)


def startup(f, p, look, style, zoom, tilt=0.0, link_x=0.7):
    """Gate image: Link right of centre, small logo top left."""
    st = hero(f, look, 280, 158, cx=p[0] / 400 - (link_x - 0.5) / zoom, cy=(p[1] - 10) / 240, zoom=zoom).convert("RGBA")
    ls = make_logo(132, STYLES[style], tilt=tilt)
    place(st, ls, 6, 6)
    return st


def variant_A(R):
    """Minish Woods, golden logo on green ribbon, Link in the woods."""
    look = dict(shadow=(-0.04, 0.02, 0.06), high=(0.06, 0.04, -0.03), contrast=1.12, sat=1.15, vignette=0.5, bloom=0.25,
                light=(0.75, 0.1, 0.45, 0.3, (1.0, 0.92, 0.6)))
    f, p = R("woods")
    bg = hero(f, look, 840, 500, cx=p[0] / 400, cy=0.5).convert("RGBA")
    logo = make_logo(330, STYLES["gold"], tilt=-2)
    place(bg, logo, 22, 18)
    accents(bg, [(345, 40, 34), (40, 150, 20), (700, 70, 26)])
    st = startup(f, p, look, "gold", 1.7, tilt=-2)
    icon = link_icon(f, p, 3, look, (255, 220, 110))
    accents(icon, [(100, 26, 24), (26, 98, 14)])
    return bg, st, icon


def variant_B(R):
    """Minish Village among the clovers (Link is tiny here), leaf-green logo on a pink ribbon."""
    look = dict(shadow=(-0.02, 0.0, 0.08), high=(0.05, 0.03, -0.02), contrast=1.1, sat=1.2, vignette=0.45, bloom=0.3,
                light=(0.3, 0.2, 0.5, 0.25, (1.0, 0.95, 0.75)))
    f, p = R("village")
    bg = hero(f, look, 840, 500, cx=0.5, cy=0.5).convert("RGBA")
    logo = make_logo(330, STYLES["leaf"], tilt=2)
    place(bg, logo, 840 - logo.width - 22, 16)
    accents(bg, [(520, 34, 30), (812, 170, 20), (120, 420, 24)])
    st = startup(f, p, look, "leaf", 2.4, tilt=2, link_x=0.72)
    icon = link_icon(f, (p[0] + 1, p[1] + 1), 6, look, (255, 170, 210))
    accents(icon, [(102, 24, 22), (24, 100, 14)])
    return bg, st, icon


def variant_C(R):
    """Cloud Tops: bright sky, white-blue logo on a golden ribbon, Link on the clouds."""
    look = dict(shadow=(-0.05, 0.0, 0.08), high=(0.02, 0.02, 0.04), contrast=1.1, sat=1.15, vignette=0.35, bloom=0.35,
                light=(0.5, 0.05, 0.5, 0.25, (1.0, 0.97, 0.85)))
    f, p = R("clouds")
    bg = hero(f, look, 840, 500, cx=0.5, cy=0.55).convert("RGBA")
    logo = make_logo(330, STYLES["sky"])
    place(bg, logo, 22, 14)
    accents(bg, [(170, 50, 30), (680, 60, 26), (760, 400, 22)])
    st = startup(f, p, look, "sky", 1.6)
    icon = link_icon(f, p, 3, look, (150, 200, 255))
    accents(icon, [(100, 26, 24), (26, 98, 14)])
    return bg, st, icon


VARIANTS = {"A": variant_A, "B": variant_B, "C": variant_C}


def quantize8(im, path):
    """Writes an 8-bit palette PNG (the LiveArea needs mode P with bit depth 8). pngquant if present (much less
    banding than PIL's median cut), the palette padded to 256 entries so PIL keeps 8 bits per pixel."""
    im = im.convert("RGB")
    q = None
    if shutil.which("pngquant"):
        tmp = path + ".rgb.png"
        im.save(tmp)
        r = subprocess.run(["pngquant", "--force", "--speed", "1", "--quality", "60-100", "--output", path + ".q.png", "256", tmp])
        os.remove(tmp)
        if r.returncode == 0:
            q = Image.open(path + ".q.png")
            q.load()
            os.remove(path + ".q.png")
            if q.mode != "P":
                q = None
    if q is None:
        q = im.quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)
    pal = (q.getpalette() or [])[:768]
    q.putpalette(pal + [0] * (768 - len(pal)))
    q.info.pop("transparency", None)
    q.save(path, optimize=False)


def save_set(bg, st, icon, d):
    os.makedirs(os.path.join(d, "livearea/contents"), exist_ok=True)
    for im, p in ((bg, "livearea/contents/bg.png"), (st, "livearea/contents/startup.png"), (icon, "icon0.png")):
        quantize8(sharpen(im.convert("RGB"), 40), os.path.join(d, p))
    shutil.copy(TEMPLATE, os.path.join(d, "livearea/contents/template.xml"))


def sheet(d, out, name):
    """Comparison sheet: bg with the gate where the LiveArea puts it, then bg / startup / icon (round mask) at 1:1."""
    # stamp the version like the VPK build does, so the sheet shows what the Vita will show
    ver = open(os.path.join(ROOT, "VERSION")).read().strip()
    stamped = []
    for p in ("bg.png", "startup.png"):
        tmp = out + "." + p
        subprocess.run([sys.executable, os.path.join(ROOT, "tools/stamp_version.py"), os.path.join(d, "livearea/contents", p), tmp, ver, "br"], check=True)
        stamped.append(Image.open(tmp).convert("RGB"))
        os.remove(tmp)
    bg, st = stamped
    ic = Image.open(os.path.join(d, "icon0.png")).convert("RGB")
    W = 840 * 2 + 60
    H = 500 + 40 + 260
    s = Image.new("RGB", (W, H), (34, 34, 40))
    dr = ImageDraw.Draw(s)
    f = ImageFont.truetype(LABEL_FONT, 16)
    s.paste(bg, (20, 30))
    dr.text((20, 6), "Variant %s - bg.png 840x500" % name, font=f, fill=(230, 230, 230))
    mock = bg.copy()
    gx, gy = (840 - 280) // 2, (500 - 158) // 2
    m2 = Image.new("RGB", (288, 166), (240, 240, 240))
    mock.paste(m2, (gx - 4, gy - 4))
    mock.paste(st, (gx, gy))
    s.paste(mock, (880, 30))
    dr.text((880, 6), "LiveArea mock-up (gate position approximate)", font=f, fill=(230, 230, 230))
    y = 30 + 500 + 30
    dr.text((20, y - 22), "startup.png 280x158", font=f, fill=(230, 230, 230))
    s.paste(st, (20, y))
    dr.text((330, y - 22), "icon0.png 128x128 (+ round bubble)", font=f, fill=(230, 230, 230))
    s.paste(ic, (330, y))
    mask = Image.new("L", (128, 128), 0)
    ImageDraw.Draw(mask).ellipse((0, 0, 127, 127), fill=255)
    s.paste(ic, (480, y), mask)
    small = ic.resize((64, 64), Image.LANCZOS)
    m64 = mask.resize((64, 64), Image.LANCZOS)
    s.paste(small, (630, y), m64)
    dr.text((630, y + 70), "64 px", font=f, fill=(180, 180, 180))
    s.save(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default=os.path.join(ROOT, "build-host/tmc_host"))
    ap.add_argument("--rom", required=True)
    ap.add_argument("--variant", default="all")
    ap.add_argument("--use", default=None)
    ap.add_argument("--out", default=os.path.join(ROOT, "sce_sys_local"))
    ap.add_argument("--cache", default=os.path.join(ROOT, "build-host/keyart"))
    ap.add_argument("--sheets", default=None)
    a = ap.parse_args()
    os.makedirs(a.cache, exist_ok=True)
    R = lambda n: render(n, a.host, a.rom, a.cache)
    names = sorted(VARIANTS) if a.variant == "all" else [a.variant]
    for v in names:
        bg, st, icon = VARIANTS[v](R)
        d = os.path.join(a.out, "variants", v)
        save_set(bg, st, icon, d)
        if a.sheets:
            os.makedirs(a.sheets, exist_ok=True)
            sheet(d, os.path.join(a.sheets, "variant_%s.png" % v), v)
        print("variant", v, "->", d)
    if a.use:
        src = os.path.join(a.out, "variants", a.use)
        for p in ("icon0.png", "livearea/contents/bg.png", "livearea/contents/startup.png"):
            os.makedirs(os.path.dirname(os.path.join(a.out, p)), exist_ok=True)
            shutil.copy(os.path.join(src, p), os.path.join(a.out, p))
        print("using variant", a.use, "->", a.out)


if __name__ == "__main__":
    main()
