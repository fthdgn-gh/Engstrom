#include "assets/effects/effect_defs.h"

#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace assets {

namespace {

// "20.0f" and "0," read as numbers, as atof does.
float toNumber(const std::string& s) {
    return float(std::atof(s.c_str()));
}

// A line's words: split on blanks and commas, the comment (';') cut off.
std::vector<std::string> words(const std::string& line) {
    std::string text = line.substr(0, line.find(';'));
    for (char& c : text) {
        if (c == ',' || c == '\t' || c == '\r') c = ' ';
    }
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

void setColour(std::array<float, 4>& colour, const std::vector<std::string>& v) {
    for (size_t i = 0; i < 4 && i < v.size(); ++i) colour[i] = toNumber(v[i]);
}

// One key on a definition; keys the game does not know are left alone.
void apply(EffectDef& d, const std::string& key, const std::vector<std::string>& v) {
    const auto n = [&](size_t i = 0) { return i < v.size() ? toNumber(v[i]) : 0.0f; };
    if (key == "BASE_TYPE")
        d.baseType = v.empty() ? std::string() : core::toUpper(v[0]);
    else if (key == "MATERIAL_NAME")
        d.material = v.empty() ? std::string() : v[0];
    else if (key == "NUM_POINTS")
        d.points = int(n());
    else if (key == "NUM_POINTS_PS2") {
    }  // PlayStation 2 only
    else if (key == "NUM_TEXTURES")
        d.textures = int(n());
    else if (key == "COLOUR_START")
        setColour(d.colourStart, v);
    else if (key == "COLOUR_END")
        setColour(d.colourEnd, v);
    else if (key == "COLOUR_VARY")
        setColour(d.colourVary, v);
    else if (key == "BRIGHTNESS_RANGE")
        d.brightnessRange = n();
    else if (key == "EMIT_INTERVAL")
        d.emitInterval = n();
    else if (key == "AGE_RANGE")
        d.ageRange = n();
    else if (key == "START_SIZE")
        d.startSize = n();
    else if (key == "GROWTH_RATE")
        d.growthRate = n();
    else if (key == "GRAVITY")
        d.gravity = n();
    else if (key == "FOLLOW_FRAC")
        d.followFrac = n();
    else if (key == "FOLLOW_FADE")
        d.followFade = n();
    else if (key == "ROTATION_RATE")
        d.rotationRate = n();
    else if (key == "FADEIN_TIME")
        d.fadeInTime = n();
    else if (key == "INITIAL_TEMP")
        d.initialTemp = n();
    else if (key == "COOLING_RATE")
        d.coolingRate = n();
    else if (key == "WIND_RESISTANCE")
        d.windResistance = n();
    else if (key == "EMIT_DIRECTION")
        d.emitDirection = {n(0), n(1), n(2)};
    else if (key == "EMIT_SPEED")
        d.emitSpeed = n();
    else if (key == "SPEED_RANGE")
        d.speedRange = n();
    else if (key == "RANDOM_DRIFT")
        d.randomDrift = n();
    else if (key == "TRIGGER_LEVEL")
        d.triggerLevel = n();
    else if (key == "MIN_AMOUNT")
        d.minAmount = n();
    else if (key == "LIFETIME")
        d.lifetime = n();
    else if (key == "LOD_OFF_MUL")
        d.lodOffMul = n();
    else if (key == "BOUNCINESS")
        d.bounciness = n();
    else if (key == "MAX_VIS_SIZE")
        d.maxVisSize = n();
    else if (key == "SOUND_EFFECT") {
        if (!v.empty()) d.sounds.push_back({v[0], v.size() > 1 ? std::max(1, int(n(1))) : 1});
    } else if (key == "NO_SOUND_EFFECT")
        d.sounds.clear();
    else if (key == "SOUND_VOLUME")
        d.soundVolume = n();
    else if (key == "SOUND_ROLLOFF")
        d.soundRolloff = n();
    else if (key == "SOUND_MINDIST")
        d.soundMinDist = n();
    else if (key == "SOUND_PITCHMUL")
        d.soundPitchMul = n();
    else if (key == "SOUND_TRIGGER_LEVEL")
        d.soundTriggerLevel = n();
    else if (key == "SOUND_MIN_VOL")
        d.soundMinVol = n();
    else if (key == "SOUND_DOPPLER")
        d.soundDoppler = n();
    else if (key == "SOUND_TRIGGER")
        d.soundLoop = n() != 0.0f;
}

} // namespace

float EffectDef::number(const std::string& key, size_t index, float fallback) const {
    auto it = values.find(key);
    if (it == values.end() || index >= it->second.size()) return fallback;
    return toNumber(it->second[index]);
}

namespace {

void scaleForDetail(EffectDef& d, float detail) {
    if (detail == 0.0f) return;
    if (detail < 1.0f) {
        d.points = int(float(d.points) * detail);
    } else if (d.baseType == "SMOKE") {
        const float k = 1.0f + 0.125f * detail;
        d.points = int(float(d.points) * k);
        d.growthRate = d.growthRate / k;
    } else if (d.baseType == "LEAVES") {
        d.points = int(float(d.points) * (detail + detail));
    } else if (d.baseType == "SPARKS") {
        d.points = int(float(d.points) * detail * 0.5f);
        d.startSize /= 1.0f + 0.1f * (detail - 1.0f);
        d.growthRate /= 1.0f + 0.05f * (detail - 1.0f);
    }
    d.points = std::min(d.points, 3000);  // the game's cap
}

} // namespace

void EffectDefs::add(const std::string& text, const std::string& source) {
    std::istringstream in(text);
    EffectDef current;
    bool open = false;
    int lineNumber = 0;
    for (std::string line; std::getline(in, line);) {
        ++lineNumber;
        std::vector<std::string> w = words(line);
        if (w.empty()) continue;
        const std::string key = core::toUpper(w[0]);
        w.erase(w.begin());
        if (key == "[BEGINEFFECT]") {
            current = EffectDef{};
            current.name = w.empty() ? std::string() : w[0];
            open = true;
        } else if (key == "[ENDEFFECT]") {
            if (open && !current.name.empty()) {
                scaleForDetail(current, detail_);
                defs_[core::toLower(current.name)] = current;
            }
            open = false;
        } else if (!open) {
            continue;
        } else if (key == "SAME_AS") {
            // Copies everything but the name.
            const EffectDef* other = w.empty() ? nullptr : find(w[0]);
            if (other) {
                const std::string name = current.name;
                current = *other;
                current.name = name;
            } else {
                core::logWarning(source + ":" + std::to_string(lineNumber) + ": SAME_AS of unknown effect");
            }
        } else {
            // Every key is kept in `values`; those the game does not know
            // (it ignores them) are there for mods' effect classes.
            current.values[key] = w;
            apply(current, key, w);
        }
    }
}

const EffectDef* EffectDefs::find(const std::string& name) const {
    auto it = defs_.find(core::toLower(name));
    return it == defs_.end() ? nullptr : &it->second;
}

} // namespace assets
