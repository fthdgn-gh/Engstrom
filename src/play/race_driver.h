#pragma once

// A race being played: a game::RaceSession on the track, the player's car
// from the game's DRIVER1 actions (or a replay), the opponents' cars drawn
// alongside. Free driving (the viewer's drive mode) is a race with one car
// and no countdown.

#include "assets/car/car_defs.h"
#include "core/log.h"
#include "game/race/force_feedback.h"
#include "game/race/player_input.h"
#include "game/race/race_car.h"
#include "game/race/race_session.h"
#include "input/actions.h"
#include "scene/car/car_model.h"
#include "scene/ui/race_map.h"

#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace play {

class RaceDriver {
public:
    // `playerModel` is drawn by the caller; the opponents' models are made
    // and drawn here.
    RaceDriver(gfx::Device& device, const std::string& installDir, const assets::RouteSpline& route,
               const physics::CollisionMesh* ground, const std::vector<game::RaceEntry>& entries, int laps,
               bool countdown, scene::CarModel* playerModel, const std::vector<assets::CarLook>* looks = nullptr)
        : route_(route),
          ground_(ground),
          laps_(laps),
          countdown_(countdown),
          session_(route, ground, laps, countdown ? game::RaceSession::kCountdown : 0.0f),
          playerModel_(playerModel) {
        const game::PartsData parts = game::loadPartsData(installDir);
        int seat = 0;  // the players' entries in order: player 1, then 2 (split screen)
        for (size_t i = 0; i < entries.size(); ++i) {
            const game::RaceEntry& e = entries[i];
            cars_.push_back({e, game::loadRaceCar(installDir, e.car, e.parts, &parts)});
            if (e.player && seat > 0) {
                // Player 2's car (split screen): drawn here, as the opponents'.
                if (seat < game::RaceSession::kSeats) {
                    steeringFactors_[size_t(seat)] = cars_.back().car.dynamics.steeringFactor;
                }
                ++seat;
                const assets::CarLook* look = looks && i < looks->size() ? &(*looks)[i] : nullptr;
                models_.push_back(std::make_unique<scene::CarModel>(device, installDir, e.car, nullptr, look));
            } else if (e.player) {
                ++seat;
                steeringFactors_[0] = cars_.back().car.dynamics.steeringFactor;
                // Its suspension and nitro parts' DATAVALs (the force feedback's).
                using C = assets::PartCategory;
                const auto value = [&](C c) {
                    const assets::PerformancePart* part = parts.catalogue.find(c, e.parts[c]);
                    return part ? part->value : 0.0f;
                };
                suspensionPart_ = value(C::Suspension);
                nitroPart_ = value(C::Nitro);
                models_.push_back(nullptr);
            } else {
                // Dressed as the race dresses it (game::arcadeLooks), if given.
                const assets::CarLook* look = looks && i < looks->size() ? &(*looks)[i] : nullptr;
                models_.push_back(std::make_unique<scene::CarModel>(device, installDir, e.car, nullptr, look));
            }
        }
        addCars();
        session_.setCareerGrid(session_.seats() > 1);  // split screen: player 1 on pole, player 2 next
        careerGrid_ = session_.seats() > 1;
        session_.placeOnGrid(heat_);
        // The models bin their body's vertices as the damage bins its hits.
        for (size_t i = 0; i < models_.size(); ++i) {
            if (scene::CarModel* m = models_[i] ? models_[i].get() : playerModel_) m->enableDents(game::dentCell);
        }
        makeInputs();
        place();
    }

    // The same race from its start again (the results menu's RETRY, the
    // game's restart_race), `startHold` seconds to the go; with `replay`,
    // playing that back instead (REPLAY). Everything is repaired. The cars'
    // models stay, so what draws them (effects, sound) stays valid.
    void restart(float startHold, const game::Replay* replay = nullptr) {
        const bool autopilot = autopilot_;
        // Repaired: the dents go (a replay dents it again as it plays).
        for (size_t i = 0; i < models_.size(); ++i) {
            if (scene::CarModel* m = models_[i] ? models_[i].get() : playerModel_) m->repairDents();
        }
        // A live run after one whose turbo blew: that car's Turbo is 1.3 from
        // then on (the game's restart sets 1.3, and only making the car sets
        // its part's value; docs/formats/damage.md). A replay starts as the
        // run it recorded did; the blown turbos are the last live run's, a
        // replay played since or not.
        if (!replaying_) {
            liveTurboBlown_.assign(cars_.size(), false);
            for (size_t i = 0; i < cars_.size() && int(i) < session_.carCount(); ++i) {
                liveTurboBlown_[i] = session_.car(int(i)).damage.turboBlown();
            }
        }
        if (!replay) {
            runTurboReset_.resize(cars_.size(), false);
            for (size_t i = 0; i < liveTurboBlown_.size() && i < runTurboReset_.size(); ++i) {
                runTurboReset_[i] = runTurboReset_[i] || liveTurboBlown_[i];
            }
        }
        session_ = game::RaceSession(route_, ground_, laps_, countdown_ ? game::RaceSession::kCountdown : 0.0f);
        // A new live run: tyres and brakes as new (docs/formats/car-dynamics.md,
        // "Wear"), the nitro tank back to the race's start. A replay plays the
        // run it recorded, so from that run's wear.
        if (!replay) {
            for (Car& c : cars_) c.entry.parts.tyreWear = c.entry.parts.brakeWear = 0;
        }
        addCars();
        for (size_t i = 0; i < runTurboReset_.size() && int(i) < session_.carCount(); ++i) {
            if (runTurboReset_[i]) session_.vehicle(int(i)).setTurbo(kRestartTurbo);
        }
        session_.setSprint(sprint_);
        session_.placeOnGrid(replay ? replay->heat : heat_);
        session_.setWet(wet_);
        session_.setExtremeNitro(extremeNitro_);
        session_.setTestDrive(testDrive_);
        session_.setRoads(roads_);
        session_.setNitrousRefill(nitrousWait_, nitrousFill_);
        session_.setChallenge(challenge_, challengeTarget_);
        session_.setElimination(elimination_, eliminationSeconds_);
        if (showOffMinutes_ > 0.0f) {
            session_.setShowOff(showOffMinutes_, showOffMultiplier_);
            session_.setShowOffZones(showOffAreas_);
        }
        session_.setAiLevel(aiLevel_, aiLevelThrottle_);
        session_.setCareerGrid(careerGrid_);
        session_.setAutoGears(autoGears_);
        session_.setHardAi(hardAi_);
        session_.setRivals(rivals_);
        session_.startCountdown(startHold);
        replaying_ = replay != nullptr;
        recording_ = false;
        if (replay) session_.play(replay);
        setAutopilot(autopilot);
        makeInputs();
        lastCount_ = -1;
        reportedFinish_ = false;
        reportTimer_ = 0.0f;
        place();
    }

    // A frame of the race: the player's controls from `a`, the race's steps
    // for `seconds`, the models put where the cars are. The three parts
    // apart (TrackSession runs the steps as a job): simulate() touches only
    // the race (the session) and the wheels' roll; the models stay as they
    // were till placeModels().
    void update(const input::Actions& a, float seconds) {
        simulate(takeControls(a, seconds), seconds);
        placeModels(seconds);
    }
    physics::VehicleControls takeControls(const input::Actions& a, float seconds) {
        const int player = session_.playerIndex();
        physics::VehicleControls controls;
        if (player >= 0 && !replaying_) {  // a replay drives the player's car itself
            if (a.active("RESET")) session_.requestRecover();
            lastRaw_[0] = rawControls(a);
            controls = inputs_[0]->update(lastRaw_[0], session_.vehicle(player), seconds);
        }
        return controls;
    }
    // Another player's controls (split screen) from their own actions, for
    // the next simulate().
    void takeSeatControls(int seat, const input::Actions& a, float seconds) {
        const int car = session_.seatIndex(seat);
        if (car < 0 || replaying_ || seat >= game::RaceSession::kSeats) return;
        if (a.active("RESET")) session_.requestRecover(seat);
        lastRaw_[size_t(seat)] = rawControls(a);
        session_.setSeatControls(seat,
                                 inputs_[size_t(seat)]->update(lastRaw_[size_t(seat)], session_.vehicle(car), seconds));
    }
    static game::PlayerInput::Raw rawControls(const input::Actions& a) {
        game::PlayerInput::Raw raw;
        raw.throttle = a.value("THROTTLE");
        raw.brake = a.value("BRAKE");
        raw.reverse = a.value("REVERSE");
        raw.handbrake = a.value("HANDBRAKE");
        raw.steering = a.value("STEERING");
        raw.nitro = a.value("NITRO") > 0.5f;
        raw.gearUp = a.active("GEAR_UP");
        raw.gearDown = a.active("GEAR_DOWN");
        return raw;
    }
    void simulate(const physics::VehicleControls& controls, float seconds) {
        session_.update(seconds, controls);
        for (int i = 0; i < session_.carCount(); ++i) {
            const physics::Vehicle& v = *session_.car(i).vehicle;
            for (int w = 0; w < v.wheelCount() && w < 4; ++w) {
                // A bent wheel (steering damage) turns at 5 % (docs/formats/damage.md).
                const float spin = w == bentWheel(i) ? 0.05f : 1.0f;
                roll_[size_t(i)][size_t(w)] =
                    std::remainder(roll_[size_t(i)][size_t(w)] + v.wheelInfo(w).spin * spin * seconds, 6.2831853f);
            }
        }
    }
    void placeModels(float seconds) {
        place();
        report(seconds);
    }

    // Car i's model (the player's is the viewer's).
    const scene::CarModel* model(int i) const { return models_[size_t(i)] ? models_[size_t(i)].get() : playerModel_; }

    // Each car's light level (scene::CarModel::setLightLevel), from `level(i)`.
    template <class Level>
    void setLightLevels(const Level& level) {
        for (int i = 0; i < session_.carCount(); ++i) {
            scene::CarModel* m = models_[size_t(i)] ? models_[size_t(i)].get() : playerModel_;
            if (m) m->setLightLevel(level(i));
        }
    }

    // Every car's detail levels picked from `eye` (scene::CarModel::setDetailView).
    void setDetailView(const core::Vec3& eye, float scale) {
        for (auto& m : models_) {
            if (m) m->setDetailView(eye, scale);
        }
        if (playerModel_) playerModel_->setDetailView(eye, scale);
    }

    // The AI's cars; `hidden`: one not to draw (the in-car view's own).
    void drawOpponents(gfx::Device& device, int hidden = -1) const {
        for (size_t i = 0; i < models_.size(); ++i) {
            if (models_[i] && int(i) != hidden) models_[i]->draw(device);
        }
    }

    // Input recording and replay (game::Replay); before the first update.
    void record(game::Replay* replay) {
        session_.record(replay);
        recording_ = replay != nullptr;
    }
    void play(const game::Replay* replay) {
        session_.play(replay);
        replaying_ = true;
    }
    bool replayEnded(float after = 0) const { return session_.replayEnded(after); }
    // A replay file's cars put where its keys say (the attract demo); before
    // the first update.
    void playKeys(const game::ReplayFile* keys) {
        session_.playKeys(keys);
        replaying_ = true;
    }
    // The seconds left before the start; before the first update.
    void startCountdown(float seconds) { session_.startCountdown(seconds); }
    void setPlayerHorn(bool on) { session_.setPlayerHorn(on); }
    // Seconds simulated since the race was set up (the countdown included):
    // the time --from and --to count, as replaycheck's checkpoints do.
    float time() const { return float(session_.steps()) * game::RaceSession::kStep; }
    // Simulates up to `seconds` without drawing (--from), as fast as it can.
    void skipTo(float seconds) {
        while (time() + 0.5f * game::RaceSession::kStep < seconds && !replayEnded(2.0f)) {
            session_.update(game::RaceSession::kStep, {});
        }
        place();
    }
    bool recording() const { return recording_; }
    // Every car's headlights (and tail-lights): the game sets them when it
    // loads the race, on at night or in the wet.
    void setHeadlights(bool on) { headlights_ = on; }
    void setAutopilot(bool on) {
        autopilot_ = on;
        session_.setAutopilot(on);
    }
    void setSprint(bool sprint) {
        sprint_ = sprint;
        session_.setSprint(sprint);
        session_.placeOnGrid(heat_);
    }
    // A Sprint's heat (from 0): the grid moves round one point a heat.
    void setHeat(int heat) {
        heat_ = heat;
        session_.placeOnGrid(heat_);
    }
    int heat() const { return heat_; }
    void setWet(bool wet) {
        wet_ = wet;
        session_.setWet(wet);
    }
    void setExtremeNitro(bool on) {
        extremeNitro_ = on;
        session_.setExtremeNitro(on);
    }
    // `nitrousWait`, `nitrousFill`: RaceSession::setNitrousRefill.
    void setFreeRoam(std::vector<assets::District::RoadPoint> roads, std::vector<assets::District::RoadLine> roadLines,
                     float nitrousWait, float nitrousFill) {
        roads_ = std::move(roads);
        roadLines_ = std::move(roadLines);
        nitrousWait_ = nitrousWait;
        nitrousFill_ = nitrousFill;
        session_.setRoads(roads_);
        session_.setNitrousRefill(nitrousWait_, nitrousFill_);
    }
    const std::vector<assets::District::RoadLine>& roadLines() const { return roadLines_; }  // none: a race
    void setTestDrive(bool on) {
        testDrive_ = on;
        session_.setTestDrive(on);
    }
    void setElimination(bool on, float seconds) {
        elimination_ = on;
        eliminationSeconds_ = seconds;
        session_.setElimination(on, seconds);
    }
    void setChallenge(game::RaceSession::Challenge type, float target) {
        challenge_ = type;
        challengeTarget_ = target;
        session_.setChallenge(type, target);
    }
    void setShowOff(float minutes, float carMultiplier) {
        showOffMinutes_ = minutes;
        showOffMultiplier_ = carMultiplier;
        session_.setShowOff(minutes, carMultiplier);
    }
    void setShowOffZones(std::vector<game::RaceSession::ShowOffArea> areas) {
        showOffAreas_ = areas;
        session_.setShowOffZones(std::move(areas));
    }
    void setAiLevel(float level, float throttle = 0.25f) {
        aiLevel_ = level;
        aiLevelThrottle_ = throttle;
        session_.setAiLevel(level, throttle);
    }
    void setCareerGrid(bool on) {
        careerGrid_ = on || session_.seats() > 1;  // split screen: player 1 on pole, player 2 beside, always
        session_.setCareerGrid(careerGrid_);
    }
    void setAutoGears(bool on) {
        autoGears_ = on;
        session_.setAutoGears(on);
    }
    void setHardAi(bool on) {
        hardAi_ = on;
        session_.setHardAi(on);
    }
    void setRivals(const game::RivalTuning& tuning) {
        rivals_ = tuning;
        session_.setRivals(tuning);
    }
    // The STEERING WHEEL page's USE STEERING WHEEL and USE SPEED DEPENDENT STEERING.
    void setWheel(bool wheel, bool speedDependent, bool multiTurn = false) {
        wheel_ = wheel;
        speedDependent_ = speedDependent;
        multiTurn_ = multiTurn;
        for (auto& in : inputs_) in->setWheel(wheel, speedDependent, multiTurn);
    }
    void setStickSensitivity(float s) {
        stickSensitivity_ = s;
        for (auto& in : inputs_) in->setStickSensitivity(s);
    }
    void setBrakeReverses(bool on) {
        brakeReverses_ = on;
        inputs_[0]->setBrakeReverses(on);
    }
    // Player 2's (split screen): their own AUTO-GEARS and HOLD BRAKE TO
    // REVERSE; the steering wheel's settings are player 1's for both (the
    // game's race reads player 2's own speed dependence and sensitivity,
    // which no page sets: docs/formats/split-screen.md).
    void setSecondPlayer(bool autoGears, bool brakeReverses) {
        secondAutoGears_ = autoGears;
        secondBrakeReverses_ = brakeReverses;
        session_.setSeatAutoGears(1, autoGears);
        inputs_[1]->setBrakeReverses(brakeReverses);
    }
    bool replaying() const { return replaying_; }
    const game::RaceSession& session() const { return session_; }
    game::RaceSession& session() { return session_; }
    void finishNow() { session_.finishNow(); }  // (testing) game::RaceSession::finishNow
    // The car the camera and HUD follow: the player's, or with none (a
    // watched career race) the one picked (setViewed; wraps).
    int viewedIndex() const {
        const int player = session_.playerIndex();
        if (player >= 0 || session_.carCount() == 0) return std::max(0, player);
        return ((viewed_ % session_.carCount()) + session_.carCount()) % session_.carCount();
    }
    void setViewed(int car) { viewed_ = car; }
    game::RaceSession::Phase phase() const { return session_.phase(); }

    // The player's pad motors since the last call (game::PadRumbleRules).
    game::PadRumble takePadRumble(int seat = 0) { return session_.takePadRumble(seat); }
    // The player's car as the force feedback reads it (game::WheelFeedback).
    game::FeedbackCar feedbackCar() const {
        const game::RaceSession::Car& car = session_.car(viewedIndex());
        const physics::Vehicle& v = *car.vehicle;
        game::FeedbackCar f;
        const core::Vec3 velocity = v.localVelocity();
        f.speed = std::sqrt(core::dot(velocity, velocity));
        const auto& wheels = car.effects.wheels();
        for (size_t i = 0; i < wheels.size(); ++i) {
            f.spin[i] = wheels[i].spin;
            f.slide[i] = wheels[i].slide;
            f.contact[i] = wheels[i].contact;
            f.surface[i] = std::max(wheels[i].surface, 0);
            if (int(i) < v.wheelCount()) f.suspension[i] = v.wheelInfo(int(i)).lift;
        }
        f.averageSpin = car.effects.averageSpin();
        f.averageSlide = car.effects.averageSlide();
        f.averageLateral = car.effects.averageLateral();
        f.suspensionPart = suspensionPart_;
        f.nitroPart = nitroPart_;
        f.nitro = v.nitroOn() && v.rpm() > 0.0f;
        f.crash = car.crash;
        f.crashDirection = car.crashDirection;
        return f;
    }
    const physics::Vehicle& player() const { return *session_.car(viewedIndex()).vehicle; }
    // Car i where it is drawn this frame, between physics steps
    // (RaceSession::drawnPlacement); the camera, models and effects use it.
    core::Mat4 placement(int i) const { return session_.drawnPlacement(i); }
    core::Mat4 playerPlacement() const { return placement(viewedIndex()); }
    core::Vec3 position() const {
        const core::Mat4 m = playerPlacement();
        return {m.m[3], m.m[7], m.m[11]};
    }
    float heading() const {
        const core::Mat4 m = playerPlacement();
        return std::atan2(m.m[2], m.m[10]);
    }
    core::Vec3 forward() const {  // the player car's nose direction
        const core::Mat4 m = playerPlacement();
        return {m.m[2], m.m[6], m.m[10]};
    }

    // A car's body colour (white if it has no model).
    const float* carColour(int i) const {
        static const float white[3] = {1, 1, 1};
        const scene::CarModel* model = models_[size_t(i)] ? models_[size_t(i)].get() : playerModel_;
        return model ? model->bodyColour() : white;
    }

    // The race map's markers (scene::RaceMap): every car in its body colour,
    // the player's last.
    std::vector<scene::RaceMap::Marker> mapMarkers() const {
        std::vector<scene::RaceMap::Marker> out;
        const int player = session_.playerIndex();
        for (int pass = 0; pass < 2; ++pass) {
            for (int i = 0; i < session_.carCount(); ++i) {
                if ((i == player) != (pass == 1)) continue;
                scene::RaceMap::Marker m;
                const core::Mat4 p = placement(i);
                m.position = {p.m[3], p.m[7], p.m[11]};
                const scene::CarModel* model = models_[size_t(i)] ? models_[size_t(i)].get() : playerModel_;
                if (model) std::copy(model->bodyColour(), model->bodyColour() + 3, m.colour);
                out.push_back(m);
            }
        }
        return out;
    }

private:
    // The front wheel steering damage bends: the left one when it pulls
    // left, else the right; -1 if none.
    int bentWheel(int car) const {
        const game::CarDamage& d = session_.car(car).damage;
        return d.steeringDamaged() ? (d.pullsRight() ? 1 : 0) : -1;
    }
    void place() {
        for (int i = 0; i < session_.carCount(); ++i) {
            scene::CarModel* model = models_[size_t(i)] ? models_[size_t(i)].get() : playerModel_;
            if (!model) continue;
            const physics::Vehicle& v = *session_.car(i).vehicle;
            model->setPlacement(placement(i));
            // The dents taken since the last frame (docs/formats/damage.md, "Dents").
            for (const game::Dent& d : session_.takeDents(i)) model->dent(d.cell, d.direction, d.amount, d.total);
            model->flushDents();
            // The loose parts' swing (docs/formats/damage.md, "Loose parts").
            for (int p = 0; p < game::PartWobble::kParts; ++p) {
                model->setLoosePart(p, session_.car(i).looseParts.angles(game::DamageShape::Part(p)));
            }
            // The car's lights each frame (boh-model.md, "Lights"): brake lights while the
            // brake is not 0, the reversing light in reverse; the
            // headlights as set when the race was loaded. Broken ones stay
            // off (docs/formats/damage.md).
            const game::CarDamage& damage = session_.car(i).damage;
            model->setLights(v.brakePedal() != 0.0f && !damage.brakeLightsBroken(),
                             v.gear() == 0 && !damage.reversingLightBroken(),
                             headlights_ && !damage.headlightsBroken());
            for (int w = 0; w < v.wheelCount() && w < 4; ++w) {
                // The bent wheel is drawn steered 0.5 more, out.
                const float bent = w != bentWheel(i) ? 0.0f : w == 0 ? -0.5f : 0.5f;
                model->setWheelPose(w, session_.drawnLift(i, w), session_.drawnSteer(i, w) + bent,
                                    roll_[size_t(i)][size_t(w)]);
            }
        }
    }

    // Race progress on the log, until there is a HUD.
    void report(float seconds) {
        const int player = session_.playerIndex();
        if (player < 0 || (session_.carCount() < 2 && session_.laps() > 100)) return;
        const game::RaceSession::Phase phase = session_.phase();
        if (phase == game::RaceSession::Phase::Countdown) {
            const int count = session_.countLeft();
            if (count != lastCount_ && count > 0) core::logDiagnostic(std::to_string(count) + "...");
            lastCount_ = count;
            return;
        }
        if (lastCount_ != 0) {
            core::logDiagnostic("GO!");
            lastCount_ = 0;
        }
        if (phase == game::RaceSession::Phase::Finished && !reportedFinish_) {
            reportedFinish_ = true;
            core::logInfo("finished: position " + std::to_string(session_.position(player)) + " of " +
                          std::to_string(session_.carCount()) + ", " + std::to_string(session_.car(player).finishTime) +
                          " s; wear: tyres " + std::to_string(session_.car(player).wear.tyres()) + ", brakes " +
                          std::to_string(session_.car(player).wear.brakes()));
            for (int i : session_.order()) {
                const auto& c = session_.car(i);
                core::logInfo("  " + std::to_string(session_.position(i)) + ". " + c.name + (c.player ? " (you)" : "") +
                              (c.finished ? " " + std::to_string(c.finishTime) + " s" : " -"));
            }
        }
        reportTimer_ += seconds;
        if (reportTimer_ < 2.0f || phase != game::RaceSession::Phase::Racing) return;
        reportTimer_ = 0.0f;
        const auto& me = session_.car(player);
        core::logInfo("lap " + std::to_string(std::min(me.lap + 1, session_.laps())) + "/" +
                      std::to_string(session_.laps()) + ", position " + std::to_string(session_.position(player)) +
                      "/" + std::to_string(session_.carCount()) + ", " +
                      std::to_string(int(std::fabs(me.vehicle->forwardSpeed()) * 3.6f)) + " km/h, " +
                      std::to_string(int(session_.raceTime())) + " s" + damageReport(me.damage) + pedalsReport(0) +
                      secondReport());
    }
    // Split screen: player 2's car, and each player's pedals as read (a
    // console's controllers can only be checked from the log).
    std::string pedalsReport(int seat) const {
        if (session_.seats() < 2) return "";
        char text[64];
        const auto& r = lastRaw_[size_t(seat)];
        std::snprintf(text, sizeof text, " (gas %.2f brake %.2f)", double(r.throttle), double(r.brake));
        return text;
    }
    std::string secondReport() const {
        const int car = session_.seatIndex(1);
        if (car < 0) return "";
        const physics::Vehicle& v = *session_.car(car).vehicle;
        const int g = v.gear();
        return "; player 2 " + std::to_string(int(std::fabs(v.forwardSpeed()) * 3.6f)) + " km/h, gear " +
               (g == 0   ? std::string("R")
                : g == 1 ? std::string("N")
                         : std::to_string(g - 1)) +
               pedalsReport(1);
    }
    // The damage so far, if any: each part's value (1 about crushed) and what failed.
    static std::string damageReport(const game::CarDamage& d) {
        const float f = d.part(game::DamageShape::FrontBumper), r = d.part(game::DamageShape::RearBumper),
                    b = d.part(game::DamageShape::Bonnet);
        if (f + r + b == 0.0f) return "";
        char text[96];
        std::snprintf(text, sizeof text, ", damage front %.2f rear %.2f bonnet %.2f", double(f), double(r), double(b));
        std::string out = text;
        if (d.nitroLeaking()) out += ", nitrous leak";
        if (d.turboBlown()) out += ", turbo blown";
        if (d.steeringDamaged()) out += ", steering damaged";
        return out;
    }

    // The session's cars from the race's entries (again on a restart).
    void makeInputs() {
        for (size_t s = 0; s < inputs_.size(); ++s) {
            inputs_[s] = std::make_unique<game::PlayerInput>(steeringFactors_[s], stickSensitivity_);
            inputs_[s]->setWheel(wheel_, speedDependent_, multiTurn_);
        }
        inputs_[0]->setBrakeReverses(brakeReverses_);
        inputs_[1]->setBrakeReverses(secondBrakeReverses_);
        session_.setSeatAutoGears(1, secondAutoGears_);
    }
    void addCars() {
        roll_.clear();
        for (const Car& c : cars_) {
            const game::RaceEntry& e = c.entry;
            game::addRaceEntry(session_, e, c.car, e.player);
            roll_.push_back({});
        }
    }

    // The cars of the run in the session at Turbo 1.3 (restarted since their
    // turbo blew); the last live run's blown turbos.
    static constexpr float kRestartTurbo = 1.3f;
    std::vector<bool> runTurboReset_, liveTurboBlown_;

    // What the race was made from, for a restart.
    struct Car {
        game::RaceEntry entry;
        game::RaceCar car;
    };
    const assets::RouteSpline& route_;
    const physics::CollisionMesh* ground_;
    int laps_;
    bool countdown_;
    std::vector<Car> cars_;
    std::array<float, game::RaceSession::kSeats> steeringFactors_{1.0f, 1.0f};
    float suspensionPart_ = 0, nitroPart_ = 0;  // the player's parts' DATAVALs (0: none)
    float stickSensitivity_ = game::PlayerInput::kDefaultStickSensitivity;
    std::array<game::PlayerInput::Raw, 2> lastRaw_{};            // each seat's controls as last read (the log)
    bool brakeReverses_ = false;                                 // HOLD BRAKE TO REVERSE
    bool secondAutoGears_ = true, secondBrakeReverses_ = false;  // player 2's (split screen)
    bool autopilot_ = false, sprint_ = false, wet_ = false, extremeNitro_ = false, testDrive_ = false;
    std::vector<assets::District::RoadPoint> roads_;  // free roam's (setFreeRoam)
    std::vector<assets::District::RoadLine> roadLines_;
    float nitrousWait_ = 0, nitrousFill_ = 0;
    float aiLevel_ = 0.0f;
    float aiLevelThrottle_ = 0.25f;
    game::RivalTuning rivals_;
    bool careerGrid_ = false;
    bool autoGears_ = true, hardAi_ = false;
    int heat_ = 0;
    bool wheel_ = false, speedDependent_ = true, multiTurn_ = false;
    std::optional<bool> secondSpeedDependent_;  // (none: player 1's)
    std::optional<float> secondStickSensitivity_;
    game::RaceSession::Challenge challenge_ = game::RaceSession::Challenge::None;
    float challengeTarget_ = 0.0f;
    bool elimination_ = false;
    float eliminationSeconds_ = 0;
    float showOffMinutes_ = 0.0f, showOffMultiplier_ = 1.0f;
    std::vector<game::RaceSession::ShowOffArea> showOffAreas_;

    game::RaceSession session_;
    bool replaying_ = false, recording_ = false, headlights_ = false;
    std::array<std::unique_ptr<game::PlayerInput>, game::RaceSession::kSeats> inputs_;  // by seat
    scene::CarModel* playerModel_;
    std::vector<std::unique_ptr<scene::CarModel>> models_;  // null for player 1's
    std::vector<std::array<float, 4>> roll_;                // wheel rolling angles, for drawing
    int viewed_ = 0;                                        // viewedIndex's pick
    int lastCount_ = -1;
    bool reportedFinish_ = false;
    float reportTimer_ = 0.0f;
};

} // namespace play
