#!/usr/bin/env python3
"""Draw Bloodroot's crimson sunburst app icon and write AppIcon.png + AppIcon.icns.

Usage: scripts/make-icon.py <output-dir>
Requires Pillow. Saving ICNS goes through Pillow so it also works off macOS.
"""
import math
import os
import sys

from PIL import Image, ImageDraw, ImageFilter

SIZE = 1024
SCALE = 4


def rgb(value):
    value = value.lstrip("#")
    return tuple(int(value[i:i + 2], 16) for i in (0, 2, 4))


def draw_icon() -> Image.Image:
    n = SIZE * SCALE
    img = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    # macOS icon grid: an 824 px rounded square centred in 1024, radius ~185.
    inset, radius = 100 * SCALE, 185 * SCALE
    shadow = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle(
        (inset, inset + 12 * SCALE, n - inset, n - inset + 12 * SCALE),
        radius,
        fill=(0, 0, 0, 120),
    )
    img.alpha_composite(shadow.filter(ImageFilter.GaussianBlur(18 * SCALE)))

    # Warm oxblood background with a soft vertical gradient.
    bg = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    bd = ImageDraw.Draw(bg)
    for y in range(inset, n - inset):
        t = (y - inset) / (n - 2 * inset)
        c = tuple(int(a + (b - a) * t) for a, b in zip((63, 20, 31), (27, 13, 20))) + (255,)
        bd.line((inset, y, n - inset, y), fill=c)
    mask = Image.new("L", (n, n), 0)
    ImageDraw.Draw(mask).rounded_rectangle((inset, inset, n - inset, n - inset), radius, fill=255)
    img.paste(bg, (0, 0), mask)

    cx = cy = n / 2
    gap = 5 * SCALE
    seam = (29, 12, 19, 255)

    def ring(r0, r1, segments, colors):
        for i, (start, end) in enumerate(segments):
            d.pieslice(
                (cx - r1, cy - r1, cx + r1, cy + r1),
                start * 360 - 90,
                end * 360 - 90,
                fill=colors[i],
            )
        d.ellipse((cx - r0, cy - r0, cx + r0, cy + r0), fill=seam)
        for start, _ in segments:
            a = start * 2 * math.pi - math.pi / 2
            d.line(
                (
                    cx + r0 * math.cos(a),
                    cy + r0 * math.sin(a),
                    cx + r1 * math.cos(a),
                    cy + r1 * math.sin(a),
                ),
                fill=seam,
                width=gap,
            )

    outer = [(0.00, 0.11), (0.125, 0.23), (0.245, 0.36), (0.375, 0.49),
             (0.505, 0.61), (0.625, 0.73), (0.745, 0.86), (0.875, 0.985)]
    outer_colors = [rgb(c) + (255,) for c in (
        "#E85765", "#B71F3B", "#F07372", "#8F1735",
        "#D94359", "#C92F4A", "#6E1833", "#F28A7A",
    )]
    ring(305 * SCALE, 345 * SCALE, outer, outer_colors)

    middle = [(0.00, 0.13), (0.145, 0.27), (0.285, 0.41), (0.425, 0.56),
              (0.575, 0.69), (0.705, 0.82), (0.835, 0.96)]
    middle_colors = [rgb(c) + (255,) for c in (
        "#C22A47", "#7C1733", "#EE5C67", "#9E1D42",
        "#D13B52", "#5F1730", "#F07B71",
    )]
    ring(205 * SCALE, 288 * SCALE, middle, middle_colors)

    inner = [(0.00, 0.16), (0.18, 0.35), (0.37, 0.55), (0.57, 0.76), (0.78, 0.98)]
    inner_colors = [rgb(c) + (255,) for c in (
        "#8E1838", "#F26B67", "#B21D40", "#FF8D7B", "#751B35",
    )]
    ring(108 * SCALE, 188 * SCALE, inner, inner_colors)

    # Dark hub with a warm seed, echoing the sunburst centre and bloodroot flower.
    d.ellipse((cx - 108 * SCALE, cy - 108 * SCALE, cx + 108 * SCALE, cy + 108 * SCALE), fill=seam)
    d.ellipse((cx - 52 * SCALE, cy - 52 * SCALE, cx + 52 * SCALE, cy + 52 * SCALE), fill=(255, 207, 190, 255))
    d.ellipse((cx - 24 * SCALE, cy - 24 * SCALE, cx + 24 * SCALE, cy + 24 * SCALE), fill=(177, 31, 62, 255))

    return img.resize((SIZE, SIZE), Image.LANCZOS)


def main():
    out_dir = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out_dir, exist_ok=True)
    icon = draw_icon()
    icon.save(os.path.join(out_dir, "AppIcon.png"))
    small = [icon.resize((s, s), Image.LANCZOS) for s in (32, 64, 128, 256, 512)]
    icon.save(os.path.join(out_dir, "AppIcon.icns"), format="ICNS", append_images=small)
    print(f"wrote {out_dir}/AppIcon.png and {out_dir}/AppIcon.icns")


if __name__ == "__main__":
    main()