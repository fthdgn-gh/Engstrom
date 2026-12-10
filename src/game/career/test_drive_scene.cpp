#include "game/career/test_drive_scene.h"

#include <algorithm>
#include <array>

namespace game::career {

namespace {

constexpr float kFrame = 1.0f / 60.0f;
// The physics' step: the frame time kept within 0.016..0.02 s, x 0.75.
constexpr float kPhysicsStep = std::clamp(kFrame, 0.016f, 0.02f) * 0.75f;
constexpr int kNeutral = 1;  // the gear index: R 0, N 1, first 2

// The cars' places (cm), by their order.
const std::array<core::Vec3, 4> kPlaces{{{0, 1, 400}, {825, 1, 400}, {825, 1, -200}, {0, 1, -200}}};

// The pedal states' lengths, as each is entered (state 1 on); from state 8
// on a car stays at full throttle.
float stateLength(int state) {
    static const float lengths[] = {1.0f, 1.0f, 0.4f, 0.2f, 1.0f, 0.5f, 10.0f};
    return state >= 1 && state <= 7 ? lengths[state - 1] : 0.0f;
}

} // namespace

TestDriveScene::TestDriveScene(const std::vector<const RaceCar*>& cars) : ground_(physics::flatGround()) {
    for (size_t i = 0; i < cars.size(); ++i) {
        Car c;
        c.vehicle = std::make_unique<physics::Vehicle>(cars[i]->dynamics, cars[i]->upgrades, cars[i]->shapes);
        core::Vec3 at = kPlaces[i % kPlaces.size()];
        if (cars.size() < 3) at.z -= 300.0f;
        c.vehicle->place(at, 0.0f);
        c.vehicle->automatic = false;
        c.timer = float(i) + 7.0f;
        cars_.push_back(std::move(c));
    }
}

TestDriveScene::~TestDriveScene() = default;

float TestDriveScene::engineLevel() const {
    return !cars_.empty() && cars_[0].state >= 7 ? 0.3f : 1.0f;
}

void TestDriveScene::step(float seconds) {
    pending_ += seconds;
    while (pending_ >= kFrame) {
        pending_ -= kFrame;
        frame();
    }
}

void TestDriveScene::select() {
    if (shot_ < 3) {
        // The shot ends, and every car moves on a state, at the next frame.
        shotTimer_ = -1.0f;
        for (Car& c : cars_) c.timer = -1.0f;
    } else {
        shot_ = 4;
    }
}

void TestDriveScene::frame() {
    // The cars, each in turn: its pedals, then a step of every car.
    for (Car& car : cars_) {
        drive(car, kFrame);
        for (Car& c : cars_) c.vehicle->step(kPhysicsStep, c.controls, &ground_);
    }
    for (Car& car : cars_) {  // each racer's frame update (its order open)
        car.vehicle->limitTilt();
        car.vehicle->scrape(kFrame);
    }
    camera(kFrame);
    // The frame is drawn under the black fade, which then clears by the time
    // passed.
    shown_ = std::clamp(fade_, 0.0f, 1.0f);
    fade_ = std::clamp(fade_ - kFrame, 0.0f, 1.0f);
}

void TestDriveScene::drive(Car& car, float dt) {
    physics::Vehicle& v = *car.vehicle;
    physics::VehicleControls& c = car.controls;
    switch (car.state) {
        case 0:  // waiting on the brake
            c.brake = 1.0f;
            c.throttle = 0.0f;
            v.automatic = false;
            break;
        case 1:  // revved in neutral
            c.brake = 1.0f;
            c.throttle = 1.0f;
            v.setGear(kNeutral);
            v.automatic = false;
            break;
        case 2:
            c.brake = 1.0f;
            c.throttle = 0.0f;
            v.automatic = false;
            car.ramp = 0.0f;
            break;
        case 3:  // rolled out
            c.handbrake = c.brake = c.throttle = 0.0f;
            v.automatic = false;
            v.setGear(kNeutral);
            v.setLocalVelocity({0.0f, 0.0f, car.ramp});
            car.ramp = std::clamp(car.ramp + dt, 0.0f, 1.0f);
            break;
        case 4:
            c.handbrake = c.brake = 0.0f;
            c.throttle = car.timer >= 1.0f ? 1.0f : car.timer * car.timer;
            v.automatic = false;
            v.setGear(kNeutral);
            v.setLocalVelocity({0.0f, 0.0f, car.ramp});
            break;
        case 5:
            c.brake = 0.0f;
            c.throttle = 0.25f;
            v.automatic = true;
            c.steering = 0.0f;
            break;
        case 6:
            c.brake = 0.0f;
            c.throttle = 0.16f;
            v.automatic = true;
            c.steering = 0.0f;
            break;
        default:  // driven off
            c.brake = 0.0f;
            c.throttle = 1.0f;
            v.automatic = true;
            c.steering = 0.0f;
            break;
    }
    car.timer -= dt;
    if (car.timer < 0.0f) {
        ++car.state;
        if (const float length = stateLength(car.state); length > 0.0f) car.timer = length;
    }
}

void TestDriveScene::camera(float dt) {
    // This shot: the camera moves on; its last second darkens.
    switch (shot_) {
        case 1:
            look_ = {0, 0, 0};
            eye_.x += 450.0f * dt;
            break;
        case 2:
            look_ = {0, 50, 100};
            eye_.x -= 25.0f * dt;
            break;
        case 3:
            look_ = {0, 0, 0};
            eye_.z += 150.0f * dt;
            break;
        case 4:
            fade_ = 1.0f;
            break;
        default:
            break;
    }
    if (shot_ >= 1 && shot_ <= 3 && shotTimer_ < 1.0f) fade_ = 1.0f - shotTimer_;
    if (shot_ >= 4) return;
    // Its time up: the next.
    shotTimer_ -= dt;
    if (shotTimer_ >= 0.0f) return;
    ++shot_;
    switch (shot_) {
        case 1:
            eye_ = {-3800, 150, 3000};
            shotTimer_ = 5.0f;
            break;
        case 2:
            eye_ = {600, 70, 250};
            shotTimer_ = 5.0f;
            break;
        case 3:
            eye_ = {250, 75, 700};
            shotTimer_ = 8.0f;
            fade_ = 1.0f;
            break;
        default:
            break;
    }
}

} // namespace game::career
