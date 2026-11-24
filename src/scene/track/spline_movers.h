#pragma once

// The track's moving objects: the blimp, planes, helicopters, trains, cable
// cars and vans that travel along the .dlh spline nodes (every root spline
// not named centre_spline*; each direct child a rider). Positions are in
// the spline node's own frame (its placement carries no rotation).
// Docs: docs/formats/track.md, "Moving objects".

#include "core/math.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace scene {

// The game's rand() (the MSVC runtime's): one sequence for every draw at
// load (riders' speeds and start knots).
class CrtRandom {
public:
    int next() {
        seed_ = seed_ * 0x343fdu + 0x269ec3u;
        return int((seed_ >> 16) & 0x7fff);
    }

private:
    uint32_t seed_ = 1;  // the runtime's default; the game's own seed is not decoded
};

// A spline node's curve: cubic Bézier segments
// from knot i (its point and out handle) to knot i + 1 (its in handle and
// point), one more back to the first if the spline is closed. Parameter t:
// segment floor(t) at u = t - floor(t), uniform within a segment.
class SplinePath {
public:
    // Knots as the .dlh holds them: point, in handle, out handle (x, y, z each).
    SplinePath(const std::vector<std::array<float, 9>>& knots, bool closed);

    core::Vec3 at(float t) const;
    size_t knots() const { return knots_; }
    bool open() const { return open_; }

private:
    struct Segment {
        core::Vec3 p[4];
    };
    std::vector<Segment> segments_;
    size_t knots_ = 0;
    bool open_ = false;
};

// One spline's riders (docs/formats/track.md, "Moving objects"). A rider
// measures how far along the chords between the knots it has come, steers
// for the point on the curve 0.6 s of its speed further along them, and
// moves along its own heading, so it cuts corners a little.
class SplineMover {
public:
    struct Settings {
        float speedMin = 0, speedMax = 0;  // SPEED_MIN, SPEED_MAX (cm/s); a missing key is 0
        bool evenSpacing = false;          // EVEN_SPACING present (its value is not read)
    };

    // `riders` names the spline's children in file order (cablecar* ones
    // never pitch). Draws from `random` as the game does at load: each
    // rider's speed, then (several riders, no EVEN_SPACING) their start knots.
    SplineMover(SplinePath path, const Settings& settings, const std::vector<std::string>& riders, CrtRandom& random);

    // One frame of `dt` seconds.
    void update(float dt);

    size_t riderCount() const { return riders_.size(); }
    // A rider's placement in the spline's frame: rotation (its model's nose
    // is -z) and translation.
    core::Mat4 placement(size_t rider) const;

private:
    // The knots joined by straight chords: chord i runs from knot i to the
    // next, the last one back to knot 0 (on an open spline too).
    struct Chords {
        std::vector<core::Vec3> knot;
        std::vector<core::Vec3> arrival;  // unit: the chord arriving at each knot
        std::vector<float> length;        // of chord i
        std::vector<float> before;        // the chords' lengths before knot i
        float total = 0;                  // every chord, the closing one too
        int count() const { return int(knot.size()); }
    };
    struct Rider {
        int chord = 0;    // the chord it travels
        float share = 0;  // how much of that chord is behind it, 0..1; only grows
        float speed = 0;  // cm/s
        float yaw = 0, pitch = 0;
        bool stopped = false;  // at the end of an open spline, for good
        bool pitches = true;   // false for cable cars
        core::Vec3 position;   // spline frame
        core::Mat4 rotation = core::Mat4::identity();
    };

    std::vector<float> startParameters(CrtRandom& random) const;  // where each rider starts on the curve
    void startAt(Rider& r, float t) const;
    void followChords(Rider& r) const;  // its share of the chord, and passing knots
    float lookAheadParameter(const Rider& r, float frameChordLength) const;
    void turnTowards(Rider& r, core::Vec3 target, float dt) const;
    float stepLength(const Rider& r, int frameChord, float dt) const;

    SplinePath path_;
    Chords chords_;
    bool evenSpacing_ = false;
    std::vector<Rider> riders_;
};

} // namespace scene
