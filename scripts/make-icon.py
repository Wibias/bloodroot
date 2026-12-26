#!/usr/bin/env python3
"""Draw Bloodroot's crimson drop-and-roots app icon and write AppIcon.png/AppIcon.ico.

Usage: scripts/make-icon.py <output-dir>
Requires Pillow.
"""
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

SIZE = 1024
SCALE = 4
N = SIZE * SCALE
ICO_SIZES = [(16, 16), (20, 20), (24, 24), (32, 32), (40, 40), (48, 48), (64, 64), (128, 128), (256, 256)]

def rgb(h):
    h = h.lstrip('#')
    return tuple(int(h[i:i+2], 16) for i in (0,2,4))

def cubic(p0, p1, p2, p3, steps=56):
    pts = []
    for i in range(steps + 1):
        t = i / steps; u = 1 - t
        pts.append((u*u*u*p0[0] + 3*u*u*t*p1[0] + 3*u*t*t*p2[0] + t*t*t*p3[0],
                    u*u*u*p0[1] + 3*u*u*t*p1[1] + 3*u*t*t*p2[1] + t*t*t*p3[1]))
    return pts

def stroke(d, pts, r0, r1, fill):
    n = len(pts)
    for i, (x, y) in enumerate(pts):
        t = i / max(1, n - 1)
        r = r0 + (r1 - r0) * t
        d.ellipse((x - r, y - r, x + r, y + r), fill=fill)

def draw_icon():
    img = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    inset, radius = 90 * SCALE, 205 * SCALE

    shadow = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle((inset, inset + 16*SCALE, N-inset, N-inset + 16*SCALE), radius, fill=(0,0,0,150))
    img.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(24*SCALE)))

    tile = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    td = ImageDraw.Draw(tile)
    top = rgb('#4d1329'); bottom = rgb('#180910')
    for y in range(inset, N-inset):
        t = (y - inset) / (N - 2*inset)
        c = tuple(int(a + (b-a)*t) for a,b in zip(top, bottom)) + (255,)
        td.line((inset, y, N-inset, y), fill=c)
    mask = Image.new('L', (N, N), 0)
    ImageDraw.Draw(mask).rounded_rectangle((inset, inset, N-inset, N-inset), radius, fill=255)
    img.paste(tile, (0,0), mask)

    bd = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    ImageDraw.Draw(bd).rounded_rectangle((inset+3*SCALE, inset+3*SCALE, N-inset-3*SCALE, N-inset-3*SCALE), radius-3*SCALE, outline=(150,50,76,160), width=3*SCALE)
    img.alpha_composite(bd)

    S = lambda p: (p[0]*SCALE, p[1]*SCALE)
    gd = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    gdraw = ImageDraw.Draw(gd)
    deep = rgb('#7a1630') + (255,)
    mid = rgb('#c92b49') + (255,)
    bright = rgb('#ef5564') + (255,)

    def path(pts, r0, r1, fill):
        stroke(gdraw, [S(p) for p in pts], r0*SCALE, r1*SCALE, fill)

    trunk = cubic((512, 424), (512, 520), (508, 610), (512, 700))
    path(trunk, 46, 38, deep)
    path(trunk, 36, 28, bright)
    cr = cubic((512, 692), (518, 750), (506, 800), (512, 872))
    path(cr, 30, 8, deep); path(cr, 21, 4, mid)
    l1 = cubic((500, 552), (438, 604), (348, 635), (238, 700))
    r1 = cubic((524, 552), (586, 604), (676, 635), (786, 700))
    l2 = cubic((506, 658), (466, 724), (398, 765), (322, 858))
    r2 = cubic((518, 658), (558, 724), (626, 765), (702, 858))
    for p in (l1, r1):
        path(p, 30, 8, deep); path(p, 21, 4, mid)
    for p in (l2, r2):
        path(p, 26, 7, deep); path(p, 17, 4, mid)

    glow = gd.filter(ImageFilter.GaussianBlur(20*SCALE))
    img.alpha_composite(glow)
    img.alpha_composite(gd)

    # teardrop seed: circle + tapered cap
    cx, cy, r = 512, 352, 112
    dm = Image.new('L', (N, N), 0)
    dm_draw = ImageDraw.Draw(dm)
    dm_draw.ellipse(((cx-r)*SCALE, (cy-r)*SCALE, (cx+r)*SCALE, (cy+r)*SCALE), fill=255)
    tip = (512, 158)
    left = (cx - r*0.91, cy - r*0.42)
    right = (cx + r*0.91, cy - r*0.42)
    for i in range(24):
        t0 = i/24; t1 = (i+1)/24
        # curved cap via left and right cubic-ish quadratics
        def q(a, c, b, t): return ((1-t)**2*a[0] + 2*(1-t)*t*c[0] + t*t*b[0], (1-t)**2*a[1] + 2*(1-t)*t*c[1] + t*t*b[1])
        l0 = q(tip, (cx-r*0.28, 224), left, t0); l1 = q(tip, (cx-r*0.28, 224), left, t1)
        r0 = q(tip, (cx+r*0.28, 224), right, t0); r1 = q(tip, (cx+r*0.28, 224), right, t1)
        dm_draw.polygon([tuple(v*SCALE for v in l0), tuple(v*SCALE for v in l1), tuple(v*SCALE for v in r1), tuple(v*SCALE for v in r0)], fill=255)

    drop = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    dd = ImageDraw.Draw(drop)
    topc = rgb('#ffb29d'); botc = rgb('#d42c4c')
    for yy in range(150 * SCALE, 470 * SCALE):
        y = yy / SCALE
        t = (y - 150) / 320.0
        c = tuple(int(a + (b-a)*t) for a,b in zip(topc, botc)) + (255,)
        dd.line((360*SCALE, yy, 664*SCALE, yy), fill=c)
    # highlight, masked to drop
    hl = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    hd = ImageDraw.Draw(hl)
    hd.ellipse((442*SCALE, 274*SCALE, 490*SCALE, 396*SCALE), fill=(255, 238, 228, 165))
    hd.ellipse((458*SCALE, 292*SCALE, 472*SCALE, 342*SCALE), fill=(255, 255, 255, 190))
    drop.alpha_composite(hl)
    # inner bottom shade
    sh = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    ImageDraw.Draw(sh).ellipse((386*SCALE, 398*SCALE, 638*SCALE, 520*SCALE), fill=(98, 16, 40, 75))
    drop.alpha_composite(sh)
    # compose drop masked
    dimg = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    dimg.paste(drop, (0, 0), dm)
    # soft shadow under seed
    shd = Image.new('RGBA', (N, N), (0,0,0,0))
    ImageDraw.Draw(shd).ellipse(((cx-96)*SCALE, (cy+42)*SCALE, (cx+96)*SCALE, (cy+142)*SCALE), fill=(0,0,0,90))
    shd = shd.filter(ImageFilter.GaussianBlur(18*SCALE))
    img.alpha_composite(shd)
    img.alpha_composite(dimg)
    return img.resize((SIZE, SIZE), Image.LANCZOS)

if __name__ == '__main__':
    out_dir = sys.argv[1] if len(sys.argv) > 1 else '.'
    os.makedirs(out_dir, exist_ok=True)
    icon = draw_icon()
    icon.save(os.path.join(out_dir, 'AppIcon.png'))
    icon.save(os.path.join(out_dir, 'AppIcon.ico'), format='ICO', sizes=ICO_SIZES)
    print(f'wrote {out_dir}/AppIcon.png and {out_dir}/AppIcon.ico')
