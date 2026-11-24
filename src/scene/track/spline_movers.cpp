#include "scene/track/spline_movers.h"

#include "core/text.h"

#include <algorithm>
#include <cmath>

namespace scene {

namespace {

constexpr float kPi = 3.14159265358979f;

core::Vec3 point(const std::array<float, 9>& knot, int which) {
    return {knot[size_t(which * 3)], knot[size_t(which * 3 + 1)], knot[size_t(which * 3 + 2)]};
}

float length(core::Vec3 v) {
    return std::sqrt(core::dot(v, v));
}

// Into [-pi, pi] by whole turns, as the game wraps angles.
float wrapPi(float a) {
    while (a > kPi) a -= 2.0f * kPi;
    while (a < -kPi) a += 2.0f * kPi;
    return a;
}

// The game's rotations (about y, and about the node's local x)
// are the port's with the angle negated.
core::Mat4 gameRotY(float a) {
    return core::Mat4::rotationY(-a);
}
core::Mat4 gameRotX(float a) {
    return core::Mat4::rotationX(-a);
}

} // namespace

SplinePath::SplinePath(const std::vector<std::array<float, 9>>& knots, bool closed)
    : knots_(knots.size()), open_(!closed) {
    // Point, in handle, out handle per knot.
    const auto segment = [&](size_t a, size_t b) {
        segments_.push_back({{point(knots[a], 0), point(knots[a], 2), point(knots[b], 1), point(knots[b], 0)}});
    };
    for (size_t i = 0; i + 1 < knots.size(); ++i) segment(i, i + 1);
    if (closed && knots.size() > 1) segment(knots.size() - 1, 0);
}

core::Vec3 SplinePath::at(float t) const {
    const int n = int(segments_.size());
    if (n == 0) return {};
    int i = int(std::floor(t));
    float u = t - float(i);
    if (open_) {
        if (i < 0) i = 0, u = 0.0f;
        if (i >= n) i = n - 1, u = 1.0f;
    } else {
        i %= n;
        if (i < 0) i = 0;
    }
    const Segment& s = segments_[size_t(i)];
    const float v = 1.0f - u;
    return s.p[0] * (v * v * v) + s.p[1] * (3.0f * v * v * u) + s.p[2] * (3.0f * v * u * u) + s.p[3] * (u * u * u);
}

namespace {

constexpr float kLookAheadTime = 0.6f;          // s of the rider's speed it steers ahead
constexpr float kLookAheadLeast = 0.125f;       // of the chord it began the frame on
constexpr float kLookAheadMost = 50000.0f;      // cm
constexpr float kTurnRate = 18.0f;              // of the heading error a second ...
constexpr float kTurnMost = 6.0f;               // ... at most this many rad/s
constexpr float kHoldHeading = 100.0f;          // cm: nearer the target the heading holds
constexpr float kSlowDown = 2000.0f;            // cm before an open spline's end
constexpr float kDefaultSpeed = 1500.0f;        // cm/s with both speed keys negative
constexpr float kRandomScale = 3.0518509e-05f;  // 1 / 32767
constexpr float kShortest = 1e-3f;              // cm: a chord measured at least this long

// How far ahead along the chords a rider steers: 0.6 s of its speed, kept
// between an eighth of its chord and 500 m. The lower bound is tested
// first, so on a chord over 4 km the eighth wins (docs: as the game does).
float lookAheadDistance(float speed, float chordLength) {
    const float wanted = kLookAheadTime * speed, least = chordLength * kLookAheadLeast;
    if (wanted < least) return least;
    return wanted > kLookAheadMost ? kLookAheadMost : wanted;
}

} // namespace

SplineMover::SplineMover(SplinePath path, const Settings& settings, const std::vector<std::string>& riders,
                         CrtRandom& random)
    : path_(std::move(path)), evenSpacing_(settings.evenSpacing) {
    // The chords between the knots (the curve's points at whole parameters).
    const int n = int(path_.knots());
    chords_.knot.resize(size_t(n));
    chords_.arrival.resize(size_t(n));
    chords_.length.resize(size_t(n));
    chords_.before.resize(size_t(n));
    for (int i = 0; i < n; ++i) chords_.knot[size_t(i)] = path_.at(float(i));
    for (int i = 0; i < n; ++i) {
        const int next = (i + 1) % n;
        const core::Vec3 d = chords_.knot[size_t(next)] - chords_.knot[size_t(i)];
        chords_.length[size_t(i)] = length(d);
        chords_.arrival[size_t(next)] = d * (1.0f / (chords_.length[size_t(i)] + 1.1920929e-7f));
    }
    for (int i = 1; i < n; ++i)
        chords_.before[size_t(i)] = chords_.before[size_t(i - 1)] + chords_.length[size_t(i - 1)];
    for (float l : chords_.length) chords_.total += l;
    if (n < 2) return;  // no curve to ride

    // Each rider's speed: one draw a rider, in file order.
    for (const std::string& name : riders) {
        Rider r;
        r.pitches = core::toLower(name.substr(0, 8)) != "cablecar";
        const float lo = settings.speedMin, hi = settings.speedMax;
        r.speed = kDefaultSpeed;
        if (lo >= 0.0f && hi >= 0.0f) {
            r.speed = lo + (hi - lo) * float(random.next()) * kRandomScale;
        } else if (lo >= 0.0f) {
            r.speed = lo;
        } else if (hi >= 0.0f) {
            r.speed = hi;
        }
        riders_.push_back(r);
    }
    const std::vector<float> starts = startParameters(random);
    for (size_t i = 0; i < riders_.size(); ++i) startAt(riders_[i], starts[i]);
}

std::vector<float> SplineMover::startParameters(CrtRandom& random) const {
    std::vector<float> t(riders_.size(), 0.0f);
    const int n = chords_.count();
    if (!evenSpacing_) {
        // A lone rider starts at knot 0; several each at a random knot.
        if (riders_.size() > 1) {
            for (float& start : t) start = float(random.next() % n);
        }
        return t;
    }
    // EVEN_SPACING: rider j belongs j x spacing along the chords (the
    // closing chord counts, on an open spline too). It starts at the first
    // knot at or past that mark, at least one knot after the rider before,
    // moved on by the stretch between the mark and that knot as a share of
    // the chord just passed: forwards, where the mark lies behind (docs: as
    // the game does).
    const float spacing = chords_.total / float(riders_.size() + 1);
    if (spacing <= 0.0f) return t;
    float reached = 0.0f;  // the chords' length up to knot `knot`
    int knot = 0;
    for (size_t j = 1; j < t.size(); ++j) {
        const float mark = float(j) * spacing;
        float last = 0.0f;
        do {
            last = chords_.length[size_t(std::min(knot, n - 1))];  // past the end: the closing chord again
            reached += last;
            ++knot;
        } while (reached < mark);
        const float past = reached - mark;
        t[j] = float(knot) + (last > 0.0f ? past / last : 0.0f);
    }
    return t;
}

void SplineMover::startAt(Rider& r, float t) const {
    // On the chord the curve parameter lies in, facing along the curve. At
    // load the pitch is applied the other way round from a turn's, and to
    // cable cars too (docs: as the game does); the first turn sets it right.
    const int n = chords_.count();
    r.chord = std::min(int(std::floor(t)), n - 1);
    r.position = path_.at(t);
    const core::Vec3 d = path_.at(t + 0.1f) - r.position;
    r.yaw = std::atan2(d.x, d.z);
    r.pitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
    r.rotation = gameRotY(wrapPi(kPi - r.yaw)) * gameRotX(r.pitch);
}

void SplineMover::followChords(Rider& r) const {
    // How much of its chord is behind it, by its distances to the two ends;
    // it never goes back. It passes the knot ahead on crossing the plane
    // through it normal to the chord arriving there.
    const int n = chords_.count();
    const int ahead = (r.chord + 1) % n;
    const core::Vec3 from = chords_.knot[size_t(r.chord)], to = chords_.knot[size_t(ahead)];
    const float behind = length(r.position - from), left = length(r.position - to);
    const float share = left + behind > 0.0f ? behind / (left + behind) : 0.0f;
    r.share = std::clamp(std::max(r.share, share), 0.0f, 1.0f);
    if (core::dot(r.position - to, chords_.arrival[size_t(ahead)]) <= 0.0f) return;
    r.share = 0.0f;
    if (path_.open() && r.chord == n - 2) {
        r.stopped = true;  // the last knot of an open spline: there for good
    } else {
        r.chord = ahead;
    }
}

float SplineMover::lookAheadParameter(const Rider& r, float frameChordLength) const {
    // The curve parameter `look` cm along the chords from the rider. The
    // rest of its chord is measured with the length of the chord it began
    // the frame on: after passing a knot, the one just finished (docs: as
    // the game does). On an open spline the walk stops at the last knot, and
    // the curve's end is the target.
    const int n = chords_.count();
    const float look = lookAheadDistance(r.speed, frameChordLength);
    float covered = (1.0f - r.share) * frameChordLength;
    float u = 1.0f - (covered - look) / frameChordLength;
    int k = r.chord;
    while (covered < look) {
        if (k == n - 1) {
            if (path_.open()) break;
            k = 0;
        } else {
            ++k;
        }
        const float len = std::max(chords_.length[size_t(k)], kShortest);
        u = (look - covered) / len;
        covered += len;
    }
    return float(k) + u;
}

void SplineMover::turnTowards(Rider& r, core::Vec3 target, float dt) const {
    // Yaw and pitch turn towards the target by 18 x dt x the error, at most
    // 6 rad/s; within a metre of it the heading holds.
    const core::Vec3 d = target - r.position;
    if (length(d) <= kHoldHeading) return;
    const float toYaw = std::atan2(d.x, d.z);
    const float toPitch = std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z));
    const float most = dt * kTurnMost, gain = dt * kTurnRate;
    r.pitch = wrapPi(r.pitch + std::clamp(wrapPi(toPitch - r.pitch) * gain, -most, most));
    r.yaw = wrapPi(r.yaw + std::clamp(wrapPi(toYaw - r.yaw) * gain, -most, most));
    r.rotation = gameRotY(wrapPi(kPi - r.yaw));
    if (r.pitches) r.rotation = r.rotation * gameRotX(wrapPi(-r.pitch));
}

float SplineMover::stepLength(const Rider& r, int frameChord, float dt) const {
    // Speed x dt; over the last 20 m of an open spline it slows to a stop,
    // the distance left measured from the chord it began the frame on.
    float step = dt * r.speed;
    if (path_.open()) {
        const int n = chords_.count();
        const float travelled = chords_.before[size_t(frameChord)] + chords_.length[size_t(frameChord)] * r.share;
        const float left = chords_.before[size_t(n - 1)] - travelled;
        if (left < kSlowDown) step *= left / kSlowDown;
    }
    return step;
}

void SplineMover::update(float dt) {
    for (Rider& r : riders_) {
        if (r.stopped) continue;
        const int frameChord = r.chord;
        const float frameChordLength = std::max(chords_.length[size_t(frameChord)], kShortest);
        followChords(r);
        if (r.stopped) continue;
        turnTowards(r, path_.at(lookAheadParameter(r, frameChordLength)), dt);
        const float step = stepLength(r, frameChord, dt);
        const float cp = std::cos(r.pitch);
        r.position = r.position + core::Vec3{std::sin(r.yaw) * cp, std::sin(r.pitch), std::cos(r.yaw) * cp} * step;
    }
}

core::Mat4 SplineMover::placement(size_t rider) const {
    const Rider& r = riders_[rider];
    core::Mat4 m = r.rotation;
    m.m[3] = r.position.x;
    m.m[7] = r.position.y;
    m.m[11] = r.position.z;
    return m;
}

} // namespace scene
