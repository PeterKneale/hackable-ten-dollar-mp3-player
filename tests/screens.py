# SPDX-License-Identifier: GPL-2.0-or-later
# /// script
# requires-python = ">=3.12"
# dependencies = ["pillow"]
# ///
"""Turn the PPM screens from tests/screens.c into PNGs for the tutorial:
each screen at 3x (sharp pixels), and a row of all of them.

    uv run tests/screens.py PPM_DIR OUT_DIR
"""
import sys
from pathlib import Path

from PIL import Image, ImageDraw

SCALE, GAP, PAD = 3, 24, 16
ORDER = ["splash", "browser", "folder", "playing", "usb"]
EXTRA = ["volume"]


def bezel(img: Image.Image) -> Image.Image:
    """A dark rounded frame like the player's front."""
    w, h = img.size
    out = Image.new("RGB", (w + 2 * PAD, h + 2 * PAD), (255, 255, 255))
    d = ImageDraw.Draw(out)
    d.rounded_rectangle((0, 0, out.width - 1, out.height - 1), radius=18, fill=(34, 36, 44))
    out.paste(img, (PAD, PAD))
    return out


def main() -> None:
    src, dst = Path(sys.argv[1]), Path(sys.argv[2])
    dst.mkdir(parents=True, exist_ok=True)
    framed = []
    for name in ORDER:
        img = Image.open(src / f"{name}.ppm").convert("RGB")
        big = img.resize((img.width * SCALE, img.height * SCALE), Image.NEAREST)
        big.save(dst / f"{name}.png", optimize=True)
        framed.append(bezel(big))
    for name in EXTRA:
        img = Image.open(src / f"{name}.ppm").convert("RGB")
        img.resize((img.width * SCALE, img.height * SCALE), Image.NEAREST).save(dst / f"{name}.png", optimize=True)
    row = Image.new("RGB", (sum(f.width for f in framed) + GAP * (len(framed) - 1), framed[0].height),
                    (255, 255, 255))
    x = 0
    for f in framed:
        row.paste(f, (x, 0))
        x += f.width + GAP
    row.save(dst / "screens.png", optimize=True)


if __name__ == "__main__":
    main()
