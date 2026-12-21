"""Draws the Challenge Series' pictures (data/ui/engstrom_challenge_*.png): an
original design, no part of it taken from the game or a real car. One picture
a series (config/challenge-series.toml) and one a kind.

    python tools/make_challenge_art.py [--sheet FILE]    # needs Pillow

--sheet also writes them all on one picture, to look at.
"""

import math
import os
import random
import re
import sys

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
OUT = os.path.join(ROOT, "data", "ui")
FONT = os.path.join(ROOT, "data", "fonts", "NotoSans-Regular.ttf")
W, H = 768, 384
S = 2  # drawn at twice the size

# Kind: what is under the name, its colours (light, deep) and the car's body.
KINDS = {
    "time_trial": ("TIME TRIAL", (255, 176, 40), (120, 34, 8), (214, 84, 20)),
    "perfect_lap": ("PERFECT LAP", (70, 235, 190), (4, 58, 70), (16, 140, 130)),
    "speed": ("SPEED CHALLENGE", (90, 170, 255), (20, 22, 110), (36, 76, 210)),
    "speed_sprint": ("SPEED SPRINT", (255, 84, 120), (96, 6, 52), (190, 20, 60)),
}


def px(*v):
    return [x * S for x in v]


def layer():
    return Image.new("RGB", (W * S, H * S))


def add(base, light, blur=0):
    if blur:
        light = light.filter(ImageFilter.GaussianBlur(blur * S))
    return ImageChops.add(base, light)


def scale(c, k):
    return tuple(max(0, min(255, int(x * k))) for x in c)


def mix(a, b, t):
    return tuple(int(x + (y - x) * t) for x, y in zip(a, b))


def backdrop(light, deep, rng, level):
    """A night street: sky glow, blocks of lit windows, a wet road."""
    im = layer()
    d = ImageDraw.Draw(im)
    horizon = 0.50 * H
    for y in range(H * S):
        t = y / (H * S)
        c = mix(scale(deep, 0.35), deep, min(t / 0.5, 1)) if t < 0.5 else mix(scale(deep, 0.7), (6, 6, 10), (t - 0.5) * 2)
        d.line([(0, y), (W * S, y)], fill=c)
    glow = layer()
    ImageDraw.Draw(glow).ellipse(px(W * 0.30, horizon - 90, W * 1.05, horizon + 70), fill=scale(light, 0.55))
    im = add(im, glow, 46)
    # The skyline, two rows of it, softly out of focus.
    for row, shade in ((0, 0.30), (1, 0.16)):
        city = Image.new("L", im.size)
        c = ImageDraw.Draw(city)
        lights = layer()
        wd = ImageDraw.Draw(lights)
        x = -20
        while x < W:
            w, h = rng.randint(34, 78), rng.randint(40, 150 - 50 * row)
            c.rectangle(px(x, horizon - h, x + w, horizon + 2), fill=255)
            for wy in range(int(horizon - h) + 6, int(horizon) - 6, 9):
                for wx in range(int(x) + 5, int(x + w) - 6, 8):
                    if rng.random() < 0.34:
                        wd.rectangle(px(wx, wy, wx + 3.5, wy + 4.5), fill=mix(light, (255, 240, 210), rng.random()))
            x += w + rng.randint(-4, 16)
        body = Image.new("RGB", im.size, scale(deep, shade * 1.6))
        im.paste(body, (0, 0), city.filter(ImageFilter.GaussianBlur(1.2 * S)))
        im = add(im, lights, 1.5 - row * 0.4)
    # Bokeh.
    bokeh = layer()
    b = ImageDraw.Draw(bokeh)
    for _ in range(12 + 5 * level):
        r, x, y = rng.uniform(5, 19), rng.uniform(0, W), rng.uniform(horizon - 110, horizon + 8)
        b.ellipse(px(x - r, y - r, x + r, y + r), fill=scale(mix(light, (255, 255, 255), rng.random() * 0.5), 0.22))
    im = add(im, bokeh, 1.2)
    # The road's streaks run out from the vanishing point; more a level up.
    road = layer()
    r = ImageDraw.Draw(road)
    vx, vy = W * 0.20, horizon
    for _ in range(46 + 26 * level):
        a = rng.uniform(0.02, 0.62)
        n, f = rng.uniform(90, 380), 0
        f = n + rng.uniform(60, 420)
        t = rng.uniform(0.5, 2.0)
        c = scale(mix(light, (255, 255, 255), rng.random() * 0.6), rng.uniform(0.12, 0.6))
        x0, y0 = vx + n * math.cos(a), vy + n * math.sin(a)
        x1, y1 = vx + f * math.cos(a), vy + f * math.sin(a)
        r.polygon([p * S for p in (x0, y0, x1, y1 - t, x1, y1 + t)], fill=c)
    im = add(add(im, road, 5), road, 0.7)
    return im


def curve(points, steps=14):
    """A smooth line through the points (Catmull-Rom)."""
    p = [points[0]] + points + [points[-1]]
    out = []
    for i in range(1, len(p) - 2):
        for k in range(steps):
            t = k / steps
            out.append(tuple(0.5 * (2 * p[i][a] + (p[i + 1][a] - p[i - 1][a]) * t
                                    + (2 * p[i - 1][a] - 5 * p[i][a] + 4 * p[i + 1][a] - p[i + 2][a]) * t * t
                                    + (3 * p[i][a] - p[i - 1][a] - 3 * p[i + 1][a] + p[i + 2][a]) * t ** 3)
                             for a in (0, 1)))
    return out + [points[-1]]


# A coupe of no make, nose to the right, on a 1000 x 300 grid; ground at 290.
ROOF = [(12, 150), (30, 122), (120, 108), (215, 98), (330, 44), (440, 22), (540, 28), (640, 66), (720, 108), (840, 124),
        (940, 146), (984, 178), (990, 214)]
GLASS = [(268, 98), (350, 52), (440, 36), (532, 41), (612, 70), (668, 104), (470, 108)]
WHEELS = ((205, 232), (790, 232))


def car(im, light, body, level, x, y, k, rng):
    """The car at x, y (its rear wheel's side, the ground), k wide a unit."""
    at = lambda q: (x * S + q[0] * k * S, y * S + (q[1] - 290) * k * S)
    # Its shadow, and its light on the road under it.
    under = Image.new("L", im.size)
    ImageDraw.Draw(under).ellipse([*at((-30, 262)), *at((1030, 322))], fill=235)
    im.paste((2, 2, 5), (0, 0), under.filter(ImageFilter.GaussianBlur(7 * S)))
    neon = layer()
    ImageDraw.Draw(neon).ellipse([*at((120, 276)), *at((900, 306))], fill=scale(light, 0.75))
    im = add(im, neon, 8)

    shape = Image.new("L", im.size)
    sd = ImageDraw.Draw(shape)
    sill = [(986, 250), (890, 262), (690, 266), (300, 266), (100, 258), (22, 236), (12, 190)]
    sd.polygon([at(q) for q in curve(ROOF) + sill], fill=255)
    if level >= 2:  # a wing, taller on the third
        h = 40 if level == 2 else 66
        sd.polygon([at(q) for q in ((60, 120), (52, 112 - h), (72, 112 - h), (92, 116))], fill=255)
        sd.polygon([at(q) for q in ((-8, 104 - h), (124, 92 - h), (130, 102 - h), (-6, 118 - h))], fill=255)
    paint = layer()
    pd = ImageDraw.Draw(paint)
    top, bottom = at((0, 20))[1], at((0, 270))[1]
    for yy in range(int(top) - 60 * S, int(bottom) + 4):
        t = (yy - top) / (bottom - top)
        c = mix(mix(body, (255, 255, 255), 0.42), body, min(max(t, 0) / 0.42, 1)) if t < 0.42 else mix(
            body, scale(body, 0.12), (t - 0.42) / 0.58)
        pd.line([(0, yy), (W * S, yy)], fill=c)
    im.paste(paint, (0, 0), shape)

    # The shoulder's highlight, the sill's shade, the door.
    shine = layer()
    s = ImageDraw.Draw(shine)
    s.line([at(q) for q in curve([(30, 142), (220, 128), (480, 134), (740, 138), (950, 166)])],
           fill=mix(light, (255, 255, 255), 0.7), width=int(5 * k * S) + 1)
    s.line([at(q) for q in curve(ROOF[1:-2])], fill=mix(light, (255, 255, 255), 0.5), width=int(4 * k * S) + 1)
    im = add(add(im, shine, 3), shine, 0.5)
    d = ImageDraw.Draw(im)
    dark = scale(body, 0.16)
    d.line([at(q) for q in ((448, 112), (440, 150), (446, 246), (640, 250), (676, 200), (672, 112))], fill=dark,
           width=max(int(3 * k * S), 1))
    d.polygon([at(q) for q in ((300, 252), (690, 252), (700, 266), (296, 266))], fill=(8, 8, 12))
    d.polygon([at(q) for q in curve(GLASS[:6], 10) + [GLASS[6]]], fill=(10, 14, 24))
    d.line([at(q) for q in ((456, 36), (462, 107))], fill=dark, width=int(9 * k * S))
    gl = Image.new("L", im.size)
    ImageDraw.Draw(gl).polygon([at(q) for q in ((520, 40), (560, 48), (500, 106), (478, 107))], fill=80)
    im.paste((210, 230, 255), (0, 0), gl)
    # A stripe, two on the third level.
    for n in range(level - 1):
        d.polygon([at(q) for q in ((250 + n * 56, 262), (276 + n * 56, 262), (366 + n * 56, 116), (340 + n * 56, 116))],
                  fill=mix(light, (255, 255, 255), 0.35))

    for wx, wy in WHEELS:
        d.ellipse([*at((wx - 68, wy - 68)), *at((wx + 68, wy + 64))], fill=(4, 4, 7))
        d.ellipse([*at((wx - 57, wy - 57)), *at((wx + 57, wy + 58))], fill=(17, 17, 21))
        rim = Image.new("L", im.size)
        rd = ImageDraw.Draw(rim)
        rd.ellipse([*at((wx - 42, wy - 42)), *at((wx + 42, wy + 42))], fill=95)
        rd.ellipse([*at((wx - 36, wy - 36)), *at((wx + 36, wy + 36))], fill=38)
        for spoke in range(5):  # turning: each spoke a fan of itself
            for blur in range(9):
                a = spoke * math.tau / 5 + blur * 0.045 + 0.3
                rd.line([at((wx, wy)), at((wx + 39 * math.cos(a), wy + 39 * math.sin(a)))], fill=70 + blur * 19,
                        width=max(int(6 * k * S), 1))
        rd.ellipse([*at((wx - 8, wy - 8)), *at((wx + 8, wy + 8))], fill=235)
        im.paste((226, 230, 240), (0, 0), rim)
        d = ImageDraw.Draw(im)

    # The lamps: the beam ahead, the tail's red drawn out behind.
    lamps = layer()
    l = ImageDraw.Draw(lamps)
    l.polygon([at(q) for q in ((905, 150), (968, 172), (962, 186), (900, 166))], fill=(255, 250, 235))
    l.polygon([at(q) for q in ((14, 150), (62, 142), (62, 158), (12, 170))], fill=(255, 40, 24))
    beam = layer()
    bd = ImageDraw.Draw(beam)
    bd.polygon([at(q) for q in ((960, 172), (1700, 130), (1700, 330), (960, 190))], fill=(74, 72, 64))
    for n in range(14 + 6 * level):
        yy = 144 + rng.uniform(0, 26)
        bd.line([at((40, yy)), at((-rng.uniform(200, 900), yy + rng.uniform(-6, 8)))],
                fill=scale((255, 44, 26), rng.uniform(0.2, 0.7)), width=max(int(3 * k * S), 1))
    im = add(im, beam, 5)
    im = add(add(im, lamps, 9), lamps, 0.6)
    return im


def emblem(im, kind, light, level, cx, cy, r):
    """The kind's sign, a large thin drawing of light behind the car."""
    e = layer()
    d = ImageDraw.Draw(e)
    pale = mix(light, (255, 255, 255), 0.55)
    ring = lambda q, w, c: d.ellipse(px(cx - q, cy - q, cx + q, cy + q), outline=c, width=int(w * S))
    ray = lambda a, q0, q1, w, c: d.line(px(cx + q0 * math.cos(a), cy + q0 * math.sin(a), cx + q1 * math.cos(a),
                                            cy + q1 * math.sin(a)), fill=c, width=max(int(w * S), 1))
    if kind == "time_trial":  # a stopwatch
        ring(r, 5, pale)
        ring(r * 0.90, 1, light)
        d.rectangle(px(cx - 9, cy - r - 20, cx + 9, cy - r - 4), fill=pale)
        d.rounded_rectangle(px(cx - 20, cy - r - 32, cx + 20, cy - r - 19), 4 * S, fill=pale)
        for n in range(60):
            ray(n * math.tau / 60, r * (0.74 if n % 5 == 0 else 0.81), r * 0.87, 3 if n % 5 == 0 else 1, light)
        left = (0.75, 0.5, 0.10)[level - 1]  # the time left, less a level
        d.pieslice(px(cx - r * 0.68, cy - r * 0.68, cx + r * 0.68, cy + r * 0.68), -90 - 360 * left, -90,
                   fill=scale(light, 0.34))
        ray(-math.pi / 2 - math.tau * left, -r * 0.16, r * 0.72, 4, pale)
        d.ellipse(px(cx - 7, cy - 7, cx + 7, cy + 7), fill=pale)
    elif kind == "perfect_lap":  # a lap closed on itself, ticked
        track = [(cx + r * 1.25 * math.cos(a) * (1 + 0.16 * math.sin(2 * a + 0.6)),
                  cy + r * 0.92 * math.sin(a) * (1 - 0.22 * math.cos(3 * a))) for a in
                 (n * math.tau / 120 for n in range(121))]
        flat = [[p * S for p in q] for q in track]
        d.line([tuple(q) for q in flat], fill=pale, width=13 * S, joint="curve")
        d.line([tuple(q) for q in flat], fill=scale(light, 0.22), width=8 * S, joint="curve")
        for n in range(0, 120, 6):
            d.line([tuple(flat[n]), tuple(flat[n + 3])], fill=light, width=S)
        d.line(px(cx - r * 0.42, cy + r * 0.0, cx - r * 0.08, cy + r * 0.34, cx + r * 0.56, cy - r * 0.42), fill=pale,
               width=12 * S, joint="curve")
        for n in range(level):
            star(d, cx + (n - (level - 1) / 2) * 30, cy - r * 0.55, 11, pale)
    elif kind == "speed":  # a speedometer, further round a level
        d.arc(px(cx - r, cy - r, cx + r, cy + r), 150, 390, fill=pale, width=5 * S)
        reach = (0.55, 0.76, 0.98)[level - 1]
        d.arc(px(cx - r * 0.9, cy - r * 0.9, cx + r * 0.9, cy + r * 0.9), 150, 150 + 240 * reach,
              fill=scale(light, 0.75), width=int(r * 0.16 * S))
        for n in range(41):
            a = math.radians(150 + 6 * n)
            ray(a, r * (0.70 if n % 5 == 0 else 0.77), r * 0.84, 4 if n % 5 == 0 else 1.4, pale if n % 5 == 0 else light)
        a = math.radians(150 + 240 * reach)
        for back in range(12):  # the needle, swept
            ray(a - back * 0.028, r * 0.08, r * 0.86, 3, scale(pale, 0.6 - back * 0.045))
        ray(a, -r * 0.12, r * 0.92, 5, (255, 255, 255))
        ring(r * 0.09, 5, pale)
    else:  # the finish line's chequers, run through, and gear-change chevrons
        cell = r * 0.21
        for row in range(3):
            for col in range(12):
                if (row + col) % 2:
                    continue
                lean, x0, y0 = 0.45, cx - 6 * cell + col * cell, cy - r * 0.92 + row * cell
                quad = [(x0, y0), (x0 + cell, y0), (x0 + cell, y0 + cell), (x0, y0 + cell)]
                d.polygon([v * S for a, b in quad for v in (a - (b - cy) * lean, b)], fill=scale(pale, 0.82))
        for n in range(level + 1):
            x0, y0, w, h = cx - r * 0.95 + n * r * 0.52, cy - r * 0.16, r * 0.34, r * 0.40
            d.polygon(px(x0, y0, x0 + w * 0.5, y0, x0 + w * 1.4, y0 + h, x0 + w * 0.5, y0 + 2 * h, x0, y0 + 2 * h,
                         x0 + w * 0.9, y0 + h), fill=scale(light, 0.45 + 0.55 * (n + 1) / (level + 1)))
    return add(add(im, ImageChops.multiply(e, Image.new("RGB", e.size, (150, 150, 150))), 9),
               ImageChops.multiply(e, Image.new("RGB", e.size, (165, 165, 165))), 0.4)


def star(d, x, y, r, c):
    p = []
    for n in range(10):
        a, q = -math.pi / 2 + n * math.pi / 5, r if n % 2 == 0 else r * 0.42
        p += [(x + q * math.cos(a)) * S, (y + q * math.sin(a)) * S]
    d.polygon(p, fill=c)


def lettering(text, size, weight, lean=0.24):
    """`text` as a mask, slanted; `weight` px added all round."""
    font = ImageFont.truetype(FONT, size * S)
    box = font.getbbox(text, stroke_width=int(weight * S))
    w, h = box[2] - box[0], box[3] - box[1]
    m = Image.new("L", (int(w + h * lean) + 4, h + 4))
    ImageDraw.Draw(m).text((int(h * lean) + 2 - box[0], 2 - box[1]), text, 255, font, stroke_width=int(weight * S))
    return m.transform(m.size, Image.Transform.AFFINE, (1, lean, -h * lean, 0, 1, 0), Image.Resampling.BICUBIC)


def title(im, name, under, light, deep, x, y):
    size = 40
    while (m := lettering(name, size, 1.7)).width > W * 0.56 * S:
        size -= 1
    bar = Image.new("L", im.size)
    b = ImageDraw.Draw(bar)
    h = m.height / S
    for n in range(int(W * 0.66)):  # a dark band behind, gone to the right
        b.line(px(n, y - 9, n, y + h + 31), fill=int(178 * min(1, (W * 0.66 - n) / (W * 0.30))), width=S)
    im.paste(scale(deep, 0.14), (0, 0), bar)
    im = add(im, Image.new("RGB", im.size), 0)
    d = ImageDraw.Draw(im)
    d.rectangle(px(0, y - 11, W * 0.44, y - 9), fill=light)
    at = (int(x * S), int(y * S))
    shade = Image.new("L", im.size)
    shade.paste(m, (at[0] + 3 * S, at[1] + 3 * S))
    im.paste((0, 0, 0), (0, 0), shade.filter(ImageFilter.GaussianBlur(S)))
    face = Image.new("RGB", m.size)
    f = ImageDraw.Draw(face)
    for yy in range(m.height):  # chrome: white, a dark line, the kind's colour
        t = yy / m.height
        f.line([(0, yy), (m.width, yy)], fill=mix((255, 255, 255), mix(light, (255, 255, 255), 0.55), t / 0.55) if t < 0.55
               else mix(light, mix(light, (255, 255, 255), 0.5), (t - 0.55) / 0.45))
    im.paste(face, at, m)
    if under:
        u = lettering(under, 15, 0.5)
        im.paste((255, 255, 255), (int((x + 4) * S), int((y + h + 8) * S)), u)
    return im


def picture(kind, name, level, seed):
    under, light, deep, body = KINDS[kind]
    rng = random.Random(seed)
    heat = (0.80, 1.0, 1.0)[level - 1]
    im = backdrop(scale(light, heat), scale(deep, (1.0, 0.85, 0.6)[level - 1]), rng, level)
    im = emblem(im, kind, light, level, W * 0.735, H * 0.41, 112)
    bodies = (mix(body, (225, 228, 235), 0.75), body, (30, 30, 38))  # silver, the kind's, black
    im = car(im, light, bodies[level - 1], level, W * 0.33, H * 0.845, 0.44, rng)
    im = title(im, name or under, under if name else "", light, deep, W * 0.085, H * 0.20)
    # Darker to the edges.
    edge = Image.new("L", (W, H), 255)
    ImageDraw.Draw(edge).ellipse((-W * 0.12, -H * 0.22, W * 1.12, H * 1.22), fill=0)
    im = im.resize((W, H), Image.Resampling.LANCZOS)
    im.paste((0, 0, 0), (0, 0), edge.filter(ImageFilter.GaussianBlur(60)).point(lambda v: int(v * 0.75)))
    return im


def main():
    jobs = [(k, "", 2) for k in KINDS]
    text = open(os.path.join(ROOT, "config", "challenge-series.toml"), encoding="utf-8").read()
    for block in re.split(r"^\[\[series\]\]$", text, flags=re.M)[1:]:
        art = re.search(r'^art\s*= "engstrom_challenge_(\w+)_(\d)"', block, re.M)
        jobs.append((art[1], re.search(r'^name\s*= "([^"]+)"', block, re.M)[1], int(art[2])))
    pictures = []
    for kind, name, level in jobs:
        im = picture(kind, name, level, f"{kind}{level}{name}")
        pictures.append(im)
        file = "engstrom_challenge_" + kind + (f"_{level}" if name else "") + ".png"
        im.quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG).convert("RGB").save(
            os.path.join(OUT, file), optimize=True)
    if "--sheet" in sys.argv:
        sheet = Image.new("RGB", (4 * 480, 4 * 240))
        for i, im in enumerate(pictures):
            at = i if i < 4 else 4 + (i - 4) % 3 * 4 + (i - 4) // 3  # a column a kind
            sheet.paste(im.resize((480, 240)), (at % 4 * 480, at // 4 * 240))
        sheet.save(sys.argv[sys.argv.index("--sheet") + 1])


if __name__ == "__main__":
    main()
