#include "play/touch_looks.h"

#include "play/touch_icons.h"
#include "play/touch_shapes.h"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace play {

namespace {

using namespace touch_shapes;

struct Rgb {
    float r = 1, g = 1, b = 1;
};

constexpr Rgb hex(uint32_t c) {
    return {float((c >> 16) & 255) / 255.0f, float((c >> 8) & 255) / 255.0f, float(c & 255) / 255.0f};
}

constexpr Rgb kWhite{1, 1, 1};

Rgb mix(Rgb a, Rgb b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

// The pixels' bounds a paint looks at (the rest left as it is).
struct Bounds {
    float x0 = -1e9f, y0 = -1e9f, x1 = 1e9f, y1 = 1e9f;
};

// Pixels painted over each other (colours premultiplied), then a layer.
class Canvas {
public:
    Canvas(int width, int height) : w_(width), h_(height), px_(size_t(width) * size_t(height) * 4, 0.0f) {}

    // `shape` filled (smooth edged) with `colour(x, y)` at `alpha`.
    template <class Colour>
    void fill(const Shape& shape, Colour colour, float alpha = 1.0f, Bounds b = {}) {
        each(b, [&](int x, int y, P p) {
            const float cover = std::clamp(0.5f - shape(p), 0.0f, 1.0f) * alpha;
            if (cover > 0.0f) over(x, y, colour(p.x, p.y), cover);
        });
    }
    void fill(const Shape& shape, Rgb colour, float alpha = 1.0f, Bounds b = {}) {
        fill(shape, [colour](float, float) { return colour; }, alpha, b);
    }
    // A soft white glow round `shape`, fading over `radius` pixels.
    void glow(const Shape& shape, float radius, float alpha = 1.0f, Bounds b = {}) {
        each(b, [&](int x, int y, P p) {
            const float d = std::max(shape(p), 0.0f);
            const float a = alpha * std::exp(-d / radius) * std::clamp(1.0f - d / (radius * 4.0f), 0.0f, 1.0f);
            if (a > 0.002f) over(x, y, kWhite, a);
        });
    }

    TouchLayer layer(TouchLayer::Tint tint, TouchLayer::When when = TouchLayer::When::Always,
                     float alpha = 1.0f) const {
        TouchLayer l;
        l.tint = tint;
        l.when = when;
        l.alpha = alpha;
        l.width = w_;
        l.height = h_;
        l.rgba.resize(size_t(w_) * size_t(h_) * 4);
        for (size_t i = 0; i < size_t(w_) * size_t(h_); ++i) {
            const float a = px_[i * 4 + 3];
            for (int c = 0; c < 3; ++c) {
                const float v = a > 0.0f ? px_[i * 4 + size_t(c)] / a : 0.0f;
                l.rgba[i * 4 + size_t(c)] = uint8_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f));
            }
            l.rgba[i * 4 + 3] = uint8_t(std::lround(std::clamp(a, 0.0f, 1.0f) * 255.0f));
        }
        return l;
    }

    int width() const { return w_; }
    int height() const { return h_; }

private:
    template <class F>
    void each(Bounds b, F f) {
        const int x0 = std::max(0, int(std::floor(b.x0))), y0 = std::max(0, int(std::floor(b.y0)));
        const int x1 = std::min(w_, int(std::ceil(b.x1))), y1 = std::min(h_, int(std::ceil(b.y1)));
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) f(x, y, P{float(x) + 0.5f, float(y) + 0.5f});
        }
    }
    void over(int x, int y, Rgb c, float a) {
        float* p = &px_[(size_t(y) * size_t(w_) + size_t(x)) * 4];
        p[0] = c.r * a + p[0] * (1.0f - a);
        p[1] = c.g * a + p[1] * (1.0f - a);
        p[2] = c.b * a + p[2] * (1.0f - a);
        p[3] = a + p[3] * (1.0f - a);
    }

    int w_, h_;
    std::vector<float> px_;
};

// --- shapes in pixels ------------------------------------------------------------------

// The band `width` wide just inside `s`'s edge.
Shape stroke(Shape s, float width) {
    return [=](P p) {
        const float d = s(p);
        return std::max(d, -(d + width));
    };
}

Shape grow(Shape s, float by) {
    return [=](P p) { return s(p) - by; };
}

Shape moved(Shape s, float dx, float dy) {
    return [=](P p) { return s({p.x - dx, p.y - dy}); };
}

// A picture (a unit square's shape) `size` pixels square, centred at c.
Shape placed(const Shape& icon, P c, float size) {
    return [=](P p) { return icon({(p.x - c.x) / size + 0.5f, (p.y - c.y) / size + 0.5f}) * size; };
}

Bounds around(P c, float half) {
    return {c.x - half, c.y - half, c.x + half, c.y + half};
}

// A rectangle's corners in, rounded by `r`.
Shape roundRect(float x0, float y0, float x1, float y1, float r) {
    return box({(x0 + x1) * 0.5f, (y0 + y1) * 0.5f}, {(x1 - x0) * 0.5f, (y1 - y0) * 0.5f}, r);
}

// A polygon whose corners are rounded by `r` (its corners `r` in first).
Shape roundPolygon(std::vector<P> v, float r) {
    P mid{0, 0};
    for (const P& p : v) mid = {mid.x + p.x / float(v.size()), mid.y + p.y / float(v.size())};
    for (P& p : v) {
        const float dx = mid.x - p.x, dy = mid.y - p.y, l = length(dx, dy);
        if (l > 0.0f) p = {p.x + dx / l * r * 1.2f, p.y + dy / l * r * 1.2f};
    }
    return polygon(v, r);
}

// The slanted panel of the game's HUD (its readouts' boxes): its top
// leaning right, as italic letters do, kSlant a pixel up.
constexpr float kSlant = 0.25f;

Shape slanted(float x0, float y0, float x1, float y1, float r) {
    const float lean = (y1 - y0) * kSlant;
    return roundPolygon({{x0 + lean, y0}, {x1, y0}, {x1 - lean, y1}, {x0, y1}}, r);
}

// The part of a ring (centre c, radius r, `width` wide) between angles a0
// and a1 (degrees, y down: -90 is up), its ends square.
Shape arc(P c, float r, float width, float a0, float a1) {
    const float mid = (a0 + a1) * 0.5f * kPi / 180.0f, half = (a1 - a0) * 0.5f * kPi / 180.0f;
    return [=](P p) {
        const float ring = std::fabs(length(p.x - c.x, p.y - c.y) - r) - width * 0.5f;
        float d = std::atan2(p.y - c.y, p.x - c.x) - mid;
        while (d > kPi) d -= 2.0f * kPi;
        while (d < -kPi) d += 2.0f * kPi;
        return std::max(ring, (std::fabs(d) - half) * r);
    };
}

// A dashed ring: `dash` pixels on, `gap` off, round it.
Shape dashedRing(P c, float r, float width, float dash, float gap) {
    return [=](P p) {
        const float ring = std::fabs(length(p.x - c.x, p.y - c.y) - r) - width * 0.5f;
        float s = (std::atan2(p.y - c.y, p.x - c.x) + kPi) * r;
        s = std::fmod(s, dash + gap);
        return std::max(ring, std::max(-s, s - dash));
    };
}

// Cubic curves (each three points after the last) sampled to a polygon
// or a line; `scale` from the points' units to pixels, `at` their origin.
std::vector<P> curve(P start, const std::vector<P>& points, float scale, P at, int steps = 8) {
    std::vector<P> out{{at.x + start.x * scale, at.y + start.y * scale}};
    P a = start;
    for (size_t i = 0; i + 2 < points.size(); i += 3) {
        const P b = points[i], c = points[i + 1], d = points[i + 2];
        for (int s = 1; s <= steps; ++s) {
            const float t = float(s) / float(steps), u = 1.0f - t;
            const float x = u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * c.x + t * t * t * d.x;
            const float y = u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * c.y + t * t * t * d.y;
            out.push_back({at.x + x * scale, at.y + y * scale});
        }
        a = d;
    }
    return out;
}

Shape polyline(const std::vector<P>& v, float r) {
    std::vector<Shape> parts;
    for (size_t i = 1; i < v.size(); ++i) parts.push_back(capsule(v[i - 1], v[i], r));
    return join(parts);
}

// --- colours -------------------------------------------------------------------------

// Brushed aluminium: light at the top left, darker to the bottom right.
Rgb metal(float x, float y, float w, float h) {
    const float t = std::clamp((x / w + y / h) * 0.5f, 0.0f, 1.0f);
    return t < 0.45f ? mix(hex(0xf4f6f9), hex(0xb3bac3), t / 0.45f)
                     : mix(hex(0xb3bac3), hex(0x5f6670), (t - 0.45f) / 0.55f);
}

// Carbon fibre's weave: diagonal stripes `unit` pixels a layout unit.
Rgb carbon(float x, float y, float unit) {
    return std::fmod((x + y) / (8.0f * unit), 1.0f) < 0.5f ? hex(0x1b1d21) : hex(0x2a2d33);
}

const Shape& iconOf(const input::TouchKey& key) {
    static const Shape none = [](P) { return 1e9f; };
    const Shape* s = touchIconShape(key.icon);
    return s ? *s : none;
}

bool small(const input::TouchKey& key) {
    return key.kind == input::TouchKey::Kind::Button && !key.round && key.h <= 60.0f;
}

// --- the looks -------------------------------------------------------------------------

using Tint = TouchLayer::Tint;
using When = TouchLayer::When;

// The picture and its shadow, centred at c, `size` pixels.
void addIcon(TouchLook& look, int w, int h, const input::TouchKey& key, P c, float size, float unit, Tint tint,
             bool shadow = true) {
    const Shape icon = placed(iconOf(key), c, size);
    const Bounds b = around(c, size * 0.6f + 4.0f * unit);
    if (shadow) {
        Canvas s(w, h);
        s.fill(moved(icon, 0.0f, 2.0f * unit), Rgb{0, 0, 0}, 0.45f, b);
        look.layers.push_back(s.layer(Tint::Fixed));
    }
    Canvas i(w, h);
    i.fill(icon, kWhite, 1.0f, b);
    look.layers.push_back(i.layer(tint));
}

// The accent key's tribal flame (the menus'): a burst as it is pressed,
// out from behind its panel's side towards the screen's middle (left of a
// key on the right, mirrored right of one on the left), fading within
// kBurst seconds, so a held GAS leaves the HUD's dials clear.
constexpr float kBurst = 0.55f;
constexpr float kFlameOut = 0.4f;  // the share of the flame out past the panel

TouchLayer flame(int plateWidth, int plateHeight, float margin, bool mirrored) {
    const float scale = float(plateHeight) / 150.0f;  // the drawing is 70 x 150
    const int w = std::max(8, int(std::lround(70.0f * scale))), h = std::max(8, plateHeight);
    Canvas c(w, h);
    const Shape body =
        polygon(curve({68, 18}, {{40, 26},  {22, 48},  {16, 78}, {30, 58}, {46, 50}, {64, 50},  {42, 60},
                                 {30, 82},  {28, 112}, {40, 94}, {52, 88}, {66, 88}, {52, 100}, {46, 118},
                                 {48, 144}, {30, 126}, {6, 106}, {2, 74},  {0, 46},  {26, 22},  {68, 18}},
                      scale, {0, 0}));
    c.fill(body, hex(0xe8331c));
    const Shape lick = polyline(curve({66, 34},
                                      {{48, 42},
                                       {36, 56},
                                       {32, 74},
                                       {42, 64},
                                       {52, 60},
                                       {64, 60},
                                       {50, 70},
                                       {42, 84},
                                       {40, 102},
                                       {48, 94},
                                       {56, 90},
                                       {64, 90}},
                                      scale, {0, 0}, 6),
                                2.5f * scale);
    c.fill(lick, hex(0xffc400));
    TouchLayer l = c.layer(Tint::Fixed, When::Down);
    l.burst = kBurst;
    const float fw = float(w) / float(plateWidth), edge = margin / float(plateWidth);
    l.rect[1] = -0.04f;
    l.rect[3] = 0.96f;
    if (mirrored) {
        // Right of the plate (its left edge a little over it), flipped.
        for (int y = 0; y < h; ++y) {
            uint8_t* row = &l.rgba[size_t(y) * size_t(w) * 4];
            for (int x = 0; x < w / 2; ++x) {
                for (int k = 0; k < 4; ++k) std::swap(row[x * 4 + k], row[(w - 1 - x) * 4 + k]);
            }
        }
        l.rect[0] = 1.0f - edge - fw * (1.0f - kFlameOut);
        l.rect[2] = l.rect[0] + fw;
    } else {
        // Left of the plate, its right edge a little over it.
        l.rect[2] = edge + fw * (1.0f - kFlameOut);
        l.rect[0] = l.rect[2] - fw;
    }
    return l;
}

TouchLook juiced(const input::TouchKey& key, int w, int h, float unit) {
    TouchLook look;
    const float W = float(w), H = float(h);
    const bool pad = key.kind == input::TouchKey::Kind::Pad;
    if (small(key)) {
        // The menus' prompt keycaps: white, a dark edge, lit when pressed.
        const float m = 4.0f * unit;
        const Shape cap = roundRect(m, m, W - m, H - m, 7.0f * unit);
        Canvas g(w, h), body(w, h), edge(w, h);
        g.glow(cap, 4.0f * unit, 0.9f);
        look.layers.push_back(g.layer(Tint::Glow, When::Down));
        const float shade = H - m - 3.5f * unit;
        body.fill(cap, [=](float, float y) { return y > shade ? hex(0xb9b9b9) : hex(0xfbfbfb); });
        look.layers.push_back(body.layer(Tint::Cap));
        edge.fill(stroke(cap, 2.0f * unit), hex(0x222222));
        look.layers.push_back(edge.layer(Tint::Fixed));
        const float size = std::min(W, H) - 2.0f * m - 12.0f * unit;
        addIcon(look, w, h, key, {W * 0.5f, H * 0.5f}, size, unit, Tint::Dark, false);
        return look;
    }
    if (key.round || pad) {
        // The map's disc: lighter towards its top, a dark ring and a light rim.
        const float m = pad ? 6.0f * unit : 9.0f * unit;
        const P c{W * 0.5f, H * 0.5f};
        const float r = std::min(W, H) * 0.5f - m;
        const Shape disc = circle(c, r);
        Canvas g(w, h), body(w, h), ring(w, h), rim(w, h);
        g.glow(disc, 6.0f * unit, 0.9f);
        look.layers.push_back(g.layer(Tint::Glow, When::Down));
        body.fill(disc, [=](float x, float y) {
            const float t = std::clamp(length(x - c.x, y - (c.y - r * 0.2f)) / (r * 1.2f), 0.0f, 1.0f);
            return mix(kWhite, Rgb{0.45f, 0.45f, 0.45f}, t);
        });
        look.layers.push_back(body.layer(Tint::Body));
        ring.fill(stroke(grow(disc, 2.0f * unit), 2.0f * unit), hex(0x0a0e3c), 0.8f);
        look.layers.push_back(ring.layer(Tint::Fixed));
        rim.fill(stroke(disc, (pad ? 4.0f : 3.0f) * unit), kWhite);
        look.layers.push_back(rim.layer(Tint::Rim));
        if (key.icon == "nitro") {
            // The HUD's N2O meter round the rim, green to red.
            constexpr uint32_t colours[kTouchMeterSegments] = {0x21d14a, 0x21d14a, 0x8be12a, 0xc9e221,
                                                               0xffc400, 0xff8a00, 0xff3b1f};
            const float step = 240.0f / float(kTouchMeterSegments);
            for (int i = 0; i < kTouchMeterSegments; ++i) {
                const float a0 = 150.0f + step * float(i) + 2.5f, a1 = 150.0f + step * float(i + 1) - 2.5f;
                Canvas s(w, h);
                s.fill(arc(c, r - 5.0f * unit, 6.0f * unit, a0, a1), hex(colours[i]));
                TouchLayer l = s.layer(Tint::Meter);
                l.meter = i;
                look.layers.push_back(std::move(l));
            }
        }
        const float size = r * 2.0f * (pad ? 0.66f : 0.5f);
        addIcon(look, w, h, key, c, size, unit, Tint::Text);
        if (pad) {
            // The wheel's top stripe.
            Canvas s(w, h);
            s.fill(arc(c, 0.36f * size, 0.13f * size, -99.0f, -81.0f), hex(0xffc400));
            look.layers.push_back(s.layer(Tint::Fixed));
        }
        return look;
    }
    // The readouts' slanted panel, lighter at its top.
    const float m = 9.0f * unit;
    const Shape panel = slanted(m, m, W - m, H - m, 8.0f * unit);
    Canvas g(w, h), body(w, h), line(w, h), rim(w, h);
    g.glow(panel, 6.0f * unit, 0.9f);
    look.layers.push_back(g.layer(Tint::Glow, When::Down));
    body.fill(panel, [=](float, float y) {
        const float t = std::clamp((y - m) / (H - 2.0f * m), 0.0f, 1.0f);
        return mix(kWhite, Rgb{0.47f, 0.47f, 0.47f}, t);
    });
    look.layers.push_back(body.layer(Tint::Body));
    line.fill(stroke(grow(panel, -3.0f * unit), 1.5f * unit), kWhite, 0.18f);
    look.layers.push_back(line.layer(Tint::Fixed));
    rim.fill(stroke(panel, 3.0f * unit), kWhite);
    look.layers.push_back(rim.layer(Tint::Rim));
    // A tall key carries its label under the picture.
    look.label = key.h >= 100.0f &&
                 std::any_of(key.label.begin(), key.label.end(), [](char c) { return std::isalpha(uint8_t(c)) != 0; });
    // The label leans with the panel, on its slanted middle line.
    look.labelSlant = kSlant;
    look.labelX = 0.5f + kSlant * (H * 0.5f - H * look.labelY) / W;
    const float inner = std::min(W, H) - 2.0f * m;
    const float size = look.label ? std::min(inner * 0.5f, (H - 2.0f * m) * 0.48f) : inner * 0.55f;
    addIcon(look, w, h, key, {W * 0.5f, look.label ? H * 0.43f : H * 0.5f}, size, unit, Tint::Text);
    // (Under the panel: drawn first.)
    if (key.accent)
        look.layers.insert(look.layers.begin(), flame(w, h, m, key.anchor == input::TouchKey::Anchor::Left));
    return look;
}

TouchLook neon(const input::TouchKey& key, int w, int h, float unit) {
    TouchLook look;
    const float W = float(w), H = float(h);
    const bool pad = key.kind == input::TouchKey::Kind::Pad;
    const float m = (small(key) ? 4.0f : 9.0f) * unit;
    const P c{W * 0.5f, H * 0.5f};
    Shape plate;
    if (key.round || pad) {
        plate = circle(c, std::min(W, H) * 0.5f - m);
    } else {
        plate = roundRect(m, m, W - m, H - m, (small(key) ? 12.0f : 16.0f) * unit);
    }
    Canvas g(w, h), body(w, h), lit(w, h), rim(w, h);
    g.glow(plate, 7.0f * unit, 0.6f);
    look.layers.push_back(g.layer(Tint::Neon, When::Down));
    // Smoked glass; lit in the key's colour while pressed.
    body.fill(plate, hex(0x080614), 0.55f);
    look.layers.push_back(body.layer(Tint::Fixed));
    lit.fill(plate, kWhite, 0.18f);
    look.layers.push_back(lit.layer(Tint::Neon, When::Down));
    if (pad) {
        rim.fill(dashedRing(c, std::min(W, H) * 0.5f - m - unit, 2.0f * unit, 9.0f * unit, 6.0f * unit), kWhite);
        look.layers.push_back(rim.layer(Tint::Neon, When::Always, 0.55f));
    } else {
        rim.fill(stroke(plate, 2.0f * unit), kWhite);
        look.layers.push_back(rim.layer(Tint::NeonRim));
    }
    // The neon tube: its glow, then its light.
    const float inner = std::min(W, H) - 2.0f * m;
    const float size = inner * (pad ? 0.6f : small(key) ? 0.62f : 0.52f);
    const Shape icon = placed(iconOf(key), c, size);
    const Bounds b = around(c, size * 0.6f + 14.0f * unit);
    Canvas tube(w, h), light(w, h);
    tube.glow(icon, 4.0f * unit, 0.85f, b);
    look.layers.push_back(tube.layer(Tint::Neon));
    light.fill(icon, kWhite, 1.0f, b);
    look.layers.push_back(light.layer(Tint::NeonCore));
    return look;
}

TouchLook tuner(const input::TouchKey& key, int w, int h, float unit) {
    TouchLook look;
    look.pressedScale = 0.95f;
    const float W = float(w), H = float(h);
    const P c{W * 0.5f, H * 0.5f};
    const float m = (small(key) ? 4.0f : 8.0f) * unit;
    const Rgb light = hex(0xe6e9ee);
    const auto glowOf = [&](const Shape& s) {
        Canvas g(w, h);
        g.glow(s, 6.0f * unit, 0.85f);
        look.layers.push_back(g.layer(Tint::Accent, When::Down));
    };
    const auto metalFill = [&](float x, float y) { return metal(x, y, W, H); };
    if (key.kind == input::TouchKey::Kind::Pad) {
        // A suede wheel, its top stripe in the HUD's colour, alloy spokes.
        const float r = std::min(W, H) * 0.5f - m;
        Canvas rim(w, h), stripe(w, h), spokes(w, h);
        rim.fill(ring(c, r - 6.0f * unit, 12.0f * unit), hex(0x1d1f23));
        rim.fill(stroke(circle(c, r), 1.5f * unit), kWhite, 0.12f);
        look.layers.push_back(rim.layer(Tint::Fixed));
        stripe.fill(arc(c, r - 6.0f * unit, 12.0f * unit, -98.0f, -82.0f), kWhite);
        look.layers.push_back(stripe.layer(Tint::Accent));
        const float s = 3.5f * unit;
        spokes.fill(join({capsule({c.x - r + 10.0f * unit, c.y + 2.0f * unit}, {c.x - r * 0.28f, c.y + r * 0.12f}, s),
                          capsule({c.x + r - 10.0f * unit, c.y + 2.0f * unit}, {c.x + r * 0.28f, c.y + r * 0.12f}, s),
                          capsule({c.x - r * 0.12f, c.y + r * 0.3f}, {c.x - r * 0.08f, c.y + r - 10.0f * unit}, s),
                          capsule({c.x + r * 0.12f, c.y + r * 0.3f}, {c.x + r * 0.08f, c.y + r - 10.0f * unit}, s)}),
                    hex(0x8c939d));
        spokes.fill(circle({c.x, c.y + r * 0.08f}, r * 0.3f), hex(0x2a2d33));
        spokes.fill(stroke(circle({c.x, c.y + r * 0.08f}, r * 0.3f), 3.0f * unit), hex(0x9aa1ab));
        look.layers.push_back(spokes.layer(Tint::Fixed));
        return look;
    }
    if (key.icon == "gas" && !key.round) {
        // The tall drilled pedal, its edge anodised.
        const Shape pedal = roundPolygon(
            {{m + (W - 2 * m) * 0.16f, m}, {W - m - (W - 2 * m) * 0.16f, m}, {W - m, H - m}, {m, H - m}}, 6.0f * unit);
        glowOf(pedal);
        Canvas plate(w, h), edge(w, h);
        plate.fill(pedal, metalFill);
        const float hole = std::min(W, H) * 0.055f;
        for (int row = 0; row < 4; ++row) {
            const float y = m + (H - 2 * m) * (0.16f + 0.2f * float(row));
            const float spread = (W - 2 * m) * (0.17f + 0.012f * float(row));
            for (int col = -1; col <= 1; ++col) plate.fill(circle({c.x + spread * float(col), y}, hole), hex(0x2a2d33));
        }
        plate.fill(capsule({m + (W - 2 * m) * 0.2f, m + 4 * unit}, {m + 6 * unit, H - m - 8 * unit}, 1.2f * unit),
                   kWhite, 0.6f);
        look.layers.push_back(plate.layer(Tint::Fixed));
        edge.fill(stroke(pedal, 2.5f * unit), kWhite);
        look.layers.push_back(edge.layer(Tint::Accent));
        return look;
    }
    if (key.icon == "brake" && !key.round) {
        // The wide pedal with its rubber strips.
        const Shape pedal = roundRect(m, m, W - m, H - m, 10.0f * unit);
        glowOf(pedal);
        Canvas plate(w, h);
        plate.fill(pedal, metalFill);
        plate.fill(stroke(pedal, 1.0f * unit), hex(0x3b4048));
        for (float f : {0.3f, 0.5f, 0.7f}) {
            const float y = m + (H - 2 * m) * f;
            plate.fill(capsule({m + (W - 2 * m) * 0.15f, y}, {W - m - (W - 2 * m) * 0.15f, y}, 5.0f * unit),
                       hex(0x1d1f23));
        }
        plate.fill(circle({m + 6 * unit, c.y}, 2.0f * unit), hex(0x3b4048));
        plate.fill(circle({W - m - 6 * unit, c.y}, 2.0f * unit), hex(0x3b4048));
        plate.fill(capsule({m + 8 * unit, m + 4 * unit}, {m + (W - 2 * m) * 0.4f, m + 4 * unit}, 1.2f * unit), kWhite,
                   0.7f);
        look.layers.push_back(plate.layer(Tint::Fixed));
        return look;
    }
    if ((key.icon == "gear-up" || key.icon == "gear-down") && !key.round) {
        // An alloy shift paddle: the up one wider below, the down one above.
        const bool up = key.icon == "gear-up";
        const float in = (W - 2 * m) * 0.08f;
        const Shape paddle = up ? roundPolygon({{m + in, m}, {W - m - in, m}, {W - m, H - m}, {m, H - m}}, 8.0f * unit)
                                : roundPolygon({{m, m}, {W - m, m}, {W - m - in, H - m}, {m + in, H - m}}, 8.0f * unit);
        glowOf(paddle);
        Canvas plate(w, h);
        plate.fill(paddle, metalFill);
        plate.fill(stroke(paddle, 1.0f * unit), hex(0x3b4048));
        look.layers.push_back(plate.layer(Tint::Fixed));
        const float size = std::min(W, H) - 2.0f * m - 18.0f * unit;
        addIcon(look, w, h, key, c, size, unit, up ? Tint::Accent : Tint::Fixed, false);
        if (!up) {  // the down arrow in dark grey
            TouchLayer& l = look.layers.back();
            for (size_t i = 0; i + 3 < l.rgba.size(); i += 4) l.rgba[i] = l.rgba[i + 1] = l.rgba[i + 2] = 0x3b;
        }
        return look;
    }
    // A carbon button: round with an anodised rim, or a keycap or plate.
    Shape plate;
    float rimWidth = 4.0f * unit;
    if (key.round) {
        plate = circle(c, std::min(W, H) * 0.5f - m);
        rimWidth = 5.0f * unit;
    } else {
        plate = roundRect(m, m, W - m, H - m, (small(key) ? 10.0f : 14.0f) * unit);
        if (small(key)) rimWidth = 3.0f * unit;
    }
    glowOf(plate);
    Canvas body(w, h), rim(w, h);
    body.fill(stroke(grow(plate, 2.0f * unit), 2.0f * unit), hex(0x0b0c0e), 0.8f);
    body.fill(plate, [unit](float x, float y) { return carbon(x, y, unit); });
    body.fill(stroke(grow(plate, -rimWidth), 1.5f * unit), kWhite, 0.12f);
    look.layers.push_back(body.layer(Tint::Fixed));
    if (small(key)) {
        rim.fill(stroke(plate, rimWidth), hex(0x9aa1ab));
        look.layers.push_back(rim.layer(Tint::Fixed));
    } else {
        rim.fill(stroke(plate, rimWidth), kWhite);
        look.layers.push_back(rim.layer(Tint::Accent));
    }
    const float inner = std::min(W, H) - 2.0f * m - 2.0f * rimWidth;
    addIcon(look, w, h, key, c, inner * (small(key) ? 0.72f : 0.56f), unit, Tint::Fixed);
    TouchLayer& l = look.layers.back();
    for (size_t i = 0; i + 3 < l.rgba.size(); i += 4) {
        l.rgba[i] = uint8_t(light.r * 255.0f), l.rgba[i + 1] = uint8_t(light.g * 255.0f),
        l.rgba[i + 2] = uint8_t(light.b * 255.0f);
    }
    return look;
}

// The HUD's colour as a light: its hue at full strength; a grey HUD's
// text colour instead (the stealth HUD's orange), else white.
Rgb vivid(const TouchColours& colours) {
    const auto strong = [](const float* c, Rgb& out) {
        const float hi = std::max({c[0], c[1], c[2]}), lo = std::min({c[0], c[1], c[2]});
        if (hi < 0.05f || (hi - lo) / hi < 0.25f) return false;
        out = mix(Rgb{c[0] / hi, c[1] / hi, c[2] / hi}, kWhite, 0.15f);
        return true;
    };
    Rgb out = kWhite;
    if (strong(colours.panel, out) || strong(colours.text, out)) return out;
    return kWhite;
}

Rgb neonOf(const input::TouchKey& key, const TouchColours& colours) {
    if (key.icon == "gas") return hex(0xb8ff3c);
    if (key.icon == "brake") return hex(0xff4566);
    if (key.icon == "nitro" || key.icon == "handbrake" || key.icon == "burnout") return hex(0xff3de0);
    return vivid(colours);
}

} // namespace

std::optional<TouchStyle> touchStyleNamed(const std::string& name) {
    if (name == "juiced") return TouchStyle::Juiced;
    if (name == "neon") return TouchStyle::Neon;
    if (name == "tuner") return TouchStyle::Tuner;
    return std::nullopt;
}

const char* touchStyleName(TouchStyle style) {
    switch (style) {
        case TouchStyle::Neon:
            return "neon";
        case TouchStyle::Tuner:
            return "tuner";
        case TouchStyle::Juiced:
            break;
    }
    return "juiced";
}

float touchPlateShare(const input::TouchKey& key) {
    return key.kind == input::TouchKey::Kind::Pad ? 0.7f : 1.0f;
}

TouchLook touchLook(TouchStyle style, const input::TouchKey& key, int width, int height) {
    width = std::max(width, 8);
    height = std::max(height, 8);
    // The plate's pixels a layout unit (a 540-tall screen's pixel).
    const float boxH =
        key.kind == input::TouchKey::Kind::Pad || key.round ? std::min(key.w, key.h) * touchPlateShare(key) : key.h;
    const float unit = float(height) / std::max(boxH, 1.0f);
    switch (style) {
        case TouchStyle::Neon:
            return neon(key, width, height, unit);
        case TouchStyle::Tuner:
            return tuner(key, width, height, unit);
        case TouchStyle::Juiced:
            break;
    }
    return juiced(key, width, height, unit);
}

void touchTint(TouchStyle style, const TouchLayer& layer, const input::TouchKey& key, bool pressed,
               const TouchColours& colours, float nitro, float out[4], float held) {
    const Rgb panel{colours.panel[0], colours.panel[1], colours.panel[2]};
    const Rgb text{colours.text[0], colours.text[1], colours.text[2]};
    Rgb c = kWhite;
    float a = layer.alpha;
    switch (layer.tint) {
        case Tint::Fixed:
            break;
        case Tint::Body:
            c = mix(panel, kWhite, pressed ? 0.45f : 0.18f);
            a *= pressed ? 1.0f : 0.85f;
            break;
        case Tint::Rim:
            c = mix(panel, kWhite, pressed ? 0.75f : 0.5f);
            break;
        case Tint::Glow:
            c = mix(panel, kWhite, 0.7f);
            break;
        case Tint::Text:
            c = text;
            break;
        case Tint::Dark:
            c = {0.07f, 0.07f, 0.07f};
            break;
        case Tint::Cap:
            c = pressed ? mix(panel, kWhite, 0.45f) : kWhite;
            break;
        case Tint::Accent:
            c = pressed ? mix(vivid(colours), kWhite, 0.3f) : vivid(colours);
            break;
        case Tint::Neon:
            c = neonOf(key, colours);
            break;
        case Tint::NeonCore:
            c = mix(neonOf(key, colours), kWhite, pressed ? 0.6f : 0.35f);
            break;
        case Tint::NeonRim:
            if (pressed) {
                c = neonOf(key, colours);
            } else {
                a *= 0.16f;
            }
            break;
        case Tint::Meter:
            if (nitro < 0.0f) {
                a = 0.0f;
            } else {
                a *= nitro * float(kTouchMeterSegments) > float(layer.meter) + 0.5f ? 1.0f : 0.25f;
            }
            break;
    }
    if (layer.burst > 0.0f) {
        // Full for its first quarter, then fading out.
        const float t = std::clamp((held - layer.burst * 0.25f) / (layer.burst * 0.75f), 0.0f, 1.0f);
        a *= 1.0f - t * t;
    }
    (void)style;
    out[0] = c.r, out[1] = c.g, out[2] = c.b, out[3] = a;
}

} // namespace play
