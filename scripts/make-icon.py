#!/usr/bin/env python3
"""Draw Bloodroot's drop-and-root app icon and write AppIcon.png/AppIcon.ico.

The roots are one continuous silhouette: a single trunk flares into a root
crown, two primary laterals, a taproot and two secondaries that fork off the
primaries, so no branch seams show through at small icon sizes.

Usage: scripts/make-icon.py <output-dir>
Requires Pillow.
"""
import os
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter

SIZE = 1024
SCALE = 4
N = SIZE * SCALE
ICO_SIZES = [(16, 16), (20, 20), (24, 24), (32, 32), (40, 40), (48, 48), (64, 64), (128, 128), (256, 256)]


def rgb(h):
    h = h.lstrip('#')
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def cubic(p0, p1, p2, p3, steps=200):
    pts = []
    for i in range(steps + 1):
        t = i / steps
        u = 1 - t
        pts.append((u * u * u * p0[0] + 3 * u * u * t * p1[0] + 3 * u * t * t * p2[0] + t * t * t * p3[0],
                    u * u * u * p0[1] + 3 * u * u * t * p1[1] + 3 * u * t * t * p2[1] + t * t * t * p3[1]))
    return pts


def stamp_root(draw, pts, r0, r1, fill=255, power=0.9, grow=0.0):
    """Stamp a tapered round-capped stroke; all strokes share union masks."""
    n = len(pts)
    for i, (x, y) in enumerate(pts):
        t = i / max(1, n - 1)
        r = (r0 + (r1 - r0) * (t ** power) + grow) * SCALE
        draw.ellipse((x * SCALE - r, y * SCALE - r, x * SCALE + r, y * SCALE + r), fill=fill)


def box(x0, y0, x1, y1):
    return (x0 * SCALE, y0 * SCALE, x1 * SCALE, y1 * SCALE)


# All coordinates in 1024 px design space.
TRUNK = cubic((512, 414), (512, 474), (512, 526), (512, 584))
TAPROOT = cubic((512, 552), (520, 652), (506, 760), (512, 900))
LEFT_PRIMARY = cubic((502, 558), (432, 602), (322, 628), (190, 738))
RIGHT_PRIMARY = cubic((522, 558), (592, 602), (702, 628), (834, 738))
LEFT_SECONDARY = cubic((438, 600), (416, 688), (350, 762), (296, 890))
RIGHT_SECONDARY = cubic((586, 600), (608, 688), (674, 762), (728, 890))

ROOTS = [
    (TRUNK, 62, 46),
    (TAPROOT, 46, 11),
    (LEFT_PRIMARY, 44, 11),
    (RIGHT_PRIMARY, 44, 11),
    (LEFT_SECONDARY, 31, 10),
    (RIGHT_SECONDARY, 31, 10),
]


def draw_icon():
    img = Image.new('RGBA', (N, N), (0, 0, 0, 0))

    # Rounded oxblood tile --------------------------------------------------
    inset, radius = 90 * SCALE, 205 * SCALE
    shadow = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle((inset, inset + 16 * SCALE, N - inset, N - inset + 16 * SCALE),
                                             radius, fill=(0, 0, 0, 150))
    img.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(24 * SCALE)))

    tile = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    td = ImageDraw.Draw(tile)
    top, bottom = rgb('#4d1329'), rgb('#180910')
    for y in range(inset, N - inset):
        t = (y - inset) / (N - 2 * inset)
        c = tuple(int(a + (b - a) * t) for a, b in zip(top, bottom)) + (255,)
        td.line((inset, y, N - inset, y), fill=c)
    # Warm halo behind the root crown separates the dark root rim from the tile.
    halo = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    ImageDraw.Draw(halo).ellipse(box(300, 420, 724, 840), fill=(196, 32, 60, 58))
    tile.alpha_composite(halo.filter(ImageFilter.GaussianBlur(105 * SCALE)))
    tile_mask = Image.new('L', (N, N), 0)
    ImageDraw.Draw(tile_mask).rounded_rectangle((inset, inset, N - inset, N - inset), radius, fill=255)
    img.paste(tile, (0, 0), tile_mask)

    border = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    ImageDraw.Draw(border).rounded_rectangle((inset + 3 * SCALE, inset + 3 * SCALE, N - inset - 3 * SCALE, N - inset - 3 * SCALE),
                                             radius - 3 * SCALE, outline=(150, 50, 76, 160), width=3 * SCALE)
    img.alpha_composite(border)

    # One connected root silhouette: every segment is stamped into the same
    # masks, so the rim wraps the union and no inner seams appear.
    roots_mask = Image.new('L', (N, N), 0)
    roots_draw = ImageDraw.Draw(roots_mask)
    for path, r0, r1 in ROOTS:
        stamp_root(roots_draw, path, r0, r1)

    rim_mask = Image.new('L', (N, N), 0)
    rim_draw = ImageDraw.Draw(rim_mask)
    for path, r0, r1 in ROOTS:
        stamp_root(rim_draw, path, r0, r1, grow=10.0)

    glow = Image.new('RGBA', (N, N), rgb('#e22c4d') + (0,))
    glow.putalpha(rim_mask.filter(ImageFilter.GaussianBlur(19 * SCALE)).point(lambda v: int(v * 0.62)))
    img.alpha_composite(glow)

    rim = Image.new('RGBA', (N, N), rgb('#2e0712') + (0,))
    rim.putalpha(rim_mask)
    img.alpha_composite(rim)

    # Root colour falls from lit coral at the crown to deep oxblood at the tips.
    stops = [(530, rgb('#ff7d76')), (620, rgb('#ee475c')), (735, rgb('#cf3050')), (910, rgb('#8f1833'))]
    gradient_rows = Image.new('RGB', (1, N))
    row_px = gradient_rows.load()
    for y in range(N):
        yy = y / SCALE
        if yy <= stops[0][0]:
            c = stops[0][1]
        elif yy >= stops[-1][0]:
            c = stops[-1][1]
        else:
            for (ya, ca), (yb, cb) in zip(stops, stops[1:]):
                if ya <= yy <= yb:
                    t = (yy - ya) / (yb - ya)
                    c = tuple(int(a + (b - a) * t) for a, b in zip(ca, cb))
                    break
        row_px[0, y] = c
    roots_fill = gradient_rows.resize((N, N), Image.BILINEAR).convert('RGBA')
    roots_fill.putalpha(roots_mask)
    img.alpha_composite(roots_fill)

    # Light caught by the collar just under the drop.
    collar = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    ImageDraw.Draw(collar).ellipse(box(392, 470, 632, 660), fill=(255, 182, 156, 82))
    collar = collar.filter(ImageFilter.GaussianBlur(42 * SCALE))
    collar.putalpha(ImageChops.multiply(collar.getchannel('A'), roots_mask))
    img.alpha_composite(collar)

    # Crimson drop ----------------------------------------------------------
    cx, cy, r = 512, 352, 112
    drop_mask = Image.new('L', (N, N), 0)
    dm_draw = ImageDraw.Draw(drop_mask)
    dm_draw.ellipse(box(cx - r, cy - r, cx + r, cy + r), fill=255)
    tip = (512, 158)
    left = (cx - r * 0.91, cy - r * 0.42)
    right = (cx + r * 0.91, cy - r * 0.42)

    def quad(a, c, b, t):
        return ((1 - t) ** 2 * a[0] + 2 * (1 - t) * t * c[0] + t * t * b[0],
                (1 - t) ** 2 * a[1] + 2 * (1 - t) * t * c[1] + t * t * b[1])

    for i in range(32):
        t0, t1 = i / 32, (i + 1) / 32
        l0 = quad(tip, (cx - r * 0.28, 224), left, t0)
        l1 = quad(tip, (cx - r * 0.28, 224), left, t1)
        r0 = quad(tip, (cx + r * 0.28, 224), right, t0)
        r1 = quad(tip, (cx + r * 0.28, 224), right, t1)
        dm_draw.polygon([tuple(v * SCALE for v in l0), tuple(v * SCALE for v in l1),
                         tuple(v * SCALE for v in r1), tuple(v * SCALE for v in r0)], fill=255)

    # The drop casts a soft shadow onto the root collar and overlaps the trunk.
    drop_shadow = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    ImageDraw.Draw(drop_shadow).ellipse(box(cx - 112, cy + 56, cx + 112, cy + 150), fill=(0, 0, 0, 105))
    img.alpha_composite(drop_shadow.filter(ImageFilter.GaussianBlur(20 * SCALE)))

    drop = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    dd = ImageDraw.Draw(drop)
    topc, botc = rgb('#ffb29d'), rgb('#d42c4c')
    for yy in range(146 * SCALE, 474 * SCALE):
        y = yy / SCALE
        t = max(0.0, min(1.0, (y - 150) / 320.0))
        c = tuple(int(a + (b - a) * t) for a, b in zip(topc, botc)) + (255,)
        dd.line((350 * SCALE, yy, 674 * SCALE, yy), fill=c)
    gloss = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    gd = ImageDraw.Draw(gloss)
    gd.ellipse(box(442, 274, 490, 396), fill=(255, 238, 228, 165))
    gd.ellipse(box(458, 292, 472, 342), fill=(255, 255, 255, 190))
    drop.alpha_composite(gloss)
    shade = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    ImageDraw.Draw(shade).ellipse(box(386, 398, 638, 520), fill=(98, 16, 40, 75))
    drop.alpha_composite(shade)
    drop_layer = Image.new('RGBA', (N, N), (0, 0, 0, 0))
    drop_layer.paste(drop, (0, 0), drop_mask)
    drop_rim = Image.new('RGBA', (N, N), rgb('#3a0714') + (0,))
    drop_rim.putalpha(drop_mask.filter(ImageFilter.MaxFilter(17)).point(lambda v: int(v * 0.9)))
    img.alpha_composite(drop_rim)
    img.alpha_composite(drop_layer)
    return img.resize((SIZE, SIZE), Image.LANCZOS)


if __name__ == '__main__':
    out_dir = sys.argv[1] if len(sys.argv) > 1 else '.'
    os.makedirs(out_dir, exist_ok=True)
    icon = draw_icon()
    icon.save(os.path.join(out_dir, 'AppIcon.png'))
    icon.save(os.path.join(out_dir, 'AppIcon.ico'), format='ICO', sizes=ICO_SIZES)
    print(f'wrote {out_dir}/AppIcon.png and {out_dir}/AppIcon.ico')
