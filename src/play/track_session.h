#pragma once

// A track on screen, and the race on it: the track and its effects, the
// weather, a car standing on the pole or a race being driven (or played
// back) with its cameras, sound, opening, HUD, results and replay screens,
// and (in the game) its pause menu.
// The viewer's track, drive, race and replay modes and the game's races all
// run through it.

#include "assets/car/car_defs.h"
#include "assets/car/car_look.h"
#include "core/math.h"
#include "game/camera/chase_camera.h"
#include "game/camera/tv_camera.h"
#include "game/hud/respect_feed.h"
#include "game/options/options.h"
#include "game/race/car_damage.h"
#include "game/race/crew_speech.h"
#include "game/race/force_feedback.h"
#include "game/race/race_car.h"
#include "game/race/race_spec.h"
#include "game/race/replay.h"
#include "game/race/replay_file.h"
#include "game/race/track_zones.h"
#include "game/race/weather.h"
#include "gfx/device.h"
#include "input/actions.h"
#include "input/touch_gestures.h"
#include "physics/collision_mesh.h"
#include "platform/platform.h"
#include "play/depth_of_field.h"
#include "play/exposure.h"
#include "play/frame_stats.h"
#include "play/ghost_car.h"
#include "play/lan_race.h"
#include "play/motion_blur.h"
#include "play/music_player.h"
#include "play/panic_marks.h"
#include "play/pause_menu.h"
#include "play/puddle_mirror.h"
#include "play/race_driver.h"
#include "play/race_opening.h"
#include "play/race_screen.h"
#include "play/race_sound.h"
#include "play/race_speech.h"
#include "play/replay_screen.h"
#include "play/screen_settings.h"
#include "play/touch_keys.h"
#include "play/track_effects.h"
#include "scene/car/car_model.h"
#include "scene/city/city_scene.h"
#include "scene/track/track_model.h"

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace play {

class PlayerControls;

class TrackSession {
public:
    struct Config {
        std::string gameDir;
        std::string track;  // the track's folder
        size_t route = 0;   // in its .tdf
        std::string timeOfDay = "noon";
        bool wet = false;
        // Free roam: the district's neighbours too, the city between them (a
        // small target has the district alone: TargetLimits::wholeCity).
        bool wholeCity = true;
        bool freeRoam = false;  // all the track's routes at once (docs/port/free-roam.md)
        game::WeatherPreset weather;
        std::string car;                       // a car on the pole (or driven); empty: none
        const assets::Paint* paint = nullptr;  // its paint; null: its own
        bool driving = false;                  // drive the car (a race when `race` is given)
        const game::RaceSpec* race = nullptr;
        // A race's cars and their dress made elsewhere (a career race's grid),
        // in grid order; null: from `race` (the arcade's and custom race's).
        const std::vector<game::RaceEntry>* entries = nullptr;
        const std::vector<assets::CarLook>* looks = nullptr;
        // With no player car (a watched career race): the car followed first.
        int spectated = 0;
        int raceNumber = 0;
        const game::Replay* replay = nullptr;  // play this back instead of driving
        // The attract demo (docs/formats/replays.md): the file's cars (the
        // entries, made from its records) put where its keys say, the demo
        // HUD; any button, or 80 % of the recording, leaves.
        const game::ReplayFile* attract = nullptr;
        bool attractTouch = false;  // ... the screen in use: TAP THE SCREEN TO EXIT
        float from = 0;             // a replay simulated up to here first
        bool autopilot = false, intro = true, motionBlur = true, widescreen = false, sound = true;
        bool depthOfField = true;  // the DOF option (the TV shots' trackside view)
        // The game's -rf switch: the depth of field on every camera, the
        // chase camera's too (a check of the effect, not a setting).
        bool forceDepthOfField = false;
        // (Testing) the screen split in two, the lower view following this
        // car (-1: one view).
        int secondView = -1;
        // Split screen's player 2 (docs/formats/split-screen.md): the
        // entries' second player car is theirs, the screen split top and
        // bottom. Their DRIVER1 controls on their device, their AUTO-GEARS,
        // HOLD BRAKE TO REVERSE and pad rumble; the rest is player 1's.
        struct SecondPlayer {
            // Their controls (none: player 1's files on their device); with
            // `playerControls`, from there, changed on their pause's CONTROLS.
            PlayerControls* playerControls = nullptr;
            std::vector<input::ActionMap> controls;
            input::Seat seat = input::Seat::player(1);
            bool autoGears = true, brakeReverses = false, rumble = true;
        };
        std::optional<SecondPlayer> secondPlayer;
        // Player 1's devices (split screen: what PRESS START left them, e.g.
        // the keyboard and wheel alone when player 2 took the only pad).
        input::Seat seat;
        bool xboxEffects = false, showCollision = false, record = false;
        int reflection = 3;      // the game's REFLECTION option, 0-3
        float sfxVolume = 1.0f;  // the AUDIO page's SFX, 0..1
        float stickSensitivity = 0.5f;
        bool steeringWheel = false, speedDependentSteering = true;  // the STEERING WHEEL page's rows
        bool multiTurnWheel = false;                                // the setup's MULTI-TURN WHEEL
        bool brakeReverses = false;  // the CONTROLS page's HOLD BRAKE TO REVERSE (with playerControls: theirs)
        // A lap or Show Off score to check against the route's record
        // (docs/formats/race-hud.md, "Lap records"): the route's world, the
        // player's car, the score. None: records are not kept.
        std::function<void(const std::string& world, const std::string& car, float score)> submitRecord;
        // Where this race's ghost is kept, if a mod has ghosts for its type
        // (docs/port/ghosts.md). None: no ghost.
        GhostCar::Store ghost;
        // The online stats (docs/formats/online.md, "What is reported"): a
        // best lap (seconds; top speed mph) or a Show Off score, with the
        // route's world, the car and its bhp. None: not logged in.
        struct OnlineResult {
            std::string world, car;
            int bhp = 0;
            float bestLap = 0, topSpeed = 0;
            int score = 0;  // a Show Off's
        };
        std::function<void(const OnlineResult&)> reportOnline;
        // A key prompt texture's UI action (a tap on the pause's prompts);
        // none: the prompts take no taps.
        std::function<std::string(const std::string&)> promptAction;
        bool forceFeedback = true;      // USE FORCE FEEDBACK
        float feedbackStrength = 0.5f;  // FORCE FEEDBACK STRENGTH
        bool autoGears = true;          // the GAME page's AUTO-GEARS
        bool hardAi = false;            // its A.I. DIFFICULTY is HARD
        float trackDetail = 0.75f;      // the GRAPHICS page's TRACK DETAIL, 0..1
        bool shadows = true;            // the GRAPHICS page's SHADOWS: the projected shadows too
        std::string controls;           // the user's controls file (empty: the default place)
        std::string settingsFolder;     // where the user's settings are (empty: the window's)
        std::string recordAudio;        // a WAV to save the race's sound in; empty: none
        gfx::DebugView debugView = gfx::DebugView::Shaded;
        ScreenSettings screen;
        // The game's pause menu on PAUSE, and "Quit Replay?" on the replay's
        // EXIT (off in the viewer, where Escape quits).
        bool pauseMenu = false;
        // A LAN race (play::LanRace): the session (kept by the caller) and
        // each car's player in it, in the entries' order.
        net::lan::LanSession* lan = nullptr;
        std::vector<LanRace::Key> lanCars;
        bool carsCollide = true;  // false: an online game's COLLISION NO
        bool pinkSlip = false;    // an online career pink slip (its quit question)
        // The game's exposure (play::Exposure; needs the motion blur's
        // image). The game sets it on (the viewer leaves it off; whether
        // the game runs it in a race is open); with `options`, only while
        // LIGHT FLARES is on.
        bool exposure = false;
        // (Testing) the puddles' mirror drawn in the screen's top right corner.
        bool showMirror = false;
        // (Testing) the car's reflection and shadows still drawn while paused.
        bool passesWhenPaused = false;
        // The player's options (null: the fields above as given). The race
        // takes them at its start and as the pause's OPTIONS changes them
        // (then `optionsChanged`; `saveOptions` as a page is left).
        game::Options* options = nullptr;
        // Where the player's controls are kept (the game's races): its
        // preset and CUSTOM's; none: options' preset and controls.toml.
        const PlayerControls* playerControls = nullptr;
        std::function<void()> optionsChanged, saveOptions;
        std::function<void(const std::string&)> uiSound;  // its menus' sounds (null: none)
        // Money as the game writes it (the name tags' stakes; null: "$1,000").
        std::function<std::string(int)> money;
        std::string notYet = "Not in Engstrom yet";  // its note for what the port has not got yet
        // The soundtrack (the app's, kept across races; null: none): a race
        // starts the next track as it loads and the next as one ends; the
        // pause holds it (docs/formats/audio-banks.md, "The soundtrack").
        MusicPlayer* music = nullptr;
        // A career race's respect (its HUD readout, messages and finish
        // lines; null: none).
        std::shared_ptr<game::RespectFeed> respect;
        // A championship this race is one of (docs/port/championship.md; null:
        // none): its standings follow the results, no RETRY.
        const game::Championship* championship = nullptr;
        bool career = false;      // a career race: its results offer no RETRY
        float bodyDamage = 0.0f;  // the player's car's saved body damage (career): lowers Show Off's multiplier
    };
    TrackSession(gfx::Device& device, platform::Window& window, const Config& config);
    ~TrackSession();
    TrackSession(const TrackSession&) = delete;
    TrackSession& operator=(const TrackSession&) = delete;

    // One frame of the race: its input, the race, the cameras. Leave: the
    // results' CONTINUE, the replay screen's EXIT, or the pause menu's
    // ABANDON RACE (a race left so is not judged: finishes() has nothing
    // of it).
    enum class Event { None, Leave };
    Event update(float seconds);
    // A LAN race: the session's events of this frame (its notices).
    void lanEvents(const std::vector<net::lan::SessionEvent>& events);
    // The pause menu opened as PAUSE opens it, at the next update (the pad
    // in use was disconnected: docs/port/frontend.md, "Prompts").
    void requestPause() { pauseRequested_ = true; }

    // The game's chase camera, or (false) the caller's own (the viewer's
    // orbit); switching to the chase camera puts it behind the car at once.
    void setChasing(bool on);
    bool chasing() const { return chasing_; }
    // The pause menu or the results are up (they take the mouse: its cursor shows).
    bool pointerMenuUp() const;
    // The mouse moved with no button held, to x, y (fractions of the
    // window): the pause menu takes the row under it.
    void hover(float x, float y);

    // A camera of the caller's, used when not chasing.
    struct View {
        core::Mat4 matrix;
        core::Vec3 eye;
        float distance = 0;  // from what it looks at (the far clip plane follows it)
    };
    // Draws the frame (begins and ends it). `elapsed`: seconds since the
    // program started (animations); `showHud`: the race's HUD on.
    void draw(const View& orbit, float seconds, float elapsed, bool showHud);

    // How the player's race went (for the arcade's pass rules): finished
    // and where, a sprint's standing after its heats so far (points, then
    // the total time), a Show Off score.
    struct Outcome {
        bool finished = false;
        int place = 0;
        int sprintStanding = 0;
        float showOffScore = 0;
        bool challengeFailed = false;
    };
    Outcome outcome() const;
    // Every car's finish (in the order the race was given its cars) and
    // the knocks counted against each crew: a career race's results.
    struct CarFinish {
        bool finished = false;
        float time = 0;
        // What the race left on the car: each damage cell's dent and the
        // failures latched.
        std::array<float, game::DentGrid::kCells> dents{};
        bool steering = false, turbo = false, leak = false, neonDamaged = false, neonGone = false;
        float tyreWear = 0, brakeWear = 0;  // game::CarWear
        float nitroTank = 0;                // what is left in it
        bool out = false;                   // out of an elimination
    };
    // Both of the live race (a replay played since does not change them).
    std::vector<CarFinish> carFinishes() const;
    std::array<int, 9> crewContacts() const;
    // A championship's race: each car's place as its standings counted them
    // (empty: left before, the race abandoned).
    const std::vector<int>& championshipPlaces() const { return championshipPlaces_; }
    // The live race's standings just before the first car finished, and
    // the race time then (a career race's respect gap).
    const std::vector<game::RaceSession::Standing>& standingsBeforeFinish() const;
    float standingsBeforeFinishTime() const;
    // (Testing) every car finishes now (game::RaceSession::finishNow).
    void finishNow() {
        if (driver_) driver_->finishNow();
    }
    // Every finish of the live race (not of a replay): the first run, and
    // each RETRY's. A sprint's comes as its results are left (its final
    // standings). The arcade judges them all: a win stays a win.
    const std::vector<Outcome>& finishes() const { return finishes_; }

    scene::TrackModel& track() { return *track_; }
    scene::CarModel* car() { return car_.get(); }
    RaceDriver* driver() { return driver_.get(); }
    const game::Replay& recording() const { return recording_; }
    core::Vec3 chasePosition() const { return chase_.position(); }
    const physics::CollisionMesh* collision() const { return collision_.get(); }
    // The viewer draws the collision over the scene (its own overlay).
    void setCollisionOverlay(std::function<void(gfx::Device&)> draw) { drawCollision_ = std::move(draw); }

private:
    // The car's reflection, as many faces as the REFLECTION option renders a frame.
    void renderReflection();
    void renderCarEnvironment(unsigned faces);
    void makeEffects();
    // What the live race left, kept as a replay of it starts.
    struct LiveResult {
        std::vector<CarFinish> cars;
        std::array<int, 9> contacts{};
        std::vector<game::RaceSession::Standing> beforeFinish;
        float beforeFinishTime = 0;
    };
    std::optional<LiveResult> liveResult_;
    LiveResult currentResult() const;
    // The race again from its start: live (RETRY: no intro; the pause's
    // RESTART: with the intro) or playing `play` back.
    void restart(const game::Replay* play, bool intro = false);
    // The pause menu's commands; true while it keeps the race frozen.
    bool paused(float seconds, Event& event);
    void cameras(float seconds, bool openingEnded);
    // The player's options (Config::options) into the config and the live
    // race: the HUD, the sound, the stick, the motion blur and exposure,
    // the reflection.
    // The wheel's force feedback or a pad's motors this frame (`racing`:
    // the player drives; otherwise the wheel rests).
    // The game's lap-record checks: the results' first update (the best
    // lap; Show Off its score) and a YES to the pause's RESTART or ABANDON.
    void submitBestLap();
    void submitShowOff(float score);
    void reportLap();
    void updateFeedback(float seconds, bool racing);
    void takeOptions();
    void applyOptions();
    void takeGestures();   // touch on the pause and the results
    void makeTouchKeys();  // from the options (none: not shown)
    void drawMirror();     // (testing) Config::showMirror
    // The cars' detail scale (scene::CarModel::detailScale): TRACK DETAIL and
    // the views' LOD factor, as the track's.
    float carDetail() const { return scene::CarModel::detailScale(track_->detailScale(), track_->lodFactor()); }
    void drawBlack();  // the whole view black (the TV road shot's)
    // Split screen (Config::secondPlayer, or the testing secondView): the
    // two views, top and bottom; the lower one's car.
    bool splitting() const;
    int secondTarget() const;
    bool splitRace() const;  // two players (not the testing secondView)
    static void splitGrid(std::vector<game::RaceEntry>& entries, std::vector<assets::CarLook>& looks);
    void drawSplit(float seconds, float elapsed, bool showHud);
    gfx::MeshId blackQuad_ = 0;
    gfx::MeshId mirrorQuad_ = 0;  // (testing) Config::showMirror's
    void applySceneOptions();
    bool exposureOn() const;

    gfx::Device& device_;
    platform::Window& window_;
    Config config_;
    std::unique_ptr<scene::CityScene> city_;  // free roam over the whole city; none: a race, or a district alone
    std::unique_ptr<scene::TrackModel> track_;
    std::unique_ptr<scene::CarModel> car_;
    gfx::TextureId environment_ = 0;
    std::unique_ptr<PuddleMirror> puddleMirror_;
    std::unique_ptr<physics::CollisionMesh> collision_;
    std::unique_ptr<input::Actions> actions_, uiActions_;       // DRIVER1 (racing), UI (the results menu)
    std::unique_ptr<input::Actions> secondActions_, secondUi_;  // split screen's player 2's DRIVER1 and UI
    // Player 2's CONTROLS page in their pause (with SecondPlayer::playerControls)
    // and the game's files it reads; their controls again after its DONE.
    std::unique_ptr<core::GameFiles> secondFiles_;
    bool firstSideways_ = false;  // player 1's pad a lone Joy-Con (applySidewaysLayout)
    std::unique_ptr<ControlsScreen> secondControls_;
    void secondControlsSaved();
    std::unique_ptr<RaceDriver> driver_;
    std::unique_ptr<GhostCar> ghost_;
    game::Replay recording_, lastRace_;  // the race as driven; what REPLAY plays
    SprintSeries sprintSeries_;
    std::vector<int> championshipPlaces_;
    std::unique_ptr<RaceScreen> screen_;
    std::unique_ptr<ReplayScreen> replayScreen_;
    // The replay's PLEASE WAIT (start_replay as REPLAY opens it,
    // restart_replay on RESTART and at its end): the race held for the
    // screen's 5 frames, then the replay from its start.
    std::unique_ptr<scene::UiScreen> replayWait_;
    float replayWaitTime_ = 0.0f;
    void waitForReplay(const char* window);
    std::unique_ptr<game::Weather> weather_;
    game::TrackZones zones_;
    std::unique_ptr<TrackEffects> effects_;
    std::unique_ptr<RaceSound> sound_;
    // A career race's speech (docs/formats/audio-banks.md, "Race speech"):
    // the player and who speaks; the crew mates' cars in grid order.
    std::unique_ptr<RaceSpeech> speech_;
    std::unique_ptr<game::CrewSpeech> crewSpeech_;
    std::vector<int> speechMates_;
    int speechRival_ = -1;  // its car, -1 none
    void startSpeech();
    void stepSpeech(float seconds);
    // The crew panel (docs/formats/career.md, "The crew panel"): a career
    // race's crew mates' rows on the HUD all race, and the crew orders.
    std::array<float, 3> rowBlink_{};  // s of blinking left, by row
    float blinkClock_ = 0;             // the blink's 0.25 s cycle
    std::array<bool, 6> orderHeld_{};  // the order keys last step
    std::vector<int> crewRows() const;
    void stepCrewPanel(float seconds);
    std::unique_ptr<RaceOpening> opening_;
    std::unique_ptr<LanRace> lan_;
    std::unique_ptr<MotionBlur> motionBlur_;
    std::unique_ptr<DepthOfField> depthOfField_;
    core::Vec3 followedPoint_;  // the followed car's point, as the cameras last saw it
    std::unique_ptr<Exposure> exposure_;
    std::unique_ptr<PauseMenu> pause_;
    std::unique_ptr<TouchKeys> touchKeys_;  // player 1's touch keys (a phone's, the Vita's)
    // The options they were made with (made again when these change).
    struct TouchMade {
        bool keys = false;
        std::string steering, style;
        bool operator!=(const TouchMade& o) const {
            return keys != o.keys || steering != o.steering || style != o.style;
        }
    };
    TouchMade touchMade_;
    bool touchAllowed_ = false;           // a race on one screen, its options given
    bool pointerMenus_ = false;           // the pause and the results by pointer (not attract)
    input::Gestures gestures_;            // taps and swipes on the pause and the results
    std::optional<uint64_t> barFinger_;   // the finger holding a pause page's bar
    std::optional<uint64_t> holdFinger_;  // ... or a slider's - or +
    bool pauseWaits_ = false;             // after a resume: PAUSE let go before it pauses again
    bool brakeReverses_ = false;          // player 1's HOLD BRAKE TO REVERSE (the touch keys' aside)
    bool pauseRequested_ = false;
    bool selectWaits_ = false;  // resumed with SELECT: the opening does not take it as a skip until let go
    std::function<void(gfx::Device&)> drawCollision_;  // the viewer's collision overlay, if any
    // A view's cameras (split screen: one per player): its chase camera,
    // the TV shots after its player's finish, the followed car's speed last
    // frame (the in-car lean), whether the finish's cut is done.
    struct ViewCameras {
        game::ChaseCamera chase;
        game::TvCamera tv;
        float lastForwardSpeed = 0;
        int lastFollowed = -1;
        bool finishCut = false;
    };
    std::array<ViewCameras, 2> views_;
    game::ChaseCamera& chase_ = views_[0].chase;  // view 0's: the only one outside split screen
    game::TvCamera& tv_ = views_[0].tv;
    // One view's cameras on car `target`, moved by `a` (null: no input).
    void followCar(ViewCameras& view, int target, const input::Actions* a, bool finished, float seconds,
                   bool openingEnded);
    bool chasing_ = false;
    bool driving_ = false;          // the player drives (the motion blur is made then)
    int followed_ = -1;             // the car the cameras follow; -1 the player's
    bool spectateHeld_ = false;     // a watched race's car switch held
    bool lanNetworkError_ = false;  // a LAN race's network lost: its box shown
    // The name tags (docs/formats/opponents.md, "Name tags"): by car, and
    // how long they still show (>= 0; else the panic marks).
    std::vector<NameTag> nameTags_;
    std::vector<std::pair<int, int>> tagStakes_;  // by car: the bet's and the side bet's stakes
    float nameTagTimer_ = 0;
    int frameNumber_ = 0;
    FrameStats frameStats_;  // the frame rate in the log
    int nextFace_ = 0;       // the reflection cube's next face, drawn in turn (TargetLimits)
    std::vector<Outcome> finishes_;
    bool playerFinished_ = false;  // the live run's player, as last seen
    // The force feedback's slots (the game's: two conditions, the push,
    // the rumble, the jolts) and its state.
    static constexpr int kSpring = 0, kDamper = 1, kPush = 2, kRumble = 3, kJolt = 4, kJoltPush = 5;
    game::WheelFeedback wheelFeedback_;
    bool feedbackAtRest_ = false;
};

} // namespace play
