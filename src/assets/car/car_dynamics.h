#pragma once

// Physics descriptions: scripts.dat dynamic_<name>.txt, for every car and for
// props (barrels, bins, lamp posts, loose bumpers). A rigid body with
// contacts (tyres, springs, rigid points), wheels, an engine and colliders.
// Format: docs/formats/car-dynamics.md. Units: metres, kilograms, seconds,
// radians, newtons (positions of colliders are in centimetres, as models).

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace assets {

// How a point of the body touches the ground.
struct DynamicsContact {
    enum class Kind { Rigid, Spring, Tyre };
    Kind kind = Kind::Rigid;
    int id = 0;  // ContactId: the line collider (wheel ray) or mesh collider it belongs to
    bool hasClippingPlane = false;
    std::array<float, 6> clippingPlane{};  // point (x, y, z) and normal (x, y, z)
    float maxCompression = 0, mu = 0, restitution = 0;
    float stiffness = 0, dampingRatio = 0, weightDistribution = 0;  // springs and tyres
    // Tyres: grip and the Pacejka "Magic Formula" coefficients.
    float lateralStiffness = 0, longitudinalStiffness = 0;
    float lateralMu = 0, longitudinalMu = 0;
    float magicB = 0, magicC = 0, magicD = 0, magicE = 0;
};

struct DynamicsWheel {
    int id = 0;
    float radius = 0, finalDrive = 0, inertia = 0, width = 0, maxSteerAngle = 0;
    float brakeMu = 0, handbrakeMu = 0, axleMu = 0;
    int drive = 0;  // 1: driven
    float baseHeight = 0;
};

struct DynamicsCollider {
    enum class Kind { Line, Sphere, Mesh, MeshCollidee, SphereCollidee, ClippingPlane };
    Kind kind = Kind::Line;
    int id = 0;
    std::array<float, 3> point{}, end{}, centre{}, normal{};  // as the kind needs (cm)
    float radius = 0, mu = 0, restitution = 0;
    std::string file;         // mesh colliders: an .ocd file
    std::string surfaceType;  // when given
};

// A wing: a force growing with the speed squared, at a point of the car,
// and extra drag (docs/formats/car-dynamics.md, "Airfoils").
struct DynamicsAirfoil {
    std::array<float, 3> position{};  // m, the car's model space
    std::array<float, 3> force{};     // N per (m/s)^2, the car's frame
    float drag = 0;                   // added to DragCoefficient
};

// J1CustomCars' gear change time (docs/formats/car-dynamics.md, "Clutch
// and gearbox"): an upshift takes `seconds` (0 the game's 0.4), a
// downshift and pulling away half; `from`..`to` added at random to each.
struct ShiftTiming {
    float seconds = 0;
    float from = 0, to = 0;
};

// One of J1CustomCars' [BeginGearbox] blocks after [EndCar]: a gearbox the
// workshop sells. What it leaves out is the car's.
struct GearboxVariant {
    std::string name;
    int price = 10000;
    std::vector<float> forwardGearRatios;  // empty: the car's
    std::optional<float> reverseGearRatio, finalDrive;
    std::optional<ShiftTiming> shift;
};

struct CarDynamics {
    std::string name;
    bool isCar = false;    // [BeginCar] (else a dynamic or collision object)
    bool primary = false;  // the car's main body
    int maxCollidees = 0;
    float mass = 0;
    std::array<float, 3> inertia{}, centreOfGravity{};
    float frontWeightDistribution = 0.5f, localGravity = 1.0f;
    float dragCoefficient = 1.55f;  // the game's default; no shipped file sets it
    std::array<float, 2> sleep{};
    // Cars: engine and transmission.
    std::vector<float> torqueCurveRpm, torqueCurveFactor;  // factor of MaxTorque at each rpm
    float maxTorque = 0, reverseGearRatio = 0;
    std::vector<float> forwardGearRatios;
    float engineInertia = 0, clutchSpeed = 0, steeringFactor = 0, steeringSpeed = 1;
    float powerRangeMin = 0, powerRangeMax = 0;
    bool abs = false, asr = false;
    float asrFactor = 1, timeFactor = 1;    // with SteeringSpeed: 1 unless a file sets them, as the game
    ShiftTiming shift;                      // J1CustomCars' ShiftTime / ShiftTimeVariation (the game passes over them)
    std::vector<GearboxVariant> gearboxes;  // J1CustomCars' (at most 3), after [EndCar]

    std::vector<DynamicsContact> contacts;
    std::vector<DynamicsWheel> wheels;
    std::vector<DynamicsCollider> colliders;
    std::vector<DynamicsAirfoil> airfoils;  // [BeginAirfoil] blocks, and the custom spoiler's and front bumper's
};

// Parses a dynamics file. Values persist from block to block as in the game's
// reader: a contact starts from the previous contact's values (of any kind),
// a wheel from the previous wheel's, so empty blocks repeat the one before.
// Unknown keys are passed over, and a car ends at its [EndCar], as in the
// game; after it only J1CustomCars' [BeginGearbox] blocks are read (the
// game reads none of it). Throws core::ParseError on malformed values.
CarDynamics parseCarDynamics(const std::string& text, const std::string& name);

// The car's gearbox variant `n` (1..3; none past its count) fitted: its
// forward and reverse ratios, every wheel's final drive and its shift time,
// each the car's where the variant has none.
void fitGearbox(CarDynamics& car, int n);

} // namespace assets
