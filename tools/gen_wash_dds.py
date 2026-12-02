#!/usr/bin/env python3
"""Write NFFA wash overlay mask DDS (RaceMenu / tattoo-pack convention).

RGB is dark grey ink; alpha is the coverage mask (white = full wash).
Runtime NiOverride tint (key 7) supplies the color — one DDS for every hue.
"""
from __future__ import annotations

import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "data" / "textures" / "actors" / "character" / "overlays" / "NFFA" / "wash.dds"

WIDTH = 64
HEIGHT = 64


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
    # Dark grey RGB (~#454545) + full alpha — tint multiplies to the mut color.
    # A8R8G8B8 little-endian: B, G, R, A
    pixel = bytes((0x45, 0x45, 0x45, 0xFF))
    OUT.write_bytes(header + pixel * (WIDTH * HEIGHT))
    # Drop the old baked-color debug file if present.
    red = OUT.with_name("wash_red.dds")
    if red.is_file():
        red.unlink()
        print(f"Removed {red}")
    print(f"Wrote {OUT} ({OUT.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
