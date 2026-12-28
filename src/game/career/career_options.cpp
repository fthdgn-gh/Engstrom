#include "game/career/career_options.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <cmath>
#include <cstdio>
#include <exception>

namespace game::career {

namespace {

constexpr double kLeast = 0.1, kMost = 10.0;
constexpr int64_t kLeastMoney = 5000, kMostMoney = 10000000;

int times(int amount, float factor) {
    return int(std::lround(double(amount) * double(factor)));
}

} // namespace

int CareerOptions::prize(int amount) const {
    return times(amount, prizes);
}

int CareerOptions::price(int amount) const {
    return times(amount, prices);
}

float CareerOptions::respect(assets::RespectCategory category, float change) const {
    return category == assets::RespectCategory::CarCollection ? change * respectGain : respect(change);
}

int CareerOptions::respect(int change) const {
    return int(std::lround(respect(float(change))));
}

void addCareerOptions(CareerOptions& to, const std::string& text, const std::string& source) {
    for (const auto& [name, node] : core::parseConfig(text, source)) {
        const toml::node& value = node;
        const std::string key = core::toLower(std::string(name.str()));
        if (key == "starting-money") {
            const auto v = value.value_exact<int64_t>();
            if (!v || *v < kLeastMoney || *v > kMostMoney)
                core::configError(value, source, "starting-money: expected 5000 to 10000000");
            to.startingMoney = int(*v);
            continue;
        }
        if (key == "host-pink-slips") {
            const auto on = value.value_exact<bool>();
            const auto crews = value.value_exact<std::string>();
            if (!on && (!crews || *crews != "any"))
                core::configError(value, source, "host-pink-slips: expected true, false or \"any\"");
            to.hostPinkSlips = on.value_or(true);
            to.pinkSlipsAnyCrew = crews.has_value();
            continue;
        }
        float* field = key == "prizes"         ? &to.prizes
                       : key == "prices"       ? &to.prices
                       : key == "respect-gain" ? &to.respectGain
                       : key == "respect-loss" ? &to.respectLoss
                                               : nullptr;
        if (!field) core::configError(value, source, "unknown key " + key);
        const auto v = value.value<double>();
        // Nothing lost is fine; nothing earned or paid would stop the career.
        const double least = field == &to.respectLoss ? 0.0 : kLeast;
        if (!v || !(*v >= least && *v <= kMost))
            core::configError(value, source, key + (least == 0.0 ? ": expected 0 to 10" : ": expected 0.1 to 10"));
        *field = float(*v);
    }
}

CareerOptions readCareerOptions() {
    CareerOptions read;
    const auto layers = core::GameFiles::readConfigLayers("career-options.toml");
    for (const core::GameFiles::ConfigText& layer : layers) {
        CareerOptions changed = read;
        try {
            addCareerOptions(changed, layer.text, layer.source);
            read = changed;
        } catch (const std::exception& e) {
            core::logWarning(std::string("career options: ") + e.what());
        }
    }
    if (!layers.empty()) {
        char text[160];
        std::snprintf(text, sizeof text,
                      "career options: prizes x%.2f, prices x%.2f, respect x%.2f won, x%.2f lost, $%d to start",
                      double(read.prizes), double(read.prices), double(read.respectGain), double(read.respectLoss),
                      read.startingMoney);
        core::logInfo(text);
    }
    return read;
}

} // namespace game::career
