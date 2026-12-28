#include "game/hud/accessibility.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <exception>

namespace game {

namespace {

Accessibility& current() {
    static Accessibility a;
    return a;
}

// "#rrggbb"
std::array<float, 3> webColour(const toml::node& value, const std::string& source) {
    const std::string s = core::toLower(value.value_or(std::string()));
    if (s.size() != 7 || s[0] != '#' || s.find_first_not_of("0123456789abcdef", 1) != std::string::npos) {
        core::configError(value, source, "expected a colour, \"#rrggbb\"");
    }
    const unsigned long rgb = std::stoul(s.substr(1), nullptr, 16);
    return {float(rgb >> 16 & 0xff) / 255.0f, float(rgb >> 8 & 0xff) / 255.0f, float(rgb & 0xff) / 255.0f};
}

} // namespace

std::array<float, 4> Accessibility::colour(Signal signal, const float own[4]) const {
    const auto& c = colours[size_t(signal)];
    return c ? std::array<float, 4>{(*c)[0], (*c)[1], (*c)[2], own[3]}
             : std::array<float, 4>{own[0], own[1], own[2], own[3]};
}

std::array<float, 4> Accessibility::colour(Signal signal, uint32_t ownArgb) const {
    const float own[4] = {float(ownArgb >> 16 & 0xff) / 255.0f, float(ownArgb >> 8 & 0xff) / 255.0f,
                          float(ownArgb & 0xff) / 255.0f, float(ownArgb >> 24) / 255.0f};
    return colour(signal, own);
}

uint32_t Accessibility::argb(Signal signal, uint32_t ownArgb) const {
    const auto& c = colours[size_t(signal)];
    if (!c) return ownArgb;
    const auto byte = [&](size_t i) { return uint32_t(std::lround((*c)[i] * 255.0f)); };
    return (ownArgb & 0xff000000u) | byte(0) << 16 | byte(1) << 8 | byte(2);
}

void addAccessibility(Accessibility& to, const std::string& text, const std::string& source) {
    for (const auto& [name, node] : core::parseConfig(text, source)) {
        const toml::node& value = node;
        const std::string key = core::toLower(std::string(name.str()));
        if (key == "hud-size" || key == "menu-text") {
            const auto v = value.value<double>();
            if (!v || !(*v >= 1.0 && *v <= 1.5)) core::configError(value, source, key + ": expected 1 to 1.5");
            (key == "hud-size" ? to.hudSize : to.menuText) = float(*v);
        } else if (key == "mark-lines") {
            const auto v = value.value_exact<bool>();
            if (!v) core::configError(value, source, "mark-lines: expected true or false");
            to.markLines = *v;
        } else if (key == "good") {
            to.colours[size_t(Signal::Good)] = webColour(value, source);
        } else if (key == "caution") {
            to.colours[size_t(Signal::Caution)] = webColour(value, source);
        } else if (key == "bad") {
            to.colours[size_t(Signal::Bad)] = webColour(value, source);
        } else {
            core::configError(value, source, "unknown key " + key);
        }
    }
}

const Accessibility& accessibility() {
    return current();
}

void readAccessibility() {
    Accessibility read;
    const auto layers = core::GameFiles::readConfigLayers("accessibility.toml");
    for (const core::GameFiles::ConfigText& layer : layers) {
        Accessibility changed = read;
        try {
            addAccessibility(changed, layer.text, layer.source);
            read = changed;
        } catch (const std::exception& e) {
            core::logWarning(std::string("accessibility: ") + e.what());
        }
    }
    if (!layers.empty()) {
        const auto shown = [&](Signal s) { return read.colours[size_t(s)] ? "changed" : "the game's"; };
        char text[160];
        std::snprintf(text, sizeof text, "accessibility: HUD x%.2f, menu text x%.2f, good %s, caution %s, bad %s",
                      double(read.hudSize), double(read.menuText), shown(Signal::Good), shown(Signal::Caution),
                      shown(Signal::Bad));
        core::logInfo(text);
    }
    current() = read;
}

} // namespace game
