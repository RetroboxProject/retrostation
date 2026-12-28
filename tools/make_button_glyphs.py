#!/usr/bin/env python3
"""Write the glyphs of the buttons (resources/help, and a folder in it for each set).

They are drawn on a grid 24 high, as solid shapes with what they say cut out of them: a glyph of
one color takes the one of the help. What is not pressed is the same shape, fainter. A set only
has the glyphs that are its own, with the names of the ones in resources/help, which are used for
the rest; one in color takes first the ones of the same set in one color (see
es-core/src/components/ButtonGlyph.h).

Needs fontTools and skia-pathops, and Nunito and Nunito Sans in bold (share/fonts of retrobox-core).
Usage: make_button_glyphs.py FONTS_FOLDER
"""

# (what draws has many points)
# pylint: disable=too-many-locals,too-many-arguments,too-many-positional-arguments

import math
import re
import sys
from pathlib import Path

import pathops
from fontTools.pens.boundsPen import BoundsPen
from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.svgLib.path import parse_path
from fontTools.ttLib import TTFont

TOOLS = Path(__file__).resolve().parent
OUT = TOOLS.parent / "resources" / "help"
LOGOS = TOOLS / "logos"  # the system that a button is of
HOUSE = TOOLS / "icons" / "retrobox-home.svg"  # the one of the menus
SIZE = 24.0
MIDDLE = SIZE / 2
FAINT = 0.38  # what is not pressed
STROKE = 2.2  # the one of a capital of Nunito Bold in a face button
KAPPA = 0.5522847498

FACES = ("south", "east", "west", "north")
SNES = {
    "south": ("B", "#f3c52f"),
    "east": ("A", "#e0393e"),
    "west": ("Y", "#25a45a"),
    "north": ("X", "#3c6bd6"),
}
# (the controller of America: the two that are sunk are lilac, the other two purple)
SNES_USA = {"south": "#5b49a6", "east": "#5b49a6", "west": "#b9b3e3", "north": "#b9b3e3"}
XBOX = {
    "south": ("A", "#3fa845"),
    "east": ("B", "#dc3a34"),
    "west": ("X", "#2f74d8"),
    "north": ("Y", "#f2b92c"),
}
XBOX_BUTTON, XBOX_LIGHT = "#979ca3", "#8ee02a"  # as the one of the Xbox 360
XBOX_ONE = {"south": "#6ed04a", "east": "#f5564f", "west": "#4fa3ff", "north": "#ffc935"}
XBOX_ONE_LOGO, XBOX_ONE_PRESSED = "#16ab2a", "#1fd834"
PLAYSTATION = {"south": "#86a9ee", "east": "#f0625d", "west": "#e58fc6", "north": "#45c9ae"}
PLAYSTATION_PRESSED = "#1f8fff"  # read over the button, and over light and dark screens
DARK_BUTTON = "#3e3f46"  # of the sets in color that have every glyph
ON_COLOR, ON_LIGHT_COLOR = "#ffffff", "#2b2b2b"  # the letter over a color


def number(value):
    """As short as it can be in a file."""
    return f"{value:.2f}".rstrip("0").rstrip(".")


# --- shapes


def moved_in(points, distance):
    """The corners of a convex shape with its sides that much closer to its middle."""
    middle_x = sum(x for x, _ in points) / len(points)
    middle_y = sum(y for _, y in points) / len(points)
    sides = []
    for (x0, y0), (x1, y1) in zip(points, points[1:] + points[:1]):
        nx, ny = y1 - y0, x0 - x1
        length = math.hypot(nx, ny)
        nx, ny = nx / length, ny / length
        if (middle_x - x0) * nx + (middle_y - y0) * ny < 0:
            nx, ny = -nx, -ny
        sides.append((nx, ny, nx * x0 + ny * y0 + distance))
    result = []
    for (a, b, c), (d, e, f) in zip(sides[-1:] + sides[:-1], sides):
        det = a * e - b * d
        result.append(((c * e - b * f) / det, (a * f - c * d) / det))
    return result


def picture(file, scale=1.0, x=MIDDLE, y=MIDDLE):
    """The path of a file that is drawn on the grid, with its middle in another place."""
    path = pathops.Path()
    place = (scale, 0, 0, scale, x - scale * MIDDLE, y - scale * MIDDLE)
    data = re.search(r' d="([^"]*)"', file.read_text(encoding="utf-8")).group(1)
    parse_path(data, TransformPen(path.getPen(), place))
    return path


def moved(path, distance):
    """The same shape, that much to the right."""
    result = pathops.Path()
    path.draw(TransformPen(result.getPen(), (1, 0, 0, 1, distance, 0)))
    return result


def polygon(points, radius=0.0):
    """A closed shape; its corners are rounded without making it larger."""
    if radius:
        path = polygon(moved_in(points, radius))
        return union(path, outline(path, 2 * radius))

    path = pathops.Path()
    pen = path.getPen()
    pen.moveTo(points[0])
    for point in points[1:]:
        pen.lineTo(point)
    pen.closePath()
    return path


def frame(points):
    """The line of a shape with corners that are only a little round, and sharp inside."""
    return cut(polygon(points, 0.8), polygon(moved_in(points, STROKE)))


def box(x, y, width, height, corners):
    """A rectangle with a radius for each corner, from the top left."""
    top_left, top_right, bottom_right, bottom_left = corners
    right, bottom = x + width, y + height
    path = pathops.Path()
    pen = path.getPen()
    pen.moveTo((x + top_left, y))
    for (corner_x, corner_y), (dx, dy), (next_dx, next_dy), radius in (
        ((right, y), (1, 0), (0, 1), top_right),
        ((right, bottom), (0, 1), (-1, 0), bottom_right),
        ((x, bottom), (-1, 0), (0, -1), bottom_left),
        ((x, y), (0, -1), (1, 0), top_left),
    ):
        start = (corner_x - dx * radius, corner_y - dy * radius)
        end = (corner_x + next_dx * radius, corner_y + next_dy * radius)
        pen.lineTo(start)
        pen.curveTo(
            (start[0] + dx * radius * KAPPA, start[1] + dy * radius * KAPPA),
            (end[0] - next_dx * radius * KAPPA, end[1] - next_dy * radius * KAPPA),
            end,
        )
    pen.closePath()
    return path


def circle(x=MIDDLE, y=MIDDLE, radius=MIDDLE):
    """The whole glyph, unless it says another place."""
    return box(x - radius, y - radius, 2 * radius, 2 * radius, (radius,) * 4)


def line(*points):
    """A line from point to point, with the thickness and the ends of the letters."""
    path = pathops.Path()
    pen = path.getPen()
    pen.moveTo(points[0])
    for point in points[1:]:
        pen.lineTo(point)
    pen.endPath()
    return outline(path, STROKE)


def outline(path, width):
    """The line around a path, round as the ones of Nunito."""
    stroked = pathops.Path(path)
    stroked.stroke(width, pathops.LineCap.ROUND_CAP, pathops.LineJoin.ROUND_JOIN, 4)
    stroked.convertConicsToQuads()
    stroked.simplify(fix_winding=True)
    return stroked


def union(*paths):
    """One shape with all of them."""
    result = pathops.Path()
    for path in paths:
        result = pathops.op(result, path, pathops.PathOp.UNION)
    return result


def cut(path, *holes):
    """A shape without what others cover."""
    for hole in holes:
        path = pathops.op(path, hole, pathops.PathOp.DIFFERENCE)
    return path


def turned(path, degrees):
    """The same shape, turned around the middle of the glyph."""
    angle = math.radians(degrees)
    c, s = round(math.cos(angle), 9), round(math.sin(angle), 9)
    result = pathops.Path()
    path.draw(
        TransformPen(result.getPen(), (c, s, -s, c, MIDDLE * (1 - c + s), MIDDLE * (1 - c - s)))
    )
    return result


# --- text


class Letters:  # pylint: disable=too-few-public-methods
    """A font to cut texts out of the glyphs."""

    def __init__(self, file):
        self.font = TTFont(file)
        self.glyphs = self.font.getGlyphSet()

    def text(self, text, cap, x=MIDDLE, y=MIDDLE):
        """The outline of a text whose capitals are `cap` high, with its ink centered."""
        ink = pathops.Path()
        advance = 0
        for char in text:
            name = self.font.getBestCmap()[ord(char)]
            self.glyphs[name].draw(
                TransformPen(ink.getPen(glyphSet=self.glyphs), (1, 0, 0, 1, advance, 0))
            )
            advance += self.glyphs[name].width
        ink.simplify(fix_winding=True)
        bounds = BoundsPen(None)
        ink.draw(bounds)
        left, bottom, right, top = bounds.bounds
        scale = cap / self.font["OS/2"].sCapHeight
        result = pathops.Path()
        ink.draw(
            TransformPen(
                result.getPen(),
                (
                    scale,
                    0,
                    0,
                    -scale,
                    x - scale * (left + right) / 2,
                    y + scale * (bottom + top) / 2,
                ),
            )
        )
        return result, scale * (right - left)


# --- files


def write(name, *layers, width=SIZE):
    """Each layer is a shape, with the color and the opacity that it has."""
    body = ""
    for layer in layers:
        path, color, opacity = (
            (layer + ("#fff", 1.0)[len(layer) - 1 :])
            if isinstance(layer, tuple)
            else (layer, "#fff", 1.0)
        )
        pen = SVGPathPen(None, ntos=number)
        path.draw(pen)
        faint = f' fill-opacity="{number(opacity)}"' if opacity < 1 else ""
        body += f'<path fill="{color}"{faint} fill-rule="evenodd" d="{pen.getCommands()}"/>'
    file = OUT / f"{name}.svg"
    file.parent.mkdir(parents=True, exist_ok=True)
    size = f'width="{number(width)}" height="24" viewBox="0 0 {number(width)} 24"'
    file.write_text(
        f'<svg xmlns="http://www.w3.org/2000/svg" {size}>{body}</svg>\n', encoding="utf-8"
    )


def button(name, body, symbol, width=SIZE, color=None, ink=ON_COLOR):
    """A shape with what it says cut out of it or, when it has a color, over it."""
    if color is None:
        write(name, cut(body, symbol), width=width)
    else:
        write(name, (body, color), (symbol, ink), width=width)


def pressed(name, shapes, which, width=SIZE, color=None, lit_color=PLAYSTATION_PRESSED):
    """Some shapes, of which the ones that are pressed stand out from the rest."""
    rest = [shape for i, shape in enumerate(shapes) if i not in which]
    lit = union(*[shapes[i] for i in which])
    layers = [lit if color is None else (lit, lit_color)]
    if rest:
        layers.insert(0, (union(*rest), "#fff", FAINT) if color is None else (union(*rest), color))
    write(name, *layers, width=width)


# --- glyphs


DIRECTIONS = {
    "all": (0, 1, 2, 3),
    "updown": (0, 2),
    "leftright": (1, 3),
    "up": (0,),
    "right": (1,),
    "down": (2,),
    "left": (3,),
}  # clockwise from the top


def directions(folder, mark, color=None, lit_color=None):
    """One solid cross, that is not taken for four buttons when it is small, with a mark sunk in
    each arm."""
    width = 8.2
    left = MIDDLE - width / 2
    upright = box(left, 0, width, SIZE, (2.0,) * 4)
    cross = union(upright, turned(upright, 90))
    cross = cut(cross, *[turned(mark, 90 * i) for i in range(4)])
    arm = cut(upright, box(0, left, SIZE, SIZE, (0,) * 4), mark)
    middle = box(left, left, width, width, (0,) * 4)
    for name, which in DIRECTIONS.items():
        lit = union(*[turned(arm, 90 * i) for i in which])
        if len(which) == 4:
            whole = cut(cross, circle(radius=1.9))
            write(f"{folder}dpad_{name}", (whole, lit_color or "#fff"))
            continue

        if len(which) == 2:
            lit = union(lit, middle)
        rest = (cut(cross, lit), "#fff", FAINT) if color is None else (cross, color)
        write(f"{folder}dpad_{name}", rest, (lit, lit_color or "#fff"))


def playstation_directions(folder, color=None):
    """Four arms that point to the middle."""
    arm = polygon([(7.7, 0.4), (16.3, 0.4), (16.3, 6.9), (12, 11.2), (7.7, 6.9)], 1.5)
    arms = [turned(arm, 90 * i) for i in range(4)]
    for name, which in DIRECTIONS.items():
        pressed(f"{folder}dpad_{name}", arms, which, color=color)


def positions():
    """The four buttons, by where they are."""
    places = {"north": (12, 4.6), "east": (19.4, 12), "south": (12, 19.4), "west": (4.6, 12)}
    shapes = [circle(x, y, 4.5) for x, y in places.values()]
    for i, name in enumerate(places):
        pressed(f"buttons_{name}", shapes, (i,))


def sticks(folder="", color=None):
    """The knob moved in its hole, or pressed."""
    rim = cut(circle(), circle(radius=MIDDLE - 1.9))
    hole = (rim, "#fff", FAINT) if color is None else (circle(), color)
    for name, x, y in (("up", 0, -1), ("down", 0, 1), ("left", -1, 0), ("right", 1, 0)):
        write(f"{folder}analog_{name}", hole, circle(MIDDLE + 4.6 * x, MIDDLE + 4.6 * y, 6.2))
    knob = cut(circle(radius=7.4), line((8.9, 10.9), (12, 14), (15.1, 10.9)))
    write(f"{folder}analog_thumb", rim if color is None else hole, knob)


def shoulders(folder, letters, names, color=None):
    """The two over the pad and, taller, the two triggers behind them: round at their outer side."""
    left, right, left_trigger, right_trigger = names
    shapes = {}
    for name, text, mirrored, trigger in (
        ("button_l", left, False, False),
        ("button_r", right, True, False),
        ("button_lt", left_trigger, False, True),
        ("button_rt", right_trigger, True, True),
    ):
        _, ink = letters.text(text, 9.6)
        width = max(20.0, ink + 9.5)
        top, height, outer = (0.6, 22.8, 10.5) if trigger else (3.6, 16.8, 8.0)
        corners = (outer, 3.2, 3.2, 3.2) if not mirrored else (3.2, outer, 3.2, 3.2)
        # (the text goes a little to the side that is not cut by the curve)
        words, _ = letters.text(
            text, 9.6, width / 2 + (-0.5 if mirrored else 0.5), top + height / 2 + 0.3
        )
        shapes[name] = (box(0, top, width, height, corners), words, width)
        button(f"{folder}{name}", *shapes[name], color=color)

    (l_body, l_words, l_width), (r_body, r_words, r_width) = shapes["button_l"], shapes["button_r"]
    side = l_width + 1.6
    button(
        f"{folder}button_lr",
        union(l_body, moved(r_body, side)),
        union(l_words, moved(r_words, side)),
        side + r_width,
        color,
    )


def pill(name, symbol, width):
    """A flat round button."""
    button(name, box(0, 4.2, width, 15.6, (7.8,) * 4), symbol, width)


def keys(folder, nunito, color=None):
    """The keys of a keyboard."""

    def key(width):
        return box(0, 1, width, 22, (5,) * 4)

    button(f"{folder}F1", key(SIZE), nunito.text("F1", 9.6)[0], color=color)
    logo = picture(LOGOS / "windows.svg", 0.6, 11)
    symbols = union(logo, moved(nunito.text("T", 11.4, 11)[0], 24))
    button(f"{folder}win_t", union(key(22), moved(key(22), 24)), symbols, 46, color)


def common(nunito):
    """The glyphs that no set has, or that every set shares."""
    # (a line along each arm, as the ones of a Nintendo DS or a Wii)
    directions("", box(MIDDLE - 0.8, 2.3, 1.6, 4.0, (0.8,) * 4))
    positions()
    sticks()
    shoulders("", nunito, ("L", "R", "L2", "R2"))
    for name, text in (("button_start", "START"), ("button_select", "SELECT")):
        _, ink = nunito.text(text, 7.6)
        pill(name, nunito.text(text, 7.6, ink / 2 + 5)[0], ink + 10)
    write("button_hotkey", cut(circle(), picture(HOUSE)))
    keys("", nunito)


def letter_sets(nunito, sans):
    """The controllers that have letters: Super Nintendo, Switch and Xbox.

    The one of the Switch only has other Start and Select, and the one of the Xbox One has every
    glyph, over a dark grey.
    """
    one = "xbox_one_color/"
    for face in FACES:
        char, color = SNES[face]
        for folder in ("snes_mono", "switch_mono"):
            write(f"{folder}/buttons_{face}", cut(circle(), nunito.text(char, 11.4)[0]))
        colored_letter(f"snes_color/buttons_{face}", nunito, char, color)
        colored_letter(f"snes_usa_color/buttons_{face}", nunito, char, SNES_USA[face])
        char, color = XBOX[face]
        write(f"xbox_mono/buttons_{face}", cut(circle(), sans.text(char, 11.4)[0]))
        colored_letter(f"xbox_color/buttons_{face}", sans, char, color)
        letter, _ = sans.text(char, 11.4)
        button(f"{one}buttons_{face}", circle(), letter, SIZE, DARK_BUTTON, XBOX_ONE[face])

    minus = line((6.4, MIDDLE), (17.6, MIDDLE))
    button("switch_mono/button_select", circle(), minus)
    button("switch_mono/button_start", circle(), union(minus, turned(minus, 90)))

    # (the logo is the whole button, that is lit through it)
    logo = picture(LOGOS / "xbox.svg")
    write("xbox_mono/button_hotkey", logo)
    write("xbox_color/button_hotkey", (circle(radius=11.6), XBOX_LIGHT), (logo, XBOX_BUTTON))
    write(f"{one}button_hotkey", (circle(radius=11.6), ON_COLOR), (logo, XBOX_ONE_LOGO))

    lines = union(*(line((7.2, y), (16.8, y)) for y in (7.6, 12, 16.4)))
    front = box(9.6, 9.6, 8.4, 8.4, (2,) * 4)
    back = cut(
        outline(box(6.9, 6.9, 6.6, 6.6, (1.2,) * 4), 1.8), box(8.2, 8.2, 11.2, 11.2, (3,) * 4)
    )
    point = polygon([(MIDDLE, 2.2), (MIDDLE + 2.5, 6.2), (MIDDLE - 2.5, 6.2)], 0.4)
    for folder, color, lit_color in (
        ("xbox_mono/", None, None),
        (one, DARK_BUTTON, XBOX_ONE_PRESSED),
    ):
        shoulders(folder, sans, ("LB", "RB", "LT", "RT"), color)
        button(f"{folder}button_start", circle(), lines, color=color)
        button(f"{folder}button_select", circle(), union(front, back), color=color)
        directions(folder, point, color, lit_color)

    sticks(one, DARK_BUTTON)
    keys(one, sans, DARK_BUTTON)


def colored_letter(name, font, char, color):
    """A button of its color, with its letter."""
    button(name, circle(), font.text(char, 11.4)[0], color=color, ink=letter_over(color))


def letter_over(color):
    """The color of a letter that is read over another."""
    red, green, blue = (int(color[i : i + 2], 16) for i in (1, 3, 5))
    return ON_LIGHT_COLOR if 0.299 * red + 0.587 * green + 0.114 * blue > 165 else ON_COLOR


def playstation(nunito):
    """The symbols, and what else its controller has of its own. In color it has every glyph, over
    the grey of its buttons."""
    # with the line of Nunito: as thick as the one of its letters, and with the ends as round
    symbols = {
        "south": union(line((7.2, 7.2), (16.8, 16.8)), line((16.8, 7.2), (7.2, 16.8))),
        "east": outline(circle(radius=5.6), STROKE),
        "west": frame([(5.7, 5.7), (18.3, 5.7), (18.3, 18.3), (5.7, 18.3)]),
        "north": frame([(12, 3.2), (19.8, 16.7), (4.2, 16.7)]),
    }
    # (their shape on the controller, up to the PlayStation 2)
    start = [(0, 3.4), (23, 12), (0, 20.6)]
    menu_buttons = (
        ("start", polygon(start, 1.7), 20),
        ("select", box(0, 5.4, 24, 13.2, (2.8,) * 4), SIZE),
    )
    for folder, color in (("playstation_mono/", None), ("playstation_color/", DARK_BUTTON)):
        for face, symbol in symbols.items():
            button(f"{folder}buttons_{face}", circle(), symbol, SIZE, color, PLAYSTATION[face])
        logo = picture(LOGOS / "playstation.svg", 0.7)
        button(f"{folder}button_hotkey", circle(), logo, color=color)
        playstation_directions(folder, color)
        shoulders(folder, nunito, ("L1", "R1", "L2", "R2"), color)
        for name, body, width in menu_buttons:
            write(f"{folder}button_{name}", (body, color or "#fff"), width=width)

    sticks("playstation_color/", DARK_BUTTON)
    keys("playstation_color/", nunito, DARK_BUTTON)


def arcade():
    """The two rows of a panel, that go up from the first button as the hand does."""
    for columns, radius, gap, where in (
        (
            3,
            5.0,
            1.2,
            {
                "buttons_west": (0, 0),
                "buttons_north": (0, 1),
                "button_l": (0, 2),
                "buttons_south": (1, 0),
                "buttons_east": (1, 1),
                "button_r": (1, 2),
            },
        ),
        (
            4,
            5.0,
            1.2,
            {
                "buttons_west": (0, 0),
                "buttons_north": (0, 1),
                "button_r": (0, 2),
                "button_l": (0, 3),
                "buttons_south": (1, 0),
                "buttons_east": (1, 1),
                "button_rt": (1, 2),
                "button_lt": (1, 3),
            },
        ),
    ):
        lift = (2.6, 0.0, 0.0, 1.4)
        step = 2 * radius + gap
        width = columns * step - gap
        shapes = [
            circle(radius + column * step, radius + 0.1 + lift[column] + row * step, radius)
            for row in (0, 1)
            for column in range(columns)
        ]
        folder = f"arcade_{2 * columns}b"
        for name, (row, column) in where.items():
            pressed(f"{folder}/{name}", shapes, (row * columns + column,), width=width)
        pressed(
            f"{folder}/button_lr",
            shapes,
            tuple(sorted(r * columns + c for r, c in (where["button_l"], where["button_r"]))),
            width=width,
        )


def main():
    """Write them all again."""
    fonts = Path(sys.argv[1])
    nunito, sans = Letters(fonts / "Nunito-Bold.ttf"), Letters(fonts / "NunitoSans-Bold.ttf")
    for old in OUT.rglob("*.svg"):
        old.unlink()
    common(nunito)
    letter_sets(nunito, sans)
    playstation(nunito)
    arcade()


if __name__ == "__main__":
    main()
