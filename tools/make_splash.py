#!/usr/bin/env python3
"""Write the splash screen (resources/logo.png): the logo of Retrobox and the name of the program.

Also, in assets, what it is made of: the background alone (background.png) and all of it as a drawing (splash.svg).
The logo and the font are the ones of retrobox-core.
Needs fontTools, numpy and Pillow. Usage: make_splash.py RETROBOX_CORE_FOLDER
"""

import sys
import xml.etree.ElementTree as ET
from pathlib import Path

import numpy as np
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
SIZE = (1920, 1080)
NAME = "retrostation"
LOGO = 330  # the side of the cube with its glow
LETTERS = 150
GAP = 6  # between the glow and the name
COLOR = "#eef2ff"
GLOW = 0.115  # what the logo's picture has around the cube, of its side

# The lights of the background, over black: the middle, the reach (at which it has 1/e of its strength) and the color
LIGHTS = (
    (232, 197, 311, "#0a256c"),
    (1693, 133, 224, "#051545"),
    (1499, 931, 355, "#0b2978"),
    (580, 1031, 223, "#031137"),
    (37, 748, 173, "#04143f"),
    (1074, 473, 197, "#040f2d"),
)
FADE = 2.5  # where a light ends in the drawing, in times its reach
STOPS = 20  # the steps of its gradient

# Bayer's matrix: with it the background goes from one level to the next without bands
BAYER = np.array([[0, 2], [3, 1]]) / 4

SVG = "{http://www.w3.org/2000/svg}"


def background():
    """The lights, as a picture."""
    y, x = np.mgrid[0 : SIZE[1], 0 : SIZE[0]]
    pixels = np.zeros((SIZE[1], SIZE[0], 3))
    for left, top, reach, color in LIGHTS:
        light = np.exp(-((x - left) ** 2 + (y - top) ** 2) / reach**2)[:, :, np.newaxis]
        pixels += light * (np.array(tuple(bytes.fromhex(color[1:]))) - pixels)

    pattern = np.tile(BAYER, (SIZE[1] // 2, SIZE[0] // 2))[:, :, np.newaxis]
    return Image.fromarray(np.floor(pixels + pattern).astype(np.uint8))


def draw_background(svg):
    """The lights, as gradients."""
    group = ET.SubElement(svg, SVG + "g", id="background")
    ET.SubElement(group, SVG + "rect", width="100%", height="100%")
    for index, (left, top, reach, color) in enumerate(LIGHTS):
        name = f"light{index}"
        gradient = ET.SubElement(group, SVG + "radialGradient", id=name)
        for step in range(STOPS + 1):
            light = np.exp(-((FADE * step / STOPS) ** 2)) if step < STOPS else 0
            ET.SubElement(
                gradient,
                SVG + "stop",
                {"offset": f"{step / STOPS:g}", "stop-color": color, "stop-opacity": f"{light:.3f}"},
            )
        circle = {"cx": str(left), "cy": str(top), "r": f"{reach * FADE:g}", "fill": f"url(#{name})"}
        ET.SubElement(group, SVG + "circle", circle)


def draw_logo(svg, path, left, top):
    """The logo, without what Inkscape leaves in it."""
    logo = ET.parse(path).getroot()
    for parent in list(logo.iter()):
        for key in [key for key in parent.attrib if key.startswith("{")]:
            del parent.attrib[key]
        for child in [child for child in parent if not child.tag.startswith(SVG)]:
            parent.remove(child)
    logo.attrib.update(id="logo", x=str(left), y=str(top), width=str(LOGO), height=str(LOGO))
    svg.append(logo)


def draw_name(svg, font, left, line):
    """The name, as outlines: whoever opens it does not need the font."""
    outlines = TTFont(font.path)
    glyphs, letters = outlines.getGlyphSet(), outlines.getBestCmap()
    scale = LETTERS / outlines["head"].unitsPerEm
    group = ET.SubElement(svg, SVG + "g", id="name", fill=COLOR)
    for index, letter in enumerate(NAME):
        pen = SVGPathPen(glyphs, lambda value: f"{value:g}")
        glyphs[letters[ord(letter)]].draw(pen)
        x = left + font.getlength(NAME[: index + 1]) - font.getlength(letter)
        place = f"translate({x:g} {line}) scale({scale:g} {-scale:g})"
        ET.SubElement(group, SVG + "path", d=pen.getCommands(), transform=place)


def main():
    """Write the images."""
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    share = Path(sys.argv[1]) / "share"
    assets = ROOT / "assets"
    assets.mkdir(exist_ok=True)

    image = background()
    image.save(assets / "background.png", optimize=True)

    # both in the middle, as one: the cube is what is centered, without its glow
    font = ImageFont.truetype(str(share / "fonts" / "Nunito-Regular.ttf"), LETTERS)
    width = LOGO + GAP + font.getlength(NAME) - LOGO * GLOW
    left = round((SIZE[0] - width) / 2 - LOGO * GLOW)
    top = (SIZE[1] - LOGO) // 2
    line = SIZE[1] // 2 - round(sum(font.getbbox("x", anchor="ls")[1::2]) / 2)  # by the small letters

    logo = Image.open(share / "icons" / "retrobox_logo.png").convert("RGBA")
    logo = logo.resize((LOGO, LOGO), Image.Resampling.LANCZOS)
    image.paste(logo, (left, top), logo)
    ImageDraw.Draw(image).text((left + LOGO + GAP, line), NAME, font=font, fill=COLOR, anchor="ls")
    image.save(ROOT / "resources" / "logo.png", optimize=True)

    ET.register_namespace("", SVG[1:-1])
    svg = ET.Element(SVG + "svg", viewBox=f"0 0 {SIZE[0]} {SIZE[1]}")
    draw_background(svg)
    draw_logo(svg, share / "icons" / "retrobox_logo.svg", left, top)
    draw_name(svg, font, left + LOGO + GAP, line)
    ET.indent(svg)
    ET.ElementTree(svg).write(assets / "splash.svg", encoding="utf-8")


if __name__ == "__main__":
    main()
