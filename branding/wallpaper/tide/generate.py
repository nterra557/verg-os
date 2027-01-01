#!/usr/bin/env python3
"""Draws the Tide wallpaper: a soft fluid of cyan, blue and pink.

    python3 branding/wallpaper/tide/generate.py [width] [height] [out.webp]

Original artwork for the Verg OS default desktop. It is not traced from any
photograph or third-party picture. The drawing is deterministic, so the
same size always gives the same picture. Standard library plus Pillow.
"""

from __future__ import annotations

import math
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter


def lerp(a, b, t):
    return a + (b - a) * t


def mix(c0, c1, t):
    return tuple(int(round(lerp(c0[i], c1[i], t))) for i in range(3))


def blob(draw, cx, cy, rx, ry, colour, alpha):
    draw.ellipse((cx - rx, cy - ry, cx + rx, cy + ry), fill=colour + (alpha,))


def draw_tide(width: int, height: int) -> Image.Image:
    # Base wash: pale cyan at the top, a cooler blue toward the bottom.
    base = Image.new("RGB", (width, height))
    px = base.load()
    top = (168, 226, 236)
    mid = (92, 176, 214)
    low = (74, 132, 206)
    for y in range(height):
        t = y / max(1, height - 1)
        if t < 0.45:
            colour = mix(top, mid, t / 0.45)
        else:
            colour = mix(mid, low, (t - 0.45) / 0.55)
        for x in range(width):
            # A slow diagonal so the wash is never a flat band.
            u = (x / max(1, width - 1) - 0.5) * 0.12
            px[x, y] = mix(colour, (210, 196, 228), max(0.0, min(1.0, 0.18 + u)))

    overlay = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    draw = ImageDraw.Draw(overlay, "RGBA")

    # Large fluid masses. Positions are fractions of the canvas so every
    # size keeps the same composition.
    masses = [
        (0.18, 0.28, 0.42, 0.38, (46, 168, 214), 150),
        (0.72, 0.22, 0.38, 0.34, (64, 118, 214), 140),
        (0.48, 0.58, 0.50, 0.36, (232, 154, 196), 120),
        (0.22, 0.74, 0.36, 0.30, (120, 214, 214), 130),
        (0.80, 0.70, 0.34, 0.32, (168, 132, 214), 110),
        (0.52, 0.18, 0.28, 0.22, (246, 186, 206), 100),
        (0.08, 0.52, 0.22, 0.26, (86, 196, 206), 120),
        (0.90, 0.42, 0.20, 0.24, (96, 168, 230), 110),
    ]
    for fx, fy, frx, fry, colour, alpha in masses:
        blob(draw, fx * width, fy * height, frx * width, fry * height, colour, alpha)

    # Soft orbs, like the floating discs in the concept, drawn as original
    # circles rather than copied shapes.
    orbs = [
        (0.14, 0.16, 0.055, (246, 176, 206), 170),
        (0.31, 0.12, 0.028, (255, 214, 226), 150),
        (0.62, 0.14, 0.070, (72, 156, 220), 160),
        (0.86, 0.18, 0.040, (186, 230, 236), 160),
        (0.78, 0.36, 0.022, (210, 236, 240), 150),
        (0.12, 0.62, 0.048, (168, 226, 230), 140),
        (0.40, 0.82, 0.060, (120, 176, 220), 130),
        (0.68, 0.78, 0.034, (236, 176, 206), 140),
        (0.92, 0.62, 0.026, (176, 214, 236), 150),
        (0.50, 0.40, 0.018, (255, 236, 242), 120),
    ]
    for fx, fy, fr, colour, alpha in orbs:
        r = fr * min(width, height)
        blob(draw, fx * width, fy * height, r, r, colour, alpha)

    overlay = overlay.filter(ImageFilter.GaussianBlur(radius=max(18, width // 48)))

    # A gentle swirl so the masses read as fluid rather than stacked discs.
    swirled = Image.new("RGBA", (width, height), (0, 0, 0, 0))
    src = overlay.load()
    dst = swirled.load()
    amp = width * 0.018
    for y in range(height):
        for x in range(width):
            nx = x / width
            ny = y / height
            dx = math.sin((ny * 4.2 + nx * 1.4) * math.pi) * amp
            dy = math.cos((nx * 3.6 - ny * 1.8) * math.pi) * amp * 0.7
            sx = min(width - 1, max(0, int(x + dx)))
            sy = min(height - 1, max(0, int(y + dy)))
            dst[x, y] = src[sx, sy]

    out = Image.alpha_composite(base.convert("RGBA"), swirled).convert("RGB")
    # A light veil keeps panels readable without flattening the colour.
    veil = Image.new("RGB", (width, height), (232, 244, 248))
    return Image.blend(out, veil, 0.08)


def main():
    width = int(sys.argv[1]) if len(sys.argv) > 1 else 5120
    height = int(sys.argv[2]) if len(sys.argv) > 2 else 2880
    dest = Path(sys.argv[3]) if len(sys.argv) > 3 else Path(__file__).resolve().parent.parent / "photos" / "tide.webp"
    dest.parent.mkdir(parents=True, exist_ok=True)
    image = draw_tide(width, height)
    suffix = dest.suffix.lower()
    if suffix in {".jpg", ".jpeg"}:
        image.save(dest, "JPEG", quality=90, optimize=True)
    else:
        image.save(dest, "WEBP", quality=88, method=6)
    print(dest, image.size)


if __name__ == "__main__":
    main()
