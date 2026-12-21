"""Draws the Challenge Series' pictures (data/ui/engstrom_challenge_*.png) in
the manner of the game's own arcade series': a street gone by in a blur, bars
and rings of light, a different lettering for every series. An original
design: nothing in it is taken from the game. The car is not in them: the
game draws it live between the background and the lettering, in the pose
config/challenge-series.toml gives (which sets the horizon and tilt here).

    python tools/make_challenge_art.py [--only TEXT]    # needs Pillow

The lettering's fonts (OFL and Apache licences) are fetched once from Google
Fonts into build/deps/art-fonts.
"""

import math
import os
import random
import sys
import tomllib
import urllib.request
from concurrent.futures import ProcessPoolExecutor

from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(ROOT, "data", "ui")
FONTS = os.path.join(ROOT, "build", "deps", "art-fonts")
FONTS_URL = "https://raw.githubusercontent.com/google/fonts/ba5b6e57f9ba58c967fbe54dafb5eaa12fcc77c9/"
W, H = 960, 540
PAD = 200  # drawn past the edges: the blur and the tilt take from there

DAY, DUSK, NIGHT, GREY = "day", "dusk", "night", "grey"
KANIT = "ofl/kanit/Kanit-BlackItalic"
# Each picture: the light it is in, its accent and deep colours, the street's
# side, the blur ("pan" along the road, "zoom" into it), the graphics over it,
# the name's font, its layout and place.
LOOKS = {
    "time_trial": (DUSK, (255, 168, 40), (120, 40, 20), "city", "pan", "dial", KANIT, "slab", (60, 128)),
    "time_trial_1": (DAY, (255, 206, 60), (60, 96, 150), "trees", "pan", "ring",
                     "ofl/chakrapetch/ChakraPetch-BoldItalic", "bar", (66, 122)),
    "time_trial_2": (NIGHT, (96, 150, 255), (40, 30, 110), "city", "zoom", "dial",
                     "apache/syncopate/Syncopate-Bold", "split", (54, 132)),
    "time_trial_3": (DUSK, (255, 72, 40), (90, 20, 30), "docks", "pan", "dial",
                     "ofl/wallpoet/Wallpoet-Regular", "tab", (70, 128)),
    "perfect_lap": (DAY, (60, 220, 190), (20, 90, 110), "stands", "pan", "ring",
                    "ofl/kronaone/KronaOne-Regular", "bar", (56, 128)),
    "perfect_lap_1": (GREY, (70, 200, 230), (40, 70, 90), "stands", "pan", "ring",
                      "ofl/quantico/Quantico-BoldItalic", "split", (64, 124)),
    "perfect_lap_2": (DAY, (240, 60, 70), (110, 60, 40), "city", "zoom", "slabs",
                      "apache/permanentmarker/PermanentMarker-Regular", "plain", (70, 118)),
    "perfect_lap_3": (NIGHT, (255, 214, 120), (80, 50, 20), "city", "pan", "ring",
                      "ofl/michroma/Michroma-Regular", "lines", (60, 132)),
    "speed": (NIGHT, (70, 160, 255), (20, 40, 130), "city", "zoom", "dial",
              "ofl/racingsansone/RacingSansOne-Regular", "slab", (60, 122)),
    "speed_1": (DAY, (130, 220, 60), (50, 90, 60), "trees", "pan", "slabs",
                "ofl/russoone/RussoOne-Regular", "bar", (62, 124)),
    "speed_2": (GREY, (255, 190, 30), (90, 80, 60), "docks", "zoom", "slabs",
                "ofl/blackopsone/BlackOpsOne-Regular", "tab", (60, 122)),
    "speed_3": (DUSK, (255, 90, 190), (90, 30, 110), "city", "pan", "dial",
                "ofl/fasterone/FasterOne-Regular", "lines", (52, 124)),
    "speed_sprint": (DUSK, (255, 70, 90), (120, 20, 50), "stands", "pan", "flag",
                     "ofl/audiowide/Audiowide-Regular", "slab", (58, 126)),
    "speed_sprint_1": (DAY, (255, 140, 30), (120, 80, 50), "docks", "pan", "flag",
                       "ofl/squadaone/SquadaOne-Regular", "tab", (70, 112)),
    "speed_sprint_2": (GREY, (170, 90, 255), (70, 50, 100), "city", "pan", "slabs",
                       "ofl/changaone/ChangaOne-Italic", "split", (64, 112)),
    "speed_sprint_3": (NIGHT, (255, 40, 40), (90, 10, 16), "stands", "zoom", "flag",
                       "ofl/goldman/Goldman-Bold", "bar", (60, 122)),
    "show_off": (DUSK, (255, 90, 30), (110, 30, 70), "stands", "zoom", "slabs",
                 "ofl/bungee/Bungee-Regular", "slab", (60, 122)),
    "show_off_1": (DAY, (255, 120, 60), (60, 110, 120), "trees", "pan", "ring",
                   "ofl/bangers/Bangers-Regular", "plain", (70, 112)),
    "show_off_2": (DUSK, (90, 230, 120), (50, 60, 110), "stands", "pan", "slabs",
                   "ofl/righteous/Righteous-Regular", "split", (60, 122)),
    "show_off_3": (NIGHT, (60, 220, 255), (60, 20, 110), "city", "zoom", "ring",
                   "ofl/bungeeinline/BungeeInline-Regular", "tab", (60, 118)),
}
KIND = {"time_trial": "TIME TRIAL", "perfect_lap": "PERFECT LAP", "speed": "SPEED CHALLENGE",
        "speed_sprint": "SPEED SPRINT", "show_off": "SHOWOFF"}
# A light's sky (top, horizon), walls, ground, share of windows lit.
LIGHT = {
    DAY: (((112, 150, 196), (206, 218, 226)), (150, 134, 116), (112, 108, 104), 0.10),
    DUSK: (((70, 52, 84), (238, 158, 96)), (92, 70, 66), (74, 62, 62), 0.35),
    NIGHT: (((8, 10, 24), (38, 40, 74)), (34, 36, 54), (40, 42, 52), 0.55),
    GREY: (((140, 144, 150), (208, 210, 212)), (124, 124, 126), (104, 104, 106), 0.10),
}


def mix(a, b, t):
    return tuple(int(x + (y - x) * t) for x, y in zip(a, b))


def scale(c, k):
    return tuple(max(0, min(255, int(x * k))) for x in c)


def smear(im, angle, length):
    """Blurred `length` px along `angle` (degrees): averaged with itself moved, doubling."""
    dx, dy, step = math.cos(math.radians(angle)), math.sin(math.radians(angle)), 1.0
    while step < length:
        im = Image.blend(im, ImageChops.offset(im, round(dx * step), round(dy * step)), 0.5)
        step *= 2
    return im


def zoomed(im, at, amount):
    """Blurred outwards from `at`."""
    for _ in range(6):
        s = 1 / (1 + amount)
        grown = im.transform(im.size, Image.Transform.AFFINE, (s, 0, at[0] * (1 - s), 0, s, at[1] * (1 - s)),
                             Image.Resampling.BILINEAR)
        im = Image.blend(im, grown, 0.5)
        amount *= 0.5
    return im


def noise(size, spread, blur=0):
    n = Image.effect_noise(size, spread)
    return n.filter(ImageFilter.GaussianBlur(blur)) if blur else n


# --- what stands along the street, each drawn from x and returning the next x ---


def tree(d, x, hz, look, rng):
    light = look[0]
    r = rng.randint(46, 92)
    green = (92, 98, 92) if light == GREY else mix((60, 96, 44), (120, 140, 70), rng.random())
    d.rectangle((x + r - 6, hz - r, x + r + 6, hz), fill=(74, 58, 44))
    for _ in range(26):
        a, q = rng.uniform(0, math.tau), rng.uniform(0, r * 0.75)
        cx, cy, b = x + r + q * math.cos(a), hz - r * 1.5 + q * math.sin(a), rng.randint(12, 26)
        d.ellipse((cx - b, cy - b, cx + b, cy + b), fill=scale(green, rng.uniform(0.6, 1.35)))
    return x + rng.randint(70, 190)


def stand(d, x, hz, look, rng):
    light, accent, deep = look[:3]
    wall = LIGHT[light][1]
    bw, top = rng.randint(260, 420), hz - rng.randint(150, 230)
    crowd = [accent, (220, 220, 220), (60, 60, 70), (196, 150, 120), deep, (150, 40, 40), (50, 80, 150)]
    dim = 0.55 if light == NIGHT else 1.0
    d.rectangle((x, top, x + bw, hz), fill=scale(wall, 0.75))
    for row in range(int(top) + 34, int(hz) - 40, 9):
        for cx in range(x + 4, x + bw - 4, 7):
            d.rectangle((cx, row, cx + 4, row + 5), fill=scale(rng.choice(crowd), dim))
    d.polygon([(x - 14, top), (x + bw + 14, top - 30), (x + bw + 14, top - 12), (x - 14, top + 18)],
              fill=scale(wall, 1.35))
    return x + bw + rng.randint(10, 60)


def dock(d, x, hz, look, rng):
    light, accent, deep = look[:3]
    wall = LIGHT[light][1]
    if rng.random() < 0.35:  # a girder tower
        tw, top = rng.randint(80, 130), hz - rng.randint(220, 330)
        steel = scale(mix(wall, accent, 0.18), 0.9)
        for post in (x, x + tw):
            d.line((post, top, post, hz), fill=steel, width=11)
        for y in range(int(top), int(hz), 46):
            d.line((x, y, x + tw, y + 46), fill=steel, width=7)
            d.line((x + tw, y, x, y + 46), fill=steel, width=7)
        return x + tw + rng.randint(20, 80)
    bw = rng.randint(120, 200)  # stacked containers
    for level in range(rng.randint(1, 4)):
        c = scale(rng.choice([accent, deep, (150, 60, 40), (60, 90, 120), (150, 150, 146)]), 0.8)
        y1 = hz - level * 52
        d.rectangle((x, y1 - 50, x + bw, y1), fill=c)
        for rib in range(x + 6, x + bw, 9):
            d.line((rib, y1 - 48, rib, y1 - 3), fill=scale(c, 0.8), width=2)
    return x + bw + rng.randint(4, 40)


def building(d, x, hz, look, rng):
    light, accent, deep = look[:3]
    _, wall, _, lit = LIGHT[light]
    bw, bh = rng.randint(110, 230), rng.randint(140, 330)
    c = mix(wall, rng.choice([accent, deep, (170, 90, 70), (200, 190, 170)]), 0.22)
    c = scale(c, rng.uniform(0.75, 1.2))
    d.rectangle((x, hz - bh, x + bw, hz), fill=c)
    for wy in range(int(hz - bh) + 10, int(hz) - 64, 25):
        for wx in range(x + 9, x + bw - 12, 21):
            on = rng.random() < lit
            glass = mix((255, 206, 130), (210, 226, 255), rng.random()) if on else scale(c, 0.6)
            d.rectangle((wx, wy, wx + 11, wy + 15), fill=glass)
    shop = rng.choice([accent, (255, 236, 200), deep, (200, 50, 40)])
    d.rectangle((x + 8, hz - 44, x + bw - 8, hz - 30), fill=shop)
    d.rectangle((x + 8, hz - 28, x + bw - 8, hz - 2), fill=scale(mix(shop, (255, 240, 210), 0.5), 0.55 + lit))
    return x + bw + rng.choice([0, 0, 0, 26, 60])


SIDES = {"trees": tree, "stands": stand, "docks": dock, "city": building}


def kerbside(d, w, hz, look, rng):
    """A barrier with chevron boards, and lamp posts."""
    light, accent = look[:2]
    _, wall, ground, _ = LIGHT[light]
    for x in range(-10, w, 74):
        if rng.random() < 0.55:
            board = rng.choice([(236, 160, 30), (236, 236, 236), accent])
            d.rectangle((x, hz - 24, x + 70, hz + 4), fill=(24, 24, 28))
            for k in range(3):
                q = x + 6 + k * 22
                d.polygon([(q, hz - 22), (q + 10, hz - 22), (q + 20, hz - 10), (q + 10, hz + 2), (q, hz + 2),
                           (q + 10, hz - 10)], fill=board)
        else:
            d.rectangle((x, hz - 16, x + 74, hz + 4), fill=mix(ground, (225, 225, 225), 0.45))
    for x in range(rng.randint(0, 150), w, 260):
        d.line((x, hz - 230, x, hz), fill=scale(wall, 0.45), width=7)
        d.ellipse((x - 13, hz - 244, x + 13, hz - 218), fill=(190, 190, 190) if light == DAY else (255, 244, 214))


def road(im, hz, look):
    """Worn asphalt running away, a kerb and a painted line."""
    light = look[0]
    ground = LIGHT[light][2]
    w, h = im.size
    depth = h - hz
    tile = noise((512, 512), 70, 0.7)
    tile = Image.blend(tile, noise((64, 64), 90, 1).resize((512, 512), Image.Resampling.BICUBIC), 0.45)
    flat = Image.new("L", (w, h))
    for ty in range(0, h, 512):
        for tx in range(0, w, 512):
            flat.paste(tile, (tx, ty))
    away = flat.transform((w, int(depth) + 1), Image.Transform.QUAD, (0, 0, w * 0.32, h, w * 0.68, h, w, 0),
                          Image.Resampling.BICUBIC)
    shades = [away.point([max(0, min(255, int(k * (0.62 + v / 335)))) for v in range(256)]) for k in ground]
    im.paste(Image.merge("RGB", shades), (0, int(hz)))
    d = ImageDraw.Draw(im)
    d.rectangle((0, hz + 2, w, hz + 11), fill=mix(ground, (230, 230, 226), 0.55))
    y = hz + depth * 0.60
    d.polygon([(0, y), (w, y - 26), (w, y - 10), (0, y + 22)], fill=mix(ground, (240, 236, 214), 0.62))
    if light in (NIGHT, DUSK):  # the street's lights again in it
        glow = im.crop((0, int(hz - depth * 0.9), w, int(hz))).transpose(Image.Transpose.FLIP_TOP_BOTTOM)
        glow = smear(glow.resize((w, int(depth) + 1)).filter(ImageFilter.GaussianBlur(9)), 90, 90)
        base = im.crop((0, int(hz), w, int(hz) + int(depth) + 1))
        im.paste(ImageChops.add(base, ImageEnhance.Brightness(glow).enhance(0.75)), (0, int(hz)))


def street(look, horizon, rng):
    """The street behind: drawn plainly, then blurred as a camera going with the car sees it."""
    light, _, _, side, blur = look[:5]
    sky = LIGHT[light][0]
    w, h = W + 2 * PAD, H + 2 * PAD
    hz = PAD + horizon
    im = Image.new("RGB", (w, h))
    d = ImageDraw.Draw(im)
    for y in range(int(hz) + 1):
        d.line([(0, y), (w, y)], fill=mix(sky[0], sky[1], (y / hz) ** 1.6))
    if light in (DAY, GREY):  # clouds
        c = noise((w // 8, h // 8), 130, 5).resize((w, h), Image.Resampling.BICUBIC)
        im.paste((236, 238, 240), (0, 0), c.point(lambda v: max(0, min(170, (v - 128) * 14))))
    x = -30
    while x < w:
        x = SIDES[side](d, x, hz, look, rng)
    kerbside(d, w, hz, look, rng)
    road(im, hz, look)

    # Blurred: the road most, the way the car goes.
    lamps = im.point(lambda v: max(0, v - 190) * 3) if light in (NIGHT, DUSK) else None
    if blur == "pan":
        behind = smear(im.filter(ImageFilter.GaussianBlur(3.2)), 0, 34)
        below = smear(im.filter(ImageFilter.GaussianBlur(1.2)), -2, 90)
    else:
        at = (w * 0.5, hz - 6)
        behind = zoomed(im.filter(ImageFilter.GaussianBlur(3.6)), at, 0.10)
        below = zoomed(im.filter(ImageFilter.GaussianBlur(1.2)), at, 0.34)
    ground = Image.new("L", (w, h))
    ramp = Image.linear_gradient("L").resize((w, h - int(hz))).point(lambda v: min(255, v * 5))
    ground.paste(ramp, (0, int(hz)))
    im = Image.composite(below, behind, ground)
    if lamps:  # out of focus
        im = ImageChops.add(im, lamps.filter(ImageFilter.GaussianBlur(14)))
        im = ImageChops.add(im, smear(lamps, 0, 60).filter(ImageFilter.GaussianBlur(2)).point(lambda v: v // 2))
    return im


def grade(im, light, deep):
    """Colours brought together as a printed picture's: less of them, the shadows tinted."""
    im = ImageEnhance.Color(im).enhance({DAY: 0.95, DUSK: 1.0, NIGHT: 1.05, GREY: 0.16}[light])
    tint = Image.new("RGB", im.size, mix(deep, (128, 128, 128), 0.6))
    im = Image.blend(im, ImageChops.overlay(im, tint), 0.25)
    return ImageEnhance.Contrast(im).enhance(1.16)


def graphics(im, kind, accent, deep, rng):
    """Rings, slabs and streaks of light over the street (behind the car)."""

    def wash(shape, colour, strength):
        m = Image.new("L", (W * 2, H * 2))
        shape(ImageDraw.Draw(m))
        m = m.resize((W, H), Image.Resampling.LANCZOS).point(lambda v: int(v * strength))
        im.paste(colour, (0, 0), m)

    def light(shape, colour, blur=0.0):
        g = Image.new("RGB", (W * 2, H * 2))
        shape(ImageDraw.Draw(g), colour)
        g = g.resize((W, H), Image.Resampling.LANCZOS)
        if blur:
            im.paste(ImageChops.add(im, g.filter(ImageFilter.GaussianBlur(blur))))
        im.paste(ImageChops.add(im, g))

    def twice(*v):
        return [2 * x for x in v]

    cx, cy = rng.choice([(300, 262), (610, 268), (430, 250)])
    r = rng.randint(168, 214)
    pale = mix(accent, (255, 255, 255), 0.6)

    def ring(q, width, a0=0, a1=360):
        return lambda d, c: d.arc(twice(cx - q, cy - q, cx + q, cy + q), a0, a1, fill=c, width=int(width * 2))

    if kind != "slabs":
        wash(lambda d: d.ellipse(twice(cx - r, cy - r, cx + r, cy + r), fill=255), scale(accent, 0.75), 0.20)
        light(ring(r, 2.2), scale(pale, 0.55), 3)
        light(ring(r + 16, 1), scale(pale, 0.35))
        light(ring(r + 9, 5, 200, 292), scale(pale, 0.5), 2)
    if kind == "dial":
        def ticks(d, c):
            for n in range(61):
                a, long = math.radians(140 + n * 260 / 60), n % 5 == 0
                q0, q1 = r * (0.80 if long else 0.88), r * 0.95
                d.line(twice(cx + q0 * math.cos(a), cy + q0 * math.sin(a), cx + q1 * math.cos(a),
                             cy + q1 * math.sin(a)), fill=c, width=7 if long else 3)
        light(ticks, scale(pale, 0.62))
        to, q = rng.uniform(300, 380), r * 0.78
        wash(lambda d: d.pieslice(twice(cx - q, cy - q, cx + q, cy + q), 140, to, fill=255), accent, 0.30)
    if kind == "flag":  # chequers, sheared, fading out
        cell = 34
        for col in range(9):
            def squares(d, col=col):
                for row in range(col % 2, 5, 2):
                    x0, y0 = cx - 150 + col * cell - row * 12, cy - 95 + row * cell
                    d.polygon(twice(x0, y0, x0 + cell, y0, x0 + cell - 12, y0 + cell, x0 - 12, y0 + cell), fill=255)
            wash(squares, (240, 240, 240), 0.52 - col * 0.055)
    if kind == "slabs":
        for _ in range(4):
            x0, wide, lean = rng.randint(120, 820), rng.randint(26, 88), 120
            wash(lambda d: d.polygon(twice(x0 + lean, 60, x0 + wide + lean, 60, x0 + wide - lean, 480, x0 - lean, 480),
                                     fill=255), rng.choice([accent, (245, 245, 245), deep]), rng.uniform(0.22, 0.42))
    for _ in range(rng.randint(9, 14)):  # streaks across, thin to thick
        y, x0, length = rng.randint(100, 430), rng.randint(-80, 560), rng.randint(160, 620)
        t, c = rng.choice([1, 1, 2, 3, 7]), scale(rng.choice([pale, (255, 255, 255), accent]), rng.uniform(0.18, 0.55))

        def streak(d, colour):
            for k in range(24):
                fade = math.sin(math.pi * (k + 0.5) / 24) ** 1.5
                d.rectangle(twice(x0 + length * k / 24, y, x0 + length * (k + 1) / 24, y + t), fill=scale(colour, fade))
        light(streak, c)
    return im


# --- the lettering --------------------------------------------------------------


def font(path, size):
    file = os.path.join(FONTS, os.path.basename(path) + ".ttf")
    if not os.path.exists(file):
        os.makedirs(FONTS, exist_ok=True)
        urllib.request.urlretrieve(FONTS_URL + path + ".ttf", file)
    return ImageFont.truetype(file, size)


def text_mask(text, path, size, lean=0.0, spacing=0):
    f = font(path, size)
    x, glyphs = 0, []
    for c in text:
        glyphs.append((c, x))
        x += f.getlength(c) + spacing
    top, bottom = f.getbbox(text)[1], f.getbbox(text)[3]
    h = bottom - top
    m = Image.new("L", (int(x + h * lean) + 24, h + 8))
    d = ImageDraw.Draw(m)
    for c, gx in glyphs:
        d.text((gx + h * lean + 8, 4 - top), c, 255, f)
    if not lean:
        return m
    return m.transform(m.size, Image.Transform.AFFINE, (1, lean, -h * lean, 0, 1, 0), Image.Resampling.BICUBIC)


def lettering(name, under, path, layout, at, accent):
    """The name over everything, transparent around it, drawn at twice the size."""
    im = Image.new("RGBA", (W * 2, H * 2))
    x, y = at[0] * 2, at[1] * 2
    size = 96
    while (m := text_mask(name, path, size, 0.0 if layout == "plain" else 0.12)).width > W * 2 * 0.60:
        size -= 2
    sub = text_mask(under, KANIT, 34, 0, 9)
    w, h = m.size

    def lay(colour, alpha):
        layer = Image.new("RGBA", im.size, colour + (0,))
        layer.putalpha(alpha)
        im.alpha_composite(layer)

    def put(mask, px, py, colour, shadow=True):
        a = Image.new("L", im.size)
        a.paste(mask, (int(px), int(py)))
        if shadow:
            dark = ImageChops.offset(a, 5, 6).filter(ImageFilter.GaussianBlur(5))
            lay((0, 0, 0), dark.point(lambda v: int(v * 0.8)))
        lay(colour, a)

    def bar(x0, y0, x1, y1, colour, alpha=255, fade=0.0, lean=0):
        """A bar; its last `fade` share fades out."""
        a = Image.new("L", im.size)
        ImageDraw.Draw(a).polygon([(x0 + lean, y0), (x1 + lean, y0), (x1, y1), (x0, y1)], fill=alpha)
        if fade:
            ramp = Image.new("L", (im.width, 1))
            ramp.putdata([int(255 * max(0.0, min(1.0, (x1 - q) / ((x1 - x0) * fade)))) for q in range(im.width)])
            a = ImageChops.multiply(a, ramp.resize(im.size))
        lay(colour, a)

    white, black = (255, 255, 255), (10, 10, 12)
    end = x + w
    if layout == "bar":  # dark letters on a white bar run in from the left
        bar(0, y - 14, end + 260, y + h + 12, white, 238, 0.35)
        bar(0, y + h + 12, end + 90, y + h + 18, accent)
        for k in range(3):
            bar(end + 34 + k * 34, y - 14, end + 50 + k * 34, y + h + 12, accent, 255, 0, 16)
        put(m, x, y, black, False)
        put(sub, end - sub.width, y + h + 30, white)
    elif layout == "slab":  # white on a leaning slab of the colour
        bar(x - 34, y - 20, end + 30, y + h + 18, scale(accent, 0.86), 246, 0, 30)
        bar(0, y + h + 26, end + 260, y + h + 32, white, 230, 0.5)
        put(m, x, y, white)
        put(sub, end - sub.width - 14, y + h + 42, white)
    elif layout == "split":  # the name in white, the kind on a white tab below
        y0, y1, tab = y + h + 14, y + h + 26 + sub.height, end - sub.width
        bar(0, y - 26, end + 320, y - 20, white, 210, 0.6)
        put(m, x, y, white)
        bar(tab - 44, y0, end + 24, y1, white, 245, 0, 14)
        for k in range(3):
            bar(tab - 134 + k * 28, y0, tab - 120 + k * 28, y1, accent, 255, 0, 14)
        put(sub, tab - 14, y0 + 6, black, False)
    elif layout == "tab":  # the colour's letters on a black band
        bar(0, y - 16, end + 360, y + h + 14, black, 225, 0.45)
        bar(0, y - 24, end + 180, y - 18, accent, 255, 0.4)
        bar(0, y + h + 16, end + 180, y + h + 22, accent, 255, 0.4)
        put(m, x, y, mix(accent, white, 0.18))
        put(sub, x + 6, y + h + 34, white)
    elif layout == "lines":  # between hairlines
        for dy, past, t in ((-30, 160, 2), (-22, 300, 4), (h + 14, 300, 4), (h + 22, 160, 2)):
            bar(0, y + dy, end + past, y + dy + t, mix(accent, white, 0.4), 235, 0.5)
        put(m, x, y, mix(white, accent, 0.12))
        put(sub, end - sub.width, y + h + 38, accent)
    else:  # plain: scrawled, underlined
        put(m, x, y, white)
        d = ImageDraw.Draw(im)
        for k in range(3):
            d.line((x + 10, y + h + 12 + k * 5, x + w * (0.96 - k * 0.13), y + h + 2 + k * 9), fill=accent + (255,),
                   width=8 - 2 * k)
        put(sub, end - sub.width - 30, y + h + 40, white)
    return im.resize((W, H), Image.Resampling.LANCZOS)


def horizon_of(pose):
    """Where the pose's camera sees the horizon, px from the top (scene::viewLens, wide)."""
    across = 0.35 * pose.get("zoom", 0.6) * math.pi * 4 / 3
    down = 2 * math.atan(math.tan(across / 2) * 0.5625) * 1.15
    pitch = math.atan2(pose.get("height", 100) - pose.get("up", 60), pose.get("distance", 600))
    return H * (0.5 - math.tan(pitch) / (2 * math.tan(down / 2)))


def draw(entry):
    key = entry["art"].removeprefix("engstrom_challenge_")
    look = LOOKS[key]
    light, accent, deep, _, _, over, path, layout, at = look
    rng = random.Random(key)
    im = street(look, horizon_of(entry["pose"]), rng)
    im = im.rotate(entry["pose"].get("tilt", 0), Image.Resampling.BICUBIC).crop((PAD, PAD, PAD + W, PAD + H))
    im = graphics(grade(im, light, deep), over, accent, deep, rng)
    im.save(os.path.join(OUT, entry["art"] + ".png"), optimize=True)
    kind = KIND[key.rstrip("_123")]
    name = lettering(entry.get("name", kind), kind if "id" in entry else "SERIES", path, layout, at, accent)
    name.save(os.path.join(OUT, entry["title"] + ".png"), optimize=True)


def main():
    only = sys.argv[sys.argv.index("--only") + 1] if "--only" in sys.argv else ""
    with open(os.path.join(ROOT, "config", "challenge-series.toml"), "rb") as f:
        config = tomllib.load(f)
    entries = [e for e in config["kind"] + config["series"] if only in e["art"]]
    with ProcessPoolExecutor(8) as pool:
        list(pool.map(draw, entries))


if __name__ == "__main__":
    main()
