#include "assets/effects/light_flare.h"

#include "core/text.h"

#include <cstdlib>
#include <map>

namespace assets {

std::optional<LightFlareDesc> parseLightFlare(const std::string& properties, bool wet) {
    std::map<std::string, std::string> keys;
    core::forEachKeyValue(properties, [&](const std::string& k, const std::string& v) { keys[k] = v; });
    return parseLightFlare(keys, wet);
}

std::optional<LightFlareDesc> parseLightFlare(const std::map<std::string, std::string>& given, bool wet) {
    // Keys are matched ignoring case.
    std::map<std::string, std::string> keys;
    for (const auto& [k, v] : given) keys[core::toUpper(k)] = v;
    // A key's value; in a dry race its DRY variant wins where there is one.
    auto value = [&](const std::string& key, const std::string& dryKey) -> const std::string* {
        if (!wet && !dryKey.empty()) {
            if (auto it = keys.find(dryKey); it != keys.end()) return &it->second;
        }
        auto it = keys.find(key);
        return it == keys.end() ? nullptr : &it->second;
    };
    auto number = [&](float& out, const std::string& key, const std::string& dryKey = {}) {
        if (const std::string* v = value(key, dryKey)) out = std::strtof(v->c_str(), nullptr);
    };

    const std::string* texture = value("LIGHTFLARE", {});
    if (!texture || texture->empty()) return std::nullopt;
    LightFlareDesc d;
    d.texture = *texture;
    if (const std::string* v = value("LIGHTFLARE_REFLECTION", {})) d.reflection = *v;
    if (const std::string* v = value("LIGHTFLARE_YREFLECTION", "LIGHTFLARE_DRYYREFLECTION")) d.yReflection = *v;
    number(d.size, "LIGHTFLARE_SIZE");
    number(d.falloffMin, "LIGHTFLARE_FALLOFF_MIN");
    number(d.falloffMax, "LIGHTFLARE_FALLOFF_MAX");
    number(d.offset, "LIGHTFLARE_OFFSET");
    number(d.reflectionSize, "LIGHTFLARE_REFLECTION_SIZE");
    number(d.yReflectWidth, "LIGHTFLARE_YREFLECT_SIZE_X", "LIGHTFLARE_DRYYREFLECT_SIZE_X");
    number(d.yReflectHeight, "LIGHTFLARE_YREFLECT_SIZE_Y", "LIGHTFLARE_DRYYREFLECT_SIZE_Y");
    number(d.yReflectAlphaTop, "LIGHTFLARE_YREFLECT_ALPHA_TOP", "LIGHTFLARE_DRYYREFLECT_ALPHA_TOP");
    number(d.yReflectAlphaBottom, "LIGHTFLARE_YREFLECT_ALPHA_BOTTOM", "LIGHTFLARE_DRYYREFLECT_ALPHA_BOTTOM");
    return d;
}

} // namespace assets
