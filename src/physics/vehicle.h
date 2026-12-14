#pragma once

// A car as the game simulates it:
// a rigid body on tyre contacts, wheels with spin, an engine coupled through
// a clutch and gearbox, ABS and traction control (ASR), and a hull that hits
// the ground, walls and other cars. Built from a dynamic_<car>.txt
// (assets::CarDynamics) and the collision meshes it names. The decoding and
// every formula's source are in docs/formats/car-dynamics.md, "Simulation"
// and "Collisions".
//
// Units: metres, kilograms, seconds, radians inside; the track and the
// models are in centimetres, so place() and placement() convert.
// Axes as the game's: x right, y up, z forward (left-handed).

#include "assets/car/car_dynamics.h"
#include "assets/car/collision_shape.h"
#include "core/math.h"
#include "physics/body_collision.h"
#include "physics/collision_mesh.h"
#include "physics/powertrain.h"
#include "physics/tyre.h"

#include <array>
#include <cstdint>
#include <vector>

namespace physics {

// What the driver asks for, after the game's shaping (see shapePedals).
struct VehicleControls {
    float throttle = 0;   // 0..1
    float brake = 0;      // 0..1
    float handbrake = 0;  // 0 or 1
    float steering = 0;   // -1 (left) .. 1, after the steering filter
    bool nitro = false;   // fire the nitro while held, if fitted
};

// The game's pedal shaping: throttle = pedal^2, brake = pedal^3
// (docs/formats/car-dynamics.md, "Driver input").
inline float shapeThrottle(float pedal) {
    return pedal * pedal;
}
inline float shapeBrake(float pedal) {
    return pedal * pedal * pedal;
}

// The game's spin limit (docs/formats/car-dynamics.md, "The state"): the
// angular velocity in world axes within 4 pi rad/s about x and z and 1.5 pi
// about y, the angular momentum made again from it. Both ways go through the
// body inertia (`invInertia`, per axis, 1/(kg m^2)) turned by the orientation
// (w, x, y, z) given, which in a step is the stage evaluated before.
core::Vec3 limitSpin(core::Vec3 angularMomentum, core::Vec3 invInertia, float qw, float qx, float qy, float qz);

// Performance parts (nitros.txt, turbos.txt). How the game maps a mod's
// PHYSICS / DATAVAL values onto these is not decoded yet; 1 = stock.
struct VehicleUpgrades {
    float turbo = 1.0f;        // engine torque factor at full boost
    float nitroTorque = 1.0f;  // engine torque factor while nitro fires
    float nitroAmount = 0.0f;  // tank (the game fills it with 15; burns 2.5 per second)
};

// The collision meshes a car's dynamics name, from its archive
// (cars/<car>.dat). Without a hull the car touches the world with its wheels only.
struct VehicleShapes {
    assets::CollisionShape hull;      // [BeginMeshCollider] File: hits the world and other cars
    assets::CollisionShape collidee;  // [BeginMeshCollidee] File: what other cars' hulls hit
};

class Vehicle {
public:
    static constexpr int kMaxWheels = 8;
    static constexpr int kMaxBodyContacts = 35;  // per kind, as the game caps them

    explicit Vehicle(const assets::CarDynamics& car, const VehicleUpgrades& upgrades = {}, VehicleShapes shapes = {});

    // Puts the model's origin at `originCm` (track space), facing `heading`
    // (0 = +z), at rest in first gear.
    void place(core::Vec3 originCm, float heading);
    // Moves the car by `cm` as it is, keeping its motion (the AI's pull
    // towards its line).
    void moveBy(core::Vec3 cm);
    // A replay's keyframe (docs/formats/replays.md, "Playing a replay"):
    // the centre of gravity moves `weight` of the way to `centreM` (world,
    // m) and the orientation as far towards the quaternion (x, y, z, w);
    // weight 1 snaps. Its motion is kept.
    void pullTo(core::Vec3 centreM, float qx, float qy, float qz, float qw, float weight);
    // And the wheels' spin (rad/s, the first four) and the engine's (rpm).
    void setSpins(const std::array<float, 4>& wheels, float engineRpm);
    // The body as another machine sees it (a LAN race's car state,
    // docs/formats/network.md): the centre of gravity (world, m), the
    // orientation {x, y, z, w}, the velocities in the car's frame (m/s,
    // rad/s). setMotion() puts it so.
    struct Motion {
        core::Vec3 centre, localVelocity, localAngularVelocity;
        std::array<float, 4> orientation{0, 0, 0, 1};
    };
    Motion motion() const;
    void setMotion(const Motion& m);
    std::array<float, 4> wheelSpins() const;  // rad/s, the first four (0 past the wheels)
    // A car's whole driving state at once, as a drive trace gives it (the
    // fidelity check, docs/port/fidelity.md): the body, the wheels' and the
    // engine's spin, the gear without a shift's re-slip and the clutch's
    // engagement (0 open .. 1 locked); the wear's brake and tyre grip
    // (setBrakeMu, setTyreLateralMu) when given (not negative). The
    // automatic's wait starts again.
    struct DriveState {
        Motion motion;
        std::array<float, 4> wheels{};  // rad/s
        float rpm = 0;
        int gear = 2;  // the game's index
        float clutch = 1;
        float brakeMu = -1, tyreLateralMu = -1;
    };
    void setDriveState(const DriveState& s);

    // One game frame (docs/formats/car-dynamics.md, "A frame"): driving aids,
    // gearbox, contacts with `ground` and the `others` (collision impulses,
    // which also push the others), an RK4 step, the clutch.
    void step(float seconds, const VehicleControls& controls, const CollisionMesh* ground,
              const std::vector<Vehicle*>& others = {});

    // Model to track transform (centimetres), for drawing.
    core::Mat4 placement() const;

    // Gears use the game's index: 0 reverse, 1 neutral, 2.. first gear on.
    int gear() const { return gearbox_.gear(); }
    int gearCount() const { return gearbox_.count(); }
    void setGear(int gear);  // a change re-slips the clutch
    bool automatic = true;

    float forwardSpeed() const;        // m/s along the car's nose
    core::Vec3 localVelocity() const;  // m/s in the car's frame (x right, z ahead)
    // Scales the velocity in the car's frame, axis by axis (a finished
    // car's stop: x and z x 0.97 a frame).
    void scaleLocalVelocity(core::Vec3 factors);
    // Sets the velocity in the car's frame (m/s; the test drive's cut scene
    // rolls its cars out so); its turning is kept.
    // The game's tilt limit, once a frame after the step (docs/formats/
    // car-dynamics.md, "Tilt limit"): a roll spring for the next step, and
    // pitch or roll past 60 degrees clamped (the orientation rebuilt in the
    // game's own Euler order, that axis' world angular momentum zeroed).
    void limitTilt();
    // The race's tuning of its own copy of the car (docs/formats/
    // car-dynamics.md, "The race's tuning"): only what the game reads live
    // changes, the LocalGravity of gravity, the tyres and the body contacts'
    // weight share, and the mass gravity and that share take. The springs,
    // the inverse mass and the inertia keep the file's.
    void tuneForRace(float localGravity, float gravityMass) {
        localGravity_ = localGravity;
        gravityMass_ = gravityMass;
    }
    float localGravity() const { return localGravity_; }
    float mass() const { return mass_; }
    // The racer's frame update, after limitTilt: a body touching the track
    // (a contact of the last step with no other car) above 20 m/s loses
    // 30 m/s a second, its direction kept (car-dynamics.md, "Collisions").
    void scrape(float seconds);
    void setLocalVelocity(core::Vec3 velocity);
    // A force and torque from outside the physics (N, N m, in the car's
    // frame) for the next step only: the game's external force and torque,
    // added in every evaluation and cleared after the step.
    void addExternalForce(core::Vec3 force, core::Vec3 torque) {
        externalForce_ = externalForce_ + force;
        externalTorque_ = externalTorque_ + torque;
    }
    float brakePedal() const { return brakePedal_; }  // the last step's brake control, 0..1
    // The engine's torque after its braking, as the last evaluation made it
    // (what the dynamometer reads).
    float engineTorque() const { return engineTorque_; }
    // Held where place() put it (the dynamometer's rollers): the centre of
    // gravity back over its x and z, no turning, upright; its speed kept.
    void holdInPlace();
    float rpm() const;
    // How far the turbo has spooled, 0..1: none without one;
    // from PowerRangeMin it ramps up over the first tenth of the power band,
    // scaled by rpm / PowerRangeMax, then follows rpm / PowerRangeMax to full
    // boost. No lag: it depends on the revs alone. The engine, the boost
    // gauge and the turbo whine all read it.
    float turboSpool() const { return engine_.spool(rpm(), upgrades_.turbo); }
    core::Vec3 velocity() const;  // m/s, track axes
    core::Vec3 centre() const;    // the centre of gravity, cm, track space

    // Scales the air drag: below 1 in another car's slipstream
    // (game::RaceSession works it out each step, as the game does).
    void setSlipstream(float factor) { slipstream_ = factor; }
    float slipstream() const { return slipstream_; }
    // Tyre and brake wear's writes (game::CarWear): every tyre's lateral
    // grip (its combined-slip constant follows), every wheel's BrakeMu.
    void setTyreLateralMu(float mu);
    void setBrakeMu(float mu);
    // What they are now, when every wheel (every tyre) has the same, as
    // after those writes; else -1 (each still the file's own).
    float uniformBrakeMu() const;
    float uniformTyreLateralMu() const;
    float nitroLeft() const { return nitroLeft_; }
    void setNitroLeft(float amount) { nitroLeft_ = amount; }  // ExtremeNitro races keep it full
    core::Vec3 localAngularVelocity() const;                  // rad/s in the car's frame (y: yaw)
    const VehicleUpgrades& upgrades() const { return upgrades_; }
    // The engine's PowerRangeMin / PowerRangeMax (rpm) and the torque
    // curve's last point (rpm): the rev counter's scale and its limiter.
    float powerRangeMin() const { return engine_.powerRangeMin(); }
    float powerRangeMax() const { return engine_.powerRangeMax(); }
    float curveTopRpm() const;
    float maxSteerAngle() const;  // the largest wheel lock (rad)

    struct WheelInfo {
        bool contact = false;
        int surfaceType = 0;     // the ground's CollisionSurface::type (0 tarmac, 1 sand, 2 grass)
        float spin = 0;          // rad/s
        float slip = 0;          // longitudinal slip ratio
        float load = 0;          // N
        float lateralForce = 0;  // N, across the wheel
        float compression = 0;   // m
        // What the game's wheel effects read from the tyre contact:
        float flat = 0;           // how level the ground is: its normal's up component
        float contactSpeed = 0;   // the contact point's speed, m/s
        core::Vec3 slipVelocity;  // the tyre's slip velocity, body frame, m/s
        core::Vec3 contactPoint;  // where the tyre touches, world, m
        float steer = 0;          // rad, + towards +x
        core::Vec3 centre;        // on its ray: End raised by the compression and the radius (model space, cm)
        // How far above its modelled position (the car model's WHEEL_ node)
        // the wheel is drawn, cm: the compression plus the wheel's BaseHeight
        // (negative), so it sits as modelled at a compression of -BaseHeight.
        float lift = 0;
    };
    int wheelCount() const { return int(wheels_.size()); }
    const WheelInfo& wheelInfo(int i) const { return wheels_[size_t(i)].info; }
    bool absActive() const { return absActive_; }
    bool asrActive() const { return asrActive_; }

    // What the engine sound reads (game::EngineSound).
    float throttle() const { return throttle_; }                 // after ASR
    bool clutchInUse() const { return clutch_.engaged(); }       // pulling away (slipping) or locked
    bool clutchLocked() const { return clutch_.locked(); }       // ... and done
    float clutchEngage() const { return clutch_.engagement(); }  // 0..1
    bool nitroOn() const { return nitroOn_; }
    int forwardGearCount() const { return gearbox_.forwardCount(); }
    float curveBottomRpm() const;  // the torque curve's first point (rpm)

    // The body contacts the last step made from hull hits.
    struct BodyContactCounts {
        int rigid = 0, spring = 0;
        int withCars = 0;  // of both kinds, against another car
        // Which end the rigid contacts are at on average (as the game's
        // collision handler tells a front hit from a rear one):
        // 0 none, 1 front, 2 rear.
        int end = 0;
        core::Vec3 point;          // the contacts' mean point, world (m)
        core::Vec3 otherVelocity;  // the last car touched: its velocity (m/s)
        // What the game's knocks read: the rigid contacts only (the hull
        // above the clipping plane; bottoming out makes spring contacts),
        // their mean point (world, m), and whether the last of them in the
        // step's order is against another car, with that car's velocity.
        core::Vec3 rigidPoint;
        bool lastRigidOnCar = false;
        core::Vec3 lastRigidOtherVelocity;
    };
    BodyContactCounts bodyContacts() const;
    // One of them (index < contactCount()) as the damage takes it: its
    // point from the centre of gravity (cm) and the normal pushing this car
    // out (unit), both in the body frame; the car touched, or null.
    struct BodyContactDetail {
        core::Vec3 point, normal;
        const Vehicle* other = nullptr;
    };
    size_t contactCount() const { return contacts_.size(); }
    BodyContactDetail contactDetail(size_t index) const;
    // The rigid ones alone, in the step's order (what a knock dents from).
    size_t rigidContactCount() const;
    BodyContactDetail rigidContactDetail(size_t index) const;
    // A blown turbo (the damage): `turbo` 1, no boost.
    void setTurbo(float turbo) { upgrades_.turbo = turbo; }

    // The hull and box, in the car's model frame (placement() maps them to the track).
    const VehicleShapes& shapes() const { return shapes_; }

private:
    struct Wheel {
        assets::DynamicsWheel params;
        float invInertia = 0;
        float brake = 0, handbrake = 0;  // this step's controls, 0..1
        WheelInfo info;
    };
    using Tyre = TyreContact;
    // A contact block ([EndTyreContact]) as hits look it up. Tyre blocks are kept
    // for the lookup's order only; tyres are made from the wheel rays.
    struct BodyContactParams {
        assets::DynamicsContact::Kind kind = assets::DynamicsContact::Kind::Rigid;
        int id = 0;  // the collider whose hits it takes (the hull's ID)
        bool hasPlane = false;
        core::Vec3 planePoint, planeNormal;  // model space, cm: hits in front of the plane belong here
        float maxCompression = 0, mu = 0, restitution = 0;
        float stiffness = 0, damping = 0;  // springs: k = Stiffness x LocalGravity, c = 2 zeta sqrt(k m)
    };
    // A contact made from one hull hit, for one frame.
    struct BodyContact {
        const BodyContactParams* params = nullptr;
        float mu = 0, restitution = 0;  // the params' times the surface's
        core::Vec3 arm;                 // body frame, from the centre of gravity (m)
        core::Vec3 normal;              // world, pushing this car out
        core::Vec3 point;               // world (m), at the step's start
        float depth = 0;                // m, at the step's start
        Vehicle* other = nullptr;       // 0: the track
        float weight = 0;               // rigid contacts: the share of the car's weight they may carry
    };
    struct Quat {
        float w = 1, x = 0, y = 0, z = 0;
    };
    struct State {
        core::Vec3 position;  // centre of gravity, world (m)
        Quat orientation;
        core::Vec3 momentum, angularMomentum;   // world
        float engine = 0;                       // rad/s
        std::array<float, kMaxWheels> wheel{};  // rad/s
    };
    struct Derivative {
        core::Vec3 velocity;
        Quat spin;
        core::Vec3 force, torque;
        float engine = 0;
        std::array<float, kMaxWheels> wheel{};
    };

    static State advance(const State& s, const Derivative& d, float h);
    Derivative evaluate(const State& s, float dt);  // the forces and derivatives
    // Limits and the locked clutch. The spin limit converts through the
    // inertia turned by `inertiaFrame`: the orientation last evaluated.
    void fix(State& s, const Quat& inertiaFrame) const;
    void castRays(const CollisionMesh* ground);
    void collide(const CollisionMesh* ground, const std::vector<Vehicle*>& others);  // the hull's hits
    // The wheel rays on one face of another car's box (model space, cm).
    void tyresOnCar(const Triangle& face, Vehicle* other);
    void addBodyHit(core::Vec3 point, core::Vec3 normal, float depth, float mu, float restitution,
                    Vehicle* other);  // a hull hit to a contact (model space, cm)
    // A body contact in state `s` and its forces, world: the normal force (rigid
    // or spring) and Coulomb friction.
    struct BodyContactForce {
        float compression = 0;     // m
        float normalVelocity = 0;  // m/s, > 0 separating
        core::Vec3 normal, friction;
    };
    BodyContactForce bodyContactForces(const BodyContact& c, const State& s) const;
    void collisionImpulses(float dt);  // the impulses of hits closing in
    void impulse(const BodyContact& c, float approach, float restitution, core::Vec3 linear, core::Vec3 angular);
    void projectOutOfContacts();                         // moves the car out of what it sank into
    core::Vec3 pointVelocity(core::Vec3 point) const;    // world, m/s, of a world point (m)
    core::Vec3 inverseInertiaWorld(core::Vec3 v) const;  // I^-1 v, world
    core::Vec3 modelToWorld(core::Vec3 p) const;         // cm
    core::Vec3 worldToModel(core::Vec3 p) const;         // cm
    void updateWheelCentres();
    void drivingAids(float dt, const VehicleControls& controls);  // ABS and traction control
    bool listDriven(const Tyre& t) const;  // the wheel at the tyre's place in the hit list is driven
    void automaticGearbox(float dt);                              // shifts while `automatic`

    // Parameters.
    float mass_ = 0, invMass_ = 0, gravityMass_ = 0, localGravity_ = 1, timeFactor_ = 1;
    float drag_ = 0;  // DragCoefficient: N per (m/s)^2
    // Airfoils: their point from the centre of gravity and force per (m/s)^2
    // (both in the car's frame), and their drag.
    struct Airfoil {
        core::Vec3 arm, force;
        float drag = 0;
    };
    std::vector<Airfoil> airfoils_;
    float slipstream_ = 1.0f;     // drag factor, see setSlipstream()
    core::Vec3 invInertia_;       // body frame, diagonal
    core::Vec3 centreOfGravity_;  // model space (m)
    Engine engine_;
    core::Vec3 externalForce_, externalTorque_;  // the car's frame, this step
    bool abs_ = false, asr_ = false;
    float asrFactor_ = 0;
    VehicleUpgrades upgrades_;
    VehicleShapes shapes_;
    int hullId_ = -1;
    float collideeMu_ = 0, collideeRestitution_ = 0;
    core::Vec3 boundsCentre_;  // a sphere around every collider, model space (cm)
    float boundsRadius_ = 0;
    std::vector<BodyContactParams> bodyParams_;  // every contact block, in file order

    // Runtime.
    float engineTorque_ = 0;
    core::Vec3 heldAt_;
    Quat heldOrientation_;
    State state_;
    std::vector<Wheel> wheels_;
    std::vector<Tyre> tyres_;
    int tyreHits_ = 0;  // tyre hits so far this step (the next one's listIndex)
    CollisionMesh::GatherStart gatherStart_;  // the game's per-body start of its track walk
    std::vector<uint32_t> orderedTriangles_;
    std::vector<uint8_t> seenTriangles_;
    void orderTyreHits(const CollisionMesh& ground);
    std::vector<BodyContact> contacts_;
    // Query scratch.
    std::vector<uint32_t> nearTriangles_, nearWalls_;
    std::vector<HullHit> hits_;
    std::vector<uint8_t> visited_;
    float clutchRate() const;  // the clutch's take-up a second now

    Gearbox gearbox_;
    Clutch clutch_;
    // J1CustomCars' shift time; with a variation, each shift's own extra
    // time from a generator seeded by the car (the same in a replay).
    assets::ShiftTiming shift_;
    uint32_t shiftDraw_ = 0;
    float shiftExtra_ = 0;
    std::vector<DrivenWheel> drivenWheels_;  // the drivetrain's view of wheels_, same order
    float shiftTimer_ = 0;
    float throttle_ = 0, steering_ = 0, brakePedal_ = 0;
    bool nitroOn_ = false;
    float nitroLeft_ = 0;
    bool absActive_ = false, asrActive_ = false;
};

} // namespace physics
