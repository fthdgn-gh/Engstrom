// Tests for play::touchIcon and play::touchLook (docs/port/touch.md,
// "Races", "Looks"): every picture config/touch.toml names is drawn,
// see-through at its corners and solid somewhere; every key has a look in
// each style, its layers painted; the tints follow the HUD's colours and
// the N2O meter what is left.

#include "play/touch_icons.h"
#include "input/touch_driving.h"
#include "play/touch_looks.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int failures = 0;

void check(bool ok, const std::string& what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what.c_str());
    if (!ok) ++failures;
}

} // namespace

int main() {
    std::ifstream in(std::string(ENGSTROM_CONFIG_DIR) + "/touch.toml");
    std::stringstream text;
    text << in.rdbuf();
    const input::TouchSettings settings = input::parseTouchSettings(text.str(), "touch.toml");
    for (const input::TouchLayout& layout : settings.layouts) {
        for (const input::TouchKey& key : layout.keys) {
            if (key.icon.empty()) continue;
            const auto pixels = play::touchIcon(key.icon, 64);
            if (pixels.empty()) {
                check(false, layout.name + "/" + key.name + ": a picture \"" + key.icon + "\"");
                continue;
            }
            int solid = 0;
            for (size_t i = 3; i < pixels.size(); i += 4) solid += pixels[i] == 255 ? 1 : 0;
            check(pixels[3] == 0 && solid > 64 * 64 / 20,
                  layout.name + "/" + key.name + ": \"" + key.icon + "\" drawn");
        }
    }
    check(play::touchIcon("no-such-picture", 64).empty(), "an unknown picture: none");

    // Each style: every key of the first layout a look, its layers painted.
    for (play::TouchStyle style : {play::TouchStyle::Juiced, play::TouchStyle::Neon, play::TouchStyle::Tuner}) {
        const std::string name = play::touchStyleName(style);
        check(play::touchStyleNamed(name) == style, name + ": its name read back");
        bool painted = !settings.layouts.empty();
        for (const input::TouchKey& key :
             settings.layouts.empty() ? std::vector<input::TouchKey>{} : settings.layouts.front().keys) {
            const bool square = key.kind == input::TouchKey::Kind::Pad || key.round;
            const float w = square ? std::min(key.w, key.h) * play::touchPlateShare(key) : key.w;
            const play::TouchLook look = play::touchLook(style, key, int(w), int(square ? w : key.h));
            if (look.layers.empty()) painted = false;
            for (const play::TouchLayer& layer : look.layers) {
                int seen = 0;
                for (size_t i = 3; i < layer.rgba.size(); i += 4) seen += layer.rgba[i] > 0 ? 1 : 0;
                if (layer.width <= 0 || layer.rgba.size() != size_t(layer.width) * size_t(layer.height) * 4 ||
                    seen == 0) {
                    painted = false;
                    std::printf("  %s/%s: an empty layer\n", name.c_str(), key.name.c_str());
                }
            }
        }
        check(painted, name + ": every key's layers painted");
    }
    check(!play::touchStyleNamed("chrome"), "an unknown style: none");

    // The tints: the HUD's panel colour on the body, its text on the
    // picture; the meter lit as far as the N2O left.
    input::TouchKey nitro;
    nitro.icon = "nitro";
    nitro.round = true;
    play::TouchColours cyan;
    cyan.panel[0] = 53 / 255.0f, cyan.panel[1] = 206 / 255.0f, cyan.panel[2] = 220 / 255.0f;
    cyan.text[0] = cyan.text[1] = cyan.text[2] = 0.0f;
    play::TouchLayer layer;
    float rgba[4];
    layer.tint = play::TouchLayer::Tint::Body;
    play::touchTint(play::TouchStyle::Juiced, layer, nitro, false, cyan, 1.0f, rgba);
    check(rgba[2] > rgba[0] && rgba[1] > rgba[0] && rgba[0] < 0.5f, "the body: the HUD's cyan");
    layer.tint = play::TouchLayer::Tint::Text;
    play::touchTint(play::TouchStyle::Juiced, layer, nitro, false, cyan, 1.0f, rgba);
    check(rgba[0] == 0.0f && rgba[1] == 0.0f && rgba[2] == 0.0f, "the picture: the HUD's black text");
    layer.tint = play::TouchLayer::Tint::Meter;
    const auto meter = [&](int segment, float left) {
        layer.meter = segment;
        play::touchTint(play::TouchStyle::Juiced, layer, nitro, false, cyan, left, rgba);
        return rgba[3];
    };
    check(meter(2, 0.5f) == 1.0f && meter(3, 0.5f) < 1.0f && meter(3, 0.5f) > 0.0f, "half the N2O: three segments lit");
    check(meter(0, -1.0f) == 0.0f, "no nitrous: no meter");
    // A grey HUD's neon: its text colour (the stealth HUD's orange).
    play::TouchColours stealth;
    stealth.panel[0] = 41 / 255.0f, stealth.panel[1] = 42 / 255.0f, stealth.panel[2] = 37 / 255.0f;
    stealth.text[0] = 252 / 255.0f, stealth.text[1] = 159 / 255.0f, stealth.text[2] = 12 / 255.0f;
    input::TouchKey view;
    view.icon = "view";
    layer.tint = play::TouchLayer::Tint::Neon;
    play::touchTint(play::TouchStyle::Neon, layer, view, false, stealth, 1.0f, rgba);
    check(rgba[0] > rgba[1] && rgba[1] > rgba[2], "the stealth HUD's neon: orange");
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
