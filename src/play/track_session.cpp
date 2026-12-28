#include "play/track_session.h"
#include "play/free_roam_city.h"

#include "game/hud/race_hud.h"

#include "assets/frontend/languages.h"

#include "play/controls_preset.h"
#include "play/player_controls.h"

#include "assets/track/track_collision.h"
#include "core/game_files.h"
#include "core/jobs.h"
#include "core/log.h"
#include "core/sections.h"
#include "core/text.h"
#include "game/camera/camera_lens.h"
#include "game/custom/custom_race.h"
#include "game/race/car_looks.h"
#include "game/race/car_value.h"
#include "game/race/race_track.h"
#include "game/race/show_off_zones.h"
#include "input/controls.h"
#include "platform/platform.h"
#include "play/panic_marks.h"
#include "play/target_limits.h"
#include "scene/environment.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>

namespace play {

namespace {

constexpr float kPi = 3.14159265f;

// The car's reflection: a cube of faces this many pixels across.
constexpr uint32_t kEnvironmentSide = 128;

// The memory left after a step of loading a race, where the system tells
// (the PS5's title heap): what each step costs.
void logMemory(const char* step) {
    if (!core::diagnosticsOn()) return;
    if (const std::string memory = platform::memoryNote(); !memory.empty()) {
        core::logDiagnostic(std::string("race load: ") + step + ", " + memory);
    }
}

} // namespace

TrackSession::TrackSession(gfx::Device& device, platform::Window& window, const Config& config)
    : device_(device), window_(window), config_(config) {
    frameStats_.watch(device_);
    takeOptions();
    const Config& c = config_;
    logMemory("start");
    std::optional<assets::District> district;
    if (c.freeRoam && c.wholeCity && targetLimits().wholeCity) city_ = loadCity(device_, c.gameDir, c.track, c.route);
    logMemory("city ground");
    if (c.freeRoam && !city_) {
        district = game::loadDistrict(c.gameDir, c.track, c.route);
        core::logDiagnostic("free roam: " + std::to_string(int(district->openArea())) + " m2 open, the route alone " +
                            std::to_string(int(district->firstRouteArea())) + ", " +
                            std::to_string(district->collision().edges.size() / 2) + " walls");
    }
    track_ = std::make_unique<scene::TrackModel>(device_, c.gameDir, c.track, c.route, c.timeOfDay, c.wet,
                                                 c.weather.atmosphere,
                                                 city_      ? &city_->district()
                                                 : district ? &*district
                                                            : nullptr,
                                                 city_ ? &city_->layout() : nullptr);
    if (city_) city_->load(*track_, c.timeOfDay, c.wet, c.weather.atmosphere);
    logMemory("track");
    // On a track the car reflects a cube rendered around it (the game
    // re-renders it as the car moves); the puddles' mirror in wet weather.
    if (!c.car.empty()) environment_ = device_.createRenderCube(kEnvironmentSide);
    if (c.wet) puddleMirror_ = std::make_unique<PuddleMirror>(device_);
    if (!c.car.empty()) {
        car_ = std::make_unique<scene::CarModel>(device_, c.gameDir, c.car, c.paint);
        const auto& grid = track_->route().grid;
        if (!grid.empty()) {
            const assets::GridPoint& pole = grid[0];
            car_->setPlacement(core::Mat4::translation({pole.position[0], pole.position[1], pole.position[2]}) *
                               core::Mat4::rotationY(pole.heading));
        }
        // As a race loads a car: headlights on at night or in the wet; a race
        // then switches the rest each frame (boh-model.md, "Lights").
        car_->setLights(false, false, track_->night() || c.wet);
        logMemory("player's car");
        renderCarEnvironment(scene::kAllFaces);
    }

    // Driving: the game's DRIVER1 controls move the car, seen through the
    // game's chase camera (or the caller's).
    const bool driving = c.driving && car_;
    if (driving) {
        track_->setDistanceCulling(true);  // as the game draws
        if (city_) city_->setDistanceCulling(true);
        chasing_ = true;
        chase_.setWidescreen(c.widescreen);
        views_[1].chase.setWidescreen(c.widescreen);
        driving_ = true;
        // The frame's capture (the motion blur, the exposure and the
        // camera cuts' transition take it).
        motionBlur_ =
            std::make_unique<MotionBlur>(device_, uint32_t(c.screen.windowWidth), uint32_t(c.screen.windowHeight));
        if (exposureOn()) exposure_ = std::make_unique<Exposure>(device_, targetLimits().exposureLate);
        depthOfField_ = std::make_unique<DepthOfField>(device_);
        core::GameFiles files(c.gameDir);
        files.mount("scripts.dat");
        // The player's preset (the CONTROLS page) in the game; the viewer
        // takes its --controls file, or the user's controls.toml.
        const std::string folder = c.settingsFolder.empty() ? window_.settingsFolder() : c.settingsFolder;
        auto controls = c.playerControls && c.controls.empty() ? c.playerControls->load(files)
                        : c.options ? loadPlayerControls(files, c.options->controlsPreset, folder, c.controls)
                                    : input::loadControls(files, input::userControlsFile(c.controls, folder),
                                                          assets::language().letter);
        // (A lone Joy-Con: its own layout, over whatever the preset.)
        firstSideways_ = applySidewaysLayout(controls, window_.devices(), c.seat);
        actions_ = std::make_unique<input::Actions>(controls, "DRIVER1", c.seat);
        if (c.secondPlayer) {
            // Their own (SecondPlayer::playerControls), else as given; none:
            // player 1's files, on player 2's device.
            if (c.secondPlayer->playerControls && c.secondPlayer->controls.empty()) {
                config_.secondPlayer->controls = c.secondPlayer->playerControls->load(files);
                config_.secondPlayer->brakeReverses = c.secondPlayer->playerControls->brakeReverses();
            }
            if (config_.secondPlayer->controls.empty()) config_.secondPlayer->controls = controls;
            if (applySidewaysLayout(config_.secondPlayer->controls, window_.devices(), c.secondPlayer->seat))
                config_.secondPlayer->brakeReverses = true;
            const auto& theirs = config_.secondPlayer->controls;
            secondActions_ = std::make_unique<input::Actions>(theirs, "DRIVER1", c.secondPlayer->seat);
            secondUi_ = std::make_unique<input::Actions>(theirs, "UI", c.secondPlayer->seat);
        }
        uiActions_ = std::make_unique<input::Actions>(controls, "UI", c.seat);
        // Player 1's touch keys in a race on one screen (docs/port/touch.md).
        touchAllowed_ = c.options && c.race && !c.secondPlayer && !c.replay && !c.attract;
        // The pause and the results by pointer (a finger, the mouse): in split
        // screen and replays too (the pause covers the screen; either
        // player's keys work it, so does the pointer).
        pointerMenus_ = c.options && !c.attract;
        makeTouchKeys();
        auto cld = track_->readRouteFile(".cld");
        if (!cld) throw std::runtime_error("the route has no collision (.cld)");
        collision_ = std::make_unique<physics::CollisionMesh>(city_      ? city_->ground().collision()
                                                              : district ? district->collision()
                                                                         : assets::parseTrackCollision(*cld, "cld"));
        core::logDiagnostic("collision: " + std::to_string(collision_->data().triangles.size()) + " triangles");
        game::RaceEntry alone;  // free driving: one car
        alone.car = c.car;
        alone.player = true;
        std::vector<game::RaceEntry> entries = {alone};
        int laps = 1000;                     // and no end
        std::vector<assets::CarLook> looks;  // how the race dresses its cars
        if (c.race) {
            const game::PartsData parts = game::loadPartsData(c.gameDir);
            if (c.entries) {
                entries = *c.entries;
                if (c.looks) looks = *c.looks;
            } else {
                entries = game::arcadeEntries(*c.race, game::loadCrews(c.gameDir), &parts.catalogue);
                looks = game::arcadeLooks(*c.race, entries, parts.carDefs, parts.catalogue,
                                          game::loadLookTables(c.gameDir));
            }
            laps = c.race->laps;
            if (c.secondPlayer && !c.entries) splitGrid(entries, looks);
            game::markBodyKit(entries, looks);  // the custom spoilers' and bumpers' downforce
            // The player's car again, in the race's livery; its HUD colours.
            for (size_t i = 0; i < entries.size() && i < looks.size(); ++i) {
                if (!entries[i].player) continue;
                if (looks[i].dials) {
                    config_.screen.hudOwnColours = true;
                    std::copy(looks[i].dialPanel, looks[i].dialPanel + 3, config_.screen.hudPanel);
                    std::copy(looks[i].dialText, looks[i].dialText + 3, config_.screen.hudText);
                }
                car_ = std::make_unique<scene::CarModel>(device_, c.gameDir, c.car, nullptr, &looks[i]);
                car_->setLights(false, false, track_->night() || c.wet);
                break;  // player 1's (split screen's player 2 is drawn with the rest)
            }
        }
        driver_ = std::make_unique<RaceDriver>(device_, c.gameDir, track_->route(), collision_.get(), entries, laps,
                                               c.race != nullptr, car_.get(), &looks);
        logMemory("the race's cars");
        // The ghost of a race driven alone, where a mod has them (ghosts.md).
        if (c.ghost.read && c.race && !c.replay && !c.attract && !c.lan && entries.size() == 1) {
            const game::GhostSettings ghosts = game::readGhostSettings();
            if (ghosts.on(c.race->finishSpeed > 0.0f ? "SpeedSprint" : c.race->type)) {
                ghost_ = std::make_unique<GhostCar>(device_, c.gameDir, c.car, looks.empty() ? nullptr : &looks[0],
                                                    ghosts, c.ghost);
                logMemory("the ghost");
            }
        }
        for (const game::RaceEntry& e : entries) tagStakes_.emplace_back(e.betStake, e.sideBetStake);
        if (city_ || district) {
            const game::FreeRoamSettings roam = game::readFreeRoamSettings();
            if (city_) {
                const scene::CityGround& ground = city_->ground();
                driver_->setFreeRoam(ground.roads(), ground.roadLines(), roam.nitrousWait, roam.nitrousFill);
            } else {
                driver_->setFreeRoam(district->roads(), district->roadLines(), roam.nitrousWait, roam.nitrousFill);
            }
        }
        driver_->setAutopilot(c.autopilot);
        driver_->setViewed(c.spectated);
        driver_->setAutoGears(c.autoGears);
        driver_->setHardAi(c.hardAi);
        // The views a mod adds to the camera button (docs/port/camera-views.md).
        const game::RaceViews views = game::readRaceViews();
        for (ViewCameras& v : views_) v.chase.setViews(views);
        // A mod's rivals (docs/port/rivals.md): a recording, the attract demo and
        // a race over the network keep the game's.
        if (c.race && !c.replay && !c.attract && !c.lan) driver_->setRivals(game::readRivalTuning());
        if (c.secondPlayer) {
            driver_->setSecondPlayer(c.secondPlayer->autoGears, c.secondPlayer->brakeReverses);
            core::logInfo(std::string("split screen: player 2 on pad ") + std::to_string(c.secondPlayer->seat.gamepad) +
                          ", auto gears " + (c.secondPlayer->autoGears ? "on" : "off") + ", brake reverses " +
                          (c.secondPlayer->brakeReverses ? "on" : "off"));
        }
        if (driver_->session().seats() > 1) {  // the split view's camera offsets (split-screen.md)
            for (ViewCameras& v : views_) v.chase.setSplit(true);
        }
        if (c.race) {
            driver_->setSprint(c.race->type == "Sprint");
            driver_->setWet(c.wet);
            driver_->setExtremeNitro(c.race->extremeNitro);
            driver_->setTestDrive(c.race->type == "TestDrive");
            if (c.race->finishSpeed > 0.0f) {
                driver_->setChallenge(game::RaceSession::Challenge::FinishSpeed, c.race->finishSpeed);
            } else {
                driver_->setChallenge(game::RaceSession::challengeOf(c.race->type), c.race->challenge);
            }
            if (c.race->type == "ShowOff") {
                const int value = game::arcadePlayerValue(*c.race, entries, game::loadPartsData(c.gameDir), c.gameDir);
                core::logDiagnostic("show off: car value " + std::to_string(value));
                driver_->setShowOff(3.0f, game::ShowOff::carMultiplier(value, c.bodyDamage));
                // Its bonus-move zones (the markers named Move... in the .dlh).
                std::vector<game::RaceSession::ShowOffArea> areas;
                if (const auto location = game::findRoute(c.gameDir, c.race->location)) {
                    areas = game::loadShowOffAreas(c.gameDir, *location, c.wet, track_->night());
                }
                core::logDiagnostic("show off: " + std::to_string(areas.size()) + " bonus-move zones");
                driver_->setShowOffZones(std::move(areas));
            }
            driver_->setElimination(c.race->elimination, c.race->eliminationSeconds);
            driver_->setAiLevel(c.race->aiLevel, c.race->aiLevelThrottle);
            driver_->setCareerGrid(c.race->career);
        }
        if (c.attract) {
            driver_->startCountdown(game::RaceSession::kKeysBeforeGo);
            driver_->playKeys(c.attract);
        }
        if (c.replay) {
            driver_->setHeat(c.replay->heat);
            driver_->startCountdown(c.replay->startHold);
            driver_->play(c.replay);
            if (c.from > 0) {
                driver_->skipTo(c.from);
                core::logDiagnostic("replay: simulated to " + std::to_string(driver_->time()) + " s");
            }
        }
        // Headlights on at night or in the wet, set once as the car loads.
        driver_->setHeadlights(track_->night() || c.wet);
        driver_->setStickSensitivity(c.stickSensitivity);
        driver_->setWheel(c.steeringWheel, c.speedDependentSteering, c.multiTurnWheel);
        brakeReverses_ = firstSideways_ || (c.playerControls ? c.playerControls->brakeReverses() : c.brakeReverses);
        driver_->setBrakeReverses(brakeReverses_ || (touchKeys_ && touchKeys_->shown()));
        // Recorded (to save it, and in a race for the results menu's REPLAY).
        // (A SOLO run records nothing: it has no results to replay from.)
        // (Nor does a career test drive: it has no results and no end.)
        if (c.record || (c.race && !c.replay && !c.attract && c.race->type != "Solo" && c.race->type != "TestDrive")) {
            recording_.race = c.raceNumber;
            driver_->record(&recording_);
        }
    }

    // A LAN race's watcher (no car of its own): hud_spectator, NEXT CAR
    // alone (docs/formats/front-end.md, "LAN").
    if (c.lan && driver_ && driver_->session().playerIndex() < 0) config_.screen.uiWindow = "hud_spectator";
    // A sprint's heats are kept from heat to heat (RaceScreen's results).
    const bool sprint = c.race && c.race->heats();
    if (city_) config_.screen.city = core::affineInverse(city_->ground().toWorld());
    screen_ = std::make_unique<RaceScreen>(device_, config_.screen, track_.get(), driver_.get(), c.race,
                                           sprint ? &sprintSeries_ : nullptr, config_.respect.get());
    screen_->setSound(config_.uiSound);
    screen_->setCareer(config_.career);
    screen_->setChampionship(config_.championship);
    // (NEXT CAR shows with two racers or more.)
    if (config_.screen.uiWindow == "hud_spectator" && screen_->window()) {
        for (const char* id : {"RP_NEXTCAR", "RP_NEXTCARTEXT"})
            screen_->window()->setVisible(id, driver_->session().carCount() >= 2);
    }
    if (driver_ && c.race) {
        // The name tags: the crew's name (language line 108 + crew; the
        // player's crew its own name), the driver's short name, the stakes.
        const std::vector<std::string>& strings = screen_->strings();
        const auto text = [&](size_t n) { return n < strings.size() ? strings[n] : std::string(); };
        const auto money = [&](int v) { return c.money ? c.money(v) : "$" + core::withThousands(v); };
        const game::RaceSession& session = driver_->session();
        nameTags_.resize(size_t(session.carCount()));
        for (int i = 0; i < session.carCount(); ++i) {
            if (i == session.playerIndex()) continue;
            const auto& car = session.car(i);
            NameTag& tag = nameTags_[size_t(i)];
            tag.crew = car.crew == 0 ? c.screen.crewName : text(size_t(108 + car.crew));
            tag.driver = car.driverName;
            tag.white = car.crew == 0;
            if (size_t(i) < tagStakes_.size()) {
                const auto [bet, side] = tagStakes_[size_t(i)];
                if (bet > 0) tag.bet = text(1929) + " " + money(bet);
                if (side > 0) tag.sideBet = money(side);
            }
        }
    }
    // The rain of a wet race (game::Weather), from the track's atmosphere.
    if (driver_) {
        const assets::AtmosphereFile atm(track_->atmosphereText());
        weather_ = std::make_unique<game::Weather>(&atm, uint32_t(std::max(1, c.raceNumber)));
    }
    makeEffects();
    // The buildings' glass: their static environment, once the flares are there.
    track_->renderStaticEnvironment([this](gfx::Device&, const core::Vec3& centre) {
        if (effects_) effects_->drawReflections(centre);
    });
    logMemory("effects");
    if (driver_ && c.sound && c.race && c.race->career && !c.replay && !c.attract) {
        speech_ = std::make_unique<RaceSpeech>(c.gameDir, assets::language().letter);
        startSpeech();
    }
    if (driver_ && c.sound) {
        sound_ = std::make_unique<RaceSound>(c.gameDir, *driver_, c.weather, c.wet, c.recordAudio);
        sound_->setVolume(c.sfxVolume);
        sound_->setPuddles(track_->puddles());
        if (effects_) sound_->setTrackSounds(*track_, effects_->defs());
        sound_->setGround(collision_.get());
    }
    // A LAN race: the other machines' cars driven by theirs; no track intro
    // (the start waits for the session's clock).
    if (driver_ && c.lan) lan_ = std::make_unique<LanRace>(*c.lan, c.lanCars, driver_->session());
    if (driver_) driver_->session().setCarsCollide(c.carsCollide);
    if (driver_ && c.race && !c.replay && !c.attract && c.intro && c.race->type != "Solo" && !c.lan) {
        opening_ = std::make_unique<RaceOpening>(c.gameDir, c.track, *track_, collision_.get(), *driver_, recording_);
    }
    // SOLO: no track intro, 4 s to the go (docs/formats/game-modes.md, "Custom race").
    // Free roam: none, there is nothing to start.
    if (driver_ && c.race && !c.replay && c.race->type == "Solo")
        driver_->startCountdown(c.freeRoam ? 0.0f : game::RaceSession::kSkippedIntro);
    // The attract demo: its HUD from the start, the director on the first
    // car (as every replay opens).
    if (driver_ && c.attract) {
        tv_.restart();
        replayScreen_ =
            std::make_unique<ReplayScreen>(device_, config_.screen, screen_->strings(), driver_->session().carCount());
        replayScreen_->setDemo(c.attractTouch);
        replayScreen_->opened();
    }
    if (driver_ && c.pauseMenu) {
        PauseMenu::OptionsHooks hooks;
        if (c.options) {
            hooks.options = c.options;
            hooks.changed = [this] {
                applyOptions();
                if (config_.optionsChanged) config_.optionsChanged();
            };
            hooks.save = config_.saveOptions;
            hooks.touch = touchAllowed_ && window_.devices().touchscreen;
        }
        if (c.secondPlayer && c.secondPlayer->playerControls) {
            secondFiles_ = std::make_unique<core::GameFiles>(c.gameDir);
            secondFiles_->mount("scripts.dat");  // the controls files
            secondControls_ = std::make_unique<ControlsScreen>(*secondFiles_, *c.secondPlayer->playerControls,
                                                               window_.devices(), screen_->strings());
            secondControls_->setSeat(c.secondPlayer->seat);
            hooks.secondControls = secondControls_.get();
            hooks.secondControlsSaved = [this] { secondControlsSaved(); };
        }
        pause_ = std::make_unique<PauseMenu>(device_, c.screen, screen_->strings(), c.uiSound, c.notYet, hooks);
        if (c.race && c.race->type == "TestDrive") pause_->setTestDrive();
        if (lan_) pause_->setLan(lan_->hosting());
        if (lan_) pause_->setPinkSlip(c.pinkSlip);
    }
    if (lan_ && screen_) screen_->setLan(lan_->hosting());
    // The soundtrack's next track, as the race has loaded (before the intro).
    if (c.music && driver_ && c.race) {
        c.music->setVolume(c.options ? c.options->music : 0.9f);
        c.music->setPaused(false);
        c.music->next();
    }
}

TrackSession::~TrackSession() {
    // Back to the menus: a wheel rests on the firm spring, as in the game's.
    if (config_.steeringWheel) {
        if (platform::ForceFeedback* ffb = window_.forceFeedback()) {
            ffb->stopAll();
            ffb->condition(kSpring, platform::ForceFeedback::Condition::Spring, 0.5f, 0.5f);
        }
    }
    effects_.reset();  // it refers to the track and the cars
    if (environment_) device_.destroyTexture(environment_);
    if (blackQuad_) device_.destroyMesh(blackQuad_);
    if (mirrorQuad_) device_.destroyMesh(mirrorQuad_);
}

void TrackSession::renderReflection() {
    // The reflection follows the car, as the game's REFLECTION option
    // sets: at 3 every face each frame, at 1 or 2 the even faces one frame
    // and the odd ones the next, at 0 not at all. A small target draws
    // fewer a frame (TargetLimits), in turn.
    if (config_.reflection == 0) return;
    const int faces = std::min(config_.reflection == 3 ? 6 : 3, targetLimits().reflectionFaces);
    if (faces == 6) {
        renderCarEnvironment(scene::kAllFaces);
    } else if (faces == 3) {
        renderCarEnvironment(frameNumber_ % 2 == 0 ? 0x15u : 0x2au);
    } else {
        unsigned mask = 0;
        for (int i = 0; i < faces; ++i) mask |= 1u << ((nextFace_ + i) % 6);
        nextFace_ = (nextFace_ + faces) % 6;
        renderCarEnvironment(mask);
    }
}

void TrackSession::renderCarEnvironment(unsigned faces) {
    const FrameStats::Timer timer(frameStats_, FrameStats::Part::Reflection);
    if (!car_ || !environment_) return;
    gfx::FrameParams environment;
    environment.zNear = 10.0f;
    environment.zFar = 2000000.0f;
    track_->setupFrame(environment);
    if (city_) city_->setView(environment);
    // Round the followed car (a watched race's stand-in model is not drawn).
    const bool spectating = driver_ && driver_->session().playerIndex() < 0;
    const core::Vec3 centre = (spectating ? driver_->playerPlacement() : car_->placement()).transformPoint({0, 100, 0});
    scene::renderEnvironment(
        device_, environment_, kEnvironmentSide, centre, environment,
        [&](gfx::Device& d, const scene::CubeFace& face) {
            track_->drawEnvironment(d, centre, face);
            if (city_) city_->drawEnvironment(d, centre, face);
            if (effects_) effects_->drawReflections(centre);
        },
        faces);
}

void TrackSession::makeEffects() {
    // The track's tunnels (game::TrackZones): in a wet race the camera is
    // under cover in one.
    zones_ = {};
    for (const auto& m : track_->markers()) zones_.add(m.name, m.shape, m.transform);
    // The cars whose lights flare: the race's, or the one on the track.
    std::vector<const scene::CarModel*> cars;
    for (int i = 0; driver_ && i < driver_->session().carCount(); ++i) cars.push_back(driver_->model(i));
    if (!driver_ && car_) cars.push_back(car_.get());
    effects_ = std::make_unique<TrackEffects>(device_, config_.gameDir, config_.track, *track_, config_.weather,
                                              collision_.get(), driver_.get(), std::move(cars),
                                              std::max(1, config_.raceNumber), config_.xboxEffects, splitRace());
    applySceneOptions();
    // The car's reflection again, now with the flares' reflections in it.
    if (car_) renderCarEnvironment(scene::kAllFaces);
}

void TrackSession::setChasing(bool on) {
    if (!driver_) return;
    chasing_ = on;
    if (on) chase_.snap();  // straight to its place behind the car
}

void TrackSession::startSpeech() {
    // docs/formats/audio-banks.md, "Race speech": the player's crew mates
    // (voices by crew-mate number: Amber's, Chief's, else Vito's) and the
    // rival leader.
    crewSpeech_.reset();
    speechMates_.clear();
    speechRival_ = -1;
    if (!speech_ || !speech_->loaded() || !driver_) return;
    const game::RaceSession& session = driver_->session();
    std::vector<game::CrewSpeech::Mate> mates;
    for (int i = 0; i < session.carCount(); ++i) {
        const auto& car = session.car(i);
        if (car.rivalVoice && session.playerIndex() != i) speechRival_ = i;
        if (car.crew != 0 || car.member == 0 || car.player) continue;
        speechMates_.push_back(i);
        mates.push_back({car.mate == 2 ? 1 : car.mate == 3 ? 2 : 0, car.ai.mode()});
    }
    const int rivalCrew = speechRival_ >= 0 ? session.car(speechRival_).crew : 0;
    crewSpeech_ = std::make_unique<game::CrewSpeech>(mates, rivalCrew, 1, game::CrewSpeech::loadLines());
    crewSpeech_->carCount = session.carCount();
}

void TrackSession::stepSpeech(float seconds) {
    if (!speech_ || !crewSpeech_ || !driver_) return;
    game::RaceSession& session = driver_->session();
    speech_->setVolume(config_.options ? config_.options->speech : 1.0f);
    speech_->update(seconds);
    if (session.phase() != game::RaceSession::Phase::Countdown && !speech_->busy()) {
        const int me = session.playerIndex();
        const auto carOf = [&](int i) {
            auto& car = session.car(i);
            game::CrewSpeech::Car out;
            const physics::Vehicle& v = *car.vehicle;
            out.place = car.place;
            out.lapsStarted = car.race.laps();
            out.finished = car.finished;
            out.nitroButton = v.nitroOn();
            out.nitroFitted = v.upgrades().nitroAmount > 0.0f;
            out.nitroLeft = v.nitroLeft();
            out.meter = car.ai.meter();
            out.spun = car.ai.spun();
            out.tailgated = car.ai.tailgated();
            out.mode = car.ai.mode();
            out.carMark = car.carMark;
            out.wallMark = car.wallMark;
            out.steeringDamaged = car.damage.steeringDamaged();
            out.playerBehind = me >= 0 && session.position(me) == car.place + 1;
            out.playerAhead = me >= 0 && session.position(me) == car.place - 1;
            return out;
        };
        std::vector<game::CrewSpeech::Car> mates;
        for (int i : speechMates_) mates.push_back(carOf(i));
        const game::CrewSpeech::Car rival = speechRival_ >= 0 ? carOf(speechRival_) : game::CrewSpeech::Car{};
        game::CrewSpeech::Player player;
        player.known = me >= 0;
        if (me >= 0) player.place = session.position(me);
        const int entry = crewSpeech_->tick(seconds, mates, rival, player);
        // The marks a line spoke of are spent.
        for (size_t k = 0; k < speechMates_.size(); ++k) {
            auto& car = session.car(speechMates_[k]);
            car.carMark = mates[k].carMark;
            car.wallMark = mates[k].wallMark;
            if (mates[k].easeOff) car.ai.startEaseOff(1);  // (its spin line: it eases off)
        }
        if (entry >= 0) speech_->queue(entry);
        // Its crew panel row blinks.
        for (size_t k = 0; k < mates.size() && k < rowBlink_.size(); ++k) {
            if (mates[k].popup) rowBlink_[k] = 1.0f;
        }
    }
    // While a line waits or plays, the effects and the soundtrack at half.
    const float duck = speech_->duck();
    if (sound_) sound_->setVolume(config_.sfxVolume * duck);
    // Show Off, with SFX over half: the soundtrack x the crowd's level. The
    // game sets it each frame and its speech update then fades back 0.12 of
    // the way (at 60 frames a second) unless a line is playing.
    float level = 1.0f;
    if (const game::ShowOff* so = session.showOff(); so && config_.options && config_.options->sfx > 0.5f) {
        const float l = so->musicLevel();
        level = speech_->busy() ? l : l + 0.12f * (1.0f - l);
    }
    if (config_.music) config_.music->setVolume((config_.options ? config_.options->music : 0.9f) * duck * level);
}

std::vector<int> TrackSession::crewRows() const {
    // The player's crew mates in the race, in grid order (the first three).
    std::vector<int> rows;
    if (!driver_ || !config_.race || !config_.race->career) return rows;
    const game::RaceSession& session = driver_->session();
    for (int i = 0; i < session.carCount() && rows.size() < 3; ++i) {
        const auto& car = session.car(i);
        if (car.crew == 0 && car.member != 0 && !car.player) rows.push_back(i);
    }
    return rows;
}

void TrackSession::stepCrewPanel(float seconds) {
    // docs/formats/career.md, "The crew panel": row k (1 at the bottom) the
    // k-th crew mate: its name, place and mode, coloured by its meter; a row
    // blinks after its mate's speech.
    const std::vector<int> rows = crewRows();
    if (rows.empty() || !screen_ || !screen_->window()) return;
    game::RaceSession& session = driver_->session();
    scene::UiScreen& w = *screen_->window();
    const std::vector<std::string>& strings = screen_->strings();
    const auto line = [&](int n) { return n >= 0 && size_t(n) < strings.size() ? strings[size_t(n)] : std::string(); };
    blinkClock_ -= seconds;
    if (blinkClock_ < 0.0f) blinkClock_ += 0.25f;
    const bool flash = (session.steps() & 1) != 0;
    for (size_t r = 0; r < 3; ++r) {
        const std::string text = "DPAD" + std::to_string(r + 1), icon = "DPADCONTROL0" + std::to_string(r + 1);
        const bool on = r < rows.size();
        w.setVisible(text, on);
        w.setVisible(icon, on);
        if (!on) continue;
        const auto& car = session.car(rows[r]);
        const int place = car.place, ten = place % 10;
        const int suffix = ten == 1 ? 37 : ten == 2 ? 38 : ten == 3 ? 39 : 40;  // st, nd, rd, th
        std::string row = car.driverName + " " + std::to_string(place) + line(suffix) + " " +
                          line(464 + std::clamp(car.ai.mode(), 0, 2));  // Low, Medium, High
        if (rowBlink_[r] > 0.0f && blinkClock_ < 0.1f) {
            row.clear();
            rowBlink_[r] -= seconds;
        }
        w.setText(text, row);
        const float meter = car.ai.meter();
        const float green =
            flash && meter > 1.9f ? 236.0f : std::round(std::clamp((2.0f - meter) * 118.0f, 0.0f, 236.0f));
        const float colour[4] = {236.0f / 255.0f, green / 255.0f, 1.0f / 255.0f, 1.0f};
        w.setTextColour(text, colour);
        w.setColour(icon, colour);  // (the port's key pictures in the row's colour; the game's stay white)
    }
    // The orders: up and down for rows 1, 2, 3 (each press once).
    static const char* const kOrders[6] = {"DRIVER_TACTICS_UP",   "DRIVER_TACTICS_DOWN", "DRIVER_TACTICS_RIGHT",
                                           "DRIVER_TACTICS_LEFT", "DRIVER_TACTICS3_UP",  "DRIVER_TACTICS3_DOWN"};
    for (size_t k = 0; k < 6; ++k) {
        const bool held = actions_->active(kOrders[k]);
        const size_t row = k / 2;
        if (held && !orderHeld_[k] && row < rows.size()) session.car(rows[row]).ai.order(k % 2 == 0 ? 1 : -1, 2);
        orderHeld_[k] = held;
    }
}

void TrackSession::waitForReplay(const char* window) {
    // A black PLEASE WAIT over everything; the race's sounds stop with it.
    replayWait_ = std::make_unique<scene::UiScreen>(device_, config_.screen.gameDir, window);
    if (config_.screen.uiAnchored) replayWait_->setLayout(scene::UiScreen::Layout::Anchored);
    if (config_.screen.uiScaledText) replayWait_->setTextSize(scene::UiScreen::TextSize::Scaled);
    replayWaitTime_ = 0.0f;
    if (sound_) sound_->setMuted(true);
    core::logInfo(std::string("replay: ") + window);
}

void TrackSession::restart(const game::Replay* play, bool intro) {
    frameStats_.reset();
    // The results menu's RETRY and REPLAY (docs/formats/race-hud.md, "The
    // finish"): the race again from its start, live or playing `play`
    // back, with 4 s to the go and no track intro. The pause menu's
    // RESTART ("The pause"): from the start of the opening, as the race
    // began, and a sprint from its first heat.
    const float hold = play ? play->startHold : config_.freeRoam ? 0.0f : game::RaceSession::kSkippedIntro;
    // The grid: the heat's (a RESTART from the pause starts the series again).
    if (intro) sprintSeries_.heat = 0;
    driver_->setHeat(sprintSeries_.heat);
    // A replay of the live race: what the race left is kept; a new live run
    // (RETRY, RESTART) leaves its own.
    if (play && !replayScreen_ && !config_.replay && !liveResult_) {
        liveResult_ = currentResult();
        core::logInfo("replay: the live race's result kept (" + std::to_string(liveResult_->cars.size()) +
                      " cars, standings at " + std::to_string(liveResult_->beforeFinishTime) + " s)");
    }
    // A replay's start leaves every car's tyres and brakes unworn, as the
    // game's does (docs/formats/car-dynamics.md, "Wear").
    if (play && liveResult_) {
        for (CarFinish& c : liveResult_->cars) c.tyreWear = c.brakeWear = 0;
    }
    if (!play) liveResult_.reset();
    driver_->restart(hold, play);
    if (ghost_ && !play) ghost_->restart();
    const bool solo = config_.race && (config_.race->type == "Solo" || config_.race->type == "TestDrive");
    if (!play && !solo) {
        recording_ = game::Replay{};
        recording_.race = config_.raceNumber;
        recording_.startHold = hold;
        recording_.heat = sprintSeries_.heat;
        driver_->record(&recording_);
    }
    opening_.reset();
    const bool sprint = config_.race && config_.race->heats();
    if (intro) {
        sprintSeries_ = {};
        if (config_.lan) sprintSeries_.heats = 1;  // a session's sprint: one heat
        if (config_.race && config_.intro && !solo) {
            opening_ = std::make_unique<RaceOpening>(config_.gameDir, config_.track, *track_, collision_.get(),
                                                     *driver_, recording_);
        }
    }
    if (exposure_) exposure_->reset();
    screen_ = std::make_unique<RaceScreen>(device_, config_.screen, track_.get(), driver_.get(), config_.race,
                                           sprint ? &sprintSeries_ : nullptr, config_.respect.get());
    screen_->setSound(config_.uiSound);
    screen_->setCareer(config_.career);
    screen_->setChampionship(config_.championship);
    for (ViewCameras& v : views_) v.finishCut = false;
    views_[1].tv.stop();
    views_[1].chase.setView(game::ChaseCamera::View::Near);
    views_[1].chase.snap();
    tv_.stop();
    chase_.setView(game::ChaseCamera::View::Near);
    chase_.snap();
    if (sound_) sound_->restart();
    if (speech_) {
        speech_->stop();
        if (play) {
            crewSpeech_.reset();  // (a replay says nothing)
        } else {
            startSpeech();
        }
    }
    if (play) {
        // Every replay opens on the director, restarted in each view on its
        // trackside camera ahead on the line (docs/formats/cameras.md, "Replays").
        tv_.restart();
        if (splitting()) views_[1].tv.restart();
        if (!replayScreen_) {
            replayScreen_ = std::make_unique<ReplayScreen>(device_, config_.screen, screen_->strings(),
                                                           driver_->session().carCount());
        }
        replayScreen_->play();
        replayScreen_->opened();
    } else {
        replayScreen_.reset();
        if (sound_) sound_->setMuted(false);
    }
    followed_ = -1;
    playerFinished_ = false;
    core::logInfo(play ? "results: REPLAY" : intro ? "pause: RESTART" : "results: RETRY");
}

void TrackSession::applySceneOptions() {
    // TRACK DETAIL (docs/formats/track.md, "`.d8g`"): the distance pairs'
    // scale, and no leaves below 0.1; SHADOWS: the projected shadows.
    track_->setDetailScale(0.66f + 1.5f * config_.trackDetail);
    track_->setRendererDetail(splitRace() ? 0.5f : 1.0f);  // split screen's half detail
    if (city_) city_->setDetail(0.66f + 1.5f * config_.trackDetail, 1.0f);
    if (effects_) effects_->setLeaves(config_.trackDetail >= 0.1f);
    if (effects_) effects_->setShadows(config_.shadows);
}

void TrackSession::submitBestLap() {
    // The player's best lap (none: 0, never a record). Split screen: the
    // faster of the two players' with the car that set it, under player
    // 1's name (docs/formats/split-screen.md).
    reportLap();
    if (!config_.submitRecord || !config_.race || !driver_) return;
    const game::RaceSession& s = driver_->session();
    if (s.playerIndex() < 0) return;
    float best = 0.0f;
    std::string car = config_.car;
    for (int seat = 0; seat < s.seats(); ++seat) {
        const int i = s.seatIndex(seat);
        const float lap = s.car(i).race.bestLap();
        if (lap > 0.0f && (best <= 0.0f || lap < best)) {
            best = lap;
            if (seat > 0) car = s.car(i).name;
        }
    }
    if (best > 0.0f) config_.submitRecord(config_.race->location, car, best);
}

void TrackSession::reportLap() {
    // A circuit's or a sprint's best lap (point to point never, the career
    // not: OPEN which of its races the original reports), the player's car.
    if (!config_.reportOnline || !config_.race || config_.race->career || !driver_) return;
    const std::string& type = config_.race->type;
    if (type != "Circuit" && type != "Sprint" && type != "Solo") return;
    const game::RaceSession& s = driver_->session();
    const int i = s.playerIndex();
    if (i < 0 || s.car(i).race.bestLap() <= 0.0f) return;
    Config::OnlineResult r;
    r.world = config_.race->location;
    r.car = s.car(i).name;
    r.bhp = s.car(i).bhp;
    r.bestLap = s.car(i).race.bestLap();
    r.topSpeed = s.car(i).topSpeed;
    config_.reportOnline(r);
}

void TrackSession::secondControlsSaved() {
    // Player 2's CONTROLS page's DONE: their controls again, from now on.
    Config::SecondPlayer& p2 = *config_.secondPlayer;
    p2.controls = p2.playerControls->load(*secondFiles_);
    p2.brakeReverses = p2.playerControls->brakeReverses();
    if (applySidewaysLayout(p2.controls, window_.devices(), p2.seat)) p2.brakeReverses = true;
    secondActions_ = std::make_unique<input::Actions>(p2.controls, "DRIVER1", p2.seat);
    secondUi_ = std::make_unique<input::Actions>(p2.controls, "UI", p2.seat);
    secondActions_->update(window_.devices(), 0.0);
    secondUi_->update(window_.devices(), 0.0);
    driver_->setSecondPlayer(p2.autoGears, p2.brakeReverses);
    core::logInfo("split screen: player 2's controls changed");
}

void TrackSession::submitShowOff(float score) {
    if (config_.submitRecord && config_.race) config_.submitRecord(config_.race->location, config_.car, score);
    if (config_.reportOnline && config_.race && !config_.race->career && driver_ &&
        driver_->session().playerIndex() >= 0) {
        Config::OnlineResult r;
        r.world = config_.race->location;
        r.car = driver_->session().car(driver_->session().playerIndex()).name;
        r.score = int(score);
        config_.reportOnline(r);
    }
}

void TrackSession::updateFeedback(float seconds, bool racing) {
    // docs/formats/force-feedback.md. A wheel (USE STEERING WHEEL) gets the
    // game's effects while the player drives (not on autopilot), from 10 s
    // before the go, with USE FORCE FEEDBACK; at rest (the pause, the
    // finish, a replay) a firm spring. A pad gets the motors.
    using FF = platform::ForceFeedback;
    const bool driving = racing && !config_.autopilot && driver_->session().countdown() < 10.0f;
    if (config_.steeringWheel) {
        FF* ffb = window_.forceFeedback();
        if (!ffb) return;
        if (!driving || !config_.forceFeedback) {
            if (!feedbackAtRest_) {
                ffb->stopAll();
                if (!driving) ffb->condition(kSpring, FF::Condition::Spring, 0.5f, 0.5f);
                feedbackAtRest_ = true;
                wheelFeedback_.reset();
            }
            return;
        }
        feedbackAtRest_ = false;
        const game::WheelEffects e = wheelFeedback_.update(driver_->feedbackCar(), config_.feedbackStrength, seconds);
        if (e.jolt == game::WheelEffects::Jolt::Side) ffb->constant(kJoltPush, e.joltMagnitude, 150.0f);
        if (e.jolt == game::WheelEffects::Jolt::Front || e.jolt == game::WheelEffects::Jolt::Rear)
            ffb->periodic(kJolt, FF::Wave::Square, e.joltMagnitude, 75.0f, 150.0f, 20.0f);
        if (e.airborne) {
            // Both front wheels off the ground: all but the jolts stop.
            for (int slot : {kSpring, kDamper, kPush, kRumble}) ffb->stop(slot);
            return;
        }
        ffb->condition(kSpring, FF::Condition::Spring, e.springCoefficient, e.springSaturation);
        ffb->condition(kDamper, FF::Condition::Damper, e.damper, 1.0f);
        ffb->constant(kPush, e.push);
        if (e.rumble) {
            ffb->periodic(kRumble, FF::Wave::Triangle, e.rumbleMagnitude, e.rumblePeriodMs);
        } else {
            ffb->stop(kRumble);
        }
        return;
    }
    // A pad: the two motors while driving (the game computes them, the PC
    // version drops them).
    if (!driving) return;
    const game::PadRumble r = driver_->takePadRumble();
    const int pad = config_.seat.gamepad;  // player 1's (none: no rumble)
    if (pad >= 0 && (r.low > 0.0f || r.high > 0.0f)) window_.rumble(size_t(pad), r.low, r.high, 100);
    // Split screen's player 2: their own pad, as their option says.
    const game::PadRumble second = driver_->takePadRumble(1);
    const auto& p2 = config_.secondPlayer;
    if (p2 && p2->rumble && p2->seat.gamepad >= 0 && (second.low > 0.0f || second.high > 0.0f)) {
        window_.rumble(size_t(p2->seat.gamepad), second.low, second.high, 100);
    }
}

void TrackSession::takeOptions() {
    if (!config_.options) return;
    const game::Options& o = *config_.options;
    config_.screen.kph = o.kph;
    config_.screen.trackMap = o.trackMap;
    config_.screen.driverAids = o.driverAids;
    config_.motionBlur = o.motionBlur;
    config_.depthOfField = o.depthOfField;
    config_.reflection = o.reflections;
    config_.stickSensitivity = o.steeringSensitivity;
    config_.steeringWheel = o.useWheel;
    config_.forceFeedback = o.forceFeedback;
    config_.feedbackStrength = o.forceFeedbackStrength;
    config_.speedDependentSteering = o.speedDependentSteering;
    config_.multiTurnWheel = o.multiTurnWheel;
    config_.sfxVolume = o.sfx;
    config_.autoGears = o.autoGears;
    config_.hardAi = o.aiDifficulty == 1;
    config_.trackDetail = o.trackDetail;
    config_.shadows = o.shadows;
}

bool TrackSession::exposureOn() const {
    // The game's GLOW option (LIGHT FLARES) gates it.
    return config_.exposure && (!config_.options || config_.options->lightFlares);
}

void TrackSession::applyOptions() {
    takeOptions();
    const Config& c = config_;
    if (screen_) screen_->setOptions(c.screen.kph, c.screen.trackMap, c.screen.driverAids);
    if (track_) applySceneOptions();
    if (sound_) sound_->setVolume(c.sfxVolume);  // (still muted while paused)
    if (c.music && c.options) c.music->setVolume(c.options->music);
    if (driver_) {
        driver_->setStickSensitivity(c.stickSensitivity);
        driver_->setWheel(c.steeringWheel, c.speedDependentSteering, c.multiTurnWheel);
        brakeReverses_ = firstSideways_ || (c.playerControls ? c.playerControls->brakeReverses() : c.brakeReverses);
        driver_->setBrakeReverses(brakeReverses_ || (touchKeys_ && touchKeys_->shown()));
        driver_->setAutoGears(c.autoGears);
        if (!driver_->replaying()) driver_->setHardAi(c.hardAi);  // (a replay plays its own back)
    }
    if (driving_) {
        if (exposureOn() && !exposure_) {
            exposure_ = std::make_unique<Exposure>(device_, targetLimits().exposureLate);
        } else if (!exposureOn()) {
            exposure_.reset();
        }
    }
}

void TrackSession::lanEvents(const std::vector<net::lan::SessionEvent>& events) {
    if (!lan_ || !screen_) return;
    for (const std::string& text : lan_->notices(events, screen_->strings())) screen_->notice(text, 3.0f);
    // The host gone: its box, and the race left on CONTINUE (english.txt
    // 1645 "The connection to the host has failed." over the pause when it
    // fell silent, 49 "Host has left the game" when it left).
    for (const net::lan::SessionEvent& e : events) {
        // A pink slip's opponent quit: quitting no longer forfeits the car.
        if (e.kind == net::lan::SessionEvent::Kind::PlayerLeft && pause_ && !e.timedOut &&
            e.machine != net::lan::LanTransport::kThisMachine)
            pause_->setPinkSlip(false);
        if (e.kind != net::lan::SessionEvent::Kind::Ended || !pause_) continue;
        const std::vector<std::string>& strings = screen_->strings();
        const size_t line = e.timedOut ? 1645 : 49;
        pause_->tellAndLeave(*uiActions_, line < strings.size() ? strings[line] : std::string(), e.timedOut);
        if (sound_) sound_->setMuted(true);
        if (speech_) speech_->setMuted(true);
        if (config_.music) config_.music->setPaused(true);
    }
}

bool TrackSession::paused(float seconds, Event& event) {
    // The pause menu, while it is up (docs/formats/race-hud.md, "The pause").
    switch (pause_->update(*uiActions_, seconds, secondUi_.get())) {
        case PauseMenu::Command::Leave:
            if (lan_ && lanNetworkError_) {
                lan_->leaveLost();
            } else if (lan_ && !pause_->tellingHostGone()) {
                lan_->quit(pause_->forfeiting());  // (the host gone: nothing to tell)
            }
            if (!replayScreen_ && !config_.replay) submitBestLap();  // ABANDON's YES
            event = Event::Leave;
            return true;
        case PauseMenu::Command::Restart:
            if (lan_) return true;                                   // (a LAN race has no restart: the session goes on)
            if (!replayScreen_ && !config_.replay) submitBestLap();  // RESTART's YES
            if (config_.music) config_.music->setPaused(false);      // the same track goes on
            restart(nullptr, true);                                  // (it moves from the next frame)
            selectWaits_ = true;                                     // the YES's SELECT does not skip the new intro
            return true;
        case PauseMenu::Command::Resume:
            // The replay's sound follows its screen; the race's comes back.
            if (sound_ && !replayScreen_) sound_->setMuted(false);
            if (speech_) speech_->setMuted(false);
            if (config_.music) config_.music->setPaused(false);
            if (replayScreen_) replayScreen_->holdKeys(*uiActions_);  // the NO's SELECT is not an icon's
            selectWaits_ = true;
            pauseWaits_ = true;
            // A lone Joy-Con's + / - closed it: let go, it is no new PAUSE.
            actions_->spendPresses();
            if (secondActions_) secondActions_->spendPresses();
            return true;
        case PauseMenu::Command::None:
            break;
    }
    return pause_->frozen();
}

void TrackSession::makeTouchKeys() {
    touchKeys_.reset();
    if (!touchAllowed_) return;
    const game::Options& o = *config_.options;
    touchMade_ = {o.touchKeys, o.touchSteering, o.touchStyle};
    // Keys off: made all the same, never shown, so taps still reach the
    // pause and the results.
    TouchKeys::Options keys;
    keys.keys = o.touchKeys;
    keys.steering = input::touchSteeringNamed(o.touchSteering).value_or(input::TouchSteering::Tilt);
    keys.style = touchStyleNamed(o.touchStyle).value_or(TouchStyle::Juiced);
    keys.manualGears = !config_.autoGears;
    keys.freeRoam = config_.freeRoam;
    touchKeys_ = std::make_unique<TouchKeys>(device_, config_.race->type, keys);
}

TrackSession::Event TrackSession::update(float seconds) {
    ++frameNumber_;
    if (!driver_) return Event::None;
    // The touch keys again when the pause's TOUCH page changed them.
    if (touchAllowed_) {
        const game::Options& o = *config_.options;
        if (TouchMade{o.touchKeys, o.touchSteering, o.touchStyle} != touchMade_) {
            makeTouchKeys();
            driver_->setBrakeReverses(brakeReverses_ || (touchKeys_ && touchKeys_->shown()));
        }
    }
    frameStats_.frame(driver_->session().steps(), device_.takeCost());
    const FrameStats::Timer timer(frameStats_, FrameStats::Part::Update);
    if (touchKeys_) {
        // The keys while the player drives: not in the intro, the pause, a
        // replay or after the finish. Hidden, a tap is the UI's SELECT (the
        // intro skipped, the results and the pause's row taken).
        const platform::Devices& devices = window_.devices();
        const bool driving = !replayScreen_ && !driver_->session().over() && !(pause_ && pause_->frozen()) &&
                             !(opening_ && opening_->inIntro()) && driver_->session().playerIndex() >= 0;
        const bool wasShown = touchKeys_->shown();
        touchKeys_->update(devices, seconds, driving, *actions_);
        // The keys have no REVERSE: while they show, the brake held at a
        // standstill reverses, whatever the CONTROLS page says.
        if (touchKeys_->shown() != wasShown) driver_->setBrakeReverses(brakeReverses_ || touchKeys_->shown());
        if (scene::UiScreen* hud = screen_->window()) hud->setTouchForm(touchKeys_->touchForm());
    }
    takeGestures();
    actions_->update(window_.devices(), seconds);
    uiActions_->update(window_.devices(), seconds);
    if (secondActions_) secondActions_->update(window_.devices(), seconds);
    if (secondUi_) secondUi_->update(window_.devices(), seconds);
    // A track at its end: the next, at once.
    if (config_.music && config_.music->update()) config_.music->next();
    // The pause: nothing of the race moves while it is up (the race, its
    // clock and countdown, the opening's cameras, the replay).
    Event event = Event::None;
    // The network lost (docs/formats/front-end.md, "LAN"): its box over the
    // pause, once; CONTINUE leaves the session for the main menu.
    if (lan_ && pause_ && !lanNetworkError_ && !pause_->tellingHostGone() && lan_->networkLost()) {
        lanNetworkError_ = true;
        const int me = driver_->session().playerIndex();
        pause_->tellNetworkError(*uiActions_, me >= 0 && !driver_->session().car(me).finished);
        if (sound_) sound_->setMuted(true);
        if (speech_) speech_->setMuted(true);
        if (config_.music) config_.music->setPaused(true);
    }
    // The host took everyone back to the lobby (gone, it says so first).
    if (lan_ && lan_->over() && !(pause_ && (pause_->tellingHostGone() || pause_->tellingNetworkError())))
        return Event::Leave;
    if (pause_ && paused(seconds, event)) {
        if (lan_) lan_->afterSteps(driver_->session(), true);  // the others see the car paused
        updateFeedback(seconds, false);                        // the pause: the wheel at rest
        if (config_.passesWhenPaused) renderReflection();
        return event;
    }
    // The replay's PLEASE WAIT: the race held for 5 of the game's frames
    // (1/60 s each), then the replay from its start.
    if (replayWait_) {
        replayWaitTime_ += seconds;
        if (replayWaitTime_ < 5.0f / 60.0f - 1e-4f) return Event::None;
        replayWait_.reset();
        restart(&lastRace_);
        return Event::None;
    }
    const bool live = !replayScreen_ && !config_.replay;
    if (live) {
        stepSpeech(seconds);
        stepCrewPanel(seconds);
    }
    const int me = driver_->session().playerIndex();
    const bool finished = driver_->session().over();
    // PAUSE opens it in a live race until the player's finish, the opening
    // included.
    const bool requested = pauseRequested_;
    pauseRequested_ = false;
    // Split screen: either player's PAUSE, until both have finished.
    const bool secondPaused = secondActions_ && secondActions_->active("PAUSE");
    // After a resume, the key that closed it (Android's Back is the game's
    // BACK and its PAUSE) pauses no more until let go.
    if (pauseWaits_ && actions_->value("PAUSE") < 0.5f && !(secondActions_ && secondActions_->value("PAUSE") >= 0.5f))
        pauseWaits_ = false;
    const bool firstPaused = actions_->active("PAUSE") && !pauseWaits_;
    if (pause_ && live && config_.race && !finished && (firstPaused || requested || (secondPaused && !pauseWaits_))) {
        const bool byFirst = firstPaused || requested;
        pause_->open(*uiActions_, driver_->session().seats(), byFirst ? 0 : 1, secondUi_.get());
        if (sound_) sound_->setMuted(true);
        if (speech_) speech_->setMuted(true);
        if (config_.music) config_.music->setPaused(true);
        return Event::None;
    }
    if (live && actions_->active("MAP")) screen_->toggleDistrictMap();
    // After a resume by SELECT the opening waits for it to be let go (it
    // would skip the intro).
    if (selectWaits_ && uiActions_->value("SELECT") < 0.5f) selectWaits_ = false;
    // A watched race (no player car): NEXT CAR follows the car one place
    // ahead, SELECT the one behind, round (docs/formats/career.md,
    // "Watching"), and the name tags show for 2 s.
    if (live) {
        nameTagTimer_ -= seconds;
        for (const char* order : {"DRIVER_TACTICS_UP", "DRIVER_TACTICS_RIGHT", "DRIVER_TACTICS_DOWN",
                                  "DRIVER_TACTICS_LEFT", "DRIVER_TACTICS3_UP", "DRIVER_TACTICS3_DOWN"}) {
            // (A LAN race: the crew orders' four only.)
            if (lan_ && std::string(order).rfind("DRIVER_TACTICS3", 0) == 0) continue;
            if (actions_->active(order)) nameTagTimer_ = 2.0f;
        }
    }
    if (me < 0 && live && lan_) {
        // A LAN watcher: SELECT the next racer round the session's table; the
        // followed car's player gone, the next at once.
        const bool next = uiActions_->active("SELECT");
        const int now = driver_->viewedIndex();
        if ((next && !spectateHeld_) || lan_->gone(now)) {
            const int to = lan_->nextToWatch(now);
            if (to >= 0 && to != now) {
                driver_->setViewed(to);
                core::logInfo("race: watching car " + std::to_string(to));
            }
        }
        spectateHeld_ = next;
    } else if (me < 0 && live) {
        const bool ahead = uiActions_->active("SELECT2"), behind = uiActions_->active("SELECT");
        if ((ahead && !spectateHeld_) || (behind && !spectateHeld_)) {
            nameTagTimer_ = 2.0f;
            const game::RaceSession& session = driver_->session();
            const int n = session.carCount();
            const int place = session.position(driver_->viewedIndex());
            const int want = ((place - 1 + (ahead ? -1 : 1)) % n + n) % n + 1;
            for (int i = 0; i < n; ++i) {
                if (session.position(i) == want) driver_->setViewed(i);
            }
        }
        spectateHeld_ = ahead || behind;
    }
    bool openingEnded = false;
    if (opening_ && opening_->active() &&
        opening_->update(seconds, *actions_, selectWaits_ ? *actions_ : *uiActions_)) {
        openingEnded = true;
        chase_.setView(game::ChaseCamera::View::Near);
        chase_.snap();
    }
    if (replayScreen_) {
        // The attract demo: a tap or a click ends it too ("PRESS ANY BUTTON",
        // and a phone has only its screen).
        if (config_.attract) {
            const std::vector<platform::PointerEvent>& events = window_.devices().pointerEvents;
            if (std::any_of(events.begin(), events.end(), [](const platform::PointerEvent& e) {
                    return e.kind == platform::PointerEvent::Kind::Down;
                })) {
                replayScreen_.reset();
                return Event::Leave;
            }
        }
        // The replay screen's controls (docs/formats/race-hud.md,
        // "The replay"), then the race at its speed.
        switch (replayScreen_->update(*uiActions_)) {
            case ReplayScreen::Command::Exit:
                if (pause_ && !config_.attract) {  // the game asks "Quit Replay?"
                    pause_->askQuitReplay(*uiActions_);
                    if (sound_) sound_->setMuted(true);
                    return Event::None;
                }
                replayScreen_.reset();
                return Event::Leave;
            case ReplayScreen::Command::Restart:
                waitForReplay("restart_replay");
                return Event::None;
            case ReplayScreen::Command::ChangeView:
                // TV shots -> near chase -> far chase -> TV shots; split
                // screen: both views (split-screen.md, "Replay").
                for (int i = 0; i < (splitting() ? 2 : 1); ++i) {
                    ViewCameras& v = views_[size_t(i)];
                    if (v.tv.active()) {
                        v.tv.stop();
                        v.chase.setView(game::ChaseCamera::View::Near);
                    } else if (v.chase.isNear()) {
                        v.chase.setView(game::ChaseCamera::View::Far);
                    } else {
                        v.tv.cut();
                    }
                }
                break;
            case ReplayScreen::Command::NextCar: {
                // The next car in the race's order, round to the first;
                // the director starts again on it: a frame from where the
                // view was, looking at it, then the cut to a new shot.
                const int carCount = driver_->session().carCount();
                const int current = followed_ >= 0 ? followed_ : driver_->viewedIndex();
                followed_ = (current + 1) % carCount;
                const bool shot = tv_.active() && tv_.mode() != 0;
                tv_.hold(shot ? tv_.position() : chase_.position(), shot ? tv_.lensScale() : chase_.lensScale());
                break;
            }
            case ReplayScreen::Command::None:
                break;
        }
        seconds = replayScreen_->raceSeconds(seconds);
        if (sound_) sound_->setMuted(!replayScreen_->soundOn());
        // At the recording's end the screen goes black and it starts again
        // (it loops).
        // The attract demo ends at 80 % of its recording (docs/formats/replays.md).
        if (config_.attract && driver_->session().keyTime() >= 0.8f * config_.attract->length) {
            replayScreen_.reset();
            return Event::Leave;
        }
        if (!config_.attract && driver_->time() >= lastRace_.seconds()) {
            waitForReplay("restart_replay");
            return Event::None;
        }
    }
    // The race's steps run as a job while the car's reflection is drawn: it
    // reads the car models and the track, which the steps leave alone (the
    // models are placed after them), so it shows where the car was a frame
    // ago. Nothing else here reads the race till they are done.
    const bool stepping = !opening_ || !opening_->active();
    if (stepping) {
        if (lan_) lan_->beforeSteps(driver_->session());
        const physics::VehicleControls controls = driver_->takeControls(*actions_, seconds);
        if (secondActions_) driver_->takeSeatControls(1, *secondActions_, seconds);
        core::Jobs::Ticket steps = core::jobs().start([this, controls, seconds] {
            static core::Section& section = core::section("race: steps (job)");
            const core::SectionTimer timer(section);
            driver_->simulate(controls, seconds);
        });
        renderReflection();
        // (The frame's wait for the steps beyond the reflection.)
        const FrameStats::Timer physics(frameStats_, FrameStats::Part::Physics);
        steps.wait();
        driver_->placeModels(seconds);
        if (ghost_ && live) ghost_->update(driver_->session(), seconds);
        if (lan_) lan_->afterSteps(driver_->session(), false);
    } else {
        renderReflection();
    }
    // The live run's finish (a circuit's, a point-to-point's, Show Off's time
    // up, a challenge's end): kept as it happens.
    const bool sprint = config_.race && config_.race->heats();
    const bool nowFinished = driver_->session().over();
    if (live && nowFinished && !playerFinished_ && !sprint) finishes_.push_back(outcome());
    playerFinished_ = nowFinished;
    // A results window just opened: the lap-record check (the race's best
    // lap; Show Off's score, whole).
    switch (screen_->takeResultsOpened()) {
        case RaceScreen::Results::Race:
        case RaceScreen::Results::Sprint:  // every heat
            if (live) submitBestLap();
            break;
        case RaceScreen::Results::ShowOff:
            if (live && driver_->session().showOff()) submitShowOff(std::trunc(driver_->session().showOff()->score()));
            break;
        case RaceScreen::Results::None:
            break;
    }
    // A LAN race's results stay till the host goes back to the lobby, or
    // their row's question is answered YES.
    RaceScreen::Choice choice = replayScreen_ ? RaceScreen::Choice::None : screen_->menu(*uiActions_);
    if (lan_ && choice == RaceScreen::Choice::Continue && pause_) {
        pause_->askLeaveLan(*uiActions_);
        choice = RaceScreen::Choice::None;
    }
    if (choice == RaceScreen::Choice::Standings) {
        // (Counted once: a replay from there repeats the race.)
        if (championshipPlaces_.empty()) championshipPlaces_ = screen_->places();
        screen_->showStandings(championshipPlaces_);
    }
    if (choice == RaceScreen::Choice::Continue) {
        if (live && sprint) finishes_.push_back(outcome());  // the final standings
        return Event::Leave;
    }
    if (choice == RaceScreen::Choice::Retry) restart(nullptr);
    if (choice == RaceScreen::Choice::NextHeat) {
        // The heat's points and times carry on; the next heat starts
        // from the grid (restart_race: heat + 1).
        const std::vector<int> points = screen_->heatPoints();
        const std::vector<float> times = screen_->heatTimes();
        sprintSeries_.points.resize(points.size(), 0);
        sprintSeries_.times.resize(times.size(), 0.0f);
        for (size_t i = 0; i < points.size(); ++i) {
            sprintSeries_.points[i] += points[i];
            sprintSeries_.times[i] += times[i];
        }
        ++sprintSeries_.heat;
        restart(nullptr);
    }
    if (choice == RaceScreen::Choice::Replay) {
        lastRace_ = !recording_.steps.empty() ? recording_ : config_.replay ? *config_.replay : recording_;
        waitForReplay("start_replay");
        return Event::None;
    }
    driver_->setPlayerHorn(actions_->value("DRIVER_HORN") > 0.5f);
    updateFeedback(seconds, live && !playerFinished_);
    if (!config_.race && frameNumber_ % 30 == 0 && core::diagnosticsOn()) {
        const physics::Vehicle& car = driver_->player();
        core::logDiagnostic("speed " + std::to_string(int(std::fabs(car.forwardSpeed()) * 3.6f)) + " km/h, gear " +
                            (car.gear() == 0   ? std::string("R")
                             : car.gear() == 1 ? std::string("N")
                                               : std::to_string(car.gear() - 1)) +
                            ", " + std::to_string(int(car.rpm())) + " rpm");
    }
    if (chasing_) cameras(seconds, openingEnded);
    return Event::None;
}

void TrackSession::cameras(float seconds, bool openingEnded) {
    const int target = followed_ >= 0 ? followed_ : driver_->viewedIndex();
    const game::RaceSession& session = driver_->session();
    // Split screen: each half follows its player and cuts to the TV shots
    // at their own finish (docs/formats/split-screen.md); one view: at the race's end.
    const bool split = splitting();
    followCar(views_[0], target, actions_.get(), split ? session.car(target).finished : session.over(), seconds,
              openingEnded);
    if (split) {
        const int second = secondTarget();
        // (A replay is player 1's to work.)
        followCar(views_[1], second, replayScreen_ ? nullptr : secondActions_.get(),
                  session.seats() > 1 && session.car(second).finished, seconds, openingEnded);
    }
    const core::Mat4 p = driver_->placement(target);
    followedPoint_ = {p.m[3], p.m[7], p.m[11]};
}

void TrackSession::followCar(ViewCameras& view, int target, const input::Actions* a, bool finished, float seconds,
                             bool openingEnded) {
    const physics::Vehicle& car = *driver_->session().car(target).vehicle;
    // The player's finish cuts to the near chase view (mode 0), then the
    // TV shots (game::TvCamera; cameras.md, "TV shots (after the finish)").
    const bool sprint = config_.race && config_.race->type == "Sprint";
    if (finished && !view.finishCut && !replayScreen_) {  // (a replay's director runs on)
        view.chase.setView(game::ChaseCamera::View::Near);
        if (!sprint) view.tv.start();  // a sprint keeps the chase view (race-finish §2)
    }
    view.finishCut = finished;
    if (a && a->active("CHANGE_CAMERA") && !openingEnded) {
        // During the TV shots a press goes back to the near chase for good.
        if (view.tv.active() && view.tv.mode() != 0) {
            view.tv.stop();
            view.chase.setView(game::ChaseCamera::View::Near);
        } else {
            view.tv.stop();
            view.chase.nextView();
        }
    }
    game::ChaseCamera::Inputs in;
    in.pan = a ? a->value("DRIVER_CAMERA_PAN") : 0.0f;
    in.rearView = a && a->value("REAR_VIEW") > 0.5f;
    // What the zoom and shake react to: nitro, speed, the wheels' slip.
    in.nitro = car.nitroOn();
    in.forwardSpeed = car.forwardSpeed();
    float spin = 0, slide = 0, lateral = 0;
    for (const auto& w : driver_->session().car(target).effects.wheels()) {
        spin = std::max(spin, std::fabs(w.spin));
        slide = std::max(slide, std::fabs(w.slide));
        lateral = std::max(lateral, std::fabs(w.lateral));
    }
    in.slip = spin + slide + lateral;
    // The in-car view's lean: the acceleration along the nose (from the
    // speed's change over the frame) and the roll rate.
    if (seconds > 0.0f) {
        in.acceleration = target == view.lastFollowed ? (car.forwardSpeed() - view.lastForwardSpeed) / seconds : 0.0f;
        view.lastForwardSpeed = car.forwardSpeed();
        view.lastFollowed = target;
    }
    in.rollRate = car.localAngularVelocity().z;
    in.crash = driver_->session().car(target).crash;  // the crash jolt
    const std::string carId = core::toLower(driver_->session().car(target).name);
    in.car = carId;  // (some views' place on it)
    const core::Vec3 v = car.velocity();
    view.chase.update(driver_->placement(target), std::sqrt(core::dot(v, v)), seconds, in, collision_.get());
    if (view.tv.active()) {  // (a watched race: the followed car)
        const game::RaceSession& session = driver_->session();
        game::TvCamera::Inputs t;
        t.car = driver_->placement(target);
        t.velocity = v;
        t.forwardSpeed = car.forwardSpeed();
        t.lineDistance = session.car(target).progress.lineDistance();
        t.line = &session.line();
        t.walls = collision_.get();
        // The slipstream pair: the car it is in the slipstream of, and one in
        // its own (the game keeps the last such).
        int ahead = session.car(target).slipstreamOf, behind = -1;
        for (int i = 0; i < session.carCount(); ++i) {
            const core::Mat4 p = session.car(i).vehicle->placement();
            t.others.push_back({p.m[3], p.m[7], p.m[11]});
            if (i != target && session.car(i).slipstreamOf == target) {
                t.chased = true;
                behind = i;
            }
        }
        for (int i : {ahead, behind}) {
            if (i >= 0 && i != target && i < session.carCount()) t.partners.push_back(t.others[size_t(i)]);
        }
        t.chaseLens = view.chase.lensScale();
        view.tv.update(t, seconds);
    }
}

TrackSession::LiveResult TrackSession::currentResult() const {
    LiveResult r;
    if (!driver_) return r;
    const game::RaceSession& session = driver_->session();
    for (int i = 0; i < session.carCount(); ++i) {
        const auto& car = session.car(i);
        const game::CarDamage& d = car.damage;
        r.cars.push_back({car.finished, car.finishTime, d.cellDents(), d.steeringDamaged(), d.turboBlown(),
                          d.nitroLeaking(), d.neonDamaged(), d.neonGone(), car.wear.tyres(), car.wear.brakes(),
                          car.vehicle->nitroLeft(), car.out});
    }
    r.contacts = session.crewContacts();
    r.beforeFinish = session.standingsBeforeFinish();
    r.beforeFinishTime = session.standingsBeforeFinishTime();
    return r;
}

std::vector<TrackSession::CarFinish> TrackSession::carFinishes() const {
    return liveResult_ ? liveResult_->cars : currentResult().cars;
}

std::array<int, 9> TrackSession::crewContacts() const {
    return liveResult_ ? liveResult_->contacts : currentResult().contacts;
}

const std::vector<game::RaceSession::Standing>& TrackSession::standingsBeforeFinish() const {
    static const std::vector<game::RaceSession::Standing> kNone;
    if (liveResult_) return liveResult_->beforeFinish;
    return driver_ ? driver_->session().standingsBeforeFinish() : kNone;
}

float TrackSession::standingsBeforeFinishTime() const {
    if (liveResult_) return liveResult_->beforeFinishTime;
    return driver_ ? driver_->session().standingsBeforeFinishTime() : 0.0f;
}

TrackSession::Outcome TrackSession::outcome() const {
    Outcome o;
    if (!driver_) return o;
    const game::RaceSession& session = driver_->session();
    const int me = session.playerIndex();
    if (me < 0) return o;
    o.finished = session.car(me).finished;
    o.place = session.car(me).place;
    if (const game::ShowOff* so = session.showOff()) o.showOffScore = so->score();
    o.challengeFailed = session.challengeFailed();
    if (config_.race && config_.race->heats()) {
        // The heats so far and this one (docs/formats/game-modes.md, "Sprint").
        const std::vector<int> heat = screen_->heatPoints();
        const std::vector<float> times = screen_->heatTimes();
        const auto points = [&](size_t k) {
            return (k < sprintSeries_.points.size() ? sprintSeries_.points[k] : 0) + (k < heat.size() ? heat[k] : 0);
        };
        const auto total = [&](size_t k) {
            return (k < sprintSeries_.times.size() ? sprintSeries_.times[k] : 0.0f) +
                   (k < times.size() ? times[k] : 0.0f);
        };
        o.sprintStanding = 1;
        for (int i = 0; i < session.carCount(); ++i) {
            if (i == me) continue;
            const size_t a = size_t(i), b = size_t(me);
            if (points(a) > points(b) || (points(a) == points(b) && total(a) < total(b))) ++o.sprintStanding;
        }
    }
    return o;
}

void TrackSession::splitGrid(std::vector<game::RaceEntry>& entries, std::vector<assets::CarLook>& looks) {
    // Split screen's race (docs/formats/split-screen.md, "The race"): the
    // two players' cars alone, player 1 on pole, player 2 beside: player
    // 1's entry and the next one (a custom race's player 2's; an arcade
    // race's first opponent in the viewer's test), made player 2's.
    size_t first = 0;
    while (first < entries.size() && !entries[first].player) ++first;
    if (first >= entries.size() || entries.size() < 2) return;
    const size_t second = first + 1 < entries.size() ? first + 1 : 0;
    std::vector<game::RaceEntry> two = {entries[first], entries[second]};
    two[1].player = true;
    two[1].driver = 0;
    if (looks.size() == entries.size()) looks = {looks[first], looks[second]};
    entries = std::move(two);
    core::logInfo("split screen: two players");
}

bool TrackSession::splitting() const {
    return chasing_ && driver_ && secondTarget() >= 0;
}

bool TrackSession::splitRace() const {
    return driver_ && driver_->session().seats() > 1;
}

int TrackSession::secondTarget() const {
    if (!driver_) return -1;
    const game::RaceSession& session = driver_->session();
    if (session.seats() > 1) return session.seatIndex(1);
    return config_.secondView < session.carCount() ? config_.secondView : -1;
}

void TrackSession::drawSplit(float seconds, float elapsed, bool showHud) {
    const float width = float(config_.screen.windowWidth), height = float(config_.screen.windowHeight);
    const float uiWidth = config_.screen.layoutWidth();  // the menus' and the HUD's (the 3D's is `width`)
    track_->update(elapsed);
    const bool frozen = pause_ && pause_->frozen();
    const float sceneSeconds = frozen ? 0.0f : seconds;
    track_->animate(sceneSeconds);
    if (weather_) weather_->update(sceneSeconds);
    // The two views, each drawn into its half (y down: the top first): its
    // chase camera, or its TV shot once its player has finished.
    struct Half {
        core::Mat4 view;
        core::Vec3 eye;
        float lensScale;
        int hidden;  // the car not drawn (its own, in the in-car view), -1 none
        float rect[4];
        bool black = false;  // its TV shot with a car right over the camera (cameras.md, "TV shots")
    };
    const int targets[2] = {followed_ >= 0 ? followed_ : driver_->viewedIndex(), secondTarget()};
    // The opening (the track intro, the pre-start): its camera in both
    // halves, the two views playing it together, with no cut transition.
    core::Mat4 openingView;
    core::Vec3 openingEye;
    float openingLens = 1.0f;
    const bool opening = opening_ && opening_->camera(openingView, openingEye, openingLens);
    Half halves[2];
    for (int i = 0; i < 2; ++i) {
        if (opening) {
            halves[i] = {openingView, openingEye, openingLens, -1, {0.0f, i * 0.5f, 1.0f, 0.5f}};
            continue;
        }
        const ViewCameras& cams = views_[size_t(i)];
        const bool shot = cams.tv.active() && cams.tv.mode() != 0;
        halves[i] = {shot ? cams.tv.viewMatrix() : cams.chase.viewMatrix(),
                     shot ? cams.tv.position() : cams.chase.position(),
                     shot ? cams.tv.lensScale() : cams.chase.drawnLensScale(),
                     !shot && cams.chase.hidesCar() ? targets[i] : -1,
                     {0.0f, i * 0.5f, 1.0f, 0.5f},
                     shot && cams.tv.black()};
    }
    gfx::FrameParams frame;
    frame.debugView = config_.debugView;
    frame.zFar = 2000000.0f;
    frame.zNear = frame.zFar / 100000.0f;
    frame.environmentMap = car_ ? environment_ : 0;
    frame.view = halves[0].view;
    frame.cameraPosition = halves[0].eye;
    track_->setupFrame(frame);
    if (effects_) effects_->hideCar(-1);
    if (effects_ && !frozen) effects_->renderShadows(halves[0].eye, config_.widescreen);
    const bool sheltered = config_.weather.wet && zones_.inside(game::TrackZones::Kind::Tunnel, halves[0].eye);
    core::Jobs::Ticket soundJob;
    if (sound_) {
        std::vector<bool> bursts = effects_ ? effects_->crashBursts() : std::vector<bool>{};
        const core::Vec3 eye = halves[0].eye;
        const core::Mat4 view = halves[0].view;
        // Both views' cameras: each sound from the nearer (split-screen.md, "Sound").
        const RaceSound::Camera second{halves[1].eye, halves[1].view};
        soundJob = core::jobs().start([this, eye, view, second, sheltered, bursts = std::move(bursts)] {
            sound_->update(eye, view, weather_.get(), sheltered, bursts, &second);
        });
    }
    if (!device_.beginFrame(frame)) {
        soundJob.wait();
        return;
    }
    for (int i = 0; i < 2; ++i) {
        const Half& h = halves[i];
        gfx::FrameParams v = frame;
        v.view = h.view;
        v.cameraPosition = h.eye;
        const float w = width * h.rect[2], ht = height * h.rect[3];
        const game::CameraLens lens =
            game::CameraLens::of(h.lensScale, w, ht, config_.widescreen,
                                 game::CameraLens::widening(width, height, config_.screen.layoutAspect));
        v.fovX = lens.horizontal;
        v.fovY = lens.vertical;
        track_->setupFrame(v);
        v.wholeFrame = true;  // the halves span the screen's width, as its 3D does
        device_.beginView(v, h.rect);
        track_->draw(device_);
        driver_->setDetailView(h.eye, carDetail());
        driver_->setLightLevels([&](int c) { return effects_ ? effects_->carLightLevel(c) : 1.0f; });
        if (car_) car_->setDetailView(h.eye, carDetail());
        if (car_ && h.hidden != driver_->session().playerIndex()) car_->draw(device_);
        driver_->drawOpponents(device_, h.hidden);
        if (effects_) {
            TrackEffects::View ev;
            ev.eye = v.cameraPosition;
            ev.matrix = v.view;
            ev.fovX = v.fovX;
            ev.width = w;
            ev.height = ht;
            ev.sheltered = sheltered;
            // (The effects move once a frame: with the first view.)
            effects_->draw(device_, ev, i == 0 ? sceneSeconds : 0.0f, driver_->time(),
                           weather_ ? weather_->rain() : 0.0f, weather_ ? weather_->wetness() : 0.0f);
        }
        if (h.black) drawBlack();  // that half alone (split-screen.md)
        device_.endView();
    }
    soundJob.wait();
    // The HUD waits for the opening's end (blank_split till then). A replay
    // keeps the two views under its one screen (split-screen.md, "Replay").
    if (!pause_ || pause_->hudShown()) {
        if (replayScreen_) {
            const float total = std::max(lastRace_.seconds(), game::RaceSession::kStep);
            replayScreen_->draw(device_, uiWidth, height, elapsed, seconds, driver_->time() / total);
        } else {
            screen_->draw(device_, showHud, opening, elapsed);
        }
    }
    if (pause_) pause_->draw(device_, uiWidth, height, elapsed, seconds);
    if (replayWait_) replayWait_->draw(device_, uiWidth, height, replayWaitTime_);
    device_.endFrame();
}

void TrackSession::draw(const View& orbit, float seconds, float elapsed, bool showHud) {
    const FrameStats::Timer timer(frameStats_, FrameStats::Part::Draw);
    if (splitting()) {
        drawSplit(seconds, elapsed, showHud);
        return;
    }
    const float width = float(config_.screen.windowWidth), height = float(config_.screen.windowHeight);
    const float uiWidth = config_.screen.layoutWidth();  // the menus' and the HUD's (the 3D's is `width`)
    track_->update(elapsed);
    // Paused, the scene stands still with the race: its animations, the
    // weather and the effects.
    const bool frozen = pause_ && pause_->frozen();
    const float sceneSeconds = frozen ? 0.0f : seconds;

    // The camera: the opening's, the chase camera (or the TV shots) or the caller's.
    const bool tvShot = chasing_ && tv_.active() && tv_.mode() != 0 && !(replayScreen_ && replayScreen_->fastForward());
    core::Mat4 view = tvShot ? tv_.viewMatrix() : chasing_ ? chase_.viewMatrix() : orbit.matrix;
    core::Vec3 eye = tvShot ? tv_.position() : chasing_ ? chase_.position() : orbit.eye;
    float lensScale = tvShot ? tv_.lensScale() : chasing_ ? chase_.drawnLensScale() : 1.0f;  // the camera's zoom
    const bool openingCamera = opening_ && opening_->camera(view, eye, lensScale);
    gfx::FrameParams frame;
    frame.debugView = config_.debugView;
    frame.view = view;
    frame.cameraPosition = eye;
    frame.fovY = 45.0f * kPi / 180.0f;
    if (chasing_ || openingCamera) {
        const game::CameraLens lens =
            game::CameraLens::of(lensScale, width, height, config_.widescreen,
                                 game::CameraLens::widening(width, height, config_.screen.layoutAspect));
        frame.fovX = lens.horizontal;
        frame.fovY = lens.vertical;
    }
    // Clip planes follow the camera: a car is metres across, a track kilometres.
    frame.zFar = std::max(2000000.0f, orbit.distance * 4.0f);  // the sky dome is ~10 km across
    frame.zNear = std::max(1.0f, frame.zFar / 100000.0f);
    frame.environmentMap = car_ ? environment_ : 0;
    track_->animate(sceneSeconds);  // the blimp, planes, trains...
    track_->setupFrame(frame);
    if (city_) {
        city_->update(elapsed);
        city_->animate(sceneSeconds);
        city_->setView(frame);
    }
    if (weather_) weather_->update(sceneSeconds);
    std::optional<FrameStats::Timer> passes(std::in_place, frameStats_, FrameStats::Part::Passes);
    if (puddleMirror_ && track_->reflectionDistance() > 0.0f) {
        TrackEffects::View streakView;
        streakView.eye = eye;
        streakView.matrix = view;
        const bool mirrored = puddleMirror_->render(frame, width / height, *track_, collision_.get(),
                                                    config_.reflection != 0, [&](gfx::Device&) {
                                                        if (effects_) effects_->drawStreaks(streakView);
                                                    });
        frame.water.reflection = puddleMirror_->texture();
        // A wet track without a race (no ground to mirror about): no puddles.
        frame.water.wetness = !mirrored ? 0.0f : weather_ ? weather_->wetness() : 1.0f;
    }
    // The in-car view (and a mod's like it) hides the car it is in (cameras.md, "In-car view").
    const int hidden = chasing_ && !tvShot && !openingCamera && chase_.hidesCar() && driver_
                           ? (followed_ >= 0 ? followed_ : driver_->viewedIndex())
                           : -1;
    if (effects_) effects_->hideCar(hidden);
    if (effects_ && (!frozen || config_.passesWhenPaused)) effects_->renderShadows(eye, config_.widescreen);
    passes.reset();
    const bool sheltered = config_.weather.wet && zones_.inside(game::TrackZones::Kind::Tunnel, eye);
    // The race's sound runs as a job while the scene is drawn: it reads the
    // race, the weather, the track's sounds and the ground, none of which
    // the drawing changes (the weather and the track's movers moved above).
    // Waited for below (or as this returns).
    core::Jobs::Ticket soundJob;
    if (sound_) {
        // The crash sparks' bursts as they stand before the drawing moves
        // them (it starts this frame's), as the cars' effects read them.
        std::vector<bool> bursts = effects_ ? effects_->crashBursts() : std::vector<bool>{};
        soundJob = core::jobs().start([this, eye, view, sheltered, bursts = std::move(bursts)] {
            static core::Section& section = core::section("race: sound (job)");
            const core::SectionTimer timer(section);
            sound_->update(eye, view, weather_.get(), sheltered, bursts);
        });
    }
    // The motion blur (the chase camera's amounts): the scene then goes
    // to a texture, the window gets it blurred, the HUD over it.
    // A camera cut's transition (the intro's, the TV shots'): the frame is
    // kept from the cut on, the previous one drawn over it.
    const float cut = opening_ && opening_->inIntro() ? opening_->cutTransition() : tv_.cutTransition();
    // The depth of field (docs/formats/effects.md, "Depth of field"): the
    // trackside shot and the replay's NEXT CAR hold ask for it.
    const bool focusing = config_.depthOfField && depthOfField_ && chasing_ && !openingCamera &&
                          (config_.forceDepthOfField || (tvShot && (tv_.mode() == 11 || tv_.mode() == 8)));
    bool focused = false;
    if (motionBlur_) {
        const bool blurring = config_.motionBlur && chasing_ && !openingCamera;
        frame.target.texture =
            motionBlur_->begin(blurring ? chase_.blurEdge() : 0.0f, blurring ? chase_.blurCentre() : 0.0f, sceneSeconds,
                               exposure_ != nullptr || cut >= 0.0f || focusing);
        frame.target.main = true;
        // (Its small image made from the previous frame before this one begins.)
        if (focusing) focused = depthOfField_->prepare(motionBlur_->previous());
    }
    bool begun = false;
    {
        const FrameStats::Timer t(frameStats_, FrameStats::Part::Frames);
        begun = device_.beginFrame(frame);
    }
    if (!begun) return;
    {
        const FrameStats::Timer t(frameStats_, FrameStats::Part::Track);
        if (city_)
            city_->draw(device_, *track_);
        else
            track_->draw(device_);
    }
    const bool playerHidden = driver_ && hidden >= 0 && hidden == driver_->session().playerIndex();
    {
        const FrameStats::Timer t(frameStats_, FrameStats::Part::Cars);
        // (A watched race has no player car: its stand-in model stays out.)
        const bool spectating = driver_ && driver_->session().playerIndex() < 0;
        if (driver_) driver_->setDetailView(frame.cameraPosition, carDetail());
        if (driver_) driver_->setLightLevels([&](int c) { return effects_ ? effects_->carLightLevel(c) : 1.0f; });
        if (car_) car_->setDetailView(frame.cameraPosition, carDetail());
        if (car_ && !playerHidden && !spectating) car_->draw(device_);
        if (driver_) driver_->drawOpponents(device_, hidden);
        if (ghost_ && !replayScreen_) ghost_->draw(device_, frame.cameraPosition, carDetail());
    }
    if (effects_) {
        const FrameStats::Timer t(frameStats_, FrameStats::Part::Effects);
        TrackEffects::View v;
        v.eye = eye;
        v.matrix = view;
        v.fovX = frame.fovX > 0.0f ? frame.fovX : 2.0f * std::atan(std::tan(frame.fovY * 0.5f) * width / height);
        v.width = width;
        v.height = height;
        v.sheltered = sheltered;
        const float time = driver_ ? driver_->time() : elapsed;
        effects_->draw(device_, v, sceneSeconds, time, weather_ ? weather_->rain() : 0.0f,
                       weather_ ? weather_->wetness() : 0.0f);
    }
    if (drawCollision_) drawCollision_(device_);
    bool drawing = true;
    if (frame.target.texture) {
        motionBlur_->blend();
        if (focused) {
            DepthOfField::View dv;
            dv.matrix = view;
            dv.fovX = frame.fovX;
            dv.fovY = frame.fovY;
            dv.zNear = frame.zNear;
            dv.zFar = frame.zFar;
            dv.focus = followedPoint_ + core::Vec3{0.0f, 100.0f, 0.0f};  // the car's point 1 m up
            depthOfField_->blend(dv);
        }
        const FrameStats::Timer t(frameStats_, FrameStats::Part::Frames);
        device_.endFrame();
        // The exposure measures the image before it is shown (the game's
        // shows the gain of the measurement before).
        const float gain = exposure_ ? exposure_->gain() : 1.0f;
        if (exposure_) exposure_->measure(motionBlur_->image(), seconds);
        gfx::FrameParams toWindow = frame;
        toWindow.target = {};
        drawing = device_.beginFrame(toWindow);
        if (drawing) motionBlur_->present(gain, cut);
    }
    // The road shot with a car right over the camera: black (cameras.md, "TV shots").
    if (drawing && tvShot && tv_.black()) drawBlack();
    if (drawing && config_.showMirror) drawMirror();
    {
        // (The frame's wait for the sound beyond the drawing.)
        const FrameStats::Timer t(frameStats_, FrameStats::Part::Sound);
        soundJob.wait();
    }
    if (!drawing) return;
    const FrameStats::Timer hud(frameStats_, FrameStats::Part::Hud);
    // The HUD shows from the sweep on (the game hides it in the intro, but
    // not after a resume there); the pause menu takes its place.
    const bool inIntro = opening_ && opening_->inIntro();
    if (!pause_ || pause_->hudShown()) {
        if (replayScreen_) {
            const float total = std::max(lastRace_.seconds(), game::RaceSession::kStep);
            replayScreen_->draw(device_, uiWidth, height, elapsed, seconds, driver_->time() / total);
        } else {
            // The marks over opponents under pressure, under the HUD (not
            // in replays, the intro or with the HUD hidden).
            if (driver_ && showHud && !inIntro && screen_->window()) {
                PanicView pv;
                pv.view = view;
                pv.fovY = frame.fovY;
                pv.fovX =
                    frame.fovX > 0.0f ? frame.fovX : 2.0f * std::atan(std::tan(frame.fovY * 0.5f) * width / height);
                pv.width = uiWidth;
                pv.height = height;
                pv.across = width;
                const game::RaceSession& session = driver_->session();
                if (lan_) {
                    // A LAN race: its labels in place of the tags and marks;
                    // a watcher's always, the others' 2 s after an order key.
                    const bool watcher = session.playerIndex() < 0;
                    const std::vector<std::string>& strings = screen_->strings();
                    if (watcher || nameTagTimer_ > 0.0f) {
                        std::vector<std::string> labels(size_t(session.carCount()));
                        for (int i = 0; i < session.carCount(); ++i)
                            labels[size_t(i)] = lan_->label(session, i, strings);
                        drawOnlineLabels(device_, *screen_->window(), session, pv, labels,
                                         watcher ? driver_->viewedIndex() : -1);
                    }
                    if (lan_->waiting() && strings.size() > 54)
                        drawWaitingLine(device_, *screen_->window(), pv, strings[54]);
                } else if (nameTagTimer_ >= 0.0f && !nameTags_.empty()) {
                    drawNameTags(device_, *screen_->window(), session, pv, nameTags_);
                } else {
                    drawPanicMarks(device_, *screen_->window(), session, pv);
                }
            }
            screen_->draw(device_, showHud, inIntro, elapsed);
        }
        if (inIntro && screen_->window()) opening_->drawCaption(device_, *screen_->window(), uiWidth, height);
    }
    if (touchKeys_ && screen_->window()) {
        TouchColours colours;
        std::copy(screen_->hudPanel(), screen_->hudPanel() + 3, colours.panel);
        std::copy(screen_->hudText(), screen_->hudText() + 3, colours.text);
        float nitro = -1.0f;  // none fitted
        if (const int me = driver_->session().playerIndex(); me >= 0) {
            const physics::Vehicle& v = *driver_->session().car(me).vehicle;
            if (v.upgrades().nitroAmount > 0.0f)
                nitro = std::clamp(v.nitroLeft() / game::RaceHud::kNitroTank, 0.0f, 1.0f);
        }
        touchKeys_->draw(*screen_->window(), width, height, colours, nitro);
    }
    if (pause_) pause_->draw(device_, uiWidth, height, elapsed, seconds);
    if (replayWait_) replayWait_->draw(device_, uiWidth, height, replayWaitTime_);
    device_.endFrame();
}

bool TrackSession::pointerMenuUp() const {
    return (pause_ && pause_->frozen()) || (screen_ && screen_->resultsUp());
}

void TrackSession::hover(float x, float y) {
    if (!pointerMenus_) return;
    const float sw = float(config_.screen.windowWidth), sh = float(config_.screen.windowHeight);
    const float left = (sw - config_.screen.layoutWidth()) * 0.5f;
    if (pause_ && pause_->frozen()) {
        pause_->hover(x * sw - left, y * sh, 0.04f * sh);
    } else if (screen_ && screen_->resultsUp()) {
        screen_->hover(x * sw - left, y * sh);
    }
}

void TrackSession::takeGestures() {
    // Touch (docs/port/touch.md): with the race keys hidden, a tap on the
    // pause takes its row or prompt, on the results their row; elsewhere
    // (the intro) it is the UI's SELECT. A swipe on the pause is a
    // direction. Taps count as the finger lifts, and not when the system
    // took the finger (Android's back gesture).
    const platform::Devices& devices = window_.devices();
    const float sw = float(config_.screen.windowWidth), sh = float(config_.screen.windowHeight);
    const float left = (sw - config_.screen.layoutWidth()) * 0.5f;
    // A finger down on an options page's bar holds it (no tap or swipe).
    const bool keysUp = touchKeys_ && touchKeys_->shown();
    if (pointerMenus_ && !keysUp && pause_ && pause_->frozen()) {
        for (const platform::PointerEvent& e : devices.pointerEvents) {
            using Kind = platform::PointerEvent::Kind;
            if (e.kind == Kind::Down && !barFinger_ && pause_->pressBar(e.at.x * sw - left, e.at.y * sh, 0.09f * sh)) {
                barFinger_ = e.at.id;
                gestures_.capture(e.at.id);
            } else if (e.kind == Kind::Down && !holdFinger_ &&
                       pause_->pressHold(e.at.x * sw - left, e.at.y * sh, 0.09f * sh)) {
                holdFinger_ = e.at.id;  // (a slider's - or +: moved while held)
                gestures_.capture(e.at.id);
            } else if (holdFinger_ && *holdFinger_ == e.at.id && e.kind == Kind::Up) {
                pause_->releaseHold();
                holdFinger_.reset();
            } else if (barFinger_ && *barFinger_ == e.at.id && e.kind != Kind::Down) {
                if (!e.canceled) pause_->dragBar(e.at.x * sw - left, e.at.y * sh);
                if (e.kind == Kind::Up) {
                    pause_->releaseBar();
                    barFinger_.reset();
                }
            }
        }
    } else if (barFinger_ || holdFinger_) {
        if (pause_) pause_->releaseBar(), pause_->releaseHold();
        barFinger_.reset(), holdFinger_.reset();
    }
    const auto gestures = gestures_.update(devices.pointerEvents, window_.timeSeconds(), sw / std::max(sh, 1.0f));
    if (keysUp || !pointerMenus_) return;
    for (const input::Gesture& g : gestures) {
        if (pause_ && pause_->frozen()) {
            if (g.kind == input::Gesture::Kind::Swipe) {
                pause_->swipe(g.dx, g.dy);
            } else if (g.kind == input::Gesture::Kind::Tap) {
                const auto none = [](const std::string&) { return std::string(); };
                pause_->tap(
                    g.x * sw - left, g.y * sh,
                    config_.promptAction ? config_.promptAction : std::function<std::string(const std::string&)>(none),
                    0.09f * sh);
            }
        } else if (g.kind == input::Gesture::Kind::Tap) {
            if (screen_ && screen_->resultsUp()) {
                screen_->tap(g.x * sw - left, g.y * sh);
            } else if (touchKeys_) {  // (a race on one screen: the intro skipped)
                uiActions_->feed({{"SELECT", 1.0f}});
            }
        }
    }
}

void TrackSession::drawMirror() {
    if (!puddleMirror_) return;
    if (!mirrorQuad_) {
        // The top right quarter's corner, 0.3 of the screen across.
        const auto corner = [](float x, float y, float u, float v) {
            gfx::Vertex out{};
            out.position[0] = x;
            out.position[1] = y;
            out.normal[2] = 1;
            out.colour[0] = out.colour[1] = out.colour[2] = out.colour[3] = 255;
            out.uv[0] = u;
            out.uv[1] = v;
            return out;
        };
        mirrorQuad_ = device_.createMesh(
            {corner(0.4f, 1, 0, 0), corner(1, 1, 1, 0), corner(0.4f, 0.4f, 0, 1), corner(1, 0.4f, 1, 1)},
            {0, 1, 2, 2, 1, 3});
    }
    gfx::DrawCall call;
    call.mesh = mirrorQuad_;
    call.indexCount = 6;
    call.texture = puddleMirror_->texture();
    call.sampler.addressU = call.sampler.addressV = gfx::AddressMode::Clamp;
    call.shading = gfx::Shading::Prelit;
    call.blend = gfx::BlendMode::Opaque;
    call.overlay = true;
    call.fog = false;
    call.doubleSided = true;
    device_.draw(call);
}

void TrackSession::drawBlack() {
    if (!blackQuad_) {
        const auto corner = [](float x, float y) {
            gfx::Vertex v{};
            v.position[0] = x;
            v.position[1] = y;
            v.normal[2] = 1;
            v.colour[3] = 255;  // black, opaque
            return v;
        };
        blackQuad_ =
            device_.createMesh({corner(-1, 1), corner(1, 1), corner(-1, -1), corner(1, -1)}, {0, 1, 2, 2, 1, 3});
    }
    gfx::DrawCall call;
    call.mesh = blackQuad_;
    call.indexCount = 6;
    call.shading = gfx::Shading::Prelit;
    call.blend = gfx::BlendMode::Opaque;
    call.overlay = true;
    call.wholeFrame = true;  // the whole screen (a split half's: its view)
    call.fog = false;
    call.doubleSided = true;
    device_.draw(call);
}

} // namespace play
