#include "assets/graphics/pmd_material.h"

#include "core/text.h"

#include <cstdint>
#include <cstdlib>

namespace assets {

std::string PmdMaterial::get(const std::string& key, const std::string& fallback) const {
    auto it = properties.find(key);
    return it == properties.end() ? fallback : it->second;
}

void PmdMaterial::colour(const std::string& key, float out[3], const float fallback[3]) const {
    // "R G B" with 0-255 components separated by spaces.
    const std::string value = get(key);
    const char* p = value.c_str();
    float rgb[3];
    for (int i = 0; i < 3; ++i) {
        char* end = nullptr;
        const long v = std::strtol(p, &end, 10);
        if (end == p) {
            for (int k = 0; k < 3; ++k) out[k] = fallback[k];
            return;
        }
        rgb[i] = float(v) / 255.0f;
        p = end;
    }
    for (int i = 0; i < 3; ++i) out[i] = rgb[i];
}

PmdMaterial parsePmd(const std::vector<uint8_t>& data) {
    PmdMaterial m;
    core::forEachKeyValue(std::string(data.begin(), data.end()),
                          [&](const std::string& key, const std::string& value) { m.properties[key] = value; });
    m.program = m.get("Material Program");
    return m;
}

std::string textureBaseName(const std::string& path) {
    const size_t slash = path.find_last_of("\\/");
    std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
    const size_t dot = name.find_last_of('.');
    if (dot != std::string::npos) name.resize(dot);
    return core::toLower(name);
}

} // namespace assets
