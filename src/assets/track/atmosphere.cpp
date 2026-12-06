#include "assets/track/atmosphere.h"

#include "core/text.h"

#include <cstdlib>
#include <sstream>

namespace assets {

AtmosphereFile::AtmosphereFile(const std::string& text) {
    std::istringstream lines(text);
    for (std::string line; std::getline(lines, line);) {
        std::istringstream words(line);
        std::string key;
        if (!(words >> key) || key[0] == ';' || key[0] == '[') continue;
        std::vector<std::string> values;
        for (std::string v; words >> v;) values.push_back(v);
        key = core::toLower(key);
        if (key == "fogcolour") {
            // The game's FogColour sets both fog colours (front-end scenes use it).
            values_["fogcolourfront"] = values;
            key = "fogcolourback";
        }
        values_[key] = std::move(values);
    }
}

const std::vector<std::string>* AtmosphereFile::find(const std::string& key) const {
    auto it = values_.find(core::toLower(key));
    return it == values_.end() ? nullptr : &it->second;
}

bool AtmosphereFile::has(const std::string& key) const {
    return find(key) != nullptr;
}

std::string AtmosphereFile::word(const std::string& key) const {
    const std::vector<std::string>* v = find(key);
    return v && !v->empty() ? (*v)[0] : std::string();
}

float AtmosphereFile::number(const std::string& key, float fallback) const {
    const auto* v = find(key);
    return v && !v->empty() ? std::strtof((*v)[0].c_str(), nullptr) : fallback;
}

void AtmosphereFile::colour(const std::string& key, float out[3]) const {
    const auto* v = find(key);
    if (!v || v->empty()) return;
    for (size_t i = 0; i < 3; ++i) {
        out[i] = std::strtof((*v)[i < v->size() ? i : 0].c_str(), nullptr) / 255.0f;
    }
}

bool AtmosphereFile::angles(const std::string& key, float& elevation, float& azimuth) const {
    const auto* v = find(key);
    if (!v || v->size() < 2) return false;
    elevation = std::strtof((*v)[0].c_str(), nullptr);
    azimuth = std::strtof((*v)[1].c_str(), nullptr);
    return true;
}

} // namespace assets
