#include "game/options/options.h"

#include "core/byte_reader.h"
#include "core/config_file.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <vector>

namespace game {

namespace {

// A value of the file's table at `section.key`, when it is there and of
// the right kind.
const toml::node* find(const toml::table& file, const char* section, const char* key) {
    const toml::node* s = file.get(section);
    const toml::table* t = s ? s->as_table() : nullptr;
    return t ? t->get(key) : nullptr;
}

void read(const toml::table& file, const char* section, const char* key, float& out, float lo, float hi) {
    const toml::node* n = find(file, section, key);
    if (!n) return;
    if (const auto* f = n->as_floating_point()) out = float(f->get());
    if (const auto* i = n->as_integer()) out = float(i->get());
    out = std::clamp(out, lo, hi);
}

void read(const toml::table& file, const char* section, const char* key, bool& out) {
    const toml::node* n = find(file, section, key);
    if (const auto* b = n ? n->as_boolean() : nullptr) out = b->get();
}

void read(const toml::table& file, const char* section, const char* key, int& out, int lo, int hi) {
    const toml::node* n = find(file, section, key);
    if (const auto* i = n ? n->as_integer() : nullptr) out = int(std::clamp<int64_t>(i->get(), lo, hi));
}

void read(const toml::table& file, const char* section, const char* key, std::string& out) {
    const toml::node* n = find(file, section, key);
    if (const auto* s = n ? n->as_string() : nullptr) out = s->get();
}

void read(const toml::table& file, const char* section, const char* key, std::vector<std::string>& out) {
    const toml::node* n = find(file, section, key);
    const toml::array* a = n ? n->as_array() : nullptr;
    if (!a) return;
    out.clear();
    for (const toml::node& v : *a) {
        if (const auto* s = v.as_string()) out.push_back(s->get());
    }
}

std::string quoted(const std::string& s) {
    std::string out = "\"";
    for (const char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        out += c;
    }
    return out + "\"";
}

} // namespace

Options parseOptions(const std::string& text, const std::string& source, const Options& base) {
    const toml::table file = core::parseConfig(text, source);
    Options o = base;
    read(file, "audio", "music", o.music, 0.0f, 1.0f);
    read(file, "audio", "sfx", o.sfx, 0.0f, 1.0f);
    read(file, "audio", "speech", o.speech, 0.0f, 1.0f);
    read(file, "audio", "soundtracks-off", o.soundtracksOff);
    read(file, "game", "auto-gears", o.autoGears);
    read(file, "game", "track-map", o.trackMap);
    read(file, "game", "kph", o.kph);
    read(file, "game", "driver-aids", o.driverAids);
    read(file, "game", "ai-difficulty", o.aiDifficulty, 0, 1);
    read(file, "game", "steering-sensitivity", o.steeringSensitivity, 0.0f, 1.0f);
    read(file, "graphics", "brightness", o.brightness, 0.0f, 1.0f);
    read(file, "graphics", "track-detail", o.trackDetail, 0.0f, 1.0f);
    read(file, "graphics", "shadows", o.shadows);
    read(file, "graphics", "reflections", o.reflections, 0, 3);
    read(file, "graphics", "motion-blur", o.motionBlur);
    read(file, "graphics", "light-flares", o.lightFlares);
    read(file, "graphics", "depth-of-field", o.depthOfField);
    read(file, "display", "width", o.windowWidth, 0, 16384);
    read(file, "display", "height", o.windowHeight, 0, 16384);
    read(file, "display", "fullscreen", o.fullscreen);
    read(file, "display", "widescreen", o.widescreen);
    read(file, "display", "side-glow", o.sideGlow);
    read(file, "display", "antialiasing", o.antialiasing, 0, 8);
    read(file, "touch", "keys", o.touchKeys);
    read(file, "touch", "steering", o.touchSteering);
    read(file, "touch", "style", o.touchStyle);
    read(file, "wheel", "use-wheel", o.useWheel);
    read(file, "wheel", "speed-dependent-steering", o.speedDependentSteering);
    read(file, "wheel", "multi-turn-wheel", o.multiTurnWheel);
    read(file, "wheel", "force-feedback", o.forceFeedback);
    read(file, "wheel", "force-feedback-strength", o.forceFeedbackStrength, 0.0f, 1.0f);
    read(file, "player-2", "auto-gears", o.secondAutoGears);
    read(file, "player-2", "force-feedback", o.secondForceFeedback);
    read(file, "player-2", "force-feedback-strength", o.secondForceFeedbackStrength, 0.0f, 1.0f);
    read(file, "player-2", "speed-dependent-steering", o.secondSpeedDependentSteering);
    read(file, "player-2", "steering-sensitivity", o.secondSteeringSensitivity, 0.0f, 1.0f);
    read(file, "player-2", "controls-preset", o.secondControlsPreset);
    if (const auto reverses = file["player-2"]["brake-reverses"].value<bool>()) o.secondBrakeReverses = *reverses;
    read(file, "controls", "preset", o.controlsPreset);
    if (const auto reverses = file["controls"]["brake-reverses"].value<bool>()) o.brakeReverses = *reverses;
    read(file, "game", "language", o.language);
    read(file, "game", "profile", o.profile);
    read(file, "voice", "input", o.voiceInput);
    read(file, "voice", "output", o.voiceOutput);
    read(file, "online", "domain", o.onlineDomain);
    return o;
}

std::string writeOptions(const Options& o) {
    std::ostringstream out;
    const auto yes = [](bool b) { return b ? "true" : "false"; };
    out << "# Engstrom's options (the OPTIONS pages). Volumes and sliders 0..1.\n\n";
    out << "[audio]\nmusic = " << o.music << "\nsfx = " << o.sfx << "\nspeech = " << o.speech;
    out << "\nsoundtracks-off = [";  // the SOUNDTRACKS page's unticked tracks
    for (size_t i = 0; i < o.soundtracksOff.size(); ++i) out << (i ? ", " : "") << quoted(o.soundtracksOff[i]);
    out << "]\n\n";
    out << "[game]\nauto-gears = " << yes(o.autoGears) << "\ntrack-map = " << yes(o.trackMap)
        << "\nkph = " << yes(o.kph) << "\ndriver-aids = " << yes(o.driverAids) << "\nai-difficulty = " << o.aiDifficulty
        << "  # 0 normal, 1 hard\nsteering-sensitivity = " << o.steeringSensitivity
        << "\nlanguage = " << quoted(o.language)
        << "  # config/languages.toml's id; empty: the game's own\nprofile = " << quoted(o.profile)
        << "  # the game's profile to read progress from; empty: the only one\n\n";
    out << "[graphics]\nbrightness = " << o.brightness << "\ntrack-detail = " << o.trackDetail
        << "\nshadows = " << yes(o.shadows) << "\nreflections = " << o.reflections
        << "  # 0 off, 1 low, 2 medium, 3 high\nmotion-blur = " << yes(o.motionBlur)
        << "\nlight-flares = " << yes(o.lightFlares) << "\ndepth-of-field = " << yes(o.depthOfField) << "\n\n";
    out << "[display]\nwidth = " << o.windowWidth << "\nheight = " << o.windowHeight
        << "  # 0: 1280 x 720\nfullscreen = " << yes(o.fullscreen)
        << "  # the desktop's resolution\nwidescreen = " << yes(o.widescreen)
        << "  # the game's 16:9 lenses\nside-glow = " << yes(o.sideGlow)
        << "  # wider screens: the menus' side bars glow (no: black)\nantialiasing = " << o.antialiasing
        << "  # 0 off, 2, 4 or 8 samples\n\n";
    out << "[touch]\nkeys = " << yes(o.touchKeys)
        << "  # races: the keys on screen while touch is in use\nsteering = " << quoted(o.touchSteering)
        << "  # tilt, pad or buttons\nstyle = " << quoted(o.touchStyle)
        << "  # the keys' look: juiced, neon or tuner\n\n";
    out << "[wheel]\nuse-wheel = " << yes(o.useWheel)
        << "\nspeed-dependent-steering = " << yes(o.speedDependentSteering)
        << "\nmulti-turn-wheel = " << yes(o.multiTurnWheel) << "  # a wheel turning more than once lock to lock"
        << "\nforce-feedback = " << yes(o.forceFeedback) << "\nforce-feedback-strength = " << o.forceFeedbackStrength
        << "\n\n";
    out << "[player-2]  # split screen's second player\nauto-gears = " << yes(o.secondAutoGears)
        << "\nforce-feedback = " << yes(o.secondForceFeedback)
        << "  # their pad's rumble\nforce-feedback-strength = " << o.secondForceFeedbackStrength
        << "\nspeed-dependent-steering = " << yes(o.secondSpeedDependentSteering)
        << "\nsteering-sensitivity = " << o.secondSteeringSensitivity
        << "\ncontrols-preset = " << quoted(o.secondControlsPreset) << "  # their CONTROLS page's\n";
    if (o.secondBrakeReverses) out << "brake-reverses = " << yes(*o.secondBrakeReverses) << "\n";
    out << "\n";
    out << "[controls]\npreset = " << quoted(o.controlsPreset) << "  # the CONTROLS page's\n";
    if (o.brakeReverses) out << "brake-reverses = " << yes(*o.brakeReverses) << "  # HOLD BRAKE TO REVERSE\n";
    out << "\n";
    out << "[voice]\ninput = " << quoted(o.voiceInput) << "\noutput = " << quoted(o.voiceOutput) << "\n\n";
    out << "[online]\ndomain = " << quoted(o.onlineDomain)
        << "  # the GameSpy-protocol servers' domain; empty: none set\n";
    return out.str();
}

bool applyGameGraphics(const std::string& data, Options& o) {
    // 0x4c bytes: 0x10000, a checksum (the sum of the next seven dwords),
    // shadows (1 no, 2 yes), reflections (0..3), track detail (float),
    // motion blur, glow, depth of field (0/1), brightness (float), zeros.
    constexpr size_t kSize = 0x4c;
    if (data.size() != kSize) return false;
    uint32_t d[kSize / 4];
    std::memcpy(d, data.data(), kSize);
    uint32_t sum = 0;
    for (int i = 2; i <= 8; ++i) sum += d[i];
    if (d[0] != 0x10000 || d[1] != sum) return false;
    float detail = 0, brightness = 0;
    std::memcpy(&detail, &d[4], 4);
    std::memcpy(&brightness, &d[8], 4);
    o.shadows = d[2] == 2;
    o.reflections = int(std::min<uint32_t>(d[3], 3));
    o.trackDetail = std::clamp(detail, 0.0f, 1.0f);
    o.motionBlur = d[5] != 0;
    o.lightFlares = d[6] != 0;
    o.depthOfField = d[7] != 0;
    o.brightness = std::clamp(brightness, 0.0f, 1.0f);
    return true;
}

bool applyGameSettings(const std::vector<uint8_t>& d, Options& o) {
    // The section's fields at their offsets (docs/formats/saves.md): 32-bit
    // floats and integers, little-endian; 64-byte device names.
    constexpr size_t kSize = 0x30d;
    if (d.size() < kSize) return false;
    const auto f32 = [&](size_t at) {
        float v;
        std::memcpy(&v, d.data() + at, 4);
        return v;
    };
    const auto i32 = [&](size_t at) {
        int32_t v;
        std::memcpy(&v, d.data() + at, 4);
        return v;
    };
    const auto text = [&](size_t at, size_t size) {
        const char* p = reinterpret_cast<const char*>(d.data() + at);
        return core::fixedText(p, size);
    };
    const auto volume = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
    o.music = volume(f32(0x000));
    o.sfx = volume(f32(0x004));
    o.speech = volume(f32(0x008));
    o.useWheel = i32(0x024) != 0;
    o.trackMap = i32(0x028) != 0;
    o.driverAids = i32(0x02c) != 0;
    o.autoGears = i32(0x030) != 0;
    o.secondAutoGears = i32(0x034) != 0;
    o.kph = i32(0x040) == 0;  // UNITS: 0 KPH
    o.forceFeedback = i32(0x21d) != 0;
    o.secondForceFeedback = i32(0x221) != 0;
    o.speedDependentSteering = i32(0x225) == 0;  // 0 ticked
    o.secondSpeedDependentSteering = i32(0x229) == 0;
    o.forceFeedbackStrength = volume(f32(0x22d));
    o.secondForceFeedbackStrength = volume(f32(0x231));
    o.steeringSensitivity = volume(f32(0x23d));
    o.secondSteeringSensitivity = volume(f32(0x241));
    o.aiDifficulty = i32(0x289) != 0 ? 1 : 0;
    const std::string in = text(0x28d, 0x40), out = text(0x2cd, 0x40);
    if (!in.empty()) o.voiceInput = in;
    if (!out.empty()) o.voiceOutput = out;
    return true;
}

bool storeGameSettings(const Options& o, std::vector<uint8_t>& d) {
    // The fields applyGameSettings reads, where it reads them.
    constexpr size_t kSize = 0x30d;
    if (d.size() < kSize) return false;
    const auto i32 = [&](size_t at, int32_t v) { std::memcpy(d.data() + at, &v, 4); };
    const auto f32 = [&](size_t at, float v) { std::memcpy(d.data() + at, &v, 4); };
    const auto text = [&](size_t at, size_t size, const std::string& v) {
        if (core::fixedText(reinterpret_cast<const char*>(d.data() + at), size) == v) return;
        std::fill(d.begin() + std::ptrdiff_t(at), d.begin() + std::ptrdiff_t(at + size), uint8_t(0));
        std::memcpy(d.data() + at, v.data(), std::min(v.size(), size - 1));
    };
    f32(0x000, o.music);
    f32(0x004, o.sfx);
    f32(0x008, o.speech);
    i32(0x024, o.useWheel ? 1 : 0);
    i32(0x028, o.trackMap ? 1 : 0);
    i32(0x02c, o.driverAids ? 1 : 0);
    i32(0x030, o.autoGears ? 1 : 0);
    i32(0x034, o.secondAutoGears ? 1 : 0);
    i32(0x040, o.kph ? 0 : 1);
    i32(0x21d, o.forceFeedback ? 1 : 0);
    i32(0x221, o.secondForceFeedback ? 1 : 0);
    i32(0x225, o.speedDependentSteering ? 0 : 1);
    i32(0x229, o.secondSpeedDependentSteering ? 0 : 1);
    f32(0x22d, o.forceFeedbackStrength);
    f32(0x231, o.secondForceFeedbackStrength);
    f32(0x23d, o.steeringSensitivity);
    f32(0x241, o.secondSteeringSensitivity);
    i32(0x289, o.aiDifficulty != 0 ? 1 : 0);
    text(0x28d, 0x40, o.voiceInput);
    text(0x2cd, 0x40, o.voiceOutput);
    return true;
}

} // namespace game
