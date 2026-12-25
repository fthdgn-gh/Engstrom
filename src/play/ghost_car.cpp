#include "play/ghost_car.h"

#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cmath>
#include <exception>

namespace play {

namespace {

// The ghost fades out as the player's car drives into it, so it never hides
// the car or the road ahead (cm between the two).
constexpr float kGone = 250.0f, kFull = 900.0f;
constexpr float kWheelRadius = 31.0f;  // cm, about every car's: only how fast its wheels turn
constexpr float kTwoPi = 6.2831853f;

core::Vec3 positionOf(const core::Mat4& m) {
    return {m.m[3], m.m[7], m.m[11]};
}

} // namespace

GhostCar::GhostCar(gfx::Device& device, const std::string& gameDir, const std::string& car, const assets::CarLook* look,
                   const game::GhostSettings& settings, Store store)
    : device_(device), gameDir_(gameDir), car_(core::toLower(car)), settings_(settings), store_(std::move(store)) {
    if (look) look_ = *look;
    run_.car = car_;
    try {
        if (const auto file = store_.read ? store_.read() : std::nullopt) best_ = game::GhostRun::read(*file);
    } catch (const std::exception& e) {
        core::logWarning(e.what());
    }
    if (best_ && best_->car != car_) best_.reset();  // the race's car has changed since
    core::logInfo(best_ ? "ghost: the best run, " + std::to_string(best_->seconds()) + " s" : "ghost: none yet");
    makeModel();
}

GhostCar::~GhostCar() {
    if (tint_) device_.destroyTexture(tint_);
}

void GhostCar::makeModel() {
    if (!best_ || model_) return;
    try {
        model_ = std::make_unique<scene::CarModel>(device_, gameDir_, car_, nullptr, look_ ? &*look_ : nullptr);
    } catch (const std::exception& e) {
        core::logWarning(std::string("ghost: ") + e.what());
        return;
    }
    uint8_t pixel[4] = {0, 0, 0, 0};  // alpha 0: the glass's own opacity (gfx::Shading::Glass)
    for (int i = 0; i < 3; ++i) pixel[i] = uint8_t(std::lround(settings_.colour[i] * 255.0f));
    tint_ = device_.createTexture(gfx::TextureFormat::RGBA8, {{1, 1, pixel, sizeof pixel}});
}

void GhostCar::restart() {
    run_ = {};
    run_.car = car_;
    finished_ = false;
    last_.reset();
    if (next_) best_ = std::move(next_);
    next_.reset();
    makeModel();  // (the run just driven may be the first kept)
}

void GhostCar::update(const game::RaceSession& session, float seconds) {
    const int player = session.playerIndex();
    if (player < 0) return;
    const auto& car = session.car(player);
    const bool racing = session.phase() != game::RaceSession::Phase::Countdown;
    if (racing && !finished_) {
        run_.sample(session.raceTime(), car.vehicle->placement(), car.vehicle->wheelInfo(0).steer);
        if (car.finished) finish(session);
    }
    opacity_ = 0;
    if (!best_ || !model_) return;
    // The cars are drawn between the last step and the one before
    // (RaceSession::drawnPlacement): so is the ghost.
    const float time = racing ? session.raceTime() - (1.0f - session.stepBlend()) * game::RaceSession::kStep : 0.0f;
    const auto ghost = best_->at(time);
    if (!ghost) return;
    const core::Vec3 at = positionOf(ghost->placement);
    const core::Vec3 apart = at - positionOf(session.drawnPlacement(player));
    opacity_ =
        settings_.opacity * std::clamp((std::sqrt(core::dot(apart, apart)) - kGone) / (kFull - kGone), 0.0f, 1.0f);
    if (last_ && seconds > 0.0f) {
        const core::Mat4& m = ghost->placement;
        const float ahead = core::dot(at - *last_, core::Vec3{m.m[2], m.m[6], m.m[10]});
        roll_ = std::remainder(roll_ + ahead / kWheelRadius, kTwoPi);
    }
    last_ = at;
    model_->setPlacement(ghost->placement);
    for (int w = 0; w < 4; ++w) model_->setWheelPose(w, 0.0f, w < 2 ? ghost->steer : 0.0f, roll_);
}

void GhostCar::finish(const game::RaceSession& session) {
    using Session = game::RaceSession;
    finished_ = true;
    const auto& car = session.car(session.playerIndex());
    const bool speed = session.challenge() == Session::Challenge::FinishSpeed;
    switch (session.finishReason()) {
        case Session::Completed:
        case Session::SpeedNotReached:  // (a speed sprint's: over the line, too slowly)
            run_.completed = true;
            run_.score = speed ? session.lineSpeed() : -car.finishTime;
            break;
        case Session::OutOfTime:
            run_.score = car.race.raceDistance();
            break;
        default:  // crashed: no run to race
            return;
    }
    if (best_ && !run_.beats(*best_)) return;
    const bool kept = store_.write && store_.write(run_.write());
    core::logInfo("ghost: a new best run, " + std::to_string(run_.seconds()) + " s" + (kept ? "" : " (not saved)"));
    // Raced from the next start: this race's ghost drives on to its finish.
    next_ = run_;
}

void GhostCar::draw(gfx::Device& device, const core::Vec3& eye, float detail) {
    if (!model_ || opacity_ <= 0.0f) return;
    model_->setDetailView(eye, detail);
    model_->drawGhost(device, tint_, settings_.colour, opacity_);
}

} // namespace play
