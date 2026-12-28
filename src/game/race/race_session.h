#pragma once

// One race: cars on a route's starting grid, a countdown, laps, positions
// and the finish as the game counts them (game::RaceProgress). Every car runs
// the game's physics (physics::Vehicle) at a fixed 60 Hz, against the track's
// ground and walls and each other; the player's from their controls, the
// others from the game's opponent driver (game::AiDriver).

#include "assets/car/car_dynamics.h"
#include "assets/track/district.h"
#include "assets/track/route_spline.h"
#include "game/ai/ai_driver.h"
#include "game/audio/car_effects.h"
#include "game/race/car_damage.h"
#include "game/race/car_wear.h"
#include "game/race/fitted_parts.h"
#include "game/race/force_feedback.h"
#include "game/race/part_wobble.h"
#include "game/race/race_progress.h"
#include "game/race/replay.h"
#include "game/race/replay_file.h"
#include "game/race/route_line.h"
#include "game/race/show_off.h"
#include "game/race/track_zones.h"
#include "physics/collision_mesh.h"
#include "physics/vehicle.h"

#include <array>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace game {

// A car another machine drives (a LAN race, docs/formats/network.md): each
// step it gives the car's controls, and after the step pulls the body to
// where that machine has it. Neither the AI nor the race puts it back on the
// track: its own machine does.
class RemoteDriver {
public:
    virtual ~RemoteDriver() = default;
    // This step's controls, gear (the game's index) and horn; false: nothing
    // heard yet (the car waits on its handbrake).
    virtual bool drive(physics::VehicleControls& c, int& gear, bool& horn) = 0;
    // After the step.
    virtual void pull(physics::Vehicle& v) = 0;
};

class RaceSession {
public:
    static constexpr float kStep = 1.0f / 60.0f;
    // The hold on the grid: the game sets 6 s when the track intro ends,
    // turns to the race camera at 4 s and sounds 3, 2, 1 and go. The intro
    // and its pre-start camera are not ported.
    static constexpr float kCountdown = 6.0f;  // seconds
    static constexpr int kCounts = 3;          // the airhorn at 3, 2 and 1 s left

    enum class Phase { Countdown, Racing, Finished };

    struct Car {
        std::string name;    // car id
        int bhp = 0;         // its power with its parts, as shown
        float topSpeed = 0;  // the fastest it has gone, mph
        bool player = false;
        // A player's car: which player drives it (0; 1 the second in split
        // screen, docs/formats/split-screen.md). -1: the AI's.
        int seat = -1;
        std::unique_ptr<physics::Vehicle> vehicle;
        RaceProgress race;        // laps, place and finish, as the game counts them
        float startDistance = 0;  // distanceFromStart at the start (its grid place; finishNow's pace)
        RouteProgress progress;   // where on the smoothed line (for the reset onto it)
        AiDriver ai;
        int lap = 0;  // laps completed
        bool finished = false;
        // Out of an elimination race (finished too, but not over the line).
        bool out = false;
        float outFor = 0;      // seconds since
        float finishTime = 0;  // seconds after the start
        int place = 1;         // 1 = leading; kept from the finish on
        bool horn = false;     // sounding its horn (the player's: setPlayerHorn)
        // Split events for the HUD, each with a count that goes up when it
        // happens (a frame may hold several steps): the split or lap delta
        // (RaceProgress::splitDelta), and the player's gaps at a split to
        // the car ahead and to the car behind, seconds.
        int splits = 0, gapsAhead = 0, gapsBehind = 0;
        float splitDelta = 0, gapAhead = 0, gapBehind = 0;
        // The last lap it completed was the fastest of the race so far, by
        // any car (the race's fastest lap).
        bool lastLapFastest = false;
        // Who drives it (the race feed's names): its crew (1..8; 0 the
        // player's) and the driver's name.
        int crew = 0;
        std::string driverName;
        // In a career race: the driver's place in its crew (0 the leader, or
        // the player in the player's crew) and, in the player's crew, its
        // crew-mate number (1..3; 0 none); a contact since its crew mate last
        // spoke of one (docs/formats/audio-banks.md, "Race speech"): with
        // another car, with the rest, 1 soft, 2 hard.
        int member = 0, mate = 0;
        bool rivalVoice = false;  // the rival leader whose taunts the player hears
        int carMark = 0, wallMark = 0;
        FittedParts parts;       // its performance parts (for its sounds)
        CarEffects effects;      // skids, scrapes, crashes (game::CarEffects)
        CarDamage damage;        // dents and what fails (game::CarDamage)
        PartWobble looseParts;   // its damaged bumpers, bonnet and skirts swinging (game::PartWobble)
        CarWear wear;            // its tyres' and brakes' (game::CarWear)
        float topTorqueRpm = 0;  // the torque curve's last point (Show Off's High Speed)
        OffroadDrag offroad;     // sand and grass (game::OffroadDrag)
        // The car whose slipstream this one is in (-1: none) and how far from
        // its slipstream point, 0 (on it) .. 1 (447 cm).
        int slipstreamOf = -1;
        float slipstreamDistance = 0;
        // Where the car was before the last step, for drawing between steps.
        core::Mat4 lastPlacement = core::Mat4::identity();
        std::array<float, 4> lastLift{}, lastSteer{};
        // The last damaging knock (the force feedback's jolt,
        // docs/formats/force-feedback.md): 50 from it on while contacts go
        // on, 0 once a step has none or only a light one; where it hit
        // (the contact's point from the centre of gravity, unit, the car's
        // frame).
        float crash = 0;
        core::Vec3 crashDirection;
        bool bodyContact = false;  // this step: a body contact of impulse 50 or more
        int wheelsDown = 0;        // wheels on the ground, the step before
        float fewWheelsTime = 0;   // seconds with under two wheels down (the reset at 4 s)
        int lastGear = 0;
        bool gridCrept = false;             // it crept on the grid: its brake goes on (the AI's)
        int upshiftSteps = 0;               // a gear up in the last two steps
        RemoteDriver* remote = nullptr;     // another machine's car (kept by the caller)
        physics::VehicleControls controls;  // the last step's
        int recovers = 0;                   // put back on the track so far
        float overNothing = 0;              // free roam: how long there has been no ground under it, s
    };
    // After an AI car is put back on its line, none is for this long (the
    // race manager's shared cooldown).
    static constexpr float kResetCooldown = 5.0f;  // seconds
    // The crash value a damaging knock leaves (its last hit's: the hits'
    // size), and the knock below which a step clears it.
    static constexpr float kCrashJolt = 50.0f, kLightKnock = 50.0f;

    // The player's pad motors (game::PadRumbleRules, stepped with the race):
    // the most of each since the last call.
    PadRumble takePadRumble(int seat = 0) {
        const PadRumble r = padRumble_[size_t(seat)];
        padRumble_[size_t(seat)] = {};
        return r;
    }
    // The players racing (split screen: two, each a car of their own).
    static constexpr int kSeats = 2;

    // `laps` of the route's loop; on a route with a ROUTETYPE POINT2POINT
    // finish, one run out to that finish whatever `laps` says, as the game
    // does. `countdown`: seconds before the start (0 for none).
    RaceSession(const assets::RouteSpline& route, const physics::CollisionMesh* ground, int laps,
                float countdown = kCountdown);

    // Adds a car on the next grid slot (pole first). Returns its index.
    // Without `shapes` the car touches the world with its wheels only.
    // `skill`: an AI driver's base skill (0..1); `named`: one of the game's
    // named drivers (a crew's), not a generic one.
    // `dynamics` carry its parts already (game::applyParts); `upgrades` and
    // `parts` are the rest of them.
    // The meshes car `car`'s damage bins its hits by (game::loadDamageShape);
    // without, it takes none.
    void setDamageShape(int car, const DamageShape& shape) { cars_[size_t(car)].damage.setShape(shape); }
    int addCar(const std::string& name, const assets::CarDynamics& dynamics, bool player,
               physics::VehicleShapes shapes = {}, float skill = AiDriver::kDefaultSkill, bool named = false,
               const physics::VehicleUpgrades& upgrades = {}, const FittedParts& parts = {});

    // Car `car` driven from another machine from now on (null: the AI again).
    void setRemote(int car, RemoteDriver* driver) { cars_[size_t(car)].remote = driver; }
    // An online game's COLLISION NO: the cars pass through one another
    // (track contact unchanged).
    void setCarsCollide(bool on) { carsCollide_ = on; }
    // A remote car finishes when its machine says so, at the race time it
    // sent (its crossing here, a moment off, does not count).
    void finishRemote(int car, float raceTime);

    // The player's horn (DRIVER_HORN held); the AI's come from their drivers.
    void setPlayerHorn(bool on) {
        if (playerIndex() >= 0) cars_[size_t(playerIndex())].horn = on;
    }

    // Advances by `seconds`: the player's car takes `playerControls`.
    void update(float seconds, const physics::VehicleControls& playerControls);

    // Sets the seconds left before the start (before the first update):
    // the game holds the start while the track intro plays, then sets 6 s,
    // or 4 s when the intro is skipped.
    void startCountdown(float seconds) {
        clock_ = -seconds;
        phase_ = seconds > 0.0f ? Phase::Countdown : Phase::Racing;
    }
    static constexpr float kSkippedIntro = 4.0f;

    Phase phase() const { return phase_; }
    float countdown() const { return std::max(0.0f, -clock_); }  // seconds to the start
    // The count the game shows and sounds: 3, 2, 1 in the last 3 s, else 0.
    const std::vector<assets::GridPoint>& grid() const { return grid_; }  // pole first
    int countLeft() const {
        const float left = countdown();
        return left > 0.0f && left < float(kCounts) ? int(std::ceil(left)) : 0;
    }
    float raceTime() const { return std::max(0.0f, clock_); }
    int laps() const { return laps_; }
    // The race's lead changes as the HUD hears of them: a car
    // that holds first place for 2 s is announced, with at least 2 s
    // between announcements. The count goes up with each one.
    int leadChanges() const { return leadChanges_; }
    // The AI drives the player's car from the start (a viewer's test aid;
    // the game hands it over only at the finish).
    // A replay recorded on autopilot keeps it on.
    void setAutopilot(bool on) { autopilot_ = on || (playing_ && playing_->autopilot); }
    // The player's car on autopilot keeps its nitrous for the last `metres`
    // of the race, then fires it all (below 0, the default: as the AI does).
    // What a driver can do that the AI does not (apps/challengecheck).
    void setAutopilotNitroFrom(float metres) { autopilotNitroFrom_ = metres; }
    // How many cars have finished; the one that finished last, -1 if none.
    int finishers() const { return finishers_; }
    // The race is over for whoever watches it: the player's car in (split
    // screen: both players'), or with no player (a watched career race)
    // every car.
    bool over() const {
        if (playerIndex() < 0) return finishers_ + outs_ >= int(cars_.size());
        for (const Car& car : cars_) {
            if (car.player && !car.finished) return false;
        }
        return true;
    }
    int lastFinisher() const;
    // Names a car's driver and crew (see Car::crew).
    void setDriver(int index, int crew, const std::string& name, int member = 0, int mate = 0);
    // An opponent's temperament: its crew driver's aggression, and its car's
    // cornering share (game::RaceCar::cornering).
    void setDriverTraits(int index, float aggression, float cornering, float skillBonus = 0) {
        cars_[size_t(index)].ai.aggression = aggression;
        cars_[size_t(index)].ai.skillBonus = skillBonus;
        cars_[size_t(index)].ai.cornering = cornering;
    }
    int leader() const { return leader_; }  // the car last announced, -1 if none
    // AI cars wiping out as the HUD hears of them (the same tracker: a car
    // that spun out, or faces more than 126 degrees off its line, while no
    // announcement is pausing it; never the same car twice in a row): the
    // count, and the last one.
    int wipeOuts() const { return wipeOuts_; }
    int wipedOut() const { return wipedOut_; }
    float raceDistance() const { return finish_; }  // cm, from the start line to the finish
    const RouteLine& line() const { return line_; }
    const ProgressLine& progressLine() const { return progressLines_[0]; }  // FAST: what distances count on
    // The driving aids for the player's car: the curve arrow's bend type
    // (0 none; game::CornerWarning) and the speed the line ahead allows (m/s).
    // `seat`: which player's car (split screen).
    int cornerWarning(int seat = 0) const { return cornerWarning_[size_t(seat)].type(); }
    float advisorySpeed(int seat = 0) const { return advisorySpeed_[size_t(seat)]; }

    // A Sprint (drag) race, the game's mode 6: the AI steers round the car
    // ahead there and does not back off. (Place the cars after it.)
    void setSprint(bool sprint) { sprint_ = sprint; }
    bool sprint() const { return sprint_; }
    void setWet(bool wet) { wet_ = wet; }                  // the race's weather: wet sand drags less
    void setExtremeNitro(bool on) { extremeNitro_ = on; }  // the arcade race's ExtremeNitro
    void setTestDrive(bool on) { testDrive_ = on; }        // a career test drive: the brakes do not wear
    // The race's AILevel (the arcade file's, in hundredths of skill).
    // `throttle`: a negative level's share on the throttle (0.25; the
    // career's intro 0.1: docs/formats/career.md, "The race's settings").
    void setAiLevel(float level, float throttle = 0.25f) {
        aiLevel_ = level;
        aiLevelThrottle_ = throttle;
    }
    // The player's AUTO-GEARS option: the player's gearbox is automatic
    // while it is on, except in a Sprint (manual only). The game sets it
    // every frame; with it on the gear buttons do nothing.
    void setAutoGears(bool on) { autoGears_ = on; }
    // The second player's (split screen: their own AUTO-GEARS).
    void setSeatAutoGears(int seat, bool on) { seatAutoGears_[size_t(seat)] = on; }
    // The A.I. DIFFICULTY option HARD (docs/formats/opponents.md); a replay
    // plays it back as recorded.
    void setHardAi(bool on) { hardAi_ = on; }
    bool hardAi() const { return hardAi_; }
    // How hard the player's rivals drive (docs/port/rivals.md): not their crew
    // mates, nor anyone in a race without the player.
    void setRivals(const RivalTuning& tuning) { rivals_ = tuning; }

    // Engstrom's own (docs/port/elimination.md): the last car still racing is
    // out once every other has done the lap, or, with `seconds`, each time
    // they have passed; the last one left wins. A point-to-point has no laps:
    // without `seconds` its length and the cars set them.
    void setElimination(bool on, float seconds = 0) {
        elimination_ = on;
        eliminationSeconds_ = seconds;
    }
    bool elimination() const { return elimination_; }
    int outs() const { return outs_; }  // how many cars are out, and the latest (-1: none)
    int lastOut() const { return lastOut_; }
    // Seconds until the next car is out (a timed elimination still going; else -1).
    float eliminationLeft() const;
    float eliminationEvery() const;  // the seconds between two cars out (0: by the lap)

    // Show Off (game::ShowOff, the game's race type 4): `minutes` of play
    // for the player's car alone; laps end nothing, time up ends the run.
    void setShowOff(float minutes, float carMultiplier) {
        showOffMinutes_ = minutes;
        showOffMultiplier_ = carMultiplier;
        // 9999 laps, as the game sets up a Show Off race: the lap count ends
        // nothing (a point-to-point route keeps its one run).
        if (!progressLines_[0].pointToPoint()) {
            laps_ = 9999;
            finish_ = progressLines_[0].lapLength() * float(laps_);
        }
    }
    const ShowOff* showOff() const { return showOffMinutes_ > 0.0f ? &showOff_ : nullptr; }
    // The car multiplier set for it (the run itself takes it at the go).
    float showOffMultiplier() const { return showOffMultiplier_; }
    // Its bonus-move zones: the markers' shapes, the moves they ask for.
    struct ShowOffArea {
        MarkerShape area;
        ShowOff::Zone zone;
        core::Vec3 position;  // the zone marker's (cm): where its crowd shouts from
        int crowds = 0;       // its GROUP_CROWD_* markers: one shouting crowd each
    };
    const std::vector<ShowOffArea>& showOffAreas() const { return showOffAreas_; }
    void setShowOffZones(std::vector<ShowOffArea> areas) {
        std::vector<ShowOff::Zone> zones;
        for (const ShowOffArea& a : areas) zones.push_back(a.zone);
        showOff_.setZones(std::move(zones));
        showOffAreas_ = std::move(areas);
    }

    // The challenge races (docs/formats/game-modes.md, "Challenges: TimedLap,
    // PerfectLap, Speed"): TimedLap and PerfectLap fail once the
    // lap time passes `target` seconds, PerfectLap also on a crash; Speed
    // fails unless the car passes `target` mph within 10 s and then stays
    // above it to the end of the lap.
    // FinishSpeed (Engstrom's own, a speed sprint): the car crosses the
    // finish line at `target` mph or more.
    enum class Challenge { None, TimedLap, PerfectLap, Speed, FinishSpeed };
    static constexpr float kSpeedToMph = 2.235f;  // m/s to mph, as the game has it
    void setChallenge(Challenge type, float target) {
        challenge_ = type;
        challengeTarget_ = target;
    }
    // The challenge from an arcade race's Type ("TimedLap"...; None for the rest).
    static Challenge challengeOf(const std::string& raceType);
    Challenge challenge() const { return challenge_; }
    float challengeTarget() const { return challengeTarget_; }
    // Why the player's car finished: 0 it completed the
    // race, 2 out of time, 3 crashed, 4 dropped below the target speed, 5
    // did not reach it in time.
    enum FinishReason { Completed = 0, OutOfTime = 2, Crashed = 3, TooSlow = 4, SpeedNotReached = 5 };
    int finishReason() const { return finishReason_; }
    // (Testing) ends the race now: every car still racing finishes at the
    // time its pace so far would take it over the line, in that order. Not a
    // game rule; the developer tools' quick finish.
    void finishNow();
    // The player's speed over the finish line, mph (0 before it).
    float lineSpeed() const { return lineSpeed_; }
    bool challengeFailed() const { return finishReason_ >= OutOfTime && finishReason_ <= SpeedNotReached; }
    // Speed: whether the car has reached the target speed, and a
    // count that goes up when it does (the HUD's "SPEED ACHIEVED").
    bool speedReached() const { return speedReached_; }

    int carCount() const { return int(cars_.size()); }
    const Car& car(int i) const { return cars_[size_t(i)]; }
    Car& car(int i) { return cars_[size_t(i)]; }
    // The dents car `i` took since the last call (its model draws them).
    std::vector<Dent> takeDents(int i) { return cars_[size_t(i)].damage.takeDents(); }

    // Drawing between steps: the physics steps at a fixed 60 Hz, frames come
    // at the display's pace, so a frame shows the cars `stepBlend` (0..1) of
    // the way from where the last step started to where it ended. The
    // physics and replays do not depend on it.
    float stepBlend() const { return accumulator_ / kStep; }
    core::Mat4 drawnPlacement(int i) const;
    float drawnLift(int car, int wheel) const;
    float drawnSteer(int car, int wheel) const;
    physics::Vehicle& vehicle(int i) { return *cars_[size_t(i)].vehicle; }
    int playerIndex() const;  // player 1's car (-1: none)
    // Player `seat`'s car (-1: none), and how many players race.
    int seatIndex(int seat) const;
    int seats() const;
    // A player's controls after the first's (split screen), for the next
    // steps (player 1's come with update()). Not recorded in a replay.
    void setSeatControls(int seat, const physics::VehicleControls& c) { seatControls_[size_t(seat)] = c; }
    // Every car onto its grid point for the start, as the game places them
    // (docs/formats/game-modes.md, "The grid"): in entry order the player
    // first takes the last point, the last car the first; in a Sprint
    // everyone moves up one point a heat (`heat` from 0), the front car
    // round to the back. Before the race starts (and again on a restart).
    void placeOnGrid(int heat = 0);
    // A career race's grid: car i on point i.
    void setCareerGrid(bool on) { careerGrid_ = on; }
    // A career race: the knocks counted against each crew
    // (docs/formats/career.md, "Respect").
    const std::array<int, 9>& crewContacts() const { return contacts_; }
    // Where each car stands (docs/formats/career.md, "Respect in the race"):
    // its crew, place, whether it has crossed the start, its race distance.
    struct Standing {
        int crew = 0;
        int place = 1;         // 1 = leading
        bool started = false;  // over the start line once
        float distance = 0;    // cm, laps x lap length + round the lap
    };
    std::vector<Standing> standings() const;
    // The standings after the last step before any car finished (the
    // career's gap bonus is judged on them), with the race time then.
    const std::vector<Standing>& standingsBeforeFinish() const { return beforeFinish_; }
    float standingsBeforeFinishTime() const { return beforeFinishTime_; }
    // Car indices by place, first to last.
    std::vector<int> order() const;
    int position(int car) const { return cars_[size_t(car)].place; }  // 1 = leading

    // Puts a car back on the racing line where it is, facing along it: at
    // the first point from there with ground under it (up to 200 m on).
    void recover(int car);
    // The player's reset: done at the start of the next step, where a
    // recording notes it and a replay repeats it.
    // Free roam (docs/port/free-roam.md): no laps and no wrong way; a car is
    // put back on the nearest of these roads, facing the way it was.
    void setRoads(const std::vector<assets::District::RoadPoint>& roads) { roads_ = roads; }
    // Free roam's nitrous: `wait` s after it was last fired the tank fills
    // again, from empty in `fill` s (0: never).
    void setNitrousRefill(float wait, float fill) { nitrousWait_ = wait, nitrousFill_ = fill; }
    void requestRecover(int seat = 0) { recoverRequested_[size_t(seat)] = true; }

    // Records the player's input of every step into `replay` (kept by the
    // caller), or, with play(), takes it from `replay` instead of update()'s
    // controls; past its end the car gets no input. Set before the first update.
    void record(Replay* replay) { recording_ = replay; }
    void play(const Replay* replay) {
        playing_ = replay;
        if (replay && replay->autopilot) autopilot_ = true;
    }
    // Puts the cars where a replay file's keys say instead of driving them
    // (the attract demo; docs/formats/replays.md, "Playing a replay"): each
    // step a car takes its key's pedals, steering, nitro and gear and steps,
    // then moves 70 % of the way to the key's place and turn and takes its
    // wheels' and engine's spin. The cars are the file's, in its order. Set
    // before the first update; `keys` is kept by the caller.
    void playKeys(const ReplayFile* keys) { keys_ = keys; }
    // The time in the replay file: its recording starts 4.005 s before the go.
    float keyTime() const { return clock_ + kKeysBeforeGo; }
    static constexpr float kKeysBeforeGo = 4.005f;
    // Whether the replay's input ran out at least `after` seconds ago.
    bool replayEnded(float after = 0) const {
        return playing_ && stepIndex_ >= playing_->steps.size() + size_t(after / kStep);
    }
    size_t steps() const { return stepIndex_; }

    // How car `index` sees the others, in the game's order:
    // the AI's traffic and the HUD's "behind you" triangles.
    std::vector<AiDriver::Neighbour> neighbours(int index) const;

private:
    void step();
    void slipstreams();  // every car's drag factor behind the others, for this step
    void places();       // every racing car's place, after the step
    void playerStep();   // the player's input for this step: live, recorded or replayed

    RouteLine line_;
    ProgressLine progressLines_[3];  // FAST, ATTACK, CENTRE, as the race code numbers them
    std::vector<Bend> bends_;        // of FAST, for the curve arrow
    // Each split's last stamp: the race time and the car
    // (-1 none) that went through it, the player's car or a car ahead of it.
    struct SplitStamp {
        float time = 0;
        int car = -1;
    };
    SplitStamp splitStamps_[RaceProgress::kSplits];
    void stampSplit(int car);
    void padStep(Car& car, bool human);
    void knock(Car& car, bool human, bool contactTick);  // the damage of this step's knock
    void placeAt(Car& car, size_t point);                // on grid point `point` (or queued behind)
    std::array<CornerWarning, kSeats> cornerWarning_;
    std::array<float, kSeats> advisorySpeed_{500.0f, 500.0f};
    bool sprint_ = false;
    bool wet_ = false;
    bool extremeNitro_ = false;
    bool testDrive_ = false;
    std::vector<assets::District::RoadPoint> roads_;  // free roam's; none: a race
    float nitrousWait_ = 0, nitrousFill_ = 0;         // setNitrousRefill
    float nitrousRest_ = 0;                           // s since the player last fired it
    void refillNitrous(physics::Vehicle& vehicle, bool firing);
    bool recoverOnRoad(Car& car);
    Challenge challenge_ = Challenge::None;
    float showOffMinutes_ = 0, showOffMultiplier_ = 1;
    ShowOff showOff_;
    std::vector<ShowOffArea> showOffAreas_;
    void showOffStep(Car& car, const physics::VehicleControls& c);
    float challengeTarget_ = 0;
    int finishReason_ = Completed;
    float lineSpeed_ = 0;
    bool speedReached_ = false;
    void challengeStep(Car& car);          // a challenge's end rules, the player's car
    void eliminate();                      // the elimination's rule, after the places
    void finishCar(Car& car, int reason);  // ends the car's race
    float resetCooldown_ = 0;
    float aiLevel_ = 0;
    float aiLevelThrottle_ = 0.25f;
    RivalTuning rivals_;
    bool careerGrid_ = false;
    std::array<int, 9> contacts_{};
    std::vector<Standing> beforeFinish_;
    float beforeFinishTime_ = 0;
    bool autoGears_ = true, hardAi_ = false;
    std::array<bool, kSeats> seatAutoGears_{true, true};  // seat 0 uses autoGears_
    std::vector<assets::GridPoint> grid_;
    const physics::CollisionMesh* ground_;
    int laps_;
    float finish_ = 0;  // race distance along the line, cm
    bool elimination_ = false;
    float eliminationSeconds_ = 0;
    int outs_ = 0, lastOut_ = -1;
    int finishers_ = 0;
    bool autopilot_ = false;
    float autopilotNitroFrom_ = -1.0f;  // m
    float fastestLap_ = 0;              // the race's fastest lap by any car, 0 if none
    // The lead tracker: the car in first place being timed, how long it has
    // still to hold it, whether it is being timed, the pause between
    // announcements.
    int leading_ = -1, leader_ = -1, leadChanges_ = 0;
    int wipedOut_ = -1, wipeOuts_ = 0;
    float leadHold_ = 0, leadPause_ = 0;
    bool leadTiming_ = false;
    void trackLeader();
    bool carsCollide_ = true;
    std::vector<Car> cars_;
    Phase phase_ = Phase::Countdown;
    float clock_;  // race time; negative during the countdown
    std::array<PadRumbleRules, kSeats> padRules_;
    std::array<PadRumble, kSeats> padRumble_;
    float accumulator_ = 0;
    physics::VehicleControls playerControls_;
    std::array<physics::VehicleControls, kSeats> seatControls_{};  // seat 0's: playerControls_
    std::array<bool, kSeats> recoverRequested_{};
    void seatSteps();        // the other players' gearbox and resets for the step
    bool launched_ = false;  // first gear went in at the start
    // The race's ticks so far. The game runs its body contacts (knocks,
    // crash and scrape sounds, the AI's head-on count) on every other tick,
    // the first, third, ... (docs/formats/damage.md, "Knocks").
    long ticks_ = 0;
    bool contactTick() const { return ticks_ % 2 == 1; }
    Replay* recording_ = nullptr;
    const ReplayFile* keys_ = nullptr;
    const Replay* playing_ = nullptr;
    size_t stepIndex_ = 0;
};

} // namespace game
