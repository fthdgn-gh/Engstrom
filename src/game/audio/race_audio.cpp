#include "game/audio/race_audio.h"

#include "assets/audio/audio_bank.h"
#include "assets/car/car_defs.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/race/race_car.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kPitchUnit = 48000.0f;  // the game's pitch for "as recorded"
constexpr float kMaxRate = 48000.0f;    // a sample plays at most this fast (Hz)
constexpr float kEmitterLift = 90.0f;   // cm above the car's origin
constexpr float kMaxDistance = 100000.0f;
// Distance settings. Dmin is twice the game's argument, the
// rolloff its two factors' product: each sound's own times 1.0 for the
// player's car or 2.0 for the others. Volume groups (gains the camera
// code sets): the player's car 1.0, the
// others 0.95.
constexpr float kPlayerFactor = 1.0f, kOtherFactor = 2.0f;
constexpr float kPlayerGroup = 1.0f, kOtherGroup = 0.95f;
struct Source {
    float distance;  // the game's argument: Dmin is twice it
    float rolloff;   // the sound's own factor
};
// The engines: 1000 for every car, as created. SetLocal(0)
// would set 350, but it is never called for the other cars: a read of a
// running race shows 1000, rolloff 0.75 x 2 and group 2 on all of them.
constexpr Source kEngine{1000, 0.75f};
constexpr Source kTransmission{350, 0.75f}, kTurbo{250, 0.75f}, kBlowOff{500, 0.75f};
constexpr Source kGear{75, 0.75f}, kNitro{200, 0.75f}, kSplutter{150, 0.07f};
// The horn, made with the car's sounds: `carhorn<n>` of the 3d bank, n the car's horn
// part, looped, volume 1, distance 1300 and rolloff 1 x 1 for
// every car.
constexpr float kHornDmin = 2.0f * 1300.0f, kHornRolloff = 1.0f;
// The start: "hk_airhorn" on the pole position at
// each count (pitch 44000) and at the go (55000), volume 2, rolloff 1e-5
// (no falloff of its own), no Doppler; each one cuts the one before.
constexpr int kCountPitch = 44000, kGoPitch = 55000;
// Effect sounds (docs/formats/audio-banks.md, "Effect sounds"): the effect
// definitions' settings. Their rolloff is SOUND_ROLLOFF x the default 5.
constexpr float kTickCooldown = 0.05f;  // Show Off: s between its score and move-point ticks
constexpr float kSkidDmin = 2.0f * 500.0f, kSkidRolloff = 1.0f * 5.0f;        // SkidSound*, set each frame
constexpr float kScrapeDmin = 2.0f * 100.0f, kScrapeRolloff = 0.001f * 5.0f;  // chassis_sparks (SOUND_ROLOFF misspelt)
constexpr float kCrashDmin = 2.0f * 800.0f, kCrashRolloff = 0.1f * 5.0f;      // chassis_flakes, set on the hit
constexpr float kCrunchDmin = 2.0f * 350.0f, kCrunchRolloff = 0.1f * 5.0f, kCrunchVolume = 0.7f;
constexpr float kEffectsGroup = 1.0f;  // group 3
constexpr float kSkidScale = 0.4f;     // the wheels' skid effects' scale k outside cruise
constexpr float kWetRoadDmin = 2.0f * 500.0f, kWetRoadRolloff = 1.0f * 5.0f;  // wet_Tarmac
constexpr float kRainGroup = 0.25f;                                           // group 0
const char* const kCrashSamples[3][2] = {{"colsmall", "colsmall2"}, {"colmedium", "colmedium2"}, {"colbig", "colbig2"}};
// An effect's sound by its amount: silent up to the trigger level, then
// rising to full over the rest, plus the minimum.
float effectVolume(float amount, float scale, float triggerLevel, float minVolume) {
    if (amount <= triggerLevel) return 0.0f;
    return std::clamp((amount / scale - triggerLevel) / (1.0f - triggerLevel) + minVolume, 0.0f, 1.0f);
}
// Road noise belongs to the racer, not the engine object: its rolloff is
// 0.1 times the default 5.0, its group not decoded (taken as the car's).
// Only the player's car plays it (a read of a running race: the others'
// voices are never started).
constexpr float kRoadDmin = 900.0f, kRoadRolloff = 0.1f * 5.0f;
// Every race bank is a 3D bank (banktype 3), so DirectSound3D attenuates
// each voice once more: min distance 1 (the game's SetMinDistance(0.0) is
// rejected), the listener's rolloff 0.001, d in cm.
// Measured on Windows: min / (min + rolloff (d - min)).
constexpr float kDs3dMin = 1.0f, kDs3dRolloff = 0.001f;
// The game's voice manager plays the 32 voices with the highest
// level x priority and silences the rest; a level of 0.01 or less is
// silenced anyway. Priority: 200 for the player's car, 1 for the others.
constexpr size_t kVoiceLimit = 32;
constexpr float kCullLevel = 0.01f;
constexpr float kPlayerPriority = 200.0f, kOtherPriority = 1.0f;
// Engine bands after idle, as the banks name their samples (<band>on, <band>off).
const char* const kBands[] = {"min", "low", "mid", "high"};

} // namespace

RaceAudio::RaceAudio(audio::Mixer& mixer, const std::string& installDir, const RaceSession& session, bool wet)
    : mixer_(mixer), installDir_(installDir) {
    loadRaceBank("3d/3d");
    if (wet) loadRaceBank("wet/wet");  // its "tarmac" replaces the dry one
    loadRaceBank("ui/race/race");      // the race's 2D sounds (the damage's `warning`)
    loadRaceBank("cruise/cruise");     // Show Off's crowds calling for a zone's move
    wet_ = wet;

    core::GameFiles files(installDir);
    files.mount("scripts.dat");
    const PartsData partsData = loadPartsData(installDir);
    const assets::CarDefs& defs = partsData.carDefs;
    for (int i = 0; i < session.carCount(); ++i) {
        const RaceSession::Car& rc = session.car(i);
        const physics::Vehicle& v = *rc.vehicle;
        Car car;
        car.player = rc.player;
        // Every loop starts at a random point, silent until
        // the first update.
        audio::VoiceParams p;
        p.loop = true;
        p.volume = 0;
        const auto start = [&](audio::SoundId s) {
            p.start = float((i * 7919 + int(s) * 104729) % 1000) / 1000.0f;
            return s ? mixer_.play(s, p) : 0;
        };
        const assets::CarDef* def = defs.find(rc.name);
        // With an exhaust fitted the bank's "b" version plays.
        const FittedParts& fitted = rc.parts;
        const std::string bankName = def && !def->engineSound.empty() ? def->engineSound : rc.name;
        car.bank = loadBank(bankName + (fitted[assets::PartCategory::Exhaust] >= 0 ? "b" : ""));
        car.hornName = "carhorn" + std::to_string(fitted.horn);
        float transmissionGain = 0;
        if (car.bank) {
            car.engine = std::make_unique<EngineSound>(car.bank->tables, v, rc.player, uint32_t(i + 1));
            car.idle = start(car.bank->idle);
            car.on.assign(size_t(car.bank->bands), 0);
            car.off.assign(size_t(car.bank->bands), 0);
            for (int b = 1; b < car.bank->bands; ++b) {
                car.on[size_t(b)] = start(car.bank->on[size_t(b)]);
                car.off[size_t(b)] = start(car.bank->off[size_t(b)]);
            }
            const auto& block2 = car.bank->tables.vol[2];
            if (block2.size() > 2) transmissionGain = block2[2].value[0];
        }
        CarSounds::Parts parts;
        parts.turbo = v.upgrades().turbo != 1.0f;
        parts.nitro = v.upgrades().nitroAmount > 0.0f;
        // Pops above a Sports exhaust; the blow-off sample by the turbo's level.
        const auto& catalogue = partsData.catalogue;
        if (const auto* e = catalogue.find(assets::PartCategory::Exhaust, fitted[assets::PartCategory::Exhaust])) {
            parts.exhaust = e->level > 1;
        }
        if (const auto* t = catalogue.find(assets::PartCategory::Turbo, fitted[assets::PartCategory::Turbo])) {
            parts.dump = std::min(t->level + 1, 4);
        }
        car.sounds = std::make_unique<CarSounds>(v, rc.player, parts, transmissionGain, uint32_t(i + 101));
        car.transmissionOn = start(named("trans_on").id);
        car.transmissionOff = start(named("trans_off").id);
        if (parts.turbo) car.turbo = start(named("turbowhine").id);
        if (rc.player) car.road = start(named("tarmac").id ? named("tarmac").id : named("tarmacdry").id);
        cars_.push_back(std::move(car));
    }
}

RaceAudio::~RaceAudio() {
    for (const Pending& o : oneShots_) mixer_.stop(o.voice);
    mixer_.stop(airhorn_);
    mixer_.stop(rainVoice_);
    for (Car& c : cars_) {
        mixer_.stop(c.idle);
        for (audio::VoiceId v : c.on) mixer_.stop(v);
        for (audio::VoiceId v : c.off) mixer_.stop(v);
        for (audio::VoiceId v :
             {c.transmissionOn, c.transmissionOff, c.turbo, c.road, c.nitro, c.horn, c.skid, c.scrape, c.crash}) {
            mixer_.stop(v);
        }
        for (audio::VoiceId v : c.wetRoad) {
            mixer_.stop(v);
        }
        for (audio::VoiceId v : c.crunch) mixer_.stop(v);
    }
    for (auto& [name, bank] : banks_) {
        if (!bank) continue;
        mixer_.destroySound(bank->idle);
        for (audio::SoundId s : bank->on) mixer_.destroySound(s);
        for (audio::SoundId s : bank->off) mixer_.destroySound(s);
    }
    for (audio::SoundId s : raceSounds_) mixer_.destroySound(s);
}

void RaceAudio::loadRaceBank(const std::string& bank) {
    try {
        core::GameFiles files(installDir_);
        const std::string dir = "audio/" + bank;
        auto dat = files.readLoose(dir + ".dat");
        auto cfg = files.readLoose(dir + ".cfg");
        if (!dat || !cfg) throw std::runtime_error("no bank " + dir);
        const assets::AudioBank samples = assets::parseAudioBank(*dat, false, dir + ".dat");
        // The game asks for sounds by their .cfg names; each plays a sample.
        std::map<std::string, audio::SoundId> loaded;
        for (const auto& [name, sampleName] : assets::parseBankSounds(std::string(cfg->begin(), cfg->end()))) {
            const assets::AudioSample* s = samples.find(sampleName);
            if (!s) continue;
            audio::SoundId& id = loaded[core::toLower(sampleName)];
            if (!id) {
                id = mixer_.createSound(s->samples, s->sampleRate, s->channels);
                raceSounds_.push_back(id);
            }
            named_[name] = Named{id, s->sampleRate};
        }
    } catch (const std::exception& e) {
        core::logWarning(std::string("race sounds: ") + e.what());
    }
}

RaceAudio::Named RaceAudio::named(const std::string& name) const {
    auto it = named_.find(core::toLower(name));
    return it == named_.end() ? Named{} : it->second;
}

const RaceAudio::Bank* RaceAudio::loadBank(const std::string& name) {
    const std::string key = core::toLower(name);
    auto it = banks_.find(key);
    if (it != banks_.end()) return it->second.get();
    std::unique_ptr<Bank> bank;
    try {
        core::GameFiles files(installDir_);
        const std::string dir = "audio/cars/" + key + "/" + key;
        auto dat = files.readLoose(dir + ".dat");
        auto rev = files.readLoose(dir + ".rev");
        auto vol = files.readLoose(dir + ".vol");
        if (!dat || !rev || !vol) throw std::runtime_error("no engine bank " + dir);
        const assets::AudioBank samples = assets::parseAudioBank(*dat, false, dir + ".dat");
        bank = std::make_unique<Bank>();
        bank->tables = assets::parseEngineSoundTables(*rev, *vol, dir);
        bank->bands = bank->tables.bands;
        const auto sound = [&](const std::string& sampleName) -> audio::SoundId {
            const assets::AudioSample* s = samples.find(sampleName);
            if (!s) return 0;
            bank->sampleRate = s->sampleRate;
            return mixer_.createSound(s->samples, s->sampleRate, s->channels);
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
    } catch (const std::exception& e) {
        core::logWarning(std::string("engine sound: ") + e.what());
        bank.reset();
    }
    return (banks_[key] = std::move(bank)).get();
}

void RaceAudio::place(core::Vec3 emitter) {
    const core::Vec3 rel = emitter - listener_.position;
    distance_ = std::sqrt(core::dot(rel, rel));
    pan_ = distance_ > 1.0f ? std::clamp(core::dot(rel, listener_.right) / distance_, -1.0f, 1.0f) : 0.0f;
}

RaceAudio::Pending RaceAudio::params(audio::VoiceId voice, float volume, int pitch, uint32_t sampleRate,
                                     const Fade& fade, bool loop) const {
    // A sound's level: V x Dmin / ((d - Dmin) x R + Dmin); the buffer
    // gets it clipped to 0..1, times the group's gain, the effects volume
    // and DirectSound3D's own attenuation.
    const float d = std::clamp(distance_, fade.dmin, kMaxDistance);
    const float level = volume * fade.dmin / ((d - fade.dmin) * fade.rolloff + fade.dmin);
    const float ds3d = kDs3dMin / (kDs3dMin + kDs3dRolloff * (std::max(distance_, kDs3dMin) - kDs3dMin));
    Pending out;
    out.voice = voice;
    out.level = level;
    out.key = level * priority_;
    audio::VoiceParams& p = out.params;
    p.loop = loop;
    p.volume = std::clamp(level, 0.0f, 1.0f) * fade.group * effectsVolume_ * ds3d;
    const float rate = float(std::max(sampleRate, 1u));
    // Doppler, by hand as the game does: the rate over
    // 1 + clamp(factor x the emitter's speed away / 3430, +-0.3).
    const float shift = std::clamp(fade.doppler * closing_, -0.3f, 0.3f);
    const float hz = std::min(rate * float(pitch) / kPitchUnit, kMaxRate) / (1.0f + shift);
    p.pitch = std::min(hz, kMaxRate) / rate;
    p.pan = pan_;
    return out;
}

void RaceAudio::submit(const Pending& voice) {
    if (voice.voice) pending_.push_back(voice);
}

void RaceAudio::mixVoices() {
    // One-shots still playing compete with the frame's loops, at their
    // starting settings.
    oneShots_.erase(
        std::remove_if(oneShots_.begin(), oneShots_.end(), [&](const Pending& o) { return !mixer_.playing(o.voice); }),
        oneShots_.end());
    pending_.insert(pending_.end(), oneShots_.begin(), oneShots_.end());
    std::stable_sort(pending_.begin(), pending_.end(),
                     [](const Pending& a, const Pending& b) { return a.key > b.key; });
    size_t playing = 0;
    for (Pending& v : pending_) {
        if (v.level <= kCullLevel || playing >= kVoiceLimit) {
            v.params.volume = 0;
        } else {
            ++playing;
        }
        mixer_.set(v.voice, v.params);
    }
    pending_.clear();
}

void RaceAudio::effectSounds(Car& c, const RaceSession::Car& car) {
    const CarEffects& fx = car.effects;
    const Fade skidFade{kSkidDmin, kSkidRolloff, kEffectsGroup, 1.0f};  // SOUND_DOPPLER 1
    // The skid: one loop per car, its sample by the ground (the wet skid in
    // the wet), louder as the skid grows past 0.1 (STL 0.1, no minimum).
    const std::string skidName = fx.skidOffRoad() ? "skid_gravel" : wet_ ? "wetskid" : "skid_road_dry";
    const Named skid = named(skidName);
    if (skid.id) {
        if (!c.skid) {
            audio::VoiceParams silent;
            silent.loop = true;
            silent.volume = 0;
            c.skid = mixer_.play(skid.id, silent);
        } else if (c.skidName != skidName) {
            mixer_.setSound(c.skid, skid.id);
        }
        c.skidName = skidName;
        submit(params(c.skid, effectVolume(fx.skidAmount(), 1.0f, 0.1f, 0.0f), fx.skidPitch(), skid.sampleRate,
                      skidFade, true));
    }
    // The scrape: a loop while its level lasts (STL 0.3).
    const Named scrape = named("scrape_metal");
    if (fx.scrapeLevel() > 0.0f && scrape.id) {
        if (!c.scrape) {
            audio::VoiceParams silent;
            silent.loop = true;
            silent.volume = 0;
            c.scrape = mixer_.play(scrape.id, silent);
        }
        submit(params(c.scrape, effectVolume(fx.scrapeLevel(), 1.0f, 0.3f, 0.0f), fx.scrapePitch(), scrape.sampleRate,
                      {kScrapeDmin, kScrapeRolloff, kEffectsGroup}, true));
    } else if (c.scrape) {
        mixer_.stop(c.scrape);
        c.scrape = 0;
    }
    // A crash: one at a time per car, at the hit, sized by the impulse
    // (the sample by the amount, then one of its two at random).
    if (fx.crashes() != c.crashesHeard) {
        c.crashesHeard = fx.crashes();
        if (!c.crash || !mixer_.playing(c.crash)) {
            const Named n = named(kCrashSamples[fx.crashSize()][effectRandom_() % 2]);
            if (n.id) {
                const float distance = distance_, pan = pan_;
                place(fx.crashPoint() * 100.0f);
                Pending o = params(0, effectVolume(fx.crashAmount(), 3.0f, 0.1f, 1.0f), 48000, n.sampleRate,
                                   {kCrashDmin, kCrashRolloff, kEffectsGroup}, false);
                distance_ = distance;
                pan_ = pan;
                o.voice = c.crash = mixer_.play(n.id, o.params);
                if (o.voice) oneShots_.push_back(o);
            }
        }
    }
    // The crunch: the player's car's suspension hitting its stops.
    for (int w = 0; w < 4; ++w) {
        if (fx.crunches(w) == c.crunchesHeard[size_t(w)]) continue;
        c.crunchesHeard[size_t(w)] = fx.crunches(w);
        audio::VoiceId& v = c.crunch[size_t(w)];
        if (v && mixer_.playing(v)) continue;
        const Named n = named("suspcrunch1");  // the game never reaches suspcrunch2 or 3
        if (!n.id) continue;
        Pending o = params(0, kCrunchVolume, 48000, n.sampleRate, {kCrunchDmin, kCrunchRolloff, 1.0f}, false);
        o.voice = v = mixer_.play(n.id, o.params);
        if (o.voice) oneShots_.push_back(o);
    }
}

void RaceAudio::update(const RaceSession& session, const Listener& listener, float dt) {
    listener_ = listener;
    const bool preStart = session.phase() == RaceSession::Phase::Countdown;

    // The start's airhorn: a count, or the go.
    const int count = session.countLeft();
    int pitch = 0;
    if (preStart && count > 0 && count != lastCount_) pitch = kCountPitch;
    if (counting_ && !preStart) pitch = kGoPitch;
    lastCount_ = count;
    counting_ = preStart;
    const Named airhorn = named("hk_airhorn");
    if (pitch && airhorn.id && !session.grid().empty()) {
        const assets::GridPoint& pole = session.grid()[0];
        place({pole.position[0], pole.position[1], pole.position[2]});
        closing_ = 0.0f;
        priority_ = 1.0f;
        mixer_.stop(airhorn_);
        Pending o = params(0, 2.0f, pitch, airhorn.sampleRate, Fade{1.0f, 1e-5f, 1.0f}, false);
        o.voice = airhorn_ = mixer_.play(airhorn.id, o.params);
        if (o.voice) oneShots_.push_back(o);
    }

    for (int i = 0; i < session.carCount() && size_t(i) < cars_.size(); ++i) {
        Car& c = cars_[size_t(i)];
        const physics::Vehicle& v = *session.car(i).vehicle;
        const core::Mat4 m = v.placement();
        const core::Vec3 emitter{m.m[3] + m.m[1] * kEmitterLift, m.m[7] + m.m[5] * kEmitterLift,
                                 m.m[11] + m.m[9] * kEmitterLift};
        place(emitter);
        // The emitter's move from the listener since the last update
        // (for the Doppler). The game takes it per frame at its frame rate; the
        // port scales it to a 1/60 s frame (a choice). 0 on the first.
        const core::Vec3 rel = emitter - listener_.position;
        closing_ = 0.0f;
        if (c.heard && dt > 0.0f && distance_ > 0.0f) {
            const core::Vec3 moved = (rel - c.lastRel) * (1.0f / (60.0f * dt));
            closing_ = core::dot(rel, moved) / (3430.0f * distance_);
        }
        c.lastRel = rel;
        c.heard = true;
        const float factor = c.player ? kPlayerFactor : kOtherFactor;
        const float group = c.player ? kPlayerGroup : kOtherGroup;
        priority_ = c.player ? kPlayerPriority : kOtherPriority;
        const auto fade = [&](const Source& s) { return Fade{2.0f * s.distance, s.rolloff * factor, group, 2.0f}; };

        if (c.engine) {
            c.engine->update(v, dt, preStart);
            const Fade engine = fade(kEngine);
            const uint32_t rate = c.bank->sampleRate;
            const auto set = [&](audio::VoiceId voice, float volume, int pitch) {
                submit(params(voice, volume, pitch, rate, engine, true));
            };
            set(c.idle, c.engine->idleVolume(), c.engine->pitch(0));
            for (int b = 1; b < c.engine->bands(); ++b) {
                set(c.on[size_t(b)], c.engine->onVolume(b), c.engine->pitch(b));
                set(c.off[size_t(b)], c.engine->offVolume(b), c.engine->pitch(b));
            }
            CarSounds& s = *c.sounds;
            s.update(v, *c.engine, dt);

            // Loops.
            const auto loop = [&](audio::VoiceId voice, const char* name, float volume, int pitch, const Fade& f) {
                submit(params(voice, volume, pitch, named(name).sampleRate, f, true));
            };
            loop(c.transmissionOn, "trans_on", s.transmissionOn, s.transmissionPitch, fade(kTransmission));
            loop(c.transmissionOff, "trans_off", s.transmissionOff, s.transmissionPitch, fade(kTransmission));
            loop(c.turbo, "turbowhine", s.turboVolume, s.turboPitch, fade(kTurbo));

            // One-shots.
            const auto once = [&](const char* name, float volume, int pitch, const Fade& f) {
                const Named n = named(name);
                if (!n.id) return;
                Pending o = params(0, volume, pitch, n.sampleRate, f, false);
                o.voice = mixer_.play(n.id, o.params);
                if (o.voice) oneShots_.push_back(o);
            };
            if (s.gearUp) once("gearup", 1.0f, 48000, fade(kGear));
            if (s.gearDown) once("geardown", 1.0f, 48000, fade(kGear));
            if (s.blowOff) {
                const std::string name = s.blowOff < 0 ? "dumpmed" : "dump" + std::to_string(s.blowOff);
                Fade dump = fade(kBlowOff);
                dump.doppler = 0.0f;  // the dumps' Doppler is set to 0 (read live)
                once(name.c_str(), s.blowOffVolume, s.blowOffPitch, dump);
            }
            if (s.splutter) once(s.splutter == 1 ? "splutter1" : "splutter2", 1.0f, 48000, fade(kSplutter));
            if (s.nitroStart) once("nitrostart", s.nitroVolume, 48000, fade(kNitro));
            if (s.nitroLoop && !c.nitro) {
                const Named n = named("nitroloop");
                if (n.id) {
                    audio::VoiceParams silent;
                    silent.loop = true;
                    silent.volume = 0;
                    c.nitro = mixer_.play(n.id, silent);
                }
            }
            if (s.nitroLoop && c.nitro) {
                submit(params(c.nitro, s.nitroVolume, 48000, named("nitroloop").sampleRate, fade(kNitro), true));
            } else if (!s.nitroLoop && c.nitro) {
                mixer_.stop(c.nitro);
                c.nitro = 0;
            }
        }

        // The horn: played while the car sounds it, stopped after (the AI's
        // from the race's car update, the player's from the controls).
        const bool honking = session.car(i).horn;
        if (honking && !c.horn) {
            const Named n = named(c.hornName);
            if (n.id) {
                audio::VoiceParams silent;
                silent.loop = true;
                silent.volume = 0;
                silent.start = float((i * 7919) % 1000) / 1000.0f;  // loops start anywhere
                c.horn = mixer_.play(n.id, silent);
            }
        } else if (!honking && c.horn) {
            mixer_.stop(c.horn);
            c.horn = 0;
        }
        if (c.horn)
            submit(params(c.horn, 1.0f, 48000, named(c.hornName).sampleRate, {kHornDmin, kHornRolloff, group, 2.0f},
                          true));

        effectSounds(c, session.car(i));

        // The wet road (wet_Tarmac's `wetroad`): a loop per wheel
        // on wet tarmac, by speed and the road's wetness, not slip: amount
        // (0.05 + puddle) x 0.04 x wetness x speed over the skid scale 0.4,
        // volume 0.3; the puddle map (.pqh) under each wheel.
        if (wet_) {
            const Named wetroad = named("wetroad");
            const core::Vec3 vw = v.velocity();
            const float speed = std::sqrt(core::dot(vw, vw));
            for (int w = 0; w < 4 && wetroad.id; ++w) {
                const CarEffects::Wheel& wheel = session.car(i).effects.wheels()[size_t(w)];
                audio::VoiceId& voice = c.wetRoad[size_t(w)];
                if (!(wheel.contact && wheel.surface == 0)) {
                    if (voice)
                        submit(params(voice, 0.0f, 48000, wetroad.sampleRate, {kWetRoadDmin, kWetRoadRolloff, 1.0f},
                                      true));
                    continue;
                }
                if (!voice) {
                    audio::VoiceParams silent;
                    silent.loop = true;
                    silent.volume = 0;
                    silent.start = float((i * 131 + w * 37) % 100) / 100.0f;
                    voice = mixer_.play(wetroad.id, silent);
                }
                const float puddle = puddles_ ? puddles_->sample(wheel.point.x, wheel.point.z) : 0.0f;
                const float amount = (0.05f + puddle) * 0.04f * wetness_ * speed;
                const float volume = 0.3f * effectVolume(amount, kSkidScale, 0.0f, 0.0f);
                submit(params(voice, volume, 48000, wetroad.sampleRate, {kWetRoadDmin, kWetRoadRolloff, 1.0f}, true));
            }
        }

        // Road noise: tarmac or sand (switching the sample keeps its loop going).
        // The followed car's tarmac is the dry one under cover (the dry road
        // of a tunnel, which the camera's update picks).
        if (c.road && c.sounds) {
            const bool dry = !named("tarmac").id || (sheltered_ && c.player);
            const Named tarmac = dry ? named("tarmacdry") : named("tarmac");
            const Named surface = c.sounds->roadSand ? named("sand") : tarmac;
            const Fade road{kRoadDmin, kRoadRolloff, group, 2.0f};
            if (surface.id) mixer_.setSound(c.road, surface.id);
            submit(params(c.road, c.sounds->roadVolume, 48000, surface.sampleRate, road, true));
        }
    }
    // The rain: a loop on the camera (the
    // weather preset's ambient sound, `rain` in the wet), its volume easing
    // 0.2 a frame (at 60 a second) towards the rain's intensity times
    // 1 - (the camera's height above the ground) / 10 m, or to
    // 0 under cover; group 0 (0.25).
    if (!ambient_.empty()) {
        const Named rain = named(ambient_);
        if (rain.id) {
            if (!rainVoice_) {
                audio::VoiceParams silent;
                silent.loop = true;
                silent.volume = 0;
                rainVoice_ = mixer_.play(rain.id, silent);
            }
            const float target = sheltered_ ? 0.0f : (1.0f - std::clamp(cameraHeight_ * 0.001f, 0.0f, 1.0f)) * rain_;
            rainLevel_ += (target - rainLevel_) * (1.0f - std::pow(0.8f, dt * 60.0f));
            rainLevel_ = std::clamp(rainLevel_, 0.0f, 1.0f);
            Pending p;
            p.voice = rainVoice_;
            p.level = rainLevel_;
            p.key = rainLevel_;
            p.params.loop = true;
            p.params.volume = rainLevel_ * kRainGroup * effectsVolume_;
            p.params.pitch = 1.0f;
            submit(p);
        }
    }

    // The damage's failures on the followed car (the player's): the race UI
    // bank's `warning`, once each, volume 1.
    const int me = session.playerIndex();
    if (me >= 0) {
        const RaceSession::Car& car = session.car(me);
        const CarDamage& d = car.damage;
        const bool leak = d.nitroLeaking() && car.vehicle->nitroLeft() > 0.0f;
        const bool warn =
            (d.steeringDamaged() && !warnedSteering_) || (d.turboBlown() && !warnedTurbo_) || (leak && !warnedLeak_);
        warnedSteering_ = d.steeringDamaged();
        warnedTurbo_ = d.turboBlown();
        warnedLeak_ = warnedLeak_ || d.nitroLeaking();
        if (warn) playUi("warning");
    }

    if (session.showOff()) {
        crowdShouts(session, dt);
        showOffSounds(session, dt);
    }

    // The track's loops (aircraft): the effects group, the effect's own
    // distance settings (Dmin 2 x SOUND_MINDIST, R = SOUND_ROLLOFF x 5).
    for (size_t i = 0; i < trackSounds_.size(); ++i) {
        TrackVoice& t = trackSounds_[i];
        const Named n = named(t.sound.sound);
        if (!n.id) continue;
        if (!t.voice) {
            audio::VoiceParams silent;
            silent.loop = true;
            silent.volume = 0;
            silent.start = float((i * 7919) % 1000) / 1000.0f;
            t.voice = mixer_.play(n.id, silent);
        }
        place(t.sound.position);
        const core::Vec3 rel = t.sound.position - listener_.position;
        closing_ = 0.0f;
        if (t.heard && dt > 0.0f && distance_ > 0.0f) {
            const core::Vec3 moved = (rel - t.lastRel) * (1.0f / (60.0f * dt));
            closing_ = core::dot(rel, moved) / (3430.0f * distance_);
        }
        t.lastRel = rel;
        t.heard = true;
        priority_ = 1.0f;
        const Fade fade{2.0f * t.sound.minDist, t.sound.rolloff * 5.0f, kEffectsGroup, t.sound.doppler};
        submit(params(t.voice, t.sound.volume, 48000, n.sampleRate, fade, true));
    }

    mixVoices();
}

void RaceAudio::restart() {
    lastCount_ = 0;
    counting_ = true;
    warnedSteering_ = warnedTurbo_ = warnedLeak_ = false;
    for (Car& c : cars_) {
        c.crashesHeard = 0;
        c.crunchesHeard = {};
        c.heard = false;
    }
}

void RaceAudio::crowdShouts(const RaceSession& session, float dt) {
    // Show Off's crowds: while the player is in a zone, each of
    // its crowds shouts every 0.5..4.5 s: one time in eight the zone's move
    // ("hk_doughnut"...) while it is not done, else a random shout of its
    // mood. From the 3D banks at the zone's marker, volume 1 (type 4).
    static const char* const kMoods[6][8] = {
        {"hk_whistle1", "hk_whistle3", "hk_airhorn"},                                      // idle
        {"hk_come_on", "hk_whistle1", "hk_ohh2"},                                          // a move armed
        {"hk_yousuck", "hk_an_ass", "hk_boo", "hk_boo2"},                                  // given up
        {"hk_wahoo", "hk_wahoo2", "hk_airhorn", "hk_nice", "hk_oh_yeah", "hk_way_to_go"},  // a move done
        {"hk_wahoo", "hk_airhorn", "hk_whistle2", "hk_whistle3", "hk_wahoo3", "hk_nice", "hk_oh_yeah",
         "hk_way_to_go"},                                                                             // the start
        {"hk_yousuck", "hk_yousuck2", "hk_momma", "hk_an_ass", "hk_boo", "hk_boo2", "hk_yousuck3"}};  // a wipeout
    const ShowOff& so = *session.showOff();
    const auto& areas = session.showOffAreas();
    const auto unit = [&] { return float(crowdRandom_() % 32768u) / 32767.0f; };
    if (!crowdMade_) {
        crowdMade_ = true;
        for (size_t z = 0; z < areas.size(); ++z) {
            for (int c = 0; c < areas[z].crowds; ++c) crowd_.push_back({int(z), 1.0f + 30.0f * unit(), 0});
        }
    }
    for (float& slot : crowdSlots_) slot -= dt;
    const int me = session.playerIndex();
    if (me < 0) return;
    const core::Mat4 p = session.car(me).vehicle->placement();
    const core::Vec3 at{p.m[3], p.m[7], p.m[11]};
    for (CrowdEmitter& e : crowd_) {
        e.timer -= dt;
        if (e.timer > 0.0f) continue;
        e.timer = 0.5f + 4.0f * unit();
        const size_t z = size_t(e.zone);
        if (z >= areas.size() || z >= so.zones().size() || !areas[z].area.contains(at)) continue;
        if (e.voice && mixer_.playing(e.voice)) continue;
        auto slot = std::find_if(crowdSlots_.begin(), crowdSlots_.end(), [](float s) { return s <= 0.0f; });
        if (slot == crowdSlots_.end()) continue;
        const ShowOff::Zone& zone = so.zones()[z];
        std::string name;
        const uint32_t r = crowdRandom_() & 7u;
        if (!zone.done && r == 0) {
            switch (zone.move) {
                case ShowOff::HighSpeed:
                    name = "hk_highspeed";
                    break;
                case 4:
                    name = "hk_doughnut";
                    break;
                case ShowOff::Bootleg:
                    name = "hk_uturn";
                    break;
                case ShowOff::Right360:
                    name = "hk_360";
                    break;
                case ShowOff::Right180:
                    name = "hk_180";
                    break;
                case ShowOff::Boomerang:
                    name = "hk_boomerang";
                    break;
                case ShowOff::RightJTurn:
                    name = "hk_jturn";
                    break;
                case ShowOff::Drift:
                    name = "hk_drift";
                    break;
                default:
                    break;
            }
        }
        if (name.empty()) {
            const auto& row = kMoods[std::clamp(zone.crowd, 0, 5)];
            int count = 0;
            while (count < 8 && row[count]) ++count;
            name = row[crowdRandom_() % uint32_t(count)];
        }
        const Named n = named(name);
        if (!n.id) continue;
        *slot = 1.0f;
        place(areas[z].position);
        closing_ = 0.0f;
        priority_ = 1.0f;
        // Dmin 2 x 1000, rolloff 0.01 (x5), no Doppler.
        Pending o = params(0, 1.0f, 48000, n.sampleRate, {2000.0f, 0.05f, kEffectsGroup}, false);
        o.voice = e.voice = mixer_.play(n.id, o.params);
        if (o.voice) oneShots_.push_back(o);
    }
}

size_t RaceAudio::addTrackSound(const TrackSound& sound) {
    TrackVoice t;
    t.sound = sound;
    trackSounds_.push_back(t);
    if (!named(sound.sound).id) core::logWarning("track sound " + sound.sound + ": not in the race banks");
    return trackSounds_.size() - 1;
}

void RaceAudio::playUi(const char* name) {
    // A race UI bank sound, once, at the effects volume.
    const Named n = named(name);
    if (!n.id) return;
    audio::VoiceParams p;
    p.volume = effectsVolume_;
    p.pitch = 1.0f;
    mixer_.play(n.id, p);
}

void RaceAudio::showOffSounds(const RaceSession& session, float dt) {
    const ShowOff& so = *session.showOff();
    if (!so.started()) return;
    // The score and the move points tick ("Count" as the score changes,
    // "Swoosh" as the move points rise), no more than once a 0.05 s.
    tickCooldown_ = std::max(0.0f, tickCooldown_ - dt);
    const float score = so.score(), points = so.movePoints();
    if (tickCooldown_ == 0.0f) {
        if (score != lastScore_) {
            playUi("Count");
            tickCooldown_ = kTickCooldown;
        } else if (points > lastMovePoints_) {
            playUi("Swoosh");
            tickCooldown_ = kTickCooldown;
        }
    }
    lastScore_ = score;
    lastMovePoints_ = points;
    // The combo: a click up, the wipeout sound down (only a crash lowers it).
    if (so.combo() > lastCombo_) playUi("click");
    if (so.combo() < lastCombo_) playUi("Wipeout");
    lastCombo_ = so.combo();
    // The last ten seconds: a warning beep each second.
    const float left = so.timeLeft();
    if (nextBeep_ > 0 && left > 0.0f && left <= float(nextBeep_)) {
        playUi("warning");
        nextBeep_ = int(std::ceil(left)) - 1;
    }
}

} // namespace game
