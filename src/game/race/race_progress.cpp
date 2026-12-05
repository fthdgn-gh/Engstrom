#include "game/race/race_progress.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace game {

namespace {

constexpr float kBendPoint = 0.1f;                    // rad between point directions
constexpr float kBendLength = 15000.0f;               // cm a bend may run
constexpr float kBendTypes[3] = {0.4f, 1.1f, 2.25f};  // rad in all
constexpr float kWarningTime = 2.5f;                  // s before the bend

} // namespace

std::vector<Bend> findBends(const ProgressLine& line) {
    std::vector<Bend> out;
    const auto& points = line.points();
    bool open = false;
    int start = 0, side = 0;
    float sum = 0, length = 0;
    const auto close = [&](int end) {
        if (open && sum > kBendTypes[0]) {
            Bend b;
            b.start = start;
            b.mid = start + (end - start) / 2;
            const int size = sum > kBendTypes[2] ? 3 : sum > kBendTypes[1] ? 2 : 1;
            b.type = side ? size + 3 : size;  // 1..3 right, 4..6 left
            b.distance = points[size_t(start)].distance;
            out.push_back(b);
        }
        open = false;
        sum = length = 0;
    };
    for (size_t i = 0; i < points.size(); ++i) {
        const core::Vec3 t = points[i].direction;
        const core::Vec3 p = i > 0 ? points[i - 1].direction : t;  // point 0 against itself
        const float a = std::acos(std::clamp(core::dot(p, t), -1.0f, 1.0f));
        const int c = p.z * t.x - t.z * p.x < 0.0f ? 1 : 0;
        if (a > kBendPoint && length < kBendLength) {
            if (!open) {
                open = true;
                start = int(i);
                side = c;
                sum = a;
                length = points[i].length;
            } else if (c == side) {
                sum += a;
                length += points[i].length;
            } else {
                close(int(i));  // turning the other way: this point is not used
            }
        } else {
            close(int(i));
        }
    }
    close(int(points.size()));
    return out;
}

void CornerWarning::update(const std::vector<Bend>& bends, const ProgressLine& line, int next, float lapDistance,
                           float speed) {
    type_ = 0;
    if (bends.empty()) return;
    bend_ = std::clamp(bend_, 0, int(bends.size()) - 1);
    const Bend& b = bends[size_t(bend_)];
    // How far to its start: round the lap for the first bend once past it.
    const float distance =
        bend_ == 0 && b.start < next ? line.lapLength() - lapDistance + b.distance : b.distance - lapDistance;
    if (distance > 0.0f) {
        const float t = distance / (speed * 100.0f);
        if (t > 0.0f && t < kWarningTime) type_ = b.type;
    }
    if (next > b.mid) bend_ = (bend_ + 1) % int(bends.size());
    if (b.start < next && next < b.mid) type_ = b.type;
    if (bend_ - 1 >= 0 && next < bends[size_t(bend_ - 1)].start) --bend_;  // driving backwards
}

ProgressLine::ProgressLine(const std::vector<assets::SplinePoint>& points, int finish) : finish_(finish) {
    const size_t n = points.size();
    points_.resize(n);
    for (size_t i = 0; i < n; ++i) {
        const auto& p = points[i].position;
        points_[i].position = {p[0], p[1], p[2]};
    }
    // Each point's direction and length from the one before it
    // (point 0's from the last), the distance round the lap, and the loop.
    for (size_t i = 0; i < n; ++i) {
        Point& p = points_[i];
        const Point& before = points_[i == 0 ? n - 1 : i - 1];
        const core::Vec3 d = p.position - before.position;
        p.length = std::sqrt(core::dot(d, d));
        p.direction = d * (1.0f / (p.length + std::numeric_limits<float>::epsilon()));
        p.distance = i == 0 ? 0.0f : points_[i - 1].distance + p.length;
    }
    if (n > 0) lapLength_ = points_[n - 1].distance + points_[0].length;
    if (finish_ >= int(n)) finish_ = -1;
}

int ProgressLine::wrap(int i) const {
    const int n = int(points_.size());
    return n > 0 ? ((i % n) + n) % n : 0;
}

core::Vec3 ProgressLine::curvePoint(int i, float t) const {
    if (points_.empty()) return {};
    const core::Vec3 &p0 = points_[size_t(wrap(i - 1))].position, &p1 = points_[size_t(wrap(i))].position,
                     &p2 = points_[size_t(wrap(i + 1))].position, &p3 = points_[size_t(wrap(i + 2))].position;
    // P1 + t(0.5(P2 - P0) + t((P0 - 2.5 P1 + 2 P2 - 0.5 P3) + t(1.5 P1 - 1.5 P2 + 0.5 P3 - 0.5 P0)))
    const auto axis = [t](float a, float b, float c, float d) {
        return b + t * (0.5f * (c - a) +
                        t * ((a - 2.5f * b + 2.0f * c - 0.5f * d) + t * (1.5f * b - 1.5f * c + 0.5f * d - 0.5f * a)));
    };
    return {axis(p0.x, p1.x, p2.x, p3.x), p1.y + (p2.y - p1.y) * t, axis(p0.z, p1.z, p2.z, p3.z)};
}

core::Vec3 ProgressLine::curveDirection(int i, float t) const {
    if (points_.empty()) return {0, 0, 1};
    const core::Vec3 &p0 = points_[size_t(wrap(i - 1))].position, &p1 = points_[size_t(wrap(i))].position,
                     &p2 = points_[size_t(wrap(i + 1))].position, &p3 = points_[size_t(wrap(i + 2))].position;
    const auto slope = [t](float a, float b, float c, float d) {
        return 0.5f * (c - a) + 2.0f * t * (a - 2.5f * b + 2.0f * c - 0.5f * d) +
               3.0f * t * t * (1.5f * b - 1.5f * c + 0.5f * d - 0.5f * a);
    };
    return core::normalize({slope(p0.x, p1.x, p2.x, p3.x), 0.0f, slope(p0.z, p1.z, p2.z, p3.z)});
}

bool RaceProgress::update(const ProgressLine& line, core::Vec3 p, int raceLaps, float clock) {
    return update(line, line, p, raceLaps, clock);
}

bool RaceProgress::update(const ProgressLine& line, const ProgressLine& driven, core::Vec3 p, int raceLaps,
                          float clock) {
    if (!finished_) {
        raceTime_ += clock;
        lapTime_ += clock;
    }
    // Every route's lines have the same number of points; the planes come
    // from the line driven, the distances from `line`.
    const std::vector<ProgressLine::Point>& points =
        driven.points().size() == line.points().size() ? driven.points() : line.points();
    const std::vector<ProgressLine::Point>& measured = line.points();
    const int n = int(points.size());
    if (n < 2) return false;
    const auto before = [n](int i) { return i > 0 ? i - 1 : n - 1; };
    const auto ahead = [&p](const ProgressLine::Point& q) {  // > 0 past its plane (in plan view)
        return (p.x - q.position.x) * q.direction.x + (p.z - q.position.z) * q.direction.z;
    };

    // Back over the previous point's plane, and nearer to it (in plan view)
    // than to the next one: heading for it again. Not back past a
    // point-to-point race's start.
    if (!(line.pointToPoint() && next_ == 0)) {
        const int previous = before(next_);
        const ProgressLine::Point& q = points[size_t(previous)];
        if (ahead(q) < 0.0f) {
            const float dx = p.x - q.position.x, dz = p.z - q.position.z;
            const core::Vec3 toNext = p - points[size_t(next_)].position;
            if (std::sqrt(dx * dx + dz * dz) < std::sqrt(core::dot(toNext, toNext))) {
                next_ = previous;
                if (next_ == 0 && laps_ > 0 && counted_ == laps_) --laps_;  // back over the start
            }
        }
    }

    // How far along the segment to the next point; past its plane, the
    // point after it. One point per update.
    bool finishedNow = false;
    passedSplit_ = -1;
    splitPassed_ = lapTimed_ = false;
    const ProgressLine::Point& target = points[size_t(next_)];
    const float d = ahead(target);
    float along = 1.0f - std::clamp(-d / target.length, 0.0f, 1.0f);
    if (d > 0.0f) {
        next_ = (next_ + 1) % n;
        along = 0.0f;
        // Through the next split: its point reached, not yet the one after.
        const auto splitPoint = [&](int k) { return k * (int(measured.size()) / kSplits); };
        if (split_ < kSplits && splitPoint(split_) <= next_ &&
            (split_ == kSplits - 1 || next_ < splitPoint(split_ + 1))) {
            passedSplit_ = split_;
            if (split_ != 0) {
                splitPassed_ = true;
                float& best = splitBest_[split_];
                if (best == 0.0f) {
                    best = lapTime_;
                    splitDelta_ = 0.0f;
                } else {
                    splitDelta_ = lapTime_ - best;
                    best = std::min(best, lapTime_);
                }
            }
            ++split_;
        }
        // Into point 1 (over the start), or past a point-to-point finish: a lap.
        if (next_ == 1 || (line.pointToPoint() && next_ == line.finish() + 1)) {
            // The lap against the best lap (none on the first crossing).
            splitDelta_ = laps_ == 0 || bestLap_ == 0.0f ? 0.0f : lapTime_ - bestLap_;
            ++laps_;
            previousLapDistance_ = 0.0f;
            // Timed only once through the lap's five splits (a car that cut
            // across or turned back keeps its lap time running).
            if (line.pointToPoint() || split_ >= kSplits || counted_ == 0) {
                counted_ = laps_;
                if (laps_ > 1) {  // a lap done: the first crossing only starts lap 1
                    lapTimed_ = true;
                    lastLap_ = lapTime_;
                    lastLapBest_ = !finished_ && (bestLap_ == 0.0f || lapTime_ < bestLap_);
                    if (lastLapBest_) bestLap_ = lapTime_;
                    if (laps_ - 1 < raceLaps) lapTime_ = 0.0f;  // the final lap's time stays
                }
                split_ = 1;  // the start line was the first
            }
            if (laps_ - 1 == raceLaps && !finished_) {
                finished_ = true;
                finishedNow = true;  // the race is over for this car
            }
        }
    }

    along_ = along;
    lapDistance_ = measured[size_t(next_)].length * along + measured[size_t(before(next_))].distance;
    backwards_ = lapDistance_ < previousLapDistance_;
    previousLapDistance_ = lapDistance_;
    lapLength_ = line.lapLength();
    raceDistance_ = laps_ > 0 ? float(laps_) * line.lapLength() + lapDistance_ : lapDistance_;
    return finishedNow;
}

void RaceProgress::watchHeading(bool facingAway, float seconds) {
    constexpr float kWrongWayTime = 1.5f;  // s facing away before it counts
    if (!facingAway) {
        facingAwayTime_ = 0.0f;
        wrongWay_ = false;
        return;
    }
    facingAwayTime_ += seconds;
    if (facingAwayTime_ > kWrongWayTime) wrongWay_ = true;
}

} // namespace game
