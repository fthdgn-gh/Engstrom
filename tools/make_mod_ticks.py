"""Draws the MODS screen's ticks (docs/port/modding.md, "The MODS screen"),
the port's own: crisp white marks on nothing, slanted as the game's menu
lettering is, in place of the game's soft ui_yes / ui_no.

    python tools/make_mod_ticks.py        # writes data/ui/mods.png

One row of 64 x 64 cells, in this order (play::ModsScreen cuts them):
on (a tick), off (the tick's outline), mixed (a pack with some mods on: a
bar), error (on but not loaded: a red cross), move (a mod picked up in the
load order: arrows up and down). Drawn at 4x and reduced. Needs Pillow.
"""

import os

from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "ui")
SIZE, SS = 64, 4
WHITE = (255, 255, 255, 255)
RED = (235, 64, 52, 255)
NAMES = ["on", "off", "mixed", "error", "move"]


def line(d, points, colour, width):
    """A thick line through `points` (cell units, 0..64), round joints and ends."""
    p = [(x * SS, y * SS) for x, y in points]
    w = width * SS
    d.line(p, fill=colour, width=w, joint="curve")
    for x, y in (p[0], p[-1]):
        d.ellipse((x - w / 2, y - w / 2, x + w / 2, y + w / 2), fill=colour)


def tick(d, colour):
    line(d, [(14, 34), (26, 46), (52, 16)], colour, 8)


def glyph(name):
    img = Image.new("RGBA", (SIZE * SS, SIZE * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    if name == "on":
        tick(d, WHITE)
    elif name == "off":
        # The tick's outline: off reads apart from on by its shape, as
        # the list draws unselected rows' marks at half strength.
        tick(d, WHITE)
        line(d, [(14, 34), (26, 46), (52, 16)], (0, 0, 0, 0), 4)
    elif name == "mixed":
        line(d, [(18, 32), (46, 32)], WHITE, 8)
    elif name == "error":
        line(d, [(18, 18), (46, 46)], RED, 8)
        line(d, [(46, 18), (18, 46)], RED, 8)
    elif name == "move":
        d.polygon([(32 * SS, 6 * SS), (46 * SS, 22 * SS), (18 * SS, 22 * SS)], fill=WHITE)
        d.polygon([(32 * SS, 58 * SS), (46 * SS, 42 * SS), (18 * SS, 42 * SS)], fill=WHITE)
        line(d, [(32, 22), (32, 42)], WHITE, 6)
    # The game's lettering leans right: so do the marks.
    img = img.transform(img.size, Image.AFFINE, (1, 0.18, -0.18 * SIZE * SS / 2, 0, 1, 0), Image.BICUBIC)
    return img.resize((SIZE, SIZE), Image.LANCZOS)


def main():
    os.makedirs(OUT, exist_ok=True)
    sheet = Image.new("RGBA", (SIZE * len(NAMES), SIZE), (0, 0, 0, 0))
    for i, name in enumerate(NAMES):
        sheet.paste(glyph(name), (i * SIZE, 0))
    sheet.save(os.path.join(OUT, "mods.png"), optimize=True)


if __name__ == "__main__":
    main()
