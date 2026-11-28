"""Draws the pad button pictures the prompts show with a pad in use
(docs/port/frontend.md, "Prompts"), per pad family's layout, in the game's
own prompt style: flat white shapes on nothing, as its key pictures (ESC,
the Enter arrow) are, with the button's marking cut out so the prompt bar
shows through. Nothing is taken from any maker's art or names; the labels
are the buttons' common markings.

    python tools/make_prompts.py          # writes data/prompts/<layout>/<control>.png

The files are named after the control's place (south, east, west, north,
lb, rb, lt, rt, ls, rs, back, start, dpad_up...), whatever the family calls
it. 64 x 64, drawn at 4x and reduced. Needs Pillow.
"""

import os

from PIL import Image, ImageDraw, ImageFont

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "prompts")
SIZE, SS = 64, 4
WHITE = (255, 255, 255, 255)  # the game's prompt pictures are plain white
FAINT = (255, 255, 255, 80)   # the d-pad's other arms
HOLE = (0, 0, 0, 0)           # a marking: cut out of the white (drawn, not blended)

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


def done(img, path):
    inner = round(SIZE * CONTENT)
    out = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    small = img.resize((inner, inner), Image.LANCZOS)
    out.paste(small, ((SIZE - inner) // 2, (SIZE - inner) // 2), small)
    out.save(path)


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
    d.text(((x0 + x1) / 2 - (l + r) / 2, (y0 + y1) / 2 - (t + b) / 2), text, font=f, fill=HOLE,
           stroke_width=SS * 3 // 2, stroke_fill=HOLE)  # bold, as the game's key pictures


def face(label, path):
    img = canvas()
    d = ImageDraw.Draw(img)
    s = SIZE * SS
    m = 3 * SS
    d.ellipse((m, m, s - m, s - m), fill=WHITE)
    c, r, w = s / 2, s * 0.22, 6 * SS
    if label == "cross":
        d.line((c - r, c - r, c + r, c + r), fill=HOLE, width=w)
        d.line((c - r, c + r, c + r, c - r), fill=HOLE, width=w)
    elif label == "circle":
        d.ellipse((c - r, c - r, c + r, c + r), outline=HOLE, width=w)
    elif label == "square":
        q = r * 0.85
        d.rectangle((c - q, c - q, c + q, c + q), outline=HOLE, width=w)
    elif label == "triangle":
        h = r * 1.1
        d.polygon([(c, c - h), (c + h * 1.05, c + h * 0.75), (c - h * 1.05, c + h * 0.75)], outline=HOLE, width=w)
    else:
        centred_text(d, (m, m, s - m, s - m), label, 30 * SS)
    done(img, path)


def pill(label, path):
    img = canvas()
    d = ImageDraw.Draw(img)
    s = SIZE * SS
    top, bottom, m = s * 0.22, s * 0.78, 2 * SS
    radius = (bottom - top) / 2
    d.rounded_rectangle((m, top, s - m, bottom), radius=radius, fill=WHITE)
    centred_text(d, (m, top, s - m, bottom), label, 26 * SS)
    done(img, path)


def dpad(direction, path):
    img = canvas()
    d = ImageDraw.Draw(img)
    s = SIZE * SS
    c, arm, half = s / 2, s * 0.42, s * 0.15
    for name, box in {
        "up": (c - half, c - arm, c + half, c),
        "down": (c - half, c, c + half, c + arm),
        "left": (c - arm, c - half, c, c + half),
        "right": (c, c - half, c + arm, c + half),
    }.items():
        d.rounded_rectangle(box, radius=3 * SS, fill=WHITE if name == direction else FAINT)
    d.rectangle((c - half, c - half, c + half, c + half), fill=FAINT)
    done(img, path)


def main():
    for family in FACES:
        folder = os.path.join(OUT, family)
        os.makedirs(folder, exist_ok=True)
        for place, label in FACES[family].items():
            face(label, os.path.join(folder, place + ".png"))
        for place, label in PILLS[family].items():
            pill(label, os.path.join(folder, place + ".png"))
        for direction in ("up", "down", "left", "right"):
            dpad(direction, os.path.join(folder, "dpad_" + direction + ".png"))
    print("written to", os.path.normpath(OUT))


if __name__ == "__main__":
    main()
