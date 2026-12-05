#pragma once

// How the game follows a car round a race: which racing-line
// point it is heading for, its laps, its distance round the lap and the
// race, going the wrong way, and when it finishes. Measured against the
// file's own spline points (not a smoothed curve), each with the plane a
// car crosses to pass it. Decoding: docs/formats/game-modes.md, "Race
// progress". Units: centimetres, track space.

#include "assets/track/route_spline.h"
#include "core/math.h"

#include <vector>

namespace game {

// A racing line's points as the race code sees them.
class ProgressLine {
public:
    struct Point {
        core::Vec3 position;
        core::Vec3 direction;  // unit, from the previous point (point 0: from the last)
        float length = 0;      // from the previous point
        float distance = 0;    // round the lap to here (0 at point 0)
    };

    ProgressLine() = default;
    // `finish`: a point-to-point race's finish point (ROUTETYPE POINT2POINT),
    // or -1 for a race of laps round the loop.
    ProgressLine(const std::vector<assets::SplinePoint>& points, int finish);

    bool empty() const { return points_.empty(); }
    const std::vector<Point>& points() const { return points_; }
    float lapLength() const { return lapLength_; }  // the whole loop
    bool pointToPoint() const { return finish_ >= 0; }
    int finish() const { return finish_; }

    // The line as the AI drives it: a Catmull-Rom curve through the points
    // (docs/formats/opponents.md, "The racing line as a curve"). The step
    // from point `i` to `i + 1` at `t`
    // (0..1), using points i - 1 .. i + 2 (indices wrap): x and z on the
    // curve, y straight between the two points; the direction is horizontal.
    core::Vec3 curvePoint(int i, float t) const;
    core::Vec3 curveDirection(int i, float t) const;  // unit
    int wrap(int i) const;                            // a point index, round the loop

private:
    std::vector<Point> points_;
    float lapLength_ = 0;
    int finish_ = -1;
};

// A bend of the racing line, for the driving aids' curve arrow (found when
// the route loads; docs/formats/race-hud.md, "Driving aids"): `start` its
// first point, `mid` the point halfway to the one that ended it, `type`
// 1..3 turning right (green, yellow, red: over 0.4, 1.1, 2.25 rad in all)
// and 4..6 the same turning left, `distance` the start's lap distance (cm).
struct Bend {
    int start = 0, mid = 0, type = 0;
    float distance = 0;
};
// The bends of `line`: points turning more than 0.1 rad from the one before
// (in 3D) the same way, over at most 150 m; a turn the other way or a
// straighter point ends one.
std::vector<Bend> findBends(const ProgressLine& line);

// The curve arrow's hint for the player's car (at the end of the game's
// progress update): the bend's type from 2.5 s before its first point (at
// the car's forward speed) until the car heads past its middle point.
class CornerWarning {
public:
    // `next`, `lapDistance`: the car's RaceProgress; `speed` its forward
    // speed (m/s).
    void update(const std::vector<Bend>& bends, const ProgressLine& line, int next, float lapDistance, float speed);
    int type() const { return type_; }  // 0: no warning

private:
    int bend_ = 0;  // the bend coming up
    int type_ = 0;
};

class RaceProgress {
public:
    // One update with the car at `position`; `raceLaps` is the race's lap
    // count (1 for a point-to-point race). `clock`: the seconds the race clock
    // runs this update (0 before the start); the race and lap times run until
    // the car finishes, counted before the car's place is measured. Returns
    // true on the update the car finishes.
    bool update(const ProgressLine& line, core::Vec3 position, int raceLaps, float clock = 0.0f);
    // The same, the planes on the line the car drives (`driven`, FAST or
    // ATTACK, as the AI chose) and the distances on FAST (`line`), as the game.
    bool update(const ProgressLine& line, const ProgressLine& driven, core::Vec3 position, int raceLaps,
                float clock = 0.0f);

    int next() const { return next_; }  // the point the car is heading for
    int laps() const { return laps_; }  // 1 from the first crossing of the start
    int lapsDone() const { return laps_ > 1 ? laps_ - 1 : 0; }
    bool finished() const { return finished_; }
    // Going the wrong way (the HUD's WRONG WAY): facing away from the line
    // for over 1.5 s (watchHeading). backwards(): the lap distance went down
    // since the last update (the game's other flag, not the HUD's).
    bool wrongWay() const { return wrongWay_; }
    bool backwards() const { return backwards_; }
    // Once a step after the start (the game's Tick: not on the grid, where
    // the flag stays as it was): `facingAway` (the car's heading against
    // the line's direction ahead, as the AI steers by: dot below 0.3) held
    // over 1.5 s sets wrongWay(); facing along clears it at once.
    void watchHeading(bool facingAway, float seconds);
    float lapDistance() const { return lapDistance_; }  // round the current lap
    // How far towards the next point (0..1): the AI's
    // place on the curve between next() - 1 and next().
    float along() const { return along_; }
    float raceDistance() const { return raceDistance_; }  // laps x lap length + lap distance: what places cars
    // From the start line (negative on the grid behind it), for reports.
    float distanceFromStart() const { return raceDistance_ - lapLength_; }

    float raceTime() const { return raceTime_; }  // since the start
    // Ends the car's race at `raceTime` (a test's early finish: RaceSession::finishNow).
    void finishAt(float raceTime) {
        finished_ = true;
        raceTime_ = raceTime;
    }
    float lapTime() const { return lapTime_; }  // this lap; lap 1 includes the run-up from the grid
    float lastLap() const { return lastLap_; }  // the last lap completed, 0 if none (kept for the HUD)
    float bestLap() const { return bestLap_; }  // 0 if none
    // The last lap completed was a new best for this car: faster
    // than its best, or its first.
    bool lastLapBest() const { return lastLapBest_; }

    // Splits: five per lap, at the FAST line's points 0, n/5, 2n/5, 3n/5
    // and 4n/5 (set when the route loads); the start line is the
    // first. A lap counts for timing only once the car has been through all
    // five (or on a point-to-point route).
    static constexpr int kSplits = 5;
    // The split the last update went through (0..4), or -1.
    int passedSplit() const { return passedSplit_; }
    // This update went through a split after the start or
    // completed a timed lap: the HUD shows the delta then.
    bool splitShown() const { return splitPassed_ || lapTimed_; }
    bool lapTimed() const { return lapTimed_; }
    // The lap time against the best at that split, or the lap against the
    // best lap; 0 the first time.
    float splitDelta() const { return splitDelta_; }

private:
    int next_ = 0;
    int laps_ = 0;
    int counted_ = 0;  // laps counted for timing
    bool finished_ = false;
    bool wrongWay_ = false, backwards_ = false;
    float facingAwayTime_ = 0;
    float lapDistance_ = 0, previousLapDistance_ = 0, raceDistance_ = 0, lapLength_ = 0, along_ = 0;
    float raceTime_ = 0, lapTime_ = 0, lastLap_ = 0, bestLap_ = 0;
    int split_ = 0;  // the next split
    int passedSplit_ = -1;
    bool splitPassed_ = false, lapTimed_ = false, lastLapBest_ = false;
    float splitBest_[kSplits] = {};  // the best lap time at each split
    float splitDelta_ = 0;
};

} // namespace game
