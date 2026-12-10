#include "assets/car/car_dynamics.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <algorithm>
#include <cstdlib>
#include <optional>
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

namespace {

template <typename Fail>
float valueAt(const Line& l, size_t i, const Fail& fail) {
    if (i >= l.values.size()) fail(l, "missing value");
    return std::strtof(l.values[i].c_str(), nullptr);
}

// ShiftTime <seconds> (0.02..2) / ShiftTimeVariation <from> <to> (-1..1).
template <typename Fail>
void readShift(const Line& l, ShiftTiming& shift, const Fail& fail) {
    if (l.key == "ShiftTime") {
        shift.seconds = std::clamp(valueAt(l, 0, fail), 0.02f, 2.0f);
    } else {
        shift.from = std::clamp(valueAt(l, 0, fail), -1.0f, 1.0f);
        shift.to = std::clamp(valueAt(l, 1, fail), shift.from, 1.0f);
    }
}

// The gears: at most 8 forward (J1CustomCars' limit).
std::vector<float> gearList(const Line& l) {
    std::vector<float> out;
    for (size_t i = 0; i < l.values.size() && out.size() < 8; ++i)
        out.push_back(std::strtof(l.values[i].c_str(), nullptr));
    return out;
}

// After [EndCar]: J1CustomCars' gearbox variants, the first three.
void readGearboxes(std::istringstream& lines, int& lineNumber, const std::string& name, CarDynamics& car) {
    const auto fail = [&](const Line& l, const std::string& what) {
        throw core::ParseError(name + ":" + std::to_string(l.number) + ": " + what + " (" + l.key + ")");
    };
    std::optional<GearboxVariant> open;
    for (std::string raw; std::getline(lines, raw);) {
        ++lineNumber;
        raw = raw.substr(0, raw.find(';'));
        std::istringstream words(raw);
        Line l;
        l.number = lineNumber;
        if (!(words >> l.key)) continue;
        for (std::string w; words >> w;) l.values.push_back(w);
        if (l.key == "[BeginGearbox]") {
            open = GearboxVariant{};
        } else if (l.key == "[EndGearbox]" && open) {
            if (open->name.empty()) open->name = "Gearbox " + std::to_string(car.gearboxes.size() + 1);
            if (car.gearboxes.size() < 3) car.gearboxes.push_back(*open);
            open.reset();
        } else if (!open) {
            continue;
        } else if (l.key == "Name") {
            std::string text;
            for (const std::string& w : l.values) text += (text.empty() ? "" : " ") + w;
            if (text.size() >= 2 && text.front() == '"' && text.back() == '"') text = text.substr(1, text.size() - 2);
            open->name = text;
        } else if (l.key == "Price") {
            open->price = std::max(0, int(valueAt(l, 0, fail)));
        } else if (l.key == "ForwardGearRatios" || l.key == "GearRatios") {
            open->forwardGearRatios = gearList(l);
        } else if (l.key == "ReverseGearRatio") {
            open->reverseGearRatio = valueAt(l, 0, fail);
        } else if (l.key == "FinalDrive") {
            open->finalDrive = valueAt(l, 0, fail);
        } else if (l.key == "ShiftTime" || l.key == "ShiftTimeVariation") {
            if (!open->shift) open->shift = ShiftTiming{};
            readShift(l, *open->shift, fail);
        }
    }
}

} // namespace

void fitGearbox(CarDynamics& car, int n) {
    if (n < 1 || size_t(n) > car.gearboxes.size()) return;
    const GearboxVariant& v = car.gearboxes[size_t(n - 1)];
    if (!v.forwardGearRatios.empty()) car.forwardGearRatios = v.forwardGearRatios;
    if (v.reverseGearRatio) car.reverseGearRatio = *v.reverseGearRatio;
    if (v.finalDrive) {
        for (DynamicsWheel& w : car.wheels) w.finalDrive = *v.finalDrive;
    }
    if (v.shift) car.shift = *v.shift;
}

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
            // ends the file, so what follows changes nothing in the game.
            // J1CustomCars' [BeginGearbox] blocks follow (car-dynamics.md).
            readGearboxes(lines, lineNumber, name, car);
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
            car.forwardGearRatios = gearList(l);
        } else if (k == "EngineInertia") {
            car.engineInertia = number(l, 0);
        } else if (k == "ShiftTime" || k == "ShiftTimeVariation") {
            readShift(l, car.shift, fail);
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
