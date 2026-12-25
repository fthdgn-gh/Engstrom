#include "game/race/ghost_run.h"

#include "core/byte_reader.h"
#include "core/compress.h"
#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace game {

namespace {

constexpr uint32_t kMagic = 0x54534847;  // "GHST"
constexpr uint32_t kVersion = 1;
constexpr size_t kMaxSamples = 72000;  // an hour: more is a damaged file
constexpr size_t kSampleBytes = 4 + 12 + 18 + 2;
constexpr float kJump = 1000.0f;  // cm between samples: put back on the road, not driven (720 km/h)

void put16(std::vector<uint8_t>& out, uint16_t v) {
    out.push_back(uint8_t(v));
    out.push_back(uint8_t(v >> 8));
}
void put32(std::vector<uint8_t>& out, uint32_t v) {
    put16(out, uint16_t(v));
    put16(out, uint16_t(v >> 16));
}
void putFloat(std::vector<uint8_t>& out, float v) {
    uint32_t bits;
    std::memcpy(&bits, &v, 4);
    put32(out, bits);
}
void putUnit(std::vector<uint8_t>& out, float v) {  // -1..1 in 16 bits
    put16(out, uint16_t(int16_t(std::lround(std::clamp(v, -1.0f, 1.0f) * 32767.0f))));
}

// Little-endian values in order; past the end is a damaged file.
struct Reader {
    const std::vector<uint8_t>& data;
    size_t at = 0;
    uint32_t bits(size_t bytes) {
        if (data.size() - at < bytes) throw core::ParseError("ghost: cut short");
        uint32_t v = 0;
        for (size_t i = 0; i < bytes; ++i) v |= uint32_t(data[at + i]) << (8 * i);
        at += bytes;
        return v;
    }
    float number() {
        const uint32_t v = bits(4);
        float f;
        std::memcpy(&f, &v, 4);
        if (!std::isfinite(f)) throw core::ParseError("ghost: damaged");
        return f;
    }
    float unit() { return float(int16_t(uint16_t(bits(2)))) / 32767.0f; }
};

constexpr int kRotation[9] = {0, 1, 2, 4, 5, 6, 8, 9, 10};
constexpr int kPosition[3] = {3, 7, 11};

} // namespace

bool GhostSettings::on(const std::string& raceType) const {
    return std::find(races.begin(), races.end(), core::toLower(raceType)) != races.end();
}

void addGhostSettings(GhostSettings& settings, const std::string& text, const std::string& source) {
    for (const auto& [name, node] : core::parseConfig(text, source)) {
        const toml::node& value = node;
        const std::string key = core::toLower(std::string(name.str()));
        const auto share = [&](const toml::node& n) {
            const auto v = n.value<double>();
            if (!v || !(*v >= 0.0 && *v <= 1.0)) core::configError(n, source, key + ": expected 0 to 1");
            return float(*v);
        };
        if (key == "races") {
            settings.races = core::configList(value);
            for (std::string& race : settings.races) {
                race = core::toLower(race);
                if (race != "timedlap" && race != "perfectlap" && race != "speedsprint")
                    core::configError(value, source, "races: no ghosts in " + race);
            }
        } else if (key == "colour") {
            const toml::array* list = value.as_array();
            if (!list || list->size() != 3) core::configError(value, source, "colour: expected [red, green, blue]");
            for (size_t i = 0; i < 3; ++i) settings.colour[i] = share(*list->get(i));
        } else if (key == "opacity") {
            settings.opacity = share(value);
        } else {
            core::configError(value, source, "unknown key " + key);
        }
    }
}

GhostSettings readGhostSettings() {
    GhostSettings settings;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("ghosts.toml")) {
        GhostSettings changed = settings;
        try {
            addGhostSettings(changed, layer.text, layer.source);
            settings = changed;
        } catch (const std::exception& e) {
            core::logWarning(std::string("ghosts: ") + e.what());
        }
    }
    return settings;
}

void GhostRun::sample(float time, const core::Mat4& placement, float steer) {
    if (!samples.empty() && time < samples.back().time + kInterval - 0.001f) return;
    if (samples.size() < kMaxSamples) samples.push_back({time, placement, steer});
}

std::optional<GhostRun::Sample> GhostRun::at(float time) const {
    if (samples.empty()) return std::nullopt;
    const auto next =
        std::upper_bound(samples.begin(), samples.end(), time, [](float t, const Sample& s) { return t < s.time; });
    if (next == samples.begin()) return samples.front();
    if (next == samples.end()) return samples.back();
    const Sample &a = *(next - 1), &b = *next;
    core::Vec3 moved{b.placement.m[3] - a.placement.m[3], b.placement.m[7] - a.placement.m[7],
                     b.placement.m[11] - a.placement.m[11]};
    if (core::dot(moved, moved) > kJump * kJump) return a;
    const float t = (time - a.time) / (b.time - a.time);
    return Sample{time, core::blendPlacement(a.placement, b.placement, t), a.steer + (b.steer - a.steer) * t};
}

bool GhostRun::beats(const GhostRun& other) const {
    return completed != other.completed ? completed : score > other.score;
}

std::vector<uint8_t> GhostRun::write() const {
    std::vector<uint8_t> body;
    body.reserve(samples.size() * kSampleBytes);
    for (const Sample& s : samples) {
        putFloat(body, s.time);
        for (int i : kPosition) putFloat(body, s.placement.m[i]);
        for (int i : kRotation) putUnit(body, s.placement.m[i]);
        putUnit(body, s.steer);
    }
    std::vector<uint8_t> out;
    put32(out, kMagic);
    put32(out, kVersion);
    put32(out, completed ? 1 : 0);
    putFloat(out, score);
    put32(out, uint32_t(car.size()));
    out.insert(out.end(), car.begin(), car.end());
    put32(out, uint32_t(samples.size()));
    const std::vector<uint8_t> packed = core::deflate(body);
    out.insert(out.end(), packed.begin(), packed.end());
    return out;
}

GhostRun GhostRun::read(const std::vector<uint8_t>& file) {
    Reader in{file};
    if (in.bits(4) != kMagic) throw core::ParseError("ghost: not a ghost");
    if (const uint32_t version = in.bits(4); version != kVersion)
        throw core::ParseError("ghost: version " + std::to_string(version));
    GhostRun run;
    run.completed = in.bits(4) != 0;
    run.score = in.number();
    const size_t name = in.bits(4);
    if (name > file.size() - in.at) throw core::ParseError("ghost: cut short");
    run.car.assign(file.begin() + ptrdiff_t(in.at), file.begin() + ptrdiff_t(in.at + name));
    in.at += name;
    const size_t count = in.bits(4);
    if (count > kMaxSamples) throw core::ParseError("ghost: damaged");
    const auto body = core::inflate({file.begin() + ptrdiff_t(in.at), file.end()}, count * kSampleBytes);
    if (!body) throw core::ParseError("ghost: damaged");
    Reader samples{*body};
    for (size_t i = 0; i < count; ++i) {
        Sample s;
        s.time = samples.number();
        if (i > 0 && s.time <= run.samples.back().time) throw core::ParseError("ghost: damaged");
        for (int k : kPosition) s.placement.m[k] = samples.number();
        for (int k : kRotation) s.placement.m[k] = samples.unit();
        s.steer = samples.unit();
        run.samples.push_back(s);
    }
    return run;
}

} // namespace game
