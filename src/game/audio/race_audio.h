#pragma once

// A race's sound: every car's engine (game::EngineSound) and other sounds
// (game::CarSounds) played through the port's mixer, heard from the
// camera, with the game's distance model (docs/formats/audio-banks.md,
// "Playing it").

#include "assets/audio/audio_bank.h"
#include "assets/track/byte_map.h"
#include "audio/mixer.h"
#include "core/math.h"
#include "game/audio/car_sounds.h"
#include "game/audio/engine_sound.h"
#include "game/audio/engine_voices.h"
#include "game/race/race_session.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace game {

class RaceAudio {
public:
    // A sound put in place of a race bank's (sound packs: play's
    // raceSoundReplacer, which decides which banks may be replaced): for
    // the bank (under audio/, "ui/race/race") and the sound's name, its
    // samples; nothing keeps the bank's own.
    using ReplaceSound =
        std::function<std::optional<assets::AudioSample>(const std::string& bank, const std::string& name)>;

    // Loads the engine bank of every car in `session` (cardefs.txt's
    // ENGINE_SOUND, audio/cars/<name>/) and the race banks (audio/3d, and
    // audio/wet in a `wet` race). A car whose bank is missing has no
    // engine sound (logged).
    RaceAudio(audio::Mixer& mixer, const std::string& installDir, const RaceSession& session, bool wet = false,
              ReplaceSound replace = {});
    ~RaceAudio();
    RaceAudio(const RaceAudio&) = delete;
    RaceAudio& operator=(const RaceAudio&) = delete;

    // Where the sound is heard from: the camera (the game's listener).
    struct Listener {
        core::Vec3 position;          // cm
        core::Vec3 right{1, 0, 0};    // unit
        core::Vec3 forward{0, 0, 1};  // unit
    };

    // The options' sound effects volume (0..1; the game's default 0.75,
    // read from the running game).
    void setEffectsVolume(float volume) { effectsVolume_ = volume; }
    // The weather this frame (game::Weather): the rain's intensity and the
    // road's wetness, 0..1. Heard in wet races only.
    // The weather preset's loop on the camera (config/weather.toml's
    // `ambient`, "rain" in the wet; empty: none), its volume the rain's
    // intensity.
    void setAmbient(const std::string& sound) { ambient_ = sound; }
    void setWeather(float rain, float wetness) {
        rain_ = rain;
        wetness_ = wetness;
    }
    // Whether the camera is under cover this frame (game::TrackZones, a
    // tunnel): the rain loop fades out, the player's road noise is dry.
    void setSheltered(bool sheltered) { sheltered_ = sheltered; }
    // How far the camera is from the topmost surface under it (cm): the
    // rain loop fades out over 10 m of it.
    void setCameraHeight(float cm) { cameraHeight_ = cm; }
    // Each car's crash sparks in a burst: a crash then makes no sound, as
    // its sparks make none (docs/formats/audio-banks.md, "Knocks"); a car
    // past the list's end is not held off.
    void setCrashBursts(const std::vector<bool>& bursts) { crashBursts_ = bursts; }
    // The track's puddle map (TrackModel::puddles; null: none): more
    // wet-road sound over puddles.
    void setPuddles(const assets::ByteMap* puddles) { puddles_ = puddles; }

    // A loop placed by the track: a sound-only effect on a node (the
    // aircraft's engines, `effect_Helisound`...), always at its full
    // SOUND_VOLUME (the game sets such an effect's amount to 1 when it creates it).
    struct TrackSound {
        std::string sound;                    // SOUND_EFFECT
        float volume = 1;                     // SOUND_VOLUME
        float rolloff = 0.001f, minDist = 1;  // SOUND_ROLLOFF, SOUND_MINDIST (Dmin 2 x it)
        float doppler = 0;                    // SOUND_DOPPLER
        core::Vec3 position;                  // cm
    };
    size_t addTrackSound(const TrackSound& sound);
    // Moves it (a moving object's), each frame.
    void moveTrackSound(size_t index, core::Vec3 position) { trackSounds_[index].sound.position = position; }

    // The race started again (a restart or a replay): the start's airhorn,
    // the damage warnings and the counts of events heard start over.
    void restart();

    // One frame: `dt` seconds of the race.
    // `second`: split screen's second view's listener: each sound is heard
    // from the nearer of the two (docs/formats/split-screen.md, "Sound").
    void update(const RaceSession& session, const Listener& listener, float dt, const Listener* second = nullptr);

private:
    struct Car {
        std::unique_ptr<EngineVoices> engine;  // none without a bank
        std::unique_ptr<CarSounds> sounds;
        audio::VoiceId transmissionOn = 0, transmissionOff = 0, turbo = 0, road = 0, nitro = 0;
        audio::VoiceId horn = 0;  // playing while the car sounds its horn
        // Effect sounds (game::CarEffects): the skid loop and its sample, the
        // scrape loop, the crash and the crunches (one each at a time), and
        // the effects' event counts already heard.
        audio::VoiceId skid = 0, scrape = 0, crash = 0;
        std::array<audio::VoiceId, 4> crunch{};
        std::string skidName;
        int crashesHeard = 0;
        std::array<int, 4> crunchesHeard{};
        std::array<audio::VoiceId, 4> wetRoad{};  // a loop per wheel in the wet
        bool player = false;
        std::string hornName;  // carhorn<n>, the car's horn part
        core::Vec3 lastRel;    // its emitter from the listener last frame (Doppler)
        bool heard = false;
        int listener = 0;  // the view it was heard from (split screen)
    };
    // A sound of the race banks by the name the game asks for, and its rate.
    struct Named {
        audio::SoundId id = 0;
        uint32_t sampleRate = 22050;
    };
    // How a sound fades with distance: Dmin (cm), the rolloff and its
    // volume group's gain.
    struct Fade {
        float dmin = 0, rolloff = 0, group = 0;
        float doppler = 0;  // the emitter's Doppler factor: car sounds 2, dumps 0, skids 1
    };

    // A voice's settings for this frame: its level (the game's distance
    // volume, before clipping) and the manager's sort key (level x priority).
    struct Pending {
        audio::VoiceId voice = 0;
        audio::VoiceParams params;
        float level = 0, key = 0;
    };

    const EngineBank* loadBank(const std::string& name);
    void loadRaceBank(const std::string& bank);  // under audio/, no extension (e.g. "3d/3d")
    Named named(const std::string& name) const;
    // A voice's settings at the emitter last placed (place()): the game's
    // distance volume and pan, its pitch (48000 = as recorded) as the
    // playback rate the mixer takes.
    Pending params(audio::VoiceId voice, float volume, int pitch, uint32_t sampleRate, const Fade& fade,
                   bool loop) const;
    // Queues a voice for the frame; mixVoices() then plays the ones the
    // game's voice manager would (the 32 loudest by level x priority).
    void submit(const Pending& voice);
    void mixVoices();
    void place(core::Vec3 emitter);
    // A car's skid, scrape, crash and crunch sounds, from its effects; the
    // emitter placed at the car.
    void effectSounds(Car& c, const RaceSession::Car& car, bool crashHeld);

    audio::Mixer& mixer_;
    std::string installDir_;
    ReplaceSound replace_;                                      // sound packs' sounds for the race banks
    std::map<std::string, std::unique_ptr<EngineBank>> banks_;  // engine banks by lower-case name
    std::map<std::string, Named> named_;                        // race banks' sounds by name
    std::vector<audio::SoundId> raceSounds_;
    std::vector<Car> cars_;
    // The start's airhorn: the count it last sounded, whether the race was
    // still counting down, the horn playing (a new one cuts it).
    int lastCount_ = 0;
    bool counting_ = true;
    audio::VoiceId airhorn_ = 0;
    float effectsVolume_ = 0.75f;
    Listener listener_;                  // the one a sound is placed for (place)
    std::array<Listener, 2> listeners_;  // the views' (split screen: two)
    int listenerCount_ = 1;
    int placedListener_ = 0;         // the view place() chose
    float distance_ = 0, pan_ = 0;   // of the emitter last placed
    float closing_ = 0;              // its speed away from the listener over 3430 (cm a 1/60 s frame), for Doppler
    float priority_ = 1;             // of the car last placed
    bool wet_ = false;               // a wet race: the wet skid, the wet road, the rain
    float rain_ = 0, wetness_ = 0;   // the weather (setWeather)
    bool sheltered_ = false;         // setSheltered
    float cameraHeight_ = 0;         // setCameraHeight
    std::vector<bool> crashBursts_;  // setCrashBursts
    const assets::ByteMap* puddles_ = nullptr;
    float rainLevel_ = 0;  // the rain loop's eased volume
    audio::VoiceId rainVoice_ = 0;
    std::string ambient_;                   // setAmbient
    std::minstd_rand effectRandom_{12345};  // which of a crash's two samples
    struct TrackVoice {
        TrackSound sound;
        audio::VoiceId voice = 0;
        core::Vec3 lastRel;  // from the listener last frame (Doppler)
        bool heard = false;
        int listener = 0;  // the view it was heard from (split screen)
    };
    std::vector<TrackVoice> trackSounds_;
    // Show Off's crowds: one per crowd marker of a zone,
    // shouting while the player is in the zone.
    struct CrowdEmitter {
        int zone = 0;
        float timer = 0;
        audio::VoiceId voice = 0;
    };
    std::vector<CrowdEmitter> crowd_;
    bool crowdMade_ = false;
    std::array<float, 4> crowdSlots_{};  // at most 4 shouts start at a time
    std::minstd_rand crowdRandom_{20051};
    void crowdShouts(const RaceSession& session, float dt);
    // Show Off's HUD sounds (docs/formats/game-modes.md, "Show Off"): the
    // score ticking, the move points rising, the combo up or down, and the
    // last ten seconds' beeps.
    void showOffSounds(const RaceSession& session, float dt);
    void playUi(const char* name);
    float lastScore_ = 0, lastMovePoints_ = 0;
    int lastCombo_ = 1;
    float tickCooldown_ = 0;  // s before the next count or swoosh
    int nextBeep_ = 10;       // the next second of the last ten to beep at
    bool warnedSteering_ = false, warnedTurbo_ = false, warnedLeak_ = false;  // the damage's warnings played
    std::vector<Pending> pending_;                                            // this frame's voices
    std::vector<Pending> oneShots_;                                           // one-shots still playing
};

} // namespace game
