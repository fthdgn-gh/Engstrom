// viewer: shows the game's cars and tracks from the user's Juiced install,
// and runs its races. `viewer help` lists the modes, `viewer help <mode>`
// a mode's options (options.h).
//
//   viewer car [name]            a car alone, reflecting the garage
//   viewer track <name>          a track (with --car, a car on its pole)
//   viewer drive <car> <track>   drive a car on a track, no race
//   viewer race <n>              arcade race n, as the game runs it
//   viewer replay <file.jrp>     a recorded race again
//   viewer ui <window>           a UI window of ui.dat over a car or a track
//
// The install is given once with --game DIR and remembered (startup.h).
//
// Keys: left-drag orbits, right-drag pans, the wheel zooms, Left/Right
// switch car (or route), P cycles the paint palette, R resets the camera,
// H hides the HUD, Esc quits, F12 saves a screenshot, Enter skips a race's intro.
//
// Driving uses the game's controls (keyboard: arrows, gamepad: triggers and
// left stick, wheels) and its chase camera (game::ChaseCamera): Insert
// changes the distance, Space looks back, Numpad 1 / 3 pan. C switches to
// the viewer's orbiting camera and back. A race opens as the game's do: the
// track intro, the sweep across the grid, then the chase camera with 4 s to
// the go (race_opening.h). Cameras see as the game's with its widescreen
// option (game::CameraLens).
//
// Capturing: --screenshot renders a few frames, saves the last and quits;
// --record saves frames as a numbered PNG sequence with frames.csv (when,
// where the car was, and the camera, for each image), F12 a single shot.
// --record-input saves a race's input as a replay (game::Replay); `replay`
// runs one again, --from simulating up to there without drawing.

#include "assets/track/track_collision.h"
#include "collision_overlay.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/png.h"
#include "core/text.h"
#include "frame_recorder.h"
#include "game/camera/camera_lens.h"
#include "game/camera/chase_camera.h"
#include "game/camera/tv_camera.h"
#include "game/race/car_looks.h"
#include "game/race/car_value.h"
#include "game/race/race_track.h"
#include "game/race/track_zones.h"
#include "gfx/device.h"
#include "input/actions.h"
#include "input/controls.h"
#include "motion_blur.h"
#include "options.h"
#include "orbit_camera.h"
#include "platform/platform.h"
#include "puddle_mirror.h"
#include "race_driver.h"
#include "race_opening.h"
#include "race_screen.h"
#include "race_sound.h"
#include "replay_screen.h"
#include "scene/car/car_model.h"
#include "scene/environment.h"
#include "scene/track/track_model.h"
#include "startup.h"
#include "track_effects.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace viewer {
namespace {

// Saves the recorded input however the loop ends.
struct SaveRecording {
    const std::string& path;
    const game::Replay& replay;
    ~SaveRecording() {
        if (path.empty()) return;
        if (replay.save(path)) {
            core::logInfo("saved the input of race " + std::to_string(replay.race) + " (" +
                          std::to_string(int(replay.seconds())) + " s) to " + path);
        } else {
            core::logError("cannot write " + path);
        }
    }
};

// The player's car's feel in the hands: rumble with wheel slip (spinning or
// locking tyres, ABS / ASR), and on a wheel a centring spring that stiffens
// with speed, as the game's force-feedback spring (channel 0) does.
void feedback(platform::Window& window, const physics::Vehicle& car) {
    const float speed = std::fabs(car.forwardSpeed());  // m/s
    float slip = 0.0f;
    for (int i = 0; i < car.wheelCount(); ++i) {
        if (car.wheelInfo(i).contact) slip = std::max(slip, std::fabs(car.wheelInfo(i).slip));
    }
    const float effort = std::min(1.0f, slip * 2.0f) * std::min(1.0f, speed / 5.0f);
    if (effort > 0.1f || car.absActive()) window.rumble(0, 0.5f * effort, car.absActive() ? 0.6f : 0.2f, 100);
    if (platform::ForceFeedback* ffb = window.forceFeedback()) {
        ffb->spring(0, 0.15f + 0.6f * std::min(1.0f, speed / 30.0f));
    }
}

int run(Options& opt, const char* argv0) {
    opt.gameDir = resolveGameFolder(opt.gameDir);
    setupLayers(opt, argv0);
    RaceSetup raceSetup;
    setupRace(opt, raceSetup);
    const assets::ArcadeRace* arcadeRace = raceSetup.race;
    const std::optional<game::Replay>& replay = raceSetup.replay;
    const game::WeatherPreset weatherPreset = chooseWeather(opt);

    // What Left/Right switch between: cars, or the routes of one track.
    const bool trackMode = !opt.track.empty();
    std::vector<std::string> cars;
    size_t index = 0, count = 0;
    if (trackMode) {
        index = size_t(std::max(0, opt.route));
    } else {
        cars = listCars(opt.gameDir);
        if (cars.empty()) throw std::runtime_error("no cars found in " + opt.gameDir + "/cars");
        if (!opt.car.empty()) {
            auto it = std::find(cars.begin(), cars.end(), opt.car);
            if (it == cars.end()) throw std::runtime_error("unknown car '" + opt.car + "'");
            index = size_t(it - cars.begin());
        }
        count = cars.size();
    }

    const std::vector<assets::Paint> paints = scene::loadPaints(opt.gameDir);
    int paintIndex = opt.paint < int(paints.size()) ? opt.paint : -1;
    auto paintFor = [&](int i) -> const assets::Paint* {
        if (arcadeRace && arcadeRace->hasPaint && i < 0) return &arcadeRace->paint;  // the race's colours
        return i >= 0 ? &paints[size_t(i)] : nullptr;
    };

    auto window = platform::createWindow("Engstrom viewer", opt.windowWidth, opt.windowHeight);
    auto device = gfx::createDevice(*window);
    std::unique_ptr<scene::Model> model;
    std::unique_ptr<scene::CarModel> trackCar;  // a car standing on the track
    scene::TrackModel* trackModel = nullptr;
    std::unique_ptr<TrackEffects> effects;  // made once the race is set up (below)
    // On a track the car reflects a cube rendered around it (the game
    // re-renders it as the car moves); alone it reflects the garage.
    const gfx::TextureId garage = trackMode ? 0 : scene::loadEnvironmentMap(*device, opt.gameDir, "garage_env");
    const gfx::TextureId trackEnvironment = trackMode && !opt.car.empty() ? device->createRenderCube(128) : 0;
    // The puddles' mirror, in wet weather.
    std::unique_ptr<PuddleMirror> puddleMirror =
        trackMode && opt.wet ? std::make_unique<PuddleMirror>(*device) : nullptr;
    auto renderCarEnvironment = [&](unsigned faces = scene::kAllFaces) {
        gfx::FrameParams environment;
        environment.zNear = 10.0f;
        environment.zFar = 2000000.0f;
        trackModel->setupFrame(environment);
        const core::Vec3 centre = trackCar->placement().transformPoint({0, 100, 0});
        scene::renderEnvironment(
            *device, trackEnvironment, centre, environment,
            [&](gfx::Device& d, const scene::CubeFace& face) {
                trackModel->drawEnvironment(d, centre, face);
                if (effects) effects->drawReflections(centre);
            },
            faces);
    };
    auto load = [&] {
        trackCar.reset();
        model.reset();
        if (!trackMode) {
            model = std::make_unique<scene::CarModel>(*device, opt.gameDir, cars[index], paintFor(paintIndex));
            return;
        }
        auto track = std::make_unique<scene::TrackModel>(*device, opt.gameDir, opt.track, index, opt.timeOfDay, opt.wet,
                                                         weatherPreset.atmosphere);
        count = track->definition().routes.size();
        if (!opt.car.empty()) {
            trackCar = std::make_unique<scene::CarModel>(*device, opt.gameDir, opt.car, paintFor(paintIndex));
            const auto& grid = track->route().grid;
            if (!grid.empty()) {
                const assets::GridPoint& pole = grid[0];
                trackCar->setPlacement(core::Mat4::translation({pole.position[0], pole.position[1], pole.position[2]}) *
                                       core::Mat4::rotationY(pole.heading));
            }
            // As a race loads a car: headlights on at night or in the wet; a race
            // then switches the rest each frame (boh-model.md, "Lights").
            trackCar->setLights(false, false, track->night() || opt.wet);
        }
        trackModel = track.get();
        model = std::move(track);
        if (trackCar) renderCarEnvironment();
    };
    load();
    auto framed = [&]() -> const scene::Model& { return trackCar ? *trackCar : *model; };

    OrbitCamera camera;
    camera.frame(framed());
    if (opt.zoom > 0.0f) camera.distance *= opt.zoom;
    camera.yaw = opt.yawDegrees * kPi / 180.0f;
    camera.pitch = opt.pitchDegrees * kPi / 180.0f;
    // As the drive camera frames the car: 120 cm above its origin.
    if (opt.lookAt) camera.target = opt.lookAtPoint + core::Vec3{0, 120, 0};
    if (opt.distance > 0.0f) camera.distance = opt.distance;

    // Driving: the game's DRIVER1 controls move the car, seen through the
    // game's chase camera or the orbiting one (C switches).
    const bool driving = opt.driving() && trackCar;
    if (driving) trackModel->setDistanceCulling(true);  // as the game draws
    bool chasing = driving && !opt.orbitCamera;
    game::ChaseCamera chase;
    chase.setWidescreen(opt.widescreen);
    bool finishCut = false;  // the camera has cut to the finish
    game::TvCamera tv;       // the TV shots after the finish
    std::unique_ptr<MotionBlur> motionBlur;
    if (opt.motionBlur && driving) {
        motionBlur = std::make_unique<MotionBlur>(*device, uint32_t(opt.windowWidth), uint32_t(opt.windowHeight));
    }
    std::unique_ptr<input::Actions> actions, uiActions;  // DRIVER1 (racing), UI (the results menu)
    std::unique_ptr<RaceDriver> driver;
    std::unique_ptr<physics::CollisionMesh> trackCollision;
    std::unique_ptr<CollisionOverlay> collisionOverlay;
    game::Replay recording;
    if (driving) {
        core::GameFiles files(opt.gameDir);
        files.mount("scripts.dat");
        const auto controls =
            input::loadControls(files, input::userControlsFile(opt.controls, window->settingsFolder()));
        actions = std::make_unique<input::Actions>(controls, "DRIVER1");
        uiActions = std::make_unique<input::Actions>(controls, "UI");
        auto cld = trackModel->readRouteFile(".cld");
        if (!cld) throw std::runtime_error("the route has no collision (.cld)");
        trackCollision = std::make_unique<physics::CollisionMesh>(assets::parseTrackCollision(*cld, "cld"));
        if (opt.showCollision) collisionOverlay = std::make_unique<CollisionOverlay>(*device, *trackCollision);
        core::logInfo("collision: " + std::to_string(trackCollision->data().triangles.size()) + " triangles");
        std::vector<game::RaceEntry> entries = {{opt.car, true, 0, 1.0f, {}, {}}};  // free driving: one car
        int laps = 1000;                                                            // and no end
        std::vector<assets::CarLook> looks;                                         // how the race dresses its cars
        if (arcadeRace) {
            const game::PartsData parts = game::loadPartsData(opt.gameDir);
            entries = game::arcadeEntries(*arcadeRace, game::loadCrews(opt.gameDir), &parts.catalogue);
            laps = arcadeRace->laps;
            looks = game::arcadeLooks(*arcadeRace, entries, parts.carDefs, parts.catalogue,
                                      game::loadLookTables(opt.gameDir));
            // The player's car again, in the race's livery.
            for (size_t i = 0; i < entries.size() && i < looks.size(); ++i) {
                if (!entries[i].player) continue;
                trackCar = std::make_unique<scene::CarModel>(*device, opt.gameDir, opt.car, nullptr, &looks[i]);
                trackCar->setLights(false, false, trackModel->night() || opt.wet);
            }
        }
        driver = std::make_unique<RaceDriver>(*device, opt.gameDir, trackModel->route(), trackCollision.get(), entries,
                                              laps, arcadeRace != nullptr, trackCar.get(), &looks);
        driver->setAutopilot(opt.autopilot);
        if (arcadeRace) {
            driver->setSprint(arcadeRace->type == "Sprint");
            driver->setWet(opt.wet);
            driver->setExtremeNitro(arcadeRace->extremeNitro);
            driver->setChallenge(game::RaceSession::challengeOf(arcadeRace->type), arcadeRace->challenge);
            if (arcadeRace->type == "ShowOff") {
                const int value =
                    game::arcadePlayerValue(*arcadeRace, entries, game::loadPartsData(opt.gameDir), opt.gameDir);
                core::logInfo("show off: car value " + std::to_string(value));
                driver->setShowOff(3.0f, game::ShowOff::carMultiplier(value));
                // Its bonus-move zones: the markers named Move... in the .dlh,
                // with the crowds hanging from them.
                std::vector<game::RaceSession::ShowOffArea> areas;
                const auto& markers = trackModel->markers();
                for (size_t k = 0; k < markers.size(); ++k) {
                    const scene::TrackModel::PlacedMarker& m = markers[k];
                    if (core::toLower(m.name.substr(0, 4)) != "move") continue;
                    std::string move, message;
                    int crowd = 0;
                    core::forEachKeyValue(m.properties, [&](const std::string& key, const std::string& value) {
                        const std::string lower = core::toLower(key);
                        if (lower == "cruise_move") move = value;
                        if (lower == "cruise_message") message = value;
                        if (lower == "cruise_crowd") crowd = std::atoi(value.c_str());
                    });
                    game::RaceSession::ShowOffArea a;
                    if (!game::MarkerShape::of(m.shape, m.transform, a.area)) continue;
                    a.zone.move = game::ShowOff::zoneMove(move);
                    a.zone.label = game::ShowOff::zoneLabel(game::ShowOff::zoneMove(message));
                    a.zone.crowdCounts = crowd != 0;
                    a.position = {m.transform.m[3], m.transform.m[7], m.transform.m[11]};
                    for (const scene::TrackModel::PlacedMarker& child : markers) {
                        if (child.parent == int(k) && core::toLower(child.name.substr(0, 11)) == "group_crowd")
                            ++a.crowds;
                    }
                    areas.push_back(a);
                }
                core::logInfo("show off: " + std::to_string(areas.size()) + " bonus-move zones");
                driver->setShowOffZones(std::move(areas));
            }
            driver->setAiLevel(arcadeRace->aiLevel);
        }
        if (replay) {
            driver->startCountdown(replay->startHold);
            driver->play(&*replay);
            if (opt.from > 0) {
                driver->skipTo(opt.from);
                camera.yaw = driver->heading() + kPi;  // start behind the car, not swinging round to it
                core::logInfo("replay: simulated to " + std::to_string(driver->time()) + " s");
            }
        }
        // Headlights on at night or in the wet, set once as the car loads.
        driver->setHeadlights(trackModel->night() || opt.wet);
        driver->setStickSensitivity(opt.stickSensitivity);
        // Recorded for --record-input, and in a race for the results
        // menu's REPLAY.
        if (!opt.recordInput.empty() || (arcadeRace && !replay)) {
            recording.race = opt.arcade;
            driver->record(&recording);
        }
    }
    SaveRecording saveRecording{opt.recordInput, recording};

    // A sprint's heats, kept from heat to heat (RaceScreen's results).
    SprintSeries sprintSeries;
    const bool sprint = arcadeRace && arcadeRace->type == "Sprint";
    const SprintSeries* series = sprint ? &sprintSeries : nullptr;
    auto screen = std::make_unique<RaceScreen>(*device, opt, trackModel, driver.get(), arcadeRace, series);
    const int seed = std::max(1, opt.arcade);
    // The rain of a wet race (game::Weather), from the track's atmosphere.
    std::unique_ptr<game::Weather> weather;
    if (driver) {
        const assets::AtmosphereFile atm(trackModel->atmosphereText());
        weather = std::make_unique<game::Weather>(&atm, uint32_t(seed));
    }
    // The track's tunnels (game::TrackZones): in a wet race the camera is
    // under cover in one.
    game::TrackZones zones;
    // The track's effects (declared with the models above), made again
    // whenever the track loads again (Left/Right).
    auto makeEffects = [&] {
        effects.reset();
        zones = {};
        if (!trackModel) return;
        for (const auto& m : trackModel->markers()) zones.add(m.name, m.shape, m.transform);
        // The cars whose lights flare: the race's, or the one on the track.
        std::vector<const scene::CarModel*> cars;
        for (int i = 0; driver && i < driver->session().carCount(); ++i) cars.push_back(driver->model(i));
        if (!driver && trackCar) cars.push_back(trackCar.get());
        effects =
            std::make_unique<TrackEffects>(*device, opt.gameDir, opt.track, *trackModel, weatherPreset,
                                           trackCollision.get(), driver.get(), std::move(cars), seed, opt.xboxEffects);
        // The car's reflection again, now with the flares' reflections in it.
        if (trackCar) renderCarEnvironment();
    };
    makeEffects();
    std::unique_ptr<RaceSound> sound;
    if (driver && !opt.mute) {
        sound = std::make_unique<RaceSound>(opt.gameDir, *driver, weatherPreset, opt.wet, opt.recordAudio);
        sound->setPuddles(trackModel->puddles());
        if (effects) sound->setTrackSounds(*trackModel, effects->defs());
        sound->setGround(trackCollision.get());
    }
    std::unique_ptr<RaceOpening> opening;
    if (driver && arcadeRace && !replay && opt.intro) {
        opening = std::make_unique<RaceOpening>(opt.gameDir, opt.track, *trackModel, trackCollision.get(), *driver,
                                                recording);
    }
    bool showHud = true;

    // The results menu's RETRY and REPLAY (docs/formats/race-hud.md, "The
    // finish"): the race again from its start, live or playing `play`
    // back, with 4 s to the go and no track intro.
    game::Replay lastRace;                       // what REPLAY plays
    std::unique_ptr<ReplayScreen> replayScreen;  // while it plays (hud_replay)
    int followed = -1;                           // the car the cameras follow; -1 the player's
    auto restartRace = [&](const game::Replay* play) {
        const float hold = play ? play->startHold : game::RaceSession::kSkippedIntro;
        driver->restart(hold, play);
        if (!play) {
            recording = game::Replay{};
            recording.race = opt.arcade;
            recording.startHold = hold;
            driver->record(&recording);
        }
        opening.reset();
        screen = std::make_unique<RaceScreen>(*device, opt, trackModel, driver.get(), arcadeRace, series);
        finishCut = false;
        const bool director = tv.active();
        tv.stop();
        chase.setView(game::ChaseCamera::View::Near);
        chase.snap();
        if (sound) sound->restart();
        if (play) {
            // The replay opens on a new TV shot if the director was running
            // (the first frame's cut), following the player.
            if (director) tv.cut();
            if (!replayScreen) {
                replayScreen =
                    std::make_unique<ReplayScreen>(*device, opt, screen->strings(), driver->session().carCount());
            }
            replayScreen->play();
        } else {
            replayScreen.reset();
            if (sound) sound->setMuted(false);
        }
        followed = -1;
        core::logInfo(play ? "results: REPLAY" : "results: RETRY");
    };

    int framesLeft = opt.screenshot.empty() ? -1 : 5;
    std::unique_ptr<FrameRecorder> recorder;  // made on the first capture
    if (opt.recordFps > 0) recorder = std::make_unique<FrameRecorder>(opt.recordFolder, opt.recordFps);
    const auto start = std::chrono::steady_clock::now();
    auto previous = start;
    int frameNumber = 0;
    platform::InputState input;
    for (;;) {
        window->pollEvents(input);
        if (input.quitRequested) break;
        if (input.keyHud) showHud = !showHud;
        if (input.keyCamera && driving) {
            chasing = !chasing;
            if (chasing) {
                chase.snap();  // straight to its place behind the car
            } else {
                camera.yaw = driver->heading() + kPi;  // the orbit starts behind the car too
            }
            core::logInfo(chasing ? "camera: the game's chase camera" : "camera: orbiting (drag to turn)");
        }
        // A replay quits by itself two seconds after its input ends.
        if (driver && replay && driver->replayEnded(2.0f)) break;
        if (driver && replay && opt.to > 0 && driver->time() >= opt.to) break;
        const auto now = std::chrono::steady_clock::now();
        float seconds = std::min(0.1f, std::chrono::duration<float>(now - previous).count());
        previous = now;
        ++frameNumber;

        if (driving) {
            // The game's keys drive; the viewer's own keys are off.
            input.keyNext = input.keyPrevious = input.keyReset = input.keyPaint = false;
            actions->update(window->devices(), seconds);
            uiActions->update(window->devices(), seconds);
            bool openingEnded = false;
            if (opening && opening->active() && opening->update(seconds, *actions, *uiActions)) {
                openingEnded = true;
                chase.setView(game::ChaseCamera::View::Near);
                chase.snap();
            }
            if (replayScreen) {
                // The replay screen's controls (docs/formats/race-hud.md,
                // "The replay"), then the race at its speed.
                switch (replayScreen->update(*uiActions)) {
                    case ReplayScreen::Command::Exit:
                        replayScreen.reset();
                        break;
                    case ReplayScreen::Command::Restart:
                        restartRace(&lastRace);
                        break;
                    case ReplayScreen::Command::ChangeView:
                        // TV shots -> near chase -> far chase -> TV shots.
                        if (tv.active()) {
                            tv.stop();
                            chase.setView(game::ChaseCamera::View::Near);
                        } else if (chase.view() == game::ChaseCamera::View::Near) {
                            chase.setView(game::ChaseCamera::View::Far);
                        } else {
                            tv.cut();
                        }
                        break;
                    case ReplayScreen::Command::NextCar: {
                        // The next car in the race's order, round to the first;
                        // the director starts again on it.
                        const int carCount = driver->session().carCount();
                        const int current = followed >= 0 ? followed : driver->session().playerIndex();
                        followed = (current + 1) % carCount;
                        tv.cut();
                        break;
                    }
                    case ReplayScreen::Command::None:
                        break;
                }
                if (!replayScreen) break;  // EXIT: no front end to go back to (the game asks "Quit Replay?")
                seconds = replayScreen->raceSeconds(seconds);
                if (sound) sound->setMuted(!replayScreen->soundOn());
                // At the recording's end it starts again (it loops).
                if (driver->time() >= lastRace.seconds()) restartRace(&lastRace);
            }
            if (!opening || !opening->active()) driver->update(*actions, seconds);
            const RaceScreen::Choice choice = replayScreen ? RaceScreen::Choice::None : screen->menu(*uiActions);
            if (choice == RaceScreen::Choice::Continue) break;  // (no front end to go back to)
            if (choice == RaceScreen::Choice::Retry) restartRace(nullptr);
            if (choice == RaceScreen::Choice::NextHeat) {
                // The heat's points and times carry on; the next heat starts
                // from the grid (restart_race,: heat + 1).
                const std::vector<int> points = screen->heatPoints();
                const std::vector<float> times = screen->heatTimes();
                sprintSeries.points.resize(points.size(), 0);
                sprintSeries.times.resize(times.size(), 0.0f);
                for (size_t i = 0; i < points.size(); ++i) {
                    sprintSeries.points[i] += points[i];
                    sprintSeries.times[i] += times[i];
                }
                ++sprintSeries.heat;
                restartRace(nullptr);
            }
            if (choice == RaceScreen::Choice::Replay) {
                lastRace = !recording.steps.empty() ? recording : replay ? *replay : recording;
                restartRace(&lastRace);
            }
            driver->setPlayerHorn(actions->value("DRIVER_HORN") > 0.5f);
            const int target = followed >= 0 ? followed : std::max(0, driver->session().playerIndex());
            const physics::Vehicle& car = *driver->session().car(target).vehicle;
            feedback(*window, driver->player());
            if (!arcadeRace && frameNumber % 30 == 0) {
                core::logInfo("speed " + std::to_string(int(std::fabs(car.forwardSpeed()) * 3.6f)) + " km/h, gear " +
                              (car.gear() == 0   ? std::string("R")
                               : car.gear() == 1 ? std::string("N")
                                                 : std::to_string(car.gear() - 1)) +
                              ", " + std::to_string(int(car.rpm())) + " rpm");
            }
            // The reflection follows the car, as the game's REFLECTION option
            // sets: at 3 every face
            // each frame, at 1 or 2 the even faces one frame and the odd ones
            // the next, at 0 not at all.
            if (opt.reflection == 3) {
                renderCarEnvironment();
            } else if (opt.reflection > 0) {
                renderCarEnvironment(frameNumber % 2 == 0 ? 0x15u : 0x2au);
            }
            if (chasing) {
                // The player's finish cuts to the near chase view (mode 0), then the
                // TV shots (game::TvCamera; cameras.md, "TV shots (after the finish)").
                const int me = driver->session().playerIndex();
                const bool finished = me >= 0 && driver->session().car(me).finished;
                if (finished && !finishCut && !replayScreen) {  // (a replay's director runs on)
                    chase.setView(game::ChaseCamera::View::Near);
                    if (!sprint) tv.start();  // a sprint keeps the chase view (race-finish §2)
                }
                finishCut = finished;
                if (actions->active("CHANGE_CAMERA") && !openingEnded) {
                    // During the TV shots a press goes back to the near chase for good.
                    if (tv.active() && tv.mode() != 0) {
                        tv.stop();
                        chase.setView(game::ChaseCamera::View::Near);
                    } else {
                        tv.stop();
                        chase.nextView();
                    }
                }
                game::ChaseCamera::Inputs in;
                in.pan = actions->value("DRIVER_CAMERA_PAN");
                in.rearView = actions->value("REAR_VIEW") > 0.5f;
                // What the zoom and shake react to: nitro, speed, the wheels' slip.
                in.nitro = car.nitroOn();
                in.forwardSpeed = car.forwardSpeed();
                float spin = 0, slide = 0, lateral = 0;
                for (const auto& w : driver->session().car(target).effects.wheels()) {
                    spin = std::max(spin, std::fabs(w.spin));
                    slide = std::max(slide, std::fabs(w.slide));
                    lateral = std::max(lateral, std::fabs(w.lateral));
                }
                in.slip = spin + slide + lateral;
                const core::Vec3 v = car.velocity();
                chase.update(driver->placement(target), std::sqrt(core::dot(v, v)), seconds, in, trackCollision.get());
                if (tv.active() && me >= 0) {
                    const game::RaceSession& session = driver->session();
                    game::TvCamera::Inputs t;
                    t.car = driver->placement(target);
                    t.velocity = v;
                    t.forwardSpeed = car.forwardSpeed();
                    t.lineDistance = session.car(target).progress.lineDistance();
                    t.line = &session.line();
                    t.walls = trackCollision.get();
                    for (int i = 0; i < session.carCount(); ++i) {
                        const core::Mat4 p = session.car(i).vehicle->placement();
                        t.others.push_back({p.m[3], p.m[7], p.m[11]});
                        if (i != target && session.car(i).slipstreamOf == target) t.chased = true;
                    }
                    t.chaseLens = chase.lensScale();
                    tv.update(t, seconds);
                }
            } else {
                // The viewer's own: orbiting behind the car; drag turns it.
                camera.target = driver->position() + core::Vec3{0, 120, 0};
                float turn = driver->heading() + kPi - camera.yaw;
                turn = std::remainder(turn, 2.0f * kPi);  // the short way round
                camera.yaw += turn * std::min(1.0f, seconds * 4.0f);
            }
        }

        const bool paintKey = input.keyPaint && !trackMode;
        if (input.keyNext || input.keyPrevious || paintKey) {
            if (paintKey) {
                paintIndex = paintIndex + 1 < int(paints.size()) ? paintIndex + 1 : -1;
                core::logInfo(paintIndex < 0
                                  ? std::string("paint: car's own colour")
                                  : "paint " + std::to_string(paintIndex) + ": " + paints[size_t(paintIndex)].name);
            } else {
                index = (index + (input.keyNext ? 1 : count - 1)) % count;
            }
            effects.reset();  // it refers to the track and car about to go
            load();
            makeEffects();
            if (!paintKey) camera.frame(framed());
        }
        if (input.keyReset) camera.frame(framed());
        camera.yaw += input.dragX * 0.01f;
        camera.pitch = std::clamp(camera.pitch + input.dragY * 0.01f, -1.5f, 1.5f);
        camera.distance = std::max(50.0f, camera.distance * std::pow(0.9f, input.wheel));
        camera.pan(-input.panX, input.panY);

        model->update(std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());

        // The camera: the opening's, the chase camera or the viewer's orbit.
        const bool tvShot = chasing && tv.active() && tv.mode() != 0 && !(replayScreen && replayScreen->fastForward());
        core::Mat4 view = tvShot ? tv.viewMatrix() : chasing ? chase.viewMatrix() : camera.view();
        core::Vec3 eye = tvShot ? tv.position() : chasing ? chase.position() : camera.eye();
        float lensScale = tvShot ? tv.lensScale() : chasing ? chase.lensScale() : 1.0f;  // the camera's zoom
        const bool openingCamera = opening && opening->camera(view, eye, lensScale);
        gfx::FrameParams frame;
        frame.debugView = opt.debugView;
        frame.view = view;
        frame.cameraPosition = eye;
        frame.fovY = 45.0f * kPi / 180.0f;
        if (chasing || openingCamera) {
            const game::CameraLens lens =
                game::CameraLens::of(lensScale, float(opt.windowWidth), float(opt.windowHeight), opt.widescreen);
            frame.fovX = lens.horizontal;
            frame.fovY = lens.vertical;
        }
        // Clip planes follow the camera: a car is metres across, a track kilometres.
        frame.zFar = std::max(2000000.0f, camera.distance * 4.0f);  // the sky dome is ~10 km across
        frame.zNear = std::max(1.0f, frame.zFar / 100000.0f);
        frame.environmentMap = trackCar ? trackEnvironment : garage;
        if (trackModel) trackModel->animate(seconds);  // the blimp, planes, trains...
        model->setupFrame(frame);
        if (weather) weather->update(seconds);
        if (puddleMirror && trackModel && trackModel->reflectionDistance() > 0.0f) {
            TrackEffects::View streakView;
            streakView.eye = eye;
            streakView.matrix = view;
            const bool mirrored =
                puddleMirror->render(frame, float(opt.windowWidth) / float(opt.windowHeight), *trackModel,
                                     trackCollision.get(), opt.reflection != 0, [&](gfx::Device&) {
                                         if (effects) effects->drawStreaks(streakView);
                                     });
            frame.water.reflection = puddleMirror->texture();
            // A wet track without a race (no ground to mirror about): no puddles.
            frame.water.wetness = !mirrored ? 0.0f : weather ? weather->wetness() : 1.0f;
        }
        const bool sheltered = weatherPreset.wet && zones.inside(game::TrackZones::Kind::Tunnel, eye);
        // The motion blur (the chase camera's amounts): the scene then goes
        // to a texture, the window gets it blurred, the HUD over it.
        if (motionBlur) {
            const bool blurring = chasing && !openingCamera;
            frame.target.texture =
                motionBlur->begin(blurring ? chase.blurEdge() : 0.0f, blurring ? chase.blurCentre() : 0.0f, seconds);
            frame.target.main = true;
        }
        if (device->beginFrame(frame)) {
            model->draw(*device);
            if (trackCar) trackCar->draw(*device);
            if (driver) driver->drawOpponents(*device);
            if (effects) {
                TrackEffects::View v;
                v.eye = eye;
                v.matrix = view;
                const float aspect = float(opt.windowWidth) / float(opt.windowHeight);
                v.fovX = frame.fovX > 0.0f ? frame.fovX : 2.0f * std::atan(std::tan(frame.fovY * 0.5f) * aspect);
                v.width = float(opt.windowWidth);
                v.height = float(opt.windowHeight);
                v.sheltered = sheltered;
                const float time = driver ? driver->time() : std::chrono::duration<float>(now - start).count();
                effects->draw(*device, v, seconds, time, weather ? weather->rain() : 0.0f,
                              weather ? weather->wetness() : 0.0f);
            }
            if (collisionOverlay) {
                collisionOverlay->drawTrack(*device);
                for (int i = 0; driver && i < driver->session().carCount(); ++i) {
                    const physics::Vehicle& v = *driver->session().car(i).vehicle;
                    collisionOverlay->drawCar(*device, v.shapes().hull, v.shapes().collidee, v.placement());
                }
            }
            bool drawing = true;
            if (frame.target.texture) {
                motionBlur->blend();
                device->endFrame();
                gfx::FrameParams toWindow = frame;
                toWindow.target = {};
                drawing = device->beginFrame(toWindow);
                if (drawing) motionBlur->present();
            }
            if (sound) sound->update(eye, view, weather.get(), sheltered);
            // The HUD shows from the sweep on (the game hides it in the intro).
            const bool inIntro = opening && opening->inIntro();
            const float opened = std::chrono::duration<float>(std::chrono::steady_clock::now() - start).count();
            if (drawing) {
                if (replayScreen) {
                    const float total = std::max(lastRace.seconds(), game::RaceSession::kStep);
                    replayScreen->draw(*device, float(opt.windowWidth), float(opt.windowHeight), opened,
                                       driver->time() / total);
                } else {
                    screen->draw(*device, showHud, inIntro, opened);
                }
                if (inIntro && screen->window()) {
                    opening->drawCaption(*device, *screen->window(), float(opt.windowWidth), float(opt.windowHeight));
                }
                device->endFrame();
            }

            // Captures: a recorded frame when due, a shot on F12.
            const bool recordNow = recorder && recorder->due(seconds);
            if (recordNow || input.keyScreenshot) {
                if (!recorder) recorder = std::make_unique<FrameRecorder>(opt.recordFolder, 0.0f);
                FrameRecorder::Info info;
                info.time = std::chrono::duration<float>(now - start).count();
                const core::Vec3 where = driver ? driver->position() : camera.target;
                info.x = where.x;
                info.y = where.y;
                info.z = where.z;
                if (driver) info.speed = std::fabs(driver->player().forwardSpeed()) * 3.6f;
                if (driver) info.simulated = driver->time();
                info.cameraYaw = camera.yaw * 180.0f / kPi;
                info.cameraPitch = camera.pitch * 180.0f / kPi;
                info.cameraDistance = camera.distance;
                if (chasing) {
                    // Where the chase camera is, as --at, --yaw, --pitch and --distance take it.
                    const core::Vec3 d = chase.position() - (where + core::Vec3{0, 120, 0});
                    const float distance = std::sqrt(core::dot(d, d));
                    info.cameraYaw = std::atan2(d.x, d.z) * 180.0f / kPi;
                    info.cameraPitch =
                        std::asin(std::clamp(d.y / std::max(distance, 1.0f), -1.0f, 1.0f)) * 180.0f / kPi;
                    info.cameraDistance = distance;
                }
                const gfx::Image image = device->captureFrame();
                if (recordNow) recorder->save(image, info, false);
                if (input.keyScreenshot) recorder->save(image, info, true);
            }
        }

        if (framesLeft > 0 && --framesLeft == 0) {
            gfx::Image image = device->captureFrame();
            // The window ignores alpha; save the frame as it is seen.
            for (size_t p = 3; p < image.rgba.size(); p += 4) image.rgba[p] = 255;
            if (!core::writePng(opt.screenshot, image.width, image.height, image.rgba)) {
                throw std::runtime_error("cannot write " + opt.screenshot);
            }
            core::logInfo("saved " + opt.screenshot);
            break;
        }
    }
    return 0;
}

} // namespace
} // namespace viewer

int main(int argc, char** argv) {
    viewer::Options opt;
    int exitCode = 0;
    if (!viewer::parseOptions(argc, argv, opt, exitCode)) return exitCode;
    try {
        return viewer::run(opt, argv[0]);
    } catch (const std::exception& e) {
        core::logError(e.what());
        return 1;
    }
}
