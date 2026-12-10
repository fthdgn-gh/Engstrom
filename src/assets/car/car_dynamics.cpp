#include "assets/car/car_dynamics.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <cstdlib>
#include <sstream>

namespace assets {

namespace {

enum class Block { None, Contact, Wheel, Collider, Airfoil };

struct Line {
    std::string key;
    std::vector<std::string> values;
    int number = 0;
};

} // namespace

CarDynamics parseCarDynamics(const std::string& text, const std::string& name) {
    CarDynamics car;
    DynamicsContact contact;  // staging: persists across contact blocks (the game's reader does the same)
    DynamicsWheel wheel;      // staging: persists across wheels
    DynamicsCollider collider;
    DynamicsAirfoil airfoil;
    Block block = Block::None;

    auto fail = [&](const Line& l, const std::string& what) {
        throw core::ParseError(name + ":" + std::to_string(l.number) + ": " + what + " (" + l.key + ")");
    };
    auto number = [&](const Line& l, size_t i) {
        if (i >= l.values.size()) fail(l, "missing value");
        return std::strtof(l.values[i].c_str(), nullptr);
    };
    auto vec3 = [&](const Line& l) { return std::array<float, 3>{number(l, 0), number(l, 1), number(l, 2)}; };
    auto list = [&](const Line& l) {
        std::vector<float> out;
        for (size_t i = 0; i < l.values.size(); ++i) out.push_back(number(l, i));
        return out;
    };
    auto beginContact = [&](DynamicsContact::Kind kind) {
        block = Block::Contact;
        contact.kind = kind;
    };
    auto beginCollider = [&](DynamicsCollider::Kind kind) {
        block = Block::Collider;
        collider = DynamicsCollider{};
        collider.kind = kind;
    };

    std::istringstream lines(text);
    int lineNumber = 0;
    for (std::string raw; std::getline(lines, raw);) {
        ++lineNumber;
        raw = raw.substr(0, raw.find(';'));
        std::istringstream words(raw);
        Line l;
        l.number = lineNumber;
        if (!(words >> l.key)) continue;
        for (std::string w; words >> w;) l.values.push_back(w);
        const std::string& k = l.key;

        // Object level.
        if (k == "[BeginCar]") {
            car.isCar = true;
        } else if (k == "[BeginDynamicObject]" || k == "[BeginCollisionObject]") {
        } else if (k == "[EndCar]" && car.isCar) {
            // The game's reader closes the car here; the next key it knows
            // ends the file, so what follows changes nothing (J1CustomCars'
            // [BeginGearbox] blocks; docs/formats/car-dynamics.md).
            break;
        } else if (k == "[EndCar]" || k == "[EndDynamicObject]" || k == "[EndCollisionObject]") {
        } else if (k == "Name") {
            car.name = l.values.empty() ? "" : l.values[0];
        } else if (k == "Primary") {
            car.primary = true;
        } else if (k == "MaxCollidees") {
            car.maxCollidees = int(number(l, 0));
        } else if (k == "Mass") {
            car.mass = number(l, 0);
        } else if (k == "Inertia") {
            car.inertia = vec3(l);
        } else if (k == "CentreOfGravity") {
            car.centreOfGravity = vec3(l);
        } else if (k == "FrontWeightDistribution") {
            car.frontWeightDistribution = number(l, 0);
        } else if (k == "LocalGravity") {
            car.localGravity = number(l, 0);
        } else if (k == "DragCoefficient" && block == Block::Airfoil) {
            airfoil.drag = number(l, 0);
        } else if (k == "DragCoefficient") {
            car.dragCoefficient = number(l, 0);
        } else if (k == "[BeginAirfoil]") {
            block = Block::Airfoil;
            airfoil = DynamicsAirfoil{};
        } else if (k == "[EndAirfoil]") {
            if (block != Block::Airfoil) fail(l, "end of an airfoil that was not begun");
            car.airfoils.push_back(airfoil);
            block = Block::None;
        } else if (k == "Position" && block == Block::Airfoil) {
            airfoil.position = vec3(l);
        } else if (k == "Force" && block == Block::Airfoil) {
            airfoil.force = vec3(l);
        } else if (k == "Sleep") {
            car.sleep = {number(l, 0), number(l, 1)};
        } else if (k == "TorqueCurveX") {
            car.torqueCurveRpm = list(l);
        } else if (k == "TorqueCurveY") {
            car.torqueCurveFactor = list(l);
        } else if (k == "MaxTorque") {
            car.maxTorque = number(l, 0);
        } else if (k == "ReverseGearRatio") {
            car.reverseGearRatio = number(l, 0);
        } else if (k == "ForwardGearRatios" || k == "GearRatios") {
            car.forwardGearRatios = list(l);
        } else if (k == "EngineInertia") {
            car.engineInertia = number(l, 0);
        } else if (k == "ClutchSpeed") {
            car.clutchSpeed = number(l, 0);
        } else if (k == "SteeringFactor") {
            car.steeringFactor = number(l, 0);
        } else if (k == "SteeringSpeed") {
            car.steeringSpeed = number(l, 0);
        } else if (k == "PowerRangeMin") {
            car.powerRangeMin = number(l, 0);
        } else if (k == "PowerRangeMax") {
            car.powerRangeMax = number(l, 0);
        } else if (k == "ABS") {
            car.abs = true;
        } else if (k == "ASR") {
            car.asr = true;
        } else if (k == "ASRFactor") {
            car.asrFactor = number(l, 0);
        } else if (k == "TimeFactor") {
            car.timeFactor = number(l, 0);

            // Contacts.
        } else if (k == "[BeginRigidContact]") {
            beginContact(DynamicsContact::Kind::Rigid);
        } else if (k == "[BeginSpringContact]") {
            beginContact(DynamicsContact::Kind::Spring);
        } else if (k == "[BeginTyreContact]") {
            beginContact(DynamicsContact::Kind::Tyre);
        } else if (k == "[EndRigidContact]" || k == "[EndSpringContact]" || k == "[EndTyreContact]") {
            if (block != Block::Contact) fail(l, "end of a contact that was not begun");
            car.contacts.push_back(contact);
            block = Block::None;
        } else if (k == "ContactId") {
            contact.id = int(number(l, 0));
        } else if (k == "ClippingPlane") {
            contact.hasClippingPlane = true;
            for (size_t i = 0; i < 6; ++i) contact.clippingPlane[i] = number(l, i);
        } else if (k == "NoClippingPlane") {
            contact.hasClippingPlane = false;
        } else if (k == "MaxCompression") {
            contact.maxCompression = number(l, 0);
        } else if (k == "Stiffness") {
            contact.stiffness = number(l, 0);
        } else if (k == "DampingRatio") {
            contact.dampingRatio = number(l, 0);
        } else if (k == "WeightDistribution") {
            contact.weightDistribution = number(l, 0);
        } else if (k == "LateralStiffness") {
            contact.lateralStiffness = number(l, 0);
        } else if (k == "LongitudinalStiffness") {
            contact.longitudinalStiffness = number(l, 0);
        } else if (k == "LateralMu") {
            contact.lateralMu = number(l, 0);
        } else if (k == "LongitudinalMu") {
            contact.longitudinalMu = number(l, 0);
        } else if (k == "MagicFormulaB") {
            contact.magicB = number(l, 0);
        } else if (k == "MagicFormulaC") {
            contact.magicC = number(l, 0);
        } else if (k == "MagicFormulaD") {
            contact.magicD = number(l, 0);
        } else if (k == "MagicFormulaE") {
            contact.magicE = number(l, 0);

            // Wheels.
        } else if (k == "[BeginWheel]") {
            block = Block::Wheel;
        } else if (k == "[EndWheel]") {
            car.wheels.push_back(wheel);
            block = Block::None;
        } else if (k == "WheelId") {
            wheel.id = int(number(l, 0));
        } else if (k == "WheelRadius") {
            wheel.radius = number(l, 0);
        } else if (k == "FinalDrive") {
            wheel.finalDrive = number(l, 0);
        } else if (k == "WheelInertia") {
            wheel.inertia = number(l, 0);
        } else if (k == "Width") {
            wheel.width = number(l, 0);
        } else if (k == "MaxSteerAngle") {
            wheel.maxSteerAngle = number(l, 0);
        } else if (k == "BrakeMu") {
            wheel.brakeMu = number(l, 0);
        } else if (k == "HandbrakeMu") {
            // As the game reads it: a value over 100 and under 10000 becomes
            // 10000 (27 cars give 3000, 4000 or 8000); others stay.
            const float mu = number(l, 0);
            wheel.handbrakeMu = mu > 100.0f && mu < 10000.0f ? 10000.0f : mu;
        } else if (k == "AxleMu") {
            wheel.axleMu = number(l, 0);
        } else if (k == "Drive") {
            wheel.drive = int(number(l, 0));
        } else if (k == "BaseHeight") {
            wheel.baseHeight = number(l, 0);

            // Colliders.
        } else if (k == "[BeginLineCollider]") {
            beginCollider(DynamicsCollider::Kind::Line);
        } else if (k == "[BeginSphereCollider]") {
            beginCollider(DynamicsCollider::Kind::Sphere);
        } else if (k == "[BeginMeshCollider]") {
            beginCollider(DynamicsCollider::Kind::Mesh);
        } else if (k == "[BeginMeshCollidee]") {
            beginCollider(DynamicsCollider::Kind::MeshCollidee);
        } else if (k == "[BeginSphereCollidee]") {
            beginCollider(DynamicsCollider::Kind::SphereCollidee);
        } else if (k == "[BeginClippingPlane]") {
            beginCollider(DynamicsCollider::Kind::ClippingPlane);
        } else if (k.rfind("[End", 0) == 0 && block == Block::Collider) {
            car.colliders.push_back(collider);
            block = Block::None;
        } else if (k.rfind("[End", 0) == 0) {
            // A collider end without its begin: some files lack [BeginMeshCollidee].
            car.colliders.push_back(collider);
            collider = DynamicsCollider{};
        } else if (k == "ID") {
            collider.id = int(number(l, 0));
        } else if (k == "Point") {
            collider.point = vec3(l);
        } else if (k == "End") {
            collider.end = vec3(l);
        } else if (k == "Centre") {
            collider.centre = vec3(l);
        } else if (k == "Normal") {
            collider.normal = vec3(l);
        } else if (k == "Radius") {
            collider.radius = number(l, 0);
        } else if (k == "File") {
            collider.file = l.values.empty() ? "" : l.values[0];
        } else if (k == "SurfaceType") {
            collider.surfaceType = l.values.empty() ? "" : l.values[0];

            // Shared by contacts and collidees.
        } else if (k == "Mu") {
            (block == Block::Contact ? contact.mu : collider.mu) = number(l, 0);
        } else if (k == "Restitution") {
            (block == Block::Contact ? contact.restitution : collider.restitution) = number(l, 0);
        } else {
            // As the game's reader: a key it does not know is passed over
            // (J1CustomCars' ShiftTime, for one).
        }
    }
    return car;
}

} // namespace assets
