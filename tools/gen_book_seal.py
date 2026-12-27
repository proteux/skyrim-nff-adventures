#!/usr/bin/env python3
"""Turn the board's seal (seal-order.jpg) into an ink stamp for book pages.

Vanilla books load plain PNGs from textures/Interface/Books. The bright parts of the seal become
the ink and the dark parts let the paper through. It is tilted, like a stamp pressed on by hand.
"""
from __future__ import annotations

from pathlib import Path

from PIL import Image, ImageChops, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "data" / "Magelight" / "NFFAdventures" / "assets" / "seal-order.jpg"
OUT = ROOT / "data" / "textures" / "Interface" / "Books" / "NFFAdventures" / "Seal.png"

INK = (74, 8, 6)  # dark, because book pages are drawn very bright
TILT = -14        # degrees, negative is clockwise
CENTER = (511, 487)
RIM = 370  # px in the 1024 source
SIZE = 256


def main() -> None:
    seal = Image.open(SRC).convert("L")
    cx, cy = CENTER

    # The rim and its four points; the leather behind them is left out.
    mask = Image.new("L", seal.size, 0)
    draw = ImageDraw.Draw(mask)
    draw.ellipse((cx - RIM, cy - RIM, cx + RIM, cy + RIM), fill=255)
    draw.polygon([(512, 50), (556, 168), (468, 168)], fill=255)
    draw.polygon([(512, 924), (556, 806), (468, 806)], fill=255)
    draw.polygon([(88, 487), (194, 438), (194, 536)], fill=255)
    draw.polygon([(934, 487), (830, 438), (830, 536)], fill=255)

    # Compare each spot with its surroundings, so the shadowed lower half prints as well as the top.
    fine = seal.filter(ImageFilter.GaussianBlur(2.5))
    around = seal.filter(ImageFilter.GaussianBlur(60)).point(lambda v: int(v * 0.72 + 10))
    ink = ImageChops.subtract(fine, around).point(lambda v: min(255, v * 14))
    alpha = Image.composite(ink, Image.new("L", seal.size, 0), mask.filter(ImageFilter.GaussianBlur(1)))

    stamp = Image.new("RGBA", seal.size, INK + (0,))
    stamp.putalpha(alpha)
    half = 440
    stamp = stamp.crop((cx - half, cy - half, cx + half, cy + half))
    stamp = stamp.rotate(TILT, Image.BICUBIC).resize((SIZE, SIZE), Image.LANCZOS)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    stamp.save(OUT, optimize=True)
    print(f"Wrote {OUT} ({OUT.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
