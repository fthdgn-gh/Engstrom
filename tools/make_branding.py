"""Draws Engstrom's banner and icon (docs/branding/): an original design, no
part of it taken from the game. The letters are drawn from rectangles and
diagonals here (no font), so the SVG and the PNG look the same everywhere.

    python tools/make_branding.py            # writes docs/branding/

Outputs: banner.svg, banner.png (1280 x 320), icon.svg, icon.png (512),
icon.ico (16..256), icon.icns (macOS, 16..1024); and the PS Vita's LiveArea
images in cmake/vita/sce_sys/, the PS5's backgrounds in cmake/ps5/sce_sys/ and
the Switch 2's NRO icon, cmake/switch2/icon.jpg; Android's launcher icons in
android/app/src/main/res/mipmap-*/; the iOS app's icons in cmake/ios/.
Needs Pillow and, for the PS5's BC7, numpy.
"""

import math
import os
import random

from PIL import Image, ImageDraw, ImageFilter

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "branding")

# --- colours ------------------------------------------------------------------------
NIGHT_TOP = (8, 14, 34)
NIGHT_BOTTOM = (2, 4, 12)
CYAN = (40, 200, 255)
BLUE = (30, 90, 255)
ORANGE = (255, 140, 20)
RED = (255, 60, 30)
CHROME_TOP = (255, 255, 255)
CHROME_BOTTOM = (150, 170, 200)

# --- the letters: polygons on a 0..100 high grid ---------------------------------------
T = 21  # stroke
H = 100


def rect(x, y, w, h):
    return [(x, y), (x + w, y), (x + w, y + h), (x, y + h)]


def letter(c):
    """(polygons, width) of a letter, y down."""
    if c == "E":
        w = 68
        return [rect(0, 0, T, H), rect(0, 0, w, T), rect(0, 40, w * 0.82, T), rect(0, H - T, w, T)], w
    if c == "N":
        w = 78
        return [rect(0, 0, T, H), rect(w - T, 0, T, H), [(0, 0), (T + 6, 0), (w, H), (w - T - 6, H)]], w
    if c == "G":
        w = 76
        return [rect(0, 0, w, T), rect(0, 0, T, H), rect(0, H - T, w, T), rect(w - T, 46, T, H - 46),
                rect(w * 0.42, 46, w * 0.58, T)], w
    if c == "S":
        w = 72
        return [rect(0, 0, w, T), rect(0, 0, T, 52), rect(0, 40, w, T), rect(w - T, 40, T, H - 40),
                rect(0, H - T, w, T)], w
    if c == "T":
        w = 74
        return [rect(0, 0, w, T), rect((w - T) / 2, 0, T, H)], w
    if c == "R":
        w = 74
        return [rect(0, 0, T, H), rect(0, 0, w, T), rect(w - T, 0, T, 56), rect(0, 40, w, T),
                [(w * 0.38, 40 + T), (w * 0.38 + T + 4, 40 + T), (w, H), (w - T - 4, H)]], w
    if c == "O":
        w = 76
        return [rect(0, 0, w, T), rect(0, H - T, w, T), rect(0, 0, T, H), rect(w - T, 0, T, H)], w
    if c == "M":
        w = 96
        m = w / 2
        # Two diagonals down to one point in the middle (a V).
        return [rect(0, 0, T, H), rect(w - T, 0, T, H), [(0, 0), (T + 8, 0), (m + T * 0.55, 52), (m, 72)],
                [(w, 0), (w - T - 8, 0), (m - T * 0.55, 52), (m, 72)]], w
    raise ValueError(c)


def word(text, gap=13):
    polys, x = [], 0.0
    for i, c in enumerate(text):
        ps, w = letter(c)
        polys += [[(px + x, py) for px, py in p] for p in ps]
        x += w + (gap if i < len(text) - 1 else 0)
    return polys, x


def place(polys, x0, y0, scale, slant=0.22):
    """Scaled, slanted (italic: the top leans right) and moved."""
    return [[(x0 + (px + (H - py) * slant) * scale, y0 + py * scale) for px, py in p] for p in polys]


# --- drawing helpers (PIL at 4x, then down) ---------------------------------------------
SS = 4


def lerp(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(len(a)))


def vertical(size, top, bottom):
    w, h = size
    img = Image.new("RGB", (1, h))
    for y in range(h):
        img.putpixel((0, y), lerp(top, bottom, y / max(h - 1, 1)))
    return img.resize((w, h))


def horizontal(size, stops):
    w, h = size
    img = Image.new("RGB", (w, 1))
    for x in range(w):
        t = x / max(w - 1, 1)
        for (t0, c0), (t1, c1) in zip(stops, stops[1:]):
            if t0 <= t <= t1:
                img.putpixel((x, 0), lerp(c0, c1, (t - t0) / max(t1 - t0, 1e-6)))
                break
    return img.resize((w, h))


STREAK_STOPS = [(0.0, BLUE), (0.35, CYAN), (0.62, ORANGE), (1.0, RED)]


def streaks(size, count, seed, y_range, thickness):
    """Light streaks: thin tapered bars across, cyan-blue to orange-red."""
    w, h = size
    mask = Image.new("L", size, 0)
    d = ImageDraw.Draw(mask)
    rnd = random.Random(seed)
    lines = []
    for _ in range(count):
        y = rnd.uniform(*y_range) * h
        x0 = rnd.uniform(-0.2, 0.6) * w
        length = rnd.uniform(0.25, 0.9) * w
        t = rnd.uniform(*thickness) * SS
        a = rnd.randint(60, 220)
        d.polygon([(x0, y), (x0 + length, y - t * 0.3), (x0 + length, y + t * 0.3 + 1), (x0 + length * 0.15, y + t)],
                  fill=a)
        lines.append((x0 / SS, y / SS, length / SS, t / SS, a / 255))
    glow = mask.filter(ImageFilter.GaussianBlur(3 * SS))
    mask = Image.composite(Image.new("L", size, 255), glow, mask)
    return horizontal(size, STREAK_STOPS), mask, lines


def fill_polys(base, polys, paint, slit=None):
    """`paint` (an image) through the polygons; a horizontal slit cut out."""
    m = Image.new("L", base.size, 0)
    d = ImageDraw.Draw(m)
    for p in polys:
        d.polygon(p, fill=255)
    if slit:
        d.rectangle(slit, fill=0)
    base.paste(paint, (0, 0), m)
    return m


# --- the banner --------------------------------------------------------------------------
def banner_drawing():
    """The banner drawn at SS times its 1280 x 320: (image, its size, what the SVG needs)."""
    W, Hb = 1280, 320
    size = (W * SS, Hb * SS)
    img = vertical(size, NIGHT_TOP, NIGHT_BOTTOM)
    paint, mask, lines = streaks(size, 46, 7, (0.08, 0.95), (0.6, 3.2))
    img.paste(paint, (0, 0), mask.point(lambda v: int(v * 0.55)))

    polys, wwidth = word("ENGSTROM")
    scale = 150 / H
    x0 = (W - (wwidth + H * 0.22) * scale) / 2
    y0 = 62
    shapes = place(polys, x0, y0, scale)
    big = [[(x * SS, y * SS) for x, y in p] for p in shapes]
    slit_y = y0 + 63 * scale
    slit = (0, slit_y * SS, size[0], (slit_y + 5) * SS)
    # A dark shadow, a cyan rim light, then the chrome face.
    shadow = Image.new("RGB", size, (0, 0, 0))
    sm = Image.new("L", size, 0)
    sd = ImageDraw.Draw(sm)
    for p in big:
        sd.polygon([(x + 10 * SS, y + 10 * SS) for x, y in p], fill=200)
    img.paste(shadow, (0, 0), sm.filter(ImageFilter.GaussianBlur(6 * SS)))
    rim = Image.new("L", size, 0)
    rd = ImageDraw.Draw(rim)
    for p in big:
        rd.polygon(p, fill=255)
    img.paste(Image.new("RGB", size, CYAN), (0, 0), rim.filter(ImageFilter.GaussianBlur(5 * SS)).point(lambda v: int(v * 0.6)))
    fill_polys(img, big, vertical(size, CHROME_TOP, CHROME_BOTTOM), slit)

    # The underline: cyan into orange.
    ux0, ux1, uy = x0 + 18, x0 + (wwidth + H * 0.22) * scale - 18, y0 + H * scale + 22
    bar = [(ux0 * SS, uy * SS), (ux1 * SS, uy * SS), ((ux1 - 8) * SS, (uy + 7) * SS), ((ux0 - 8) * SS, (uy + 7) * SS)]
    fill_polys(img, [bar], horizontal(size, STREAK_STOPS))
    return img, (W, Hb), (shapes, slit_y, lines, bar)


def banner(path_png, path_svg):
    img, (W, Hb), (shapes, slit_y, lines, bar) = banner_drawing()
    img.resize((W, Hb), Image.LANCZOS).save(path_png)
    write_svg(path_svg, W, Hb, shapes, slit_y, lines, bar=[(x / SS, y / SS) for x, y in bar])


def write_svg(path, W, Hb, shapes, slit_y, lines, bar):
    def pts(p):
        return " ".join(f"{x:.1f},{y:.1f}" for x, y in p)

    streak_svg = []
    for x, y, length, t, a in lines:
        p = [(x, y), (x + length, y - t * 0.3), (x + length, y + t * 0.3 + 0.25), (x + length * 0.15, y + t)]
        streak_svg.append(f'<polygon points="{pts(p)}" fill="url(#streak)" opacity="{a * 0.55:.2f}"/>')
    letters = "\n    ".join(f'<polygon points="{pts(p)}"/>' for p in shapes)
    # One chrome gradient over the whole word (as the PNG), not one per shape.
    chrome_top = min(y for p in shapes for _, y in p)
    chrome_bottom = max(y for p in shapes for _, y in p)
    stops = "".join(f'<stop offset="{t}" stop-color="rgb{c}"/>' for t, c in STREAK_STOPS)
    svg = f"""<svg xmlns="http://www.w3.org/2000/svg" width="{W}" height="{Hb}" viewBox="0 0 {W} {Hb}">
  <title>Engstrom</title>
  <defs>
    <linearGradient id="night" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="rgb{NIGHT_TOP}"/><stop offset="1" stop-color="rgb{NIGHT_BOTTOM}"/>
    </linearGradient>
    <linearGradient id="streak" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="{W}" y2="0">{stops}</linearGradient>
    <linearGradient id="chrome" gradientUnits="userSpaceOnUse" x1="0" y1="{chrome_top:.1f}" x2="0" y2="{chrome_bottom:.1f}">
      <stop offset="0" stop-color="rgb{CHROME_TOP}"/><stop offset="1" stop-color="rgb{CHROME_BOTTOM}"/>
    </linearGradient>
    <filter id="blur" x="-10%" y="-30%" width="120%" height="160%"><feGaussianBlur stdDeviation="6"/></filter>
    <filter id="glow" x="-10%" y="-30%" width="120%" height="160%"><feGaussianBlur stdDeviation="5"/></filter>
    <mask id="slit"><rect width="{W}" height="{Hb}" fill="white"/><rect y="{slit_y:.1f}" width="{W}" height="5" fill="black"/></mask>
  </defs>
  <rect width="{W}" height="{Hb}" fill="url(#night)"/>
  <g filter="url(#glow)">{"".join(streak_svg)}</g>
  {"".join(streak_svg)}
  <g fill="black" opacity="0.75" transform="translate(10 10)" filter="url(#blur)">
    {letters}
  </g>
  <g fill="rgb{CYAN}" opacity="0.6" filter="url(#glow)">
    {letters}
  </g>
  <g fill="url(#chrome)" mask="url(#slit)">
    {letters}
  </g>
  <polygon points="{pts(bar)}" fill="url(#streak)"/>
</svg>
"""
    open(path, "w", encoding="utf-8", newline="\n").write(svg)


# --- the icon ---------------------------------------------------------------------------------
def icon_drawing(radius=96):
    """The icon drawn at SS times its 512 x 512, its tile's corners rounded by
    `radius` (0: square): (image, what the SVG needs)."""
    S = 512
    size = (S * SS, S * SS)
    img = Image.new("RGBA", size, (0, 0, 0, 0))
    radius = radius * SS
    tile = Image.new("L", size, 0)
    ImageDraw.Draw(tile).rounded_rectangle((0, 0, size[0] - 1, size[1] - 1), radius=radius, fill=255)
    bg = vertical(size, NIGHT_TOP, NIGHT_BOTTOM).convert("RGBA")
    paint, mask, lines = streaks(size, 16, 3, (0.12, 0.92), (2.5, 7.0))
    bg.paste(paint, (0, 0), mask.point(lambda v: int(v * 0.6)))
    img.paste(bg, (0, 0), tile)

    polys, w = letter("E")
    scale = 300 / H
    x0 = (S - (w + H * 0.22) * scale) / 2
    y0 = (S - H * scale) / 2 - 14
    shapes = place(polys, x0, y0, scale)
    big = [[(x * SS, y * SS) for x, y in p] for p in shapes]
    slit_y = y0 + 63 * scale
    sm = Image.new("L", size, 0)
    sd = ImageDraw.Draw(sm)
    for p in big:
        sd.polygon([(x + 14 * SS, y + 14 * SS) for x, y in p], fill=210)
    img.paste(Image.new("RGBA", size, (0, 0, 0, 255)), (0, 0),
              Image.composite(sm.filter(ImageFilter.GaussianBlur(10 * SS)), Image.new("L", size, 0), tile))
    rim = Image.new("L", size, 0)
    rd = ImageDraw.Draw(rim)
    for p in big:
        rd.polygon(p, fill=255)
    img.paste(Image.new("RGBA", size, CYAN + (255,)), (0, 0), rim.filter(ImageFilter.GaussianBlur(8 * SS)).point(lambda v: int(v * 0.7)))
    fill_polys(img, big, vertical(size, CHROME_TOP, CHROME_BOTTOM).convert("RGBA"),
               slit=(0, slit_y * SS, size[0], (slit_y + 12) * SS))
    uy = y0 + H * scale + 30
    bar = [((x0 + 30) * SS, uy * SS), ((S - x0 + 10) * SS, uy * SS), ((S - x0 - 4) * SS, (uy + 16) * SS),
           ((x0 + 16) * SS, (uy + 16) * SS)]
    fill_polys(img, [bar], horizontal(size, STREAK_STOPS).convert("RGBA"))
    return img, (shapes, slit_y, lines, bar)


def icon(path_png, path_svg, path_ico, path_icns):
    S = 512
    img, (shapes, slit_y, lines, bar) = icon_drawing()
    out = img.resize((S, S), Image.LANCZOS)
    out.save(path_png)
    out.save(path_ico, sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    # macOS: from the drawing at 1024 (Pillow makes the smaller sizes).
    img.resize((1024, 1024), Image.LANCZOS).save(path_icns)

    def pts(p):
        return " ".join(f"{x:.1f},{y:.1f}" for x, y in p)

    stops = "".join(f'<stop offset="{t}" stop-color="rgb{c}"/>' for t, c in STREAK_STOPS)
    streak_svg = "".join(
        f'<polygon points="{pts([(x, y), (x + l, y - t * 0.3), (x + l, y + t * 0.3 + 0.25), (x + l * 0.15, y + t)])}" '
        f'fill="url(#streak)" opacity="{a * 0.6:.2f}"/>' for x, y, l, t, a in lines)
    letters = "".join(f'<polygon points="{pts(p)}"/>' for p in shapes)
    chrome_top = min(y for p in shapes for _, y in p)
    chrome_bottom = max(y for p in shapes for _, y in p)
    bar_svg = pts([(x / SS, y / SS) for x, y in bar])
    svg = f"""<svg xmlns="http://www.w3.org/2000/svg" width="{S}" height="{S}" viewBox="0 0 {S} {S}">
  <title>Engstrom</title>
  <defs>
    <linearGradient id="night" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="rgb{NIGHT_TOP}"/><stop offset="1" stop-color="rgb{NIGHT_BOTTOM}"/>
    </linearGradient>
    <linearGradient id="streak" gradientUnits="userSpaceOnUse" x1="0" y1="0" x2="{S}" y2="0">{stops}</linearGradient>
    <linearGradient id="chrome" gradientUnits="userSpaceOnUse" x1="0" y1="{chrome_top:.1f}" x2="0" y2="{chrome_bottom:.1f}">
      <stop offset="0" stop-color="rgb{CHROME_TOP}"/><stop offset="1" stop-color="rgb{CHROME_BOTTOM}"/>
    </linearGradient>
    <clipPath id="tile"><rect width="{S}" height="{S}" rx="96"/></clipPath>
    <filter id="blur" x="-20%" y="-20%" width="140%" height="140%"><feGaussianBlur stdDeviation="10"/></filter>
    <filter id="glow" x="-20%" y="-20%" width="140%" height="140%"><feGaussianBlur stdDeviation="8"/></filter>
    <mask id="slit"><rect width="{S}" height="{S}" fill="white"/><rect y="{slit_y:.1f}" width="{S}" height="12" fill="black"/></mask>
  </defs>
  <g clip-path="url(#tile)">
    <rect width="{S}" height="{S}" fill="url(#night)"/>
    {streak_svg}
    <g fill="black" opacity="0.8" transform="translate(14 14)" filter="url(#blur)">{letters}</g>
  </g>
  <g fill="rgb{CYAN}" opacity="0.7" filter="url(#glow)">{letters}</g>
  <g fill="url(#chrome)" mask="url(#slit)">{letters}</g>
  <polygon points="{bar_svg}" fill="url(#streak)"/>
</svg>
"""
    open(path_svg, "w", encoding="utf-8", newline="\n").write(svg)


# --- the PS Vita's LiveArea ------------------------------------------------------------
def palette(img):
    """The Vita takes only 8-bit palette PNGs in a VPK's sce_sys/ (a true
    colour one fails the install)."""
    return img.convert("RGB").quantize(256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)


def night(size, count, seed):
    """The night sky with light streaks, drawn at SS times `size`."""
    big = (size[0] * SS, size[1] * SS)
    img = vertical(big, NIGHT_TOP, NIGHT_BOTTOM)
    paint, mask, _ = streaks(big, count, seed, (0.06, 0.96), (0.6, 3.2))
    img.paste(paint, (0, 0), mask.point(lambda v: int(v * 0.55)))
    return img


def vita_livearea(out):
    """sce_sys/ of the Vita's VPK: the bubble (icon0.png, 128: the system
    rounds it, so the tile is square), the LiveArea's background (840 x 500,
    streaks only: the gate and the title sit on it) and the gate's picture
    (startup.png, 280 x 158: the word)."""
    contents = os.path.join(out, "livearea", "contents")
    os.makedirs(contents, exist_ok=True)
    img, _ = icon_drawing(radius=0)
    palette(img.resize((128, 128), Image.LANCZOS)).save(os.path.join(out, "icon0.png"))
    palette(night((840, 500), 40, 11).resize((840, 500), Image.LANCZOS)).save(os.path.join(contents, "bg.png"))
    gate = night((280, 158), 14, 5)
    word, (W, Hb), _ = banner_drawing()
    w = 264
    word = word.resize((w * SS, w * Hb // W * SS), Image.LANCZOS)
    gate.paste(word, ((gate.width - word.width) // 2, (gate.height - word.height) // 2))
    palette(gate.resize((280, 158), Image.LANCZOS)).save(os.path.join(contents, "startup.png"))


# --- the PS5's backgrounds ---------------------------------------------------------------
# BC7 mode 6: one pair of RGBA endpoints a 4 x 4 block (7 bits a channel and
# a shared low bit each), 16 levels between them. Enough for the night sky's
# gradients and streaks; the alpha is 255 throughout (the low bits 1).
BC7_WEIGHTS = [0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64]


def bc7_mode6(rgb):
    """BC7 blocks (bytes) of an RGB image (numpy, uint8, sides multiples of 4)."""
    import numpy as np

    h, w, _ = rgb.shape
    blocks = rgb.reshape(h // 4, 4, w // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3).astype(np.int32)
    # Endpoints: the block's darkest and brightest corner of its colour box,
    # each channel 7 bits with the low bit 1 (so the alpha can be 255).
    lo, hi = blocks.min(axis=1), blocks.max(axis=1)
    q0, q1 = np.clip((lo - 1 + 1) // 2, 0, 127), np.clip((hi - 1 + 1) // 2, 0, 127)
    e0, e1 = q0 * 2 + 1, q1 * 2 + 1
    wts = np.array(BC7_WEIGHTS, dtype=np.int32)
    out = []
    for start in range(0, len(blocks), 65536):
        sl = slice(start, start + 65536)
        pal = ((64 - wts)[None, :, None] * e0[sl, None, :] + wts[None, :, None] * e1[sl, None, :] + 32) >> 6
        dist = ((blocks[sl, :, None, :] - pal[:, None, :, :]) ** 2).sum(axis=3)
        out.append(dist.argmin(axis=2))
    idx = np.concatenate(out)
    # The first pixel's index has 3 bits: when its top bit would be set, the
    # endpoints swap and the indices turn round.
    swap = idx[:, 0] >= 8
    q0[swap], q1[swap] = q1[swap].copy(), q0[swap].copy()
    idx[swap] = 15 - idx[swap]
    data = bytearray()
    for a, b, ix in zip(q0.tolist(), q1.tolist(), idx.tolist()):
        v, pos = 1 << 6, 7  # mode 6
        for c in range(3):
            v |= a[c] << pos | b[c] << (pos + 7)
            pos += 14
        v |= 127 << pos | 127 << (pos + 7)  # alpha
        pos += 14
        v |= 1 << pos | 1 << (pos + 1)  # the endpoints' low bits
        pos += 2
        v |= ix[0] << pos
        pos += 3
        for i in ix[1:]:
            v |= i << pos
            pos += 4
        data += v.to_bytes(16, "little")
    return bytes(data)


def bc7_decode_mode6(block):
    """The 16 RGB pixels of one mode 6 block (to check the encoder)."""
    v = int.from_bytes(block, "little")
    assert v & 0x7F == 1 << 6
    f = lambda pos, n: (v >> pos) & ((1 << n) - 1)
    e = [[f(7 + c * 14 + k * 7, 7) for c in range(3)] for k in range(2)]
    p = [f(63, 1), f(64, 1)]
    e = [[x * 2 + p[k] for x in e[k]] for k in range(2)]
    idx, pos = [f(65, 3)], 68
    for _ in range(15):
        idx.append(f(pos, 4))
        pos += 4
    return [tuple(((64 - BC7_WEIGHTS[i]) * e[0][c] + BC7_WEIGHTS[i] * e[1][c] + 32) >> 6 for c in range(3)) for i in idx]


def dds_bc7(width, height, blocks):
    """A DDS file of one BC7 level: the header the PS5's homebrew titles carry
    (DX10, BC7_UNORM, a 2D texture, straight alpha)."""
    import struct

    header = struct.pack("<4s7I44x", b"DDS ", 124, 0x000A1007, height, width, width * height, 1, 1)
    header += struct.pack("<2I4s5I", 32, 0x4, b"DX10", 0, 0, 0, 0, 0)
    header += struct.pack("<5I", 0x1000, 0, 0, 0, 0)
    header += struct.pack("<5I", 98, 3, 0, 1, 1)
    return header + blocks


def ps5_backgrounds(out):
    """sce_sys/ of the PS5's title: pic0.dds (behind the title when it is
    selected on the home screen) and pic1.dds (while it starts), 3840 x 2160
    BC7. The night sky alone: the system writes the title's name over it."""
    import numpy as np

    os.makedirs(out, exist_ok=True)
    for name, seed in (("pic0", 21), ("pic1", 22)):
        img = night((1920, 1080), 60, seed).resize((3840, 2160), Image.LANCZOS)
        rgb = np.asarray(img.convert("RGB"))
        blocks = bc7_mode6(rgb)
        # Check a few blocks against the picture.
        for b in (0, 1000, 250000, len(blocks) // 16 - 1):
            by, bx = divmod(b, 3840 // 4)
            want = rgb[by * 4:by * 4 + 4, bx * 4:bx * 4 + 4].reshape(16, 3)
            got = np.array(bc7_decode_mode6(blocks[b * 16:b * 16 + 16]))
            assert np.abs(got - want).max() <= 24, (name, b)
        with open(os.path.join(out, name + ".dds"), "wb") as f:
            f.write(dds_bc7(3840, 2160, blocks))


VITA_OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "cmake", "vita", "sce_sys")


PS5_OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "cmake", "ps5", "sce_sys")


SWITCH2_OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "cmake", "switch2")


def switch2_icon(out):
    """The NRO's icon (hbmenu and the stores show it): a 256 x 256 JPEG."""
    img, _ = icon_drawing()
    img.convert("RGB").resize((256, 256), Image.LANCZOS).save(os.path.join(out, "icon.jpg"), quality=92)


ANDROID_OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "android", "app", "src", "main", "res")


def android_icons(out):
    """The launcher icon at Android's five densities (mipmap-*/ic_launcher.png)."""
    img, _ = icon_drawing()
    for density, size in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)):
        folder = os.path.join(out, "mipmap-" + density)
        os.makedirs(folder, exist_ok=True)
        img.resize((size, size), Image.LANCZOS).save(os.path.join(folder, "ic_launcher.png"))


IOS_OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "cmake", "ios")


def ios_icons(out):
    """The iOS app's icons (its Info.plist names them, CFBundleIconFiles):
    square and opaque, the system rounds them; iPhone 60 pt at 2x and 3x,
    iPad 76 pt and 83.5 pt at 2x."""
    img, _ = icon_drawing(radius=0)
    img = img.convert("RGB")
    for name, size in (("AppIcon60x60@2x", 120), ("AppIcon60x60@3x", 180), ("AppIcon76x76@2x~ipad", 152),
                       ("AppIcon83.5x83.5@2x~ipad", 167)):
        img.resize((size, size), Image.LANCZOS).save(os.path.join(out, name + ".png"))


def main():
    os.makedirs(OUT, exist_ok=True)
    banner(os.path.join(OUT, "banner.png"), os.path.join(OUT, "banner.svg"))
    icon(os.path.join(OUT, "icon.png"), os.path.join(OUT, "icon.svg"), os.path.join(OUT, "icon.ico"),
         os.path.join(OUT, "icon.icns"))
    vita_livearea(VITA_OUT)
    ps5_backgrounds(PS5_OUT)
    switch2_icon(SWITCH2_OUT)
    android_icons(ANDROID_OUT)
    ios_icons(IOS_OUT)
    print("written to", os.path.normpath(OUT), os.path.normpath(VITA_OUT), os.path.normpath(PS5_OUT),
          os.path.normpath(SWITCH2_OUT), os.path.normpath(ANDROID_OUT), "and", os.path.normpath(IOS_OUT))


if __name__ == "__main__":
    main()
