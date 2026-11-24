#pragma once

// Particle effect definitions (scripts.dat effectsdefs_<set>.txt): text
// blocks "[BeginEffect] name ... [EndEffect]" of "KEY values" lines, ';'
// starting a comment. The game reads effectsdefs_com.txt, then
// effectsdefs_dry.txt or effectsdefs_wet.txt by the weather as a race starts;
// later definitions replace earlier ones of the same name. Unset keys keep
// the defaults [BeginEffect] sets; SAME_AS copies
// another definition's values. Format: docs/formats/effects.md,
// "Effect definitions".

#include <array>
#include <map>
#include <string>
#include <vector>

namespace assets {

struct EffectDef {
    std::string name;
    std::string baseType = "SMOKE";                       // BASE_TYPE: the class (SMOKE, RAIN, SPLASH, LEAVES, ...)
    std::string material = "smoke_tarmac";                // MATERIAL_NAME: mesh.dat mats\<name>.pmd
    int points = 50;                                      // NUM_POINTS
    int textures = 1;                                     // NUM_TEXTURES: cells in the bitmap
    std::array<float, 4> colourStart{128, 128, 128, 35};  // COLOUR_START, RGBA 0..255
    std::array<float, 4> colourEnd{128, 128, 128, 0};     // COLOUR_END
    std::array<float, 4> colourVary{10, 10, 10, 0};       // COLOUR_VARY
    float brightnessRange = 0.25f;                        // BRIGHTNESS_RANGE
    float emitInterval = 0.1f;                            // EMIT_INTERVAL, s
    float ageRange = 0.0f;                                // AGE_RANGE, 0..1
    float startSize = 20.0f;                              // START_SIZE, cm
    float growthRate = 5.0f;                              // GROWTH_RATE
    float gravity = 0.0f;                                 // GRAVITY, 0..1
    float followFrac = 0.0f;                              // FOLLOW_FRAC: share of the emitter's velocity
    float followFade = 1.0f;                              // FOLLOW_FADE
    float rotationRate = 0.3f;                            // ROTATION_RATE
    float fadeInTime = 0.2f;                              // FADEIN_TIME, s
    float initialTemp = 0.7f;                             // INITIAL_TEMP
    float coolingRate = 0.02f;                            // COOLING_RATE
    float windResistance = 0.95f;                         // WIND_RESISTANCE, 0..1
    std::array<float, 3> emitDirection{0, 1, 0};          // EMIT_DIRECTION
    float emitSpeed = 10.0f;                              // EMIT_SPEED
    float speedRange = 3.0f;                              // SPEED_RANGE
    float randomDrift = 24.0f;                            // RANDOM_DRIFT
    float triggerLevel = 0.6f;                            // TRIGGER_LEVEL
    float minAmount = 0.0f;                               // MIN_AMOUNT
    float lifetime = 0.0f;                                // LIFETIME, s
    float lodOffMul = 1.0e6f;                             // LOD_OFF_MUL (the file's comment says 1; the code sets 1e6)
    float bounciness = 0.3f;                              // BOUNCINESS
    float maxVisSize = 0.1f;                              // MAX_VIS_SIZE: share of the screen
    // Sound (docs/formats/audio-banks.md).
    std::vector<std::pair<std::string, int>> sounds;  // SOUND_EFFECT name [count of consecutive sets]
    float soundVolume = 0.5f;                         // SOUND_VOLUME
    float soundRolloff = 0.001f;                      // SOUND_ROLLOFF
    float soundMinDist = 1.0f;                        // SOUND_MINDIST
    float soundPitchMul = 1.0f;                       // SOUND_PITCHMUL (not read by the game)
    float soundTriggerLevel = 0.3f;                   // SOUND_TRIGGER_LEVEL
    float soundMinVol = 0.0f;                         // SOUND_MIN_VOL
    float soundDoppler = 0.0f;                        // SOUND_DOPPLER
    bool soundLoop = true;                            // SOUND_TRIGGER: 1 loop, 0 one shot
    // Every line as written (keys upper-cased), after SAME_AS: keys the
    // game does not know are kept for mods' effect classes.
    std::map<std::string, std::vector<std::string>> values;

    // A kept value as a number (`fallback` if the key or the index is missing).
    float number(const std::string& key, size_t index = 0, float fallback = 0.0f) const;
};

class EffectDefs {
public:
    // `detail`: the game's detail factor (8 on capable hardware, 0.5 on weak;
    // 0 leaves the files' numbers as written). Each definition is scaled by
    // it when its [EndEffect] is read: below 1 every class's NUM_POINTS x detail; from 1 SMOKE
    // NUM_POINTS x k and GROWTH_RATE / k (k = 1 + detail / 8), LEAVES
    // NUM_POINTS x 2 detail, SPARKS NUM_POINTS x detail / 2, START_SIZE /
    // (1 + 0.1 (detail - 1)), GROWTH_RATE / (1 + 0.05 (detail - 1)); then
    // NUM_POINTS at most 3000. SAME_AS copies the scaled values, which its
    // own [EndEffect] scales again, as in the game.
    explicit EffectDefs(float detail = 0.0f) : detail_(detail) {}

    // Reads one file's definitions; those with names already known replace
    // them (case-insensitive). `source` names the file in warnings.
    void add(const std::string& text, const std::string& source = {});

    // nullptr if there is none of that name.
    const EffectDef* find(const std::string& name) const;
    size_t size() const { return defs_.size(); }

private:
    float detail_ = 0.0f;
    std::map<std::string, EffectDef> defs_;  // by lower-case name
};

} // namespace assets
