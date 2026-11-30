"""Draws the pad button pictures the prompts show with a pad in use
(docs/port/frontend.md, "Prompts"), per pad family's layout, in the game's
own prompt colours: white lines on nothing, as its key pictures (ESC, the
Enter arrow) are white on the prompt bar; a button is its outline and its
marking. Nothing is taken from any maker's art or names; the labels
are the buttons' common markings.

    python tools/make_prompts.py          # writes data/prompts/<sheet>.png and <sheet>.toml

One sheet per pad layout (letters, letters-mirrored, shapes) and one of
keyboard keys (keys): 64 x 64 glyphs in a grid, row by row, and beside each
sheet its index (the cell size, the columns, the glyphs' names in order),
from which the game cuts the glyph it needs. Pad glyphs are named after the
control's place (south, east, west, north, lb, rb, lt, rt, ls, rs, back,
start, dpad_up...), whatever the family calls it; key glyphs after the
controls files' key names without KEY_ (a, 1, up, lshift...), drawn as a key
cap with its marking, for the prompts the game has no picture of (the crew
panel's orders). Drawn at 4x and reduced. Needs Pillow.
"""

import os

from PIL import Image, ImageDraw, ImageFont

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "prompts")
SIZE, SS = 64, 4
WHITE = (255, 255, 255, 255)  # the game's prompt pictures are plain white
FAINT = (255, 255, 255, 80)   # the d-pad's other arms

# What each place is called, by face-button layout: letters (A bottom),
# letters mirrored (B bottom), shapes (drawn, not written).
FACES = {
    "letters": {"south": "A", "east": "B", "west": "X", "north": "Y"},
    "letters-mirrored": {"south": "B", "east": "A", "west": "Y", "north": "X"},
    "shapes": {"south": "cross", "east": "circle", "west": "square", "north": "triangle"},
}
PILLS = {
    "letters": {"lb": "LB", "rb": "RB", "lt": "LT", "rt": "RT", "ls": "LS", "rs": "RS", "back": "VIEW", "start": "MENU"},
    "letters-mirrored": {"lb": "L", "rb": "R", "lt": "ZL", "rt": "ZR", "ls": "LS", "rs": "RS", "back": "-", "start": "+"},
    "shapes": {"lb": "L1", "rb": "R1", "lt": "L2", "rt": "R2", "ls": "L3", "rs": "R3", "back": "CREATE",
                    "start": "OPTIONS"},
}


def font(size):
    return ImageFont.load_default(size=size)


def canvas():
    return Image.new("RGBA", (SIZE * SS, SIZE * SS), (0, 0, 0, 0))


# The drawing's share of the picture: the game's key pictures leave a clear
# margin round the key, so the prompts' slots expect one.
CONTENT = 0.72


COLUMNS = 8
SHEETS = {}  # sheet -> [(name, 64 x 64 glyph)] in order


def done(img, sheet_name):
    sheet, name = sheet_name
    inner = round(SIZE * CONTENT)
    out = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    small = img.resize((inner, inner), Image.LANCZOS)
    out.paste(small, ((SIZE - inner) // 2, (SIZE - inner) // 2), small)
    SHEETS.setdefault(sheet, []).append((name, out))


def write_sheets():
    os.makedirs(OUT, exist_ok=True)
    for sheet, glyphs in SHEETS.items():
        rows = (len(glyphs) + COLUMNS - 1) // COLUMNS
        img = Image.new("RGBA", (COLUMNS * SIZE, rows * SIZE), (0, 0, 0, 0))
        for i, (_, g) in enumerate(glyphs):
            img.paste(g, ((i % COLUMNS) * SIZE, (i // COLUMNS) * SIZE))
        img.save(os.path.join(OUT, sheet + ".png"))
        names = ", ".join('"%s"' % n for n, _ in glyphs)
        with open(os.path.join(OUT, sheet + ".toml"), "w", newline="\n") as f:
            f.write("# The glyphs of %s.png (tools/make_prompts.py): %d x %d cells, row by row.\n" % (sheet, SIZE, SIZE))
            f.write("cell = %d\ncolumns = %d\nnames = [%s]\n" % (SIZE, COLUMNS, names))


def centred_text(d, box, text, max_size):
    x0, y0, x1, y1 = box
    size = max_size
    while size > 8:
        f = font(size)
        l, t, r, b = d.textbbox((0, 0), text, font=f)
        if r - l <= (x1 - x0) * 0.82 and b - t <= (y1 - y0) * 0.62:
            break
        size -= 2
    l, t, r, b = d.textbbox((0, 0), text, font=f)
    d.text(((x0 + x1) / 2 - (l + r) / 2, (y0 + y1) / 2 - (t + b) / 2), text, font=f, fill=WHITE,
           stroke_width=SS, stroke_fill=WHITE)  # bold, as the game's key pictures


def face(label, path):
    img = canvas()
    d = ImageDraw.Draw(img)
    s = SIZE * SS
    m, rim = 3 * SS, 4 * SS
    d.ellipse((m, m, s - m, s - m), outline=WHITE, width=rim)
    c, r, w = s / 2, s * 0.22, 6 * SS
    if label == "cross":
        d.line((c - r, c - r, c + r, c + r), fill=WHITE, width=w)
        d.line((c - r, c + r, c + r, c - r), fill=WHITE, width=w)
    elif label == "circle":
        d.ellipse((c - r, c - r, c + r, c + r), outline=WHITE, width=w)
    elif label == "square":
        q = r * 0.85
        d.rectangle((c - q, c - q, c + q, c + q), outline=WHITE, width=w)
    elif label == "triangle":
        h = r * 1.1
        d.polygon([(c, c - h), (c + h * 1.05, c + h * 0.75), (c - h * 1.05, c + h * 0.75)], outline=WHITE, width=w)
    else:
        centred_text(d, (m, m, s - m, s - m), label, 30 * SS)
    done(img, path)


def pill(label, path):
    img = canvas()
    d = ImageDraw.Draw(img)
    s = SIZE * SS
    top, bottom, m = s * 0.22, s * 0.78, 2 * SS
    radius = (bottom - top) / 2
    d.rounded_rectangle((m, top, s - m, bottom), radius=radius, outline=WHITE, width=4 * SS)
    centred_text(d, (m, top, s - m, bottom), label, 26 * SS)
    done(img, path)


def dpad(direction, path):
    # The cross's outline, the arm pressed filled (bold enough to read small,
    # as on the race HUD's crew panel).
    img = canvas()
    d = ImageDraw.Draw(img)
    s = SIZE * SS
    c, arm, half, w = s / 2, s * 0.46, s * 0.17, 5 * SS
    cross = [(c - half, c - arm), (c + half, c - arm), (c + half, c - half), (c + arm, c - half),
             (c + arm, c + half), (c + half, c + half), (c + half, c + arm), (c - half, c + arm),
             (c - half, c + half), (c - arm, c + half), (c - arm, c - half), (c - half, c - half)]
    d.polygon(cross, outline=WHITE, width=w)
    arms = {
        "up": (c - half, c - arm, c + half, c - half),
        "down": (c - half, c + half, c + half, c + arm),
        "left": (c - arm, c - half, c - half, c + half),
        "right": (c + half, c - half, c + arm, c + half),
    }
    d.rectangle(arms[direction], fill=WHITE)
    done(img, path)


# The keyboard keys a key cap is drawn for: the controls files' names
# (KEY_<name>) and their marking ("" for an arrow).
KEYS = {**{chr(c).lower(): chr(c) for c in range(ord("A"), ord("Z") + 1)},
        **{str(i): str(i) for i in range(10)},
        **{f"numpad{i}": f"NUM{i}" for i in range(10)},
        **{f"f{i}": f"F{i}" for i in range(1, 13)},
        "up": "", "down": "", "left": "", "right": "",
        "space": "SPACE", "return": "", "escape": "ESC", "tab": "", "back": "BKSP",
        "insert": "INS", "delete": "DEL", "home": "HOME", "end": "END",
        "prior": "PG\nUP", "pgup": "PG\nUP", "next": "PG\nDN", "pgdn": "PG\nDN",
        "lcontrol": "CTRL", "rcontrol": "CTRL", "lshift": "SHIFT", "rshift": "SHIFT",
        "lmenu": "ALT", "rmenu": "ALT", "comma": ",", "period": ".", "minus": "-", "equals": "="}


def keycap(name, label, path):
    img = canvas()
    d = ImageDraw.Draw(img)
    s = SIZE * SS
    m = 3 * SS
    d.rounded_rectangle((m, m, s - m, s - m), radius=10 * SS, outline=WHITE, width=6 * SS)
    c, w = s / 2, 5 * SS
    # The marking keeps clear of the rim: drawn in a smaller box inside.
    p = m + 11 * SS
    if "\n" in label:
        # Two lines (PG over UP / DN), as the game's own picture.
        top, bottom = label.split("\n")
        centred_text(d, (p, p - 2 * SS, s - p, c + 2 * SS), top, 26 * SS)
        centred_text(d, (p, c - 2 * SS, s - p, s - p + 2 * SS), bottom, 26 * SS)
    elif label:
        centred_text(d, (p, p, s - p, s - p), label, 38 * SS)
    elif name == "return":
        # Enter: the down-and-left arrow.
        x0, x1, y0, y1, h = s * 0.32, s * 0.66, s * 0.34, s * 0.58, s * 0.09
        d.line((x1, y0, x1, y1), fill=WHITE, width=w)
        d.line((x0 + h, y1, x1 + w / 2, y1), fill=WHITE, width=w)
        d.polygon([(x0, y1), (x0 + h * 1.4, y1 - h), (x0 + h * 1.4, y1 + h)], fill=WHITE)
    elif name == "tab":
        # Tab: an arrow to a bar.
        x0, x1, y, h = s * 0.31, s * 0.62, c, s * 0.09
        d.line((x0, y, x1 - h, y), fill=WHITE, width=w)
        d.polygon([(x1, y), (x1 - h * 1.4, y - h), (x1 - h * 1.4, y + h)], fill=WHITE)
        d.line((x1 + w, y - h * 1.3, x1 + w, y + h * 1.3), fill=WHITE, width=w)
    else:
        # An arrow key: its arrow.
        r = s * 0.16
        turn ={"up": 0, "right": 1, "down": 2, "left": 3}[name]
        pts = [(0, -r), (r, r * 0.6), (-r, r * 0.6)]
        for _ in range(turn):
            pts = [(-y, x) for x, y in pts]
        d.polygon([(c + x, c + y) for x, y in pts], fill=WHITE)
    done(img, path)


def main():
    for name, label in KEYS.items():
        keycap(name, label, ("keys", name))
    for family in FACES:
        for place, label in FACES[family].items():
            face(label, (family, place))
        for place, label in PILLS[family].items():
            pill(label, (family, place))
        for direction in ("up", "down", "left", "right"):
            dpad(direction, (family, "dpad_" + direction))
    write_sheets()
    print("written to", os.path.normpath(OUT))


if __name__ == "__main__":
    main()
