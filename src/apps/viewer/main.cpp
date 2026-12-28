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
// Capturing: --screenshot renders a few frames (1/60 s apart), saves the last and quits;
// --record saves frames as a numbered PNG sequence with frames.csv (when,
// where the car was, and the camera, for each image), F12 a single shot.
// --record-input saves a race's input as a replay (game::Replay); `replay`
// runs one again, --from simulating up to there without drawing.

#include "collision_overlay.h"
#include "core/log.h"
#include "core/png.h"
#include "frame_recorder.h"
#include "game/hud/accessibility.h"
#include "gfx/device.h"
#include "options.h"

#include "assets/frontend/languages.h"
#include "orbit_camera.h"
#include "platform/platform.h"
#include "play/race_screen.h"
#include "play/track_session.h"
#include "scene/car/car_model.h"
#include "scene/environment.h"
#include "scene/track/track_model.h"
#include "startup.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace viewer {

using play::RaceScreen;

namespace {

int run(Options& opt, const char* argv0) {
    opt.gameDir =
        resolveGameFolder(opt.gameDir, std::filesystem::absolute(std::filesystem::path(argv0)).parent_path().string());
    setupLayers(opt, argv0);
    RaceSetup raceSetup;
    setupRace(opt, raceSetup);
    const game::RaceSpec* arcadeRace = raceSetup.race ? &raceSetup.spec : nullptr;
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
    device->setBrightness(opt.brightness);
    device->setAreaAspect(16.0f / 9.0f);  // as the game's (play::ScreenSettings::layoutAspect)
    game::readAccessibility();
    if (!opt.language.empty()) assets::setLanguage(assets::findLanguage(assets::loadLanguages(), opt.language));
    // A car alone reflects the garage; on a track everything is the
    // session's (play::TrackSession).
    const gfx::TextureId garage = trackMode ? 0 : scene::loadEnvironmentMap(*device, opt.gameDir, "garage_env");
    std::unique_ptr<scene::CarModel> carAlone;
    std::unique_ptr<play::TrackSession> session;
    std::unique_ptr<RaceScreen> carScreen;  // a UI window over the car alone (ui mode)
    std::unique_ptr<CollisionOverlay> collisionOverlay;
    const bool driving = opt.driving() && trackMode && !opt.car.empty();
    auto load = [&] {
        session.reset();
        carAlone.reset();
        collisionOverlay.reset();
        if (!trackMode) {
            carAlone = std::make_unique<scene::CarModel>(*device, opt.gameDir, cars[index], paintFor(paintIndex));
            carScreen = std::make_unique<RaceScreen>(*device, screenSettings(opt), nullptr, nullptr, arcadeRace);
            return;
        }
        play::TrackSession::Config c;
        c.gameDir = opt.gameDir;
        c.track = opt.track;
        c.route = index;
        c.freeRoam = opt.freeRoam;
        c.timeOfDay = opt.timeOfDay;
        c.wet = opt.wet;
        c.weather = weatherPreset;
        c.car = opt.car;
        c.paint = paintFor(paintIndex);
        c.driving = driving;
        c.race = arcadeRace;
        c.raceNumber = opt.arcade;
        c.replay = replay ? &*replay : nullptr;
        c.from = opt.from;
        c.autopilot = opt.autopilot;
        c.intro = opt.intro;
        c.motionBlur = opt.motionBlur;
        c.depthOfField = opt.depthOfField;
        c.forceDepthOfField = opt.forceDepthOfField;
        c.secondView = opt.secondView;
        if (opt.split) c.secondPlayer.emplace();
        c.widescreen = opt.widescreen;
        c.sound = !opt.mute;
        c.xboxEffects = opt.xboxEffects;
        if (opt.noMerge) scene::TrackModel::setMerging(false);
        c.record = !opt.recordInput.empty();
        c.reflection = opt.reflection;
        c.stickSensitivity = opt.stickSensitivity;
        c.autoGears = !opt.manualGears;
        c.hardAi = opt.hardAi;
        c.trackDetail = opt.trackDetail;
        c.shadows = !opt.noShadows;
        c.controls = opt.controls;
        c.recordAudio = opt.recordAudio;
        c.debugView = opt.debugView;
        c.screen = screenSettings(opt);
        session = std::make_unique<play::TrackSession>(*device, *window, c);
        count = session->track().definition().routes.size();
        if (opt.showCollision && session->collision()) {
            collisionOverlay = std::make_unique<CollisionOverlay>(*device, *session->collision());
            session->setCollisionOverlay([&](gfx::Device& d) {
                collisionOverlay->drawTrack(d);
                play::RaceDriver* driver = session->driver();
                for (int i = 0; driver && i < driver->session().carCount(); ++i) {
                    const physics::Vehicle& v = *driver->session().car(i).vehicle;
                    collisionOverlay->drawCar(d, v.shapes().hull, v.shapes().collidee, v.placement());
                }
            });
        }
        if (driving && opt.orbitCamera) session->setChasing(false);
    };
    load();
    auto framed = [&]() -> const scene::Model& {
        if (session) return session->car() ? *session->car() : static_cast<const scene::Model&>(session->track());
        return *carAlone;
    };
    play::RaceDriver* driver = session ? session->driver() : nullptr;
    // Saves the recorded input however the loop ends (--record-input).
    struct SaveRecording {
        const std::string& path;
        const play::TrackSession* session;
        ~SaveRecording() {
            if (path.empty() || !session) return;
            const game::Replay& replay = session->recording();
            if (replay.save(path)) {
                core::logInfo("saved the input of race " + std::to_string(replay.race) + " (" +
                              std::to_string(int(replay.seconds())) + " s) to " + path);
            } else {
                core::logError("cannot write " + path);
            }
        }
    } saveRecording{opt.recordInput, session.get()};

    OrbitCamera camera;
    camera.frame(framed());
    if (opt.zoom > 0.0f) camera.distance *= opt.zoom;
    camera.yaw = opt.yawDegrees * kPi / 180.0f;
    camera.pitch = opt.pitchDegrees * kPi / 180.0f;
    // As the drive camera frames the car: 120 cm above its origin.
    if (opt.lookAt) camera.target = opt.lookAtPoint + core::Vec3{0, 120, 0};
    if (opt.distance > 0.0f) camera.distance = opt.distance;
    if (driver && replay && opt.from > 0) camera.yaw = driver->heading() + kPi;  // behind the car, not swinging round
    bool showHud = true;

    int framesLeft = opt.screenshot.empty() ? -1 : 5;
    std::unique_ptr<FrameRecorder> recorder;  // made on the first capture
    if (opt.recordFps > 0) recorder = std::make_unique<FrameRecorder>(opt.recordFolder, opt.recordFps);
    const auto start = std::chrono::steady_clock::now();
    auto previous = start;
    platform::InputState input;
    for (;;) {
        window->pollEvents(input);
        if (input.quitRequested || input.keyEscape) break;  // Esc quits the viewer
        if (input.keyHud) showHud = !showHud;
        if (input.keyCamera && driver) {
            session->setChasing(!session->chasing());
            if (!session->chasing()) camera.yaw = driver->heading() + kPi;  // the orbit starts behind the car too
            core::logInfo(session->chasing() ? "camera: the game's chase camera" : "camera: orbiting (drag to turn)");
        }
        // A replay quits by itself two seconds after its input ends.
        if (driver && replay && driver->replayEnded(2.0f)) break;
        if (driver && replay && opt.to > 0 && driver->time() >= opt.to) break;
        const auto now = std::chrono::steady_clock::now();
        float seconds = std::min(0.1f, std::chrono::duration<float>(now - previous).count());
        previous = now;
        float elapsed = std::chrono::duration<float>(now - start).count();
        if (framesLeft >= 0) {
            // A screenshot's frames on a clock of their own (1/60 s each), so
            // that two runs draw the same picture however long each frame took.
            seconds = 1.0f / 60.0f;
            elapsed = float(5 - framesLeft) / 60.0f;
        }

        if (driving) {
            // The game's keys drive; the viewer's own keys are off.
            input.keyNext = input.keyPrevious = input.keyReset = input.keyPaint = false;
            if (session->update(seconds) == play::TrackSession::Event::Leave) break;  // (no front end to go back to)
            if (!session->chasing()) {
                // The viewer's own: orbiting behind the car; drag turns it.
                camera.target = driver->position() + core::Vec3{0, 120, 0};
                float turn = driver->heading() + kPi - camera.yaw;
                turn = std::remainder(turn, 2.0f * kPi);  // the short way round
                camera.yaw += turn * std::min(1.0f, seconds * 4.0f);
            }
        } else if (session) {
            session->update(seconds);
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
            load();
            if (!paintKey) camera.frame(framed());
        }
        if (input.keyReset) camera.frame(framed());
        camera.yaw += input.dragX * 0.01f;
        camera.pitch = std::clamp(camera.pitch + input.dragY * 0.01f, -1.5f, 1.5f);
        camera.distance = std::max(50.0f, camera.distance * std::pow(0.9f, input.wheel));
        camera.pan(-input.panX, input.panY);

        if (session) {
            session->draw({camera.view(), camera.eye(), camera.distance}, seconds, elapsed, showHud);
        } else {
            // A car alone, in the garage's reflection.
            carAlone->update(elapsed);
            gfx::FrameParams frame;
            frame.debugView = opt.debugView;
            frame.view = camera.view();
            frame.cameraPosition = camera.eye();
            frame.fovY = 45.0f * kPi / 180.0f;
            frame.zFar = std::max(2000000.0f, camera.distance * 4.0f);
            frame.zNear = std::max(1.0f, frame.zFar / 100000.0f);
            frame.environmentMap = garage;
            carAlone->setupFrame(frame);
            if (device->beginFrame(frame)) {
                carAlone->draw(*device);
                carScreen->draw(*device, showHud, false, elapsed);
                device->endFrame();
            }
        }

        // Captures: a recorded frame when due, a shot on F12.
        const bool recordNow = recorder && recorder->due(seconds);
        if (recordNow || input.keyScreenshot) {
            if (!recorder) recorder = std::make_unique<FrameRecorder>(opt.recordFolder, 0.0f);
            FrameRecorder::Info info;
            info.time = elapsed;
            const core::Vec3 where = driver ? driver->position() : camera.target;
            info.x = where.x;
            info.y = where.y;
            info.z = where.z;
            if (driver) info.speed = std::fabs(driver->player().forwardSpeed()) * 3.6f;
            if (driver) info.simulated = driver->time();
            info.cameraYaw = camera.yaw * 180.0f / kPi;
            info.cameraPitch = camera.pitch * 180.0f / kPi;
            info.cameraDistance = camera.distance;
            if (driver && session->chasing()) {
                // Where the chase camera is, as --at, --yaw, --pitch and --distance take it.
                const core::Vec3 d = session->chasePosition() - (where + core::Vec3{0, 120, 0});
                const float distance = std::sqrt(core::dot(d, d));
                info.cameraYaw = std::atan2(d.x, d.z) * 180.0f / kPi;
                info.cameraPitch = std::asin(std::clamp(d.y / std::max(distance, 1.0f), -1.0f, 1.0f)) * 180.0f / kPi;
                info.cameraDistance = distance;
            }
            const gfx::Image image = device->captureFrame();
            if (recordNow) recorder->save(image, info, false);
            if (input.keyScreenshot) recorder->save(image, info, true);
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
    core::setDiagnostics(true);  // a developer tool: the log's diagnostics too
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
