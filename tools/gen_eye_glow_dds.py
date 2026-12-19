#!/usr/bin/env python3
"""Write NFFA eye glow-map DDS (TextureSet / NiOverride slot 3).

White RGB = full emissive contribution; soft radial alpha so the iris glows
harder than the sclera. Runtime emissive color tints the glow (were yellow / vamp red).
"""
from __future__ import annotations

import math
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "data" / "textures" / "actors" / "character" / "overlays" / "NFFA" / "eye_glow.dds"

WIDTH = 128
HEIGHT = 128


def main() -> None:
    OUT.parent.mkdir(parents=True, exist_ok=True)
    flags = 0x00001007  # CAPS | HEIGHT | WIDTH | PIXELFORMAT
    pitch = WIDTH * 4
    caps = 0x00001000  # TEXTURE
    pf_flags = 0x00000041  # RGB | ALPHAPIXELS
    header = b"DDS "
    header += struct.pack("<IIIIIII", 124, flags, HEIGHT, WIDTH, pitch, 0, 0)
    header += b"\x00" * 44
    header += struct.pack(
        "<IIIIIIII",
        32,
        pf_flags,
        0,
        32,
        0x00FF0000,
        0x0000FF00,
        0x000000FF,
        0xFF000000,
    )
    header += struct.pack("<IIIII", caps, 0, 0, 0, 0)
    assert len(header) == 128, len(header)

    cx, cy = (WIDTH - 1) / 2.0, (HEIGHT - 1) / 2.0
    # Two soft discs roughly matching typical eye UV irises (left/right).
    pupils = ((WIDTH * 0.32, cy), (WIDTH * 0.68, cy))
    pixels = bytearray()
    for y in range(HEIGHT):
        for x in range(WIDTH):
            best = 0.0
            for px, py in pupils:
                dx = (x - px) / (WIDTH * 0.22)
                dy = (y - py) / (HEIGHT * 0.28)
                d = math.sqrt(dx * dx + dy * dy)
                # 1 at center → 0 past the iris edge
                v = max(0.0, 1.0 - d)
                v = v * v
                best = max(best, v)
            # Hot white core; alpha carries strength for some shaders.
            c = int(255 * best)
            a = int(255 * min(1.0, best * 1.15))
            pixels.extend((c, c, c, a))  # B,G,R,A

    OUT.write_bytes(header + pixels)
    print(f"Wrote {OUT} ({OUT.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
