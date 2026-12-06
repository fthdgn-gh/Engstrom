#pragma once

// Track atmosphere files (<track>_<morn|noon|eve|night>_<dry|wet>.atm):
// sky colours, fog, ambient and three directional lights, as text lines
// "Key value...". Format: docs/formats/track.md.

#include <map>
#include <string>
#include <vector>

namespace assets {

class AtmosphereFile {
public:
    // Keys are matched ignoring case. Lines starting with ';' are comments.
    // A later line wins; FogColour sets FogColourFront and FogColourBack.
    explicit AtmosphereFile(const std::string& text);

    bool has(const std::string& key) const;
    float number(const std::string& key, float fallback = 0.0f) const;
    // The key's first word as written (texture names); empty if missing.
    std::string word(const std::string& key) const;
    // A colour given as "r g b" in 0..255 (values may be negative), as 0..1.
    // A single value is used for all three channels.
    void colour(const std::string& key, float out[3]) const;
    // A direction given as "elevation azimuth" in degrees: the direction the
    // light comes from. Returns false if the key is missing.
    bool angles(const std::string& key, float& elevation, float& azimuth) const;

private:
    const std::vector<std::string>* find(const std::string& key) const;
    std::map<std::string, std::vector<std::string>> values_;
};

} // namespace assets
