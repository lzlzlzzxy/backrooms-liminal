#!/usr/bin/env python3
"""Convert the raw PPM frames written by BackroomsLiminal --shot-script to PNG.

Usage: python scripts/ppm_to_png.py shots_ppm docs/screenshots
Requires: Pillow (pip install pillow)
"""
from pathlib import Path
import sys

try:
    from PIL import Image
except ImportError:
    raise SystemExit("Pillow is required: pip install pillow")


def main() -> int:
    src = Path(sys.argv[1] if len(sys.argv) > 1 else "shots_ppm")
    dst = Path(sys.argv[2] if len(sys.argv) > 2 else "docs/screenshots")
    if not src.is_dir():
        raise SystemExit(f"Source directory not found: {src}")
    dst.mkdir(parents=True, exist_ok=True)
    files = sorted(src.glob("*.ppm"))
    if not files:
        raise SystemExit(f"No .ppm files found in {src}")
    for p in files:
        with Image.open(p) as im:
            out = dst / (p.stem + ".png")
            im.convert("RGB").save(out, optimize=True)
            print(f"{p.name} -> {out}  ({im.width}x{im.height})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
