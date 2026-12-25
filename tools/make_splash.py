#!/usr/bin/env python3
"""Write the splash screen (resources/logo.png): the logo of Retrobox and the name of the program.

The background, the logo and the font are the ones of retrobox-core.
Needs numpy and Pillow. Usage: make_splash.py RETROBOX_CORE_FOLDER
"""

import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).resolve().parent.parent / "resources" / "logo.png"
SIZE = (1920, 1080)
NAME = "retrostation"
LOGO = 330  # the side of the cube with its glow
LETTERS = 150
GAP = 6  # between the glow and the name
COLOR = (238, 242, 255)
GLOW = 0.115  # what the logo's picture has around the cube, of its side

# Bayer's matrix: with it the background goes from one level to the next without bands
BAYER = np.array([[0, 2], [3, 1]]) / 4
SOFT = 5  # what the background is blurred, in pixels of the small one: it has steps


def background(path):
    """The one of retrobox-core, which is small, as smooth as it was meant to be."""
    small = np.asarray(Image.open(path).convert("RGB"), dtype=np.float32)
    reach = 3 * SOFT
    kernel = np.exp(-(np.arange(-reach, reach + 1) ** 2) / (2 * SOFT**2))
    kernel /= kernel.sum()
    small = np.pad(small, ((reach, reach), (reach, reach), (0, 0)), mode="edge")
    for axis in (0, 1):
        small = np.apply_along_axis(np.convolve, axis, small, kernel, "valid")

    large = [
        np.asarray(
            Image.fromarray(small[:, :, channel].astype(np.float32)).resize(
                SIZE, Image.Resampling.BICUBIC
            )
        )
        for channel in range(3)
    ]
    pattern = np.tile(BAYER, (SIZE[1] // 2, SIZE[0] // 2))[:, :, np.newaxis]
    pixels = np.floor(np.stack(large, axis=-1) + pattern)
    return Image.fromarray(np.clip(pixels, 0, 255).astype(np.uint8))


def main():
    """Write the image."""
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    share = Path(sys.argv[1]) / "share"

    image = background(share / "emusetup" / "background.png")
    logo = Image.open(share / "icons" / "retrobox_logo.png").convert("RGBA")
    logo = logo.resize((LOGO, LOGO), Image.Resampling.LANCZOS)
    font = ImageFont.truetype(str(share / "fonts" / "Nunito-Regular.ttf"), LETTERS)

    # both in the middle, as one: the cube is what is centered, without its glow
    draw = ImageDraw.Draw(image)
    width = LOGO + GAP + draw.textlength(NAME, font=font) - LOGO * GLOW
    left = round((SIZE[0] - width) / 2 - LOGO * GLOW)
    middle = SIZE[1] // 2
    image.paste(logo, (left, middle - LOGO // 2), logo)
    line = middle - round(sum(font.getbbox("x", anchor="ls")[1::2]) / 2)  # by the small letters
    draw.text((left + LOGO + GAP, line), NAME, font=font, fill=COLOR, anchor="ls")

    image.save(OUT, optimize=True)
    print(f"{OUT.name}: {OUT.stat().st_size} bytes")


if __name__ == "__main__":
    main()
