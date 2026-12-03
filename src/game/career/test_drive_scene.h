#pragma once

// The test drive's cut scene (docs/formats/career.md, "Test drive"): three
// camera shots outside the Super Speedway's garage while the career's cars
// roll out of it, each car on a pedal script of its own; then the drive.
// Its rules, on the game's 1/60 s frames:
// - The shots: 5 s from (-3800, 150, 3000) cm moving +x at 450 cm/s, looking
//   at the origin; 5 s from (600, 70, 250) moving -x at 25 cm/s, looking at
//   (0, 50, 100); 8 s from (250, 75, 700) moving +z at 150 cm/s, looking at
//   the origin. A shot ends once its timer drops below 0. Over its last
//   second the screen darkens (the black fade at 1 - the time left); the
//   fade otherwise clears by the time passed, so each shot comes in from
//   black over a second. The third starts black. After it, the drive.
// - The cars, each from its timer (the car's place + 7 s): brake held;
//   brake and full throttle in neutral (1 s); brake (1 s); no pedals, rolled
//   out by setting their speed ahead, growing by 1 m/s a second (0.4 s);
//   throttle the timer squared, still rolled (0.2 s); automatic, throttle
//   0.25 (1 s); 0.16 (0.5 s); then full throttle, straight on.
// - The physics: each frame, for each car in turn its pedals are set and
//   then every car is stepped by 0.0125 s (the game's frame time, kept
//   within 0.016..0.02 s, x 0.75), so with n cars each moves n steps a
//   frame. A car moves on to its next state once its timer drops below 0.
// - SELECT in the first two shots ends the shot and moves every car on to
//   its next pedal state; in the third, the drive starts at once.

#include "core/math.h"
#include "game/race/race_car.h"
#include "physics/collision_mesh.h"
#include "physics/vehicle.h"

#include <memory>
#include <vector>

namespace game::career {

class TestDriveScene {
public:
    // The cars, in the order they stand: at most four (the game has room
    // for four, and its list is not capped: docs/formats/career.md, "Test
    // drive").
    explicit TestDriveScene(const std::vector<const RaceCar*>& cars);
    ~TestDriveScene();
    TestDriveScene(const TestDriveScene&) = delete;
    TestDriveScene& operator=(const TestDriveScene&) = delete;

    // Time passes; it runs a frame each 1/60 s.
    void step(float seconds);
    // SELECT (CONTINUE).
    void select();
    // The shots are over: the drive is due.
    bool done() const { return shot_ >= 4; }

    int shot() const { return shot_; }  // 1..3, 4 when over
    core::Vec3 eye() const { return eye_; }
    core::Vec3 lookAt() const { return look_; }
    // The black over the screen as the frame is drawn, 0..1.
    float fade() const { return shown_; }
    // The first car's engine level: 1, then 0.3 once it drives off.
    float engineLevel() const;

    int carCount() const { return int(cars_.size()); }
    const physics::Vehicle& vehicle(int i) const { return *cars_[size_t(i)].vehicle; }

private:
    struct Car {
        std::unique_ptr<physics::Vehicle> vehicle;
        physics::VehicleControls controls;
        int state = 0;
        float timer = 0;  // the state's time left
        float ramp = 0;   // the roll-out speed, m/s
    };
    void frame();
    void drive(Car& car, float dt);
    void camera(float dt);

    physics::CollisionMesh ground_;
    std::vector<Car> cars_;
    int shot_ = 0;
    float shotTimer_ = 0;
    core::Vec3 eye_{1800, 75, 2000}, look_{0, 0, 0};
    float fade_ = 1, shown_ = 1;  // the screen starts black
    float pending_ = 0;
};

} // namespace game::career
