#!/usr/bin/env python3
"""Write the font of the icons (resources/icons/icons.ttf) from the SVG files in tools/icons.

To change an icon, edit its file and run this again. To use another one, name it in the sources
(":/icons/NAME.svg", see es-core/src/resources/IconFont.h) or in CODES, and run this: if there is
no file with that name, it is brought from Remix Icon. What nothing names is left out of the font.

CODES has the icons that are written in the texts, with the codes that Font Awesome gave them, which
the themes know too. The square of an icon is as large as the font, and a little under the line of
the letters. Only the shapes count: the font has no colors.

Needs fontTools, skia-pathops and picosvg. Usage: make_icon_font.py
"""

import hashlib
import io
import re
import sys
import tarfile
import urllib.request
from pathlib import Path

from fontTools.fontBuilder import FontBuilder
from fontTools.pens.cu2quPen import Cu2QuPen
from fontTools.pens.transformPen import TransformPen
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.svgLib.path import parse_path
from picosvg.svg import SVG

ROOT = Path(__file__).resolve().parent.parent
ICONS = ROOT / "tools" / "icons"
OUT = ROOT / "resources" / "icons" / "icons.ttf"

# The last one with the Apache License 2.0: the ones after it are not free software
REMIX = "https://registry.npmjs.org/remixicon/-/remixicon-4.7.0.tgz"
REMIX_SHA256 = "d96407736d531fbced76d26b5d33dbab7e99696e23f0a79984716e52b37e98be"

EM = 1200
UNDER = 150  # what the square has under the line: the icons stand on it

CODES = {
    0xF001: "music-2-fill",
    0xF002: "search-line",
    0xF005: "star-fill",
    0xF006: "star-fill",
    0xF007: "user-fill",
    0xF008: "film-fill",
    0xF011: "retrobox-shut-down",
    0xF013: "retrobox-settings",
    0xF014: "delete-bin-fill",
    0xF019: "download-2-fill",
    0xF023: "lock-fill",
    0xF026: "volume-mute-fill",
    0xF027: "volume-down-fill",
    0xF028: "volume-up-fill",
    0xF02D: "book-2-fill",
    0xF031: "font-size",
    0xF03D: "vidicon-fill",
    0xF03E: "image-fill",
    0xF046: "checkbox-fill",
    0xF048: "skip-back-fill",
    0xF04B: "play-large-fill",
    0xF04C: "pause-large-fill",
    0xF051: "skip-forward-fill",
    0xF057: "close-circle-fill",
    0xF058: "checkbox-circle-fill",
    0xF059: "question-fill",
    0xF05A: "information-fill",
    0xF05B: "crosshair-2-line",
    0xF05E: "forbid-fill",
    0xF06A: "error-warning-fill",
    0xF06E: "eye-fill",
    0xF070: "bug-fill",
    0xF071: "alert-fill",
    0xF073: "retrobox-calendar",
    0xF079: "repeat-line",
    0xF07C: "folder-open-fill",
    0xF07E: "expand-left-right-line",
    0xF085: "retrobox-settings",
    0xF087: "thumb-up-fill",
    0xF088: "thumb-down-line",
    0xF091: "trophy-fill",
    0xF096: "checkbox-blank-line",
    0xF0A0: "hard-drive-2-fill",
    0xF0AC: "global-fill",
    0xF0C2: "cloud-fill",
    0xF0C5: "file-copy-fill",
    0xF0C7: "save-3-fill",
    0xF0E8: "organization-chart",
    0xF108: "computer-line",
    0xF10C: "checkbox-blank-circle-line",
    0xF111: "checkbox-blank-circle-fill",
    0xF114: "folder-fill",
    0xF11B: "retrobox-gamepad",
    0xF11C: "keyboard-box-fill",
    0xF11E: "flag-fill",
    0xF124: "mouse-fill",
    0xF127: "link-unlink",
    0xF141: "more-fill",
    0xF144: "play-large-fill",
    0xF149: "corner-down-left-line",
    0xF15D: "sort-alphabet-asc",
    0xF15E: "sort-alphabet-desc",
    0xF160: "sort-asc",
    0xF161: "sort-desc",
    0xF162: "sort-number-asc",
    0xF163: "sort-number-desc",
    0xF164: "thumb-up-fill",
    0xF165: "thumb-down-line",
    0xF176: "arrow-up-line",
    0xF177: "delete-back-2-fill",
    0xF1B9: "steering-2-fill",
    0xF1DE: "equalizer-fill",
    0xF51F: "retrobox-discs",
}


def sources():
    """The text of the C++ sources."""
    for folder in ("es-app", "es-core"):
        for path in sorted((ROOT / folder / "src").rglob("*")):
            if path.suffix in (".cpp", ".h"):
                yield path.read_text(encoding="latin-1")


def used():
    """The names of the icons in the sources; the codes in their texts must be in CODES."""
    names, codes = set(), set()
    for text in sources():
        names.update(re.findall(r'":/icons/([a-z0-9-]+)\.svg"', text))
        codes.update(int(code, 16) for code in re.findall(r"\\u([Ff][0-9A-Fa-f]{3})", text))
    if codes - set(CODES):
        sys.exit("No icon for " + ", ".join(f"U+{code:04X}" for code in sorted(codes - set(CODES))))
    return names


def bring(names):
    """Bring these icons from Remix Icon to the folder."""
    print("From Remix Icon:", ", ".join(names))
    with urllib.request.urlopen(REMIX) as answer:
        data = answer.read()
    if hashlib.sha256(data).hexdigest() != REMIX_SHA256:
        sys.exit("The package of Remix Icon is not the one that was expected")
    with tarfile.open(fileobj=io.BytesIO(data)) as package:
        for member in package:
            path = Path(member.name)
            if path.suffix == ".svg" and path.stem in names and "/icons/" in member.name:
                (ICONS / path.name).write_bytes(package.extractfile(member).read())


def glyph(text):
    """The glyph of an icon, from its SVG."""
    image = SVG.fromstring(text).topicosvg()
    box = image.view_box()
    scale = EM / box.h
    pen = TTGlyphPen(None)
    flip = (scale, 0, 0, -scale, -box.x * scale, EM - UNDER + box.y * scale)
    to_font = TransformPen(Cu2QuPen(pen, max_err=0.5, reverse_direction=True), flip)
    for shape in image.shapes():
        parse_path(shape.as_path().d, to_font)
    return pen.glyph()


def main():
    """Write the font."""
    names = sorted(used() | set(CODES.values()))
    files = {name: ICONS / f"{name}.svg" for name in names}
    if absent := [name for name in names if not files[name].exists()]:
        bring(absent)
    if absent := [name for name in names if not files[name].exists()]:
        sys.exit("There is no " + ", ".join(absent))

    glyphs = {".notdef": TTGlyphPen(None).glyph()}
    glyphs.update((name, glyph(files[name].read_text(encoding="utf-8"))) for name in names)

    font = FontBuilder(EM, isTTF=True)
    font.setupGlyphOrder(list(glyphs))
    font.setupCharacterMap(CODES)
    font.setupGlyf(glyphs)
    table = font.font["glyf"]
    font.setupHorizontalMetrics({name: (EM, getattr(table[name], "xMin", 0)) for name in glyphs})
    font.setupHorizontalHeader(ascent=EM - UNDER, descent=-UNDER)
    font.setupNameTable(
        {
            "familyName": "Retrobox Icons",
            "styleName": "Regular",
            "copyright": "Remix Icon 4.7.0, Copyright (c) 2017 Remix Design; Retrobox",
            "licenseDescription": "Apache License 2.0",
            "licenseInfoURL": "https://www.apache.org/licenses/LICENSE-2.0",
        }
    )
    font.setupOS2(
        sTypoAscender=EM - UNDER, sTypoDescender=-UNDER, usWinAscent=EM, usWinDescent=UNDER
    )
    font.setupPost()
    font.font["head"].created = font.font["head"].modified = 0  # the same icons, the same file
    font.font.recalcTimestamp = False
    OUT.parent.mkdir(parents=True, exist_ok=True)
    font.save(OUT)
    print(f"{len(names)} icons, {OUT.stat().st_size} bytes")


if __name__ == "__main__":
    main()
