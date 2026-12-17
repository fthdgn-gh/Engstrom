#include "play/race_sound.h"

#include "core/log.h"
#include "play/sound_replacements.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>

namespace play {

RaceSound::WavRecording::~WavRecording() {
    if (path.empty()) return;
    std::ofstream out(path, std::ios::binary);
    const auto u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
    const auto u16 = [&](uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
    const uint32_t bytes = uint32_t(samples.size() * 2);
    out.write("RIFF", 4);
    u32(36 + bytes);
    out.write("WAVEfmt ", 8);
    u32(16);
    u16(1);
    u16(2);
    u32(rate);
    u32(rate * 4);
    u16(4);
    u16(16);
    out.write("data", 4);
    u32(bytes);
    out.write(reinterpret_cast<const char*>(samples.data()), std::streamsize(bytes));
    core::logInfo("recorded " + std::to_string(samples.size() / 2 / rate) + " s of sound to " + path);
}

RaceSound::RaceSound(const std::string& installDir, RaceDriver& driver, const game::WeatherPreset& weather, bool wet,
                     const std::string& recordTo)
    : driver_(driver), audioTime_(driver.time()) {
    wav_.path = recordTo;
    output_ = audio::openOutput(mixer_);
    if (!recordTo.empty()) {
        wav_.rate = mixer_.outputRate();
        mixer_.setTap([this](const float* frames, size_t count) {
            std::lock_guard<std::mutex> lock(wav_.mutex);
            for (size_t i = 0; i < count * 2; ++i) {
                wav_.samples.push_back(int16_t(std::clamp(frames[i], -1.0f, 1.0f) * 32767.0f));
            }
        });
    }
    if (output_->active()) {
        raceAudio_ = std::make_unique<game::RaceAudio>(mixer_, installDir, driver.session(), wet, raceSoundReplacer());
        raceAudio_->setAmbient(weather.ambient);
    }
}

void RaceSound::update(const core::Vec3& eye, const core::Mat4& view, const game::Weather* weather, bool sheltered,
                       const std::vector<bool>& crashBursts, const Camera* second) {
    if (!raceAudio_) return;
    raceAudio_->setCrashBursts(crashBursts);
    const auto listenerOf = [](const core::Vec3& at, const core::Mat4& m) {
        game::RaceAudio::Listener l;
        l.position = at;
        l.right = {m.m[0], m.m[1], m.m[2]};
        l.forward = {m.m[8], m.m[9], m.m[10]};
        return l;
    };
    const game::RaceAudio::Listener listener = listenerOf(eye, view);
    game::RaceAudio::Listener other;
    if (second) other = listenerOf(second->eye, second->view);
    if (weather) raceAudio_->setWeather(weather->rain(), weather->wetness());
    raceAudio_->setSheltered(sheltered);
    // The topmost surface under the camera (the game looks down from y = 1e6;
    // where there is none the last one stays).
    if (ground_) ground_->groundHeight(eye.x, eye.z, 1e6f, groundY_, 2e6f);
    raceAudio_->setCameraHeight(ground_ ? std::fabs(eye.y - groundY_) : 0.0f);
    for (const auto& [placed, index] : movingSounds_) {
        raceAudio_->moveTrackSound(index, track_->placedEffects()[placed].transform.transformPoint({0, 0, 0}));
    }
    raceAudio_->update(driver_.session(), listener, std::max(0.0f, driver_.time() - audioTime_),
                       second ? &other : nullptr);
    audioTime_ = driver_.time();
}

void RaceSound::setTrackSounds(const scene::TrackModel& track, const assets::EffectDefs& defs) {
    if (!raceAudio_) return;
    track_ = &track;
    for (size_t i = 0; i < track.placedEffects().size(); ++i) {
        const scene::TrackModel::PlacedEffect& placed = track.placedEffects()[i];
        const assets::EffectDef* def = defs.find(placed.effect);
        if (!def || def->points > 0 || def->sounds.empty()) continue;  // particles: TrackEffects
        game::RaceAudio::TrackSound t;
        t.sound = def->sounds[0].first;
        t.volume = def->soundVolume;
        t.rolloff = def->soundRolloff;
        t.minDist = def->soundMinDist;
        t.doppler = def->soundDoppler;
        t.position = placed.transform.transformPoint({0, 0, 0});
        const size_t index = raceAudio_->addTrackSound(t);
        if (placed.moving) movingSounds_.push_back({i, index});
    }
}

} // namespace play
