// Tests for play::touchIcon (docs/port/touch.md, "Races"): every picture
// config/touch.toml names is drawn, see-through at its corners and solid
// somewhere.

#include "play/touch_icons.h"
#include "input/touch_driving.h"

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
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
