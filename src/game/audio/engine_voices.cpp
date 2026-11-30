#include "game/audio/engine_voices.h"

#include "assets/audio/audio_bank.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <stdexcept>

namespace game {

namespace {

// Engine bands after idle, as the banks name their samples (<band>on, <band>off).
const char* const kBands[] = {"min", "low", "mid", "high"};

} // namespace

std::unique_ptr<EngineBank> loadEngineBank(audio::Mixer& mixer, const std::string& installDir,
                                           const std::string& name) {
    const std::string key = core::toLower(name);
    try {
        core::GameFiles files(installDir);
        const std::string dir = "audio/cars/" + key + "/" + key;
        auto dat = files.readLoose(dir + ".dat");
        auto rev = files.readLoose(dir + ".rev");
        auto vol = files.readLoose(dir + ".vol");
        if (!dat || !rev || !vol) throw std::runtime_error("no engine bank " + dir);
        const assets::AudioBank samples = assets::parseAudioBank(*dat, false, dir + ".dat");
        auto bank = std::make_unique<EngineBank>();
        bank->tables = assets::parseEngineSoundTables(*rev, *vol, dir);
        bank->bands = bank->tables.bands;
        const auto sound = [&](const std::string& sampleName) -> audio::SoundId {
            const assets::AudioSample* s = samples.find(sampleName);
            if (!s) return 0;
            bank->sampleRate = s->sampleRate;
            return mixer.createSound(s->samples, s->sampleRate, s->channels);
        };
        bank->idle = sound("idle");
        // The bands after idle are the ones the bank has samples for, in
        // order (tries min, low, mid and high).
        bank->on.assign(size_t(bank->bands), 0);
        bank->off.assign(size_t(bank->bands), 0);
        int band = 1;
        for (const char* b : kBands) {
            if (band >= bank->bands) break;
            if (!samples.find(std::string(b) + "on")) continue;
            bank->on[size_t(band)] = sound(std::string(b) + "on");
            bank->off[size_t(band)] = sound(std::string(b) + "off");
            ++band;
        }
        if (band != bank->bands) core::logWarning(dir + ": fewer engine samples than its .rev's bands");
        return bank;
    } catch (const std::exception& e) {
        core::logWarning(std::string("engine sound: ") + e.what());
        return nullptr;
    }
}

void destroyEngineBank(audio::Mixer& mixer, const EngineBank& bank) {
    mixer.destroySound(bank.idle);
    for (audio::SoundId s : bank.on) mixer.destroySound(s);
    for (audio::SoundId s : bank.off) mixer.destroySound(s);
}

EngineVoices::EngineVoices(audio::Mixer& mixer, const EngineBank& bank, const physics::Vehicle& car, bool player,
                           uint32_t seed, int salt)
    : mixer_(mixer), bank_(bank), sound_(bank.tables, car, player, seed) {
    audio::VoiceParams p;
    p.loop = true;
    p.volume = 0;
    const auto start = [&](audio::SoundId s) {
        p.start = float((salt * 7919 + int(s) * 104729) % 1000) / 1000.0f;
        return s ? mixer_.play(s, p) : 0;
    };
    idle_ = start(bank.idle);
    on_.assign(size_t(bank.bands), 0);
    off_.assign(size_t(bank.bands), 0);
    for (int b = 1; b < bank.bands; ++b) {
        on_[size_t(b)] = start(bank.on[size_t(b)]);
        off_[size_t(b)] = start(bank.off[size_t(b)]);
    }
}

EngineVoices::~EngineVoices() {
    mixer_.stop(idle_);
    for (audio::VoiceId v : on_) mixer_.stop(v);
    for (audio::VoiceId v : off_) mixer_.stop(v);
}

} // namespace game
