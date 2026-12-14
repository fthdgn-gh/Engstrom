#include "physics/vehicle.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>

namespace physics {

namespace {

using core::Vec3;

constexpr float kRpmPerRadian = 9.549296f;    // 60 / 2 pi
constexpr float kRadianPerRpm = 0.10471976f;  // TorqueCurveX is stored in rad/s
constexpr float kEpsilon = 1.19e-7f;

Vec3 operator-(Vec3 v) {
    return {-v.x, -v.y, -v.z};
}
float length(Vec3 v) {
    return std::sqrt(core::dot(v, v));
}
float sign(float v) {
    return v > 0.0f ? 1.0f : (v < 0.0f ? -1.0f : 0.0f);
}
// clamp((x - a) / (b - a), 0, 1)
float ramp(float a, float x, float b) {
    return std::clamp((x - a) / (b - a), 0.0f, 1.0f);
}
Vec3 projectOnPlane(Vec3 v, Vec3 n) {
    return v - n * core::dot(v, n);
}
Vec3 cmToM(const std::array<float, 3>& v) {
    return {v[0] * 0.01f, v[1] * 0.01f, v[2] * 0.01f};
}

// Rotation matrix rows of a unit quaternion.
struct Mat3 {
    Vec3 r[3];
    Vec3 operator*(Vec3 v) const { return {core::dot(r[0], v), core::dot(r[1], v), core::dot(r[2], v)}; }
    Vec3 transposed(Vec3 v) const { return r[0] * v.x + r[1] * v.y + r[2] * v.z; }
};

} // namespace

namespace {

Mat3 rotation(float w, float x, float y, float z) {
    return {{{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)},
             {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)},
             {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}}};
}

Vec3 toVec(const std::array<float, 3>& a) {
    return {a[0], a[1], a[2]};
}

} // namespace

Vehicle::Vehicle(const assets::CarDynamics& car, const VehicleUpgrades& upgrades, VehicleShapes shapes)
    : engine_(car), upgrades_(upgrades), shapes_(std::move(shapes)), gearbox_(car), shift_(car.shift) {
    shiftDraw_ = 2166136261u;  // FNV-1a of the car's name: its shift draws
    for (const char c : car.name) shiftDraw_ = (shiftDraw_ ^ uint8_t(c)) * 16777619u;
    if (shiftDraw_ == 0) shiftDraw_ = 1;
    mass_ = car.mass;
    gravityMass_ = car.mass;
    invMass_ = mass_ > 0 ? 1.0f / mass_ : 0.0f;
    localGravity_ = car.localGravity;
    drag_ = car.dragCoefficient;
    timeFactor_ = car.timeFactor;
    // Inertia is Mass x the file's factors, a diagonal body tensor.
    auto inv = [&](float f) { return f * mass_ > 0 ? 1.0f / (f * mass_) : 0.0f; };
    invInertia_ = {inv(car.inertia[0]), inv(car.inertia[1]), inv(car.inertia[2])};
    centreOfGravity_ = {car.centreOfGravity[0], car.centreOfGravity[1], car.centreOfGravity[2]};
    for (const assets::DynamicsAirfoil& a : car.airfoils) {
        const Vec3 at{a.position[0], a.position[1], a.position[2]};
        airfoils_.push_back({at - centreOfGravity_, {a.force[0], a.force[1], a.force[2]}, a.drag});
    }
    abs_ = car.abs;
    asr_ = car.asr;
    asrFactor_ = car.asrFactor;

    for (const auto& w : car.wheels) {
        if (wheels_.size() == kMaxWheels) break;
        Wheel wheel;
        wheel.params = w;
        wheel.invInertia = w.inertia != 0 ? 1.0f / w.inertia : 0.0f;
        wheels_.push_back(wheel);
        DrivenWheel driven;
        driven.driven = w.drive;
        driven.finalDrive = w.finalDrive;
        driven.inverseFinalDrive = w.finalDrive != 0 ? 1.0f / w.finalDrive : 0.0f;
        driven.inertia = w.inertia;
        drivenWheels_.push_back(driven);
    }

    // Tyre contacts, their wheel (same id) and their line collider (same id).
    // Contact constants as the game makes them at [EndTyreContact]:
    // k = Stiffness x LocalGravity, sprung mass = a quarter by the front
    // weight distribution, damping c = 2 zeta sqrt(k m).
    for (const auto& c : car.contacts) {
        if (c.kind != assets::DynamicsContact::Kind::Tyre) continue;
        Tyre t;
        for (size_t i = 0; i < wheels_.size(); ++i) {
            if (wheels_[i].params.id == c.id) t.wheel = int(i);
        }
        const assets::DynamicsCollider* ray = nullptr;
        for (const auto& col : car.colliders) {
            if (col.kind == assets::DynamicsCollider::Kind::Line && col.id == c.id) ray = &col;
        }
        if (t.wheel < 0 || !ray) continue;
        t.point = cmToM(ray->point) - centreOfGravity_;
        t.end = cmToM(ray->end) - centreOfGravity_;
        t.maxCompression = c.maxCompression;
        t.restitution = c.restitution;
        t.mu = c.mu;
        t.stiffness = c.stiffness * localGravity_;
        const bool front = c.id == 0 || c.id == 1;
        const float sprung = mass_ * (front ? car.frontWeightDistribution : 1.0f - car.frontWeightDistribution) * 0.5f;
        t.damping = 2.0f * c.dampingRatio * std::sqrt(t.stiffness * sprung);
        t.model = TyreModel::from(c);
        tyres_.push_back(t);
    }

    // Every contact block, for the hull's hits to find theirs. Springs are
    // damped against Mass x WeightDistribution.
    for (const auto& c : car.contacts) {
        BodyContactParams p;
        p.kind = c.kind;
        p.id = c.id;
        p.hasPlane = c.hasClippingPlane;
        p.planePoint = {c.clippingPlane[0], c.clippingPlane[1], c.clippingPlane[2]};
        p.planeNormal = {c.clippingPlane[3], c.clippingPlane[4], c.clippingPlane[5]};
        p.maxCompression = c.maxCompression;
        p.mu = c.mu;
        p.restitution = c.restitution;
        p.stiffness = c.stiffness * localGravity_;
        p.damping = 2.0f * c.dampingRatio * std::sqrt(std::max(p.stiffness * mass_ * c.weightDistribution, 0.0f));
        bodyParams_.push_back(p);
    }

    // The hull's ID, the box's grip, and a sphere around every collider
    // (centred on their box, grown as the game grows it: lines' starts and
    // ends, then the hull's and the box's points, a point that lowers a
    // minimum never raising the maximum).
    Vec3 lo{FLT_MAX, FLT_MAX, FLT_MAX}, hi{-FLT_MAX, -FLT_MAX, -FLT_MAX};
    std::vector<Vec3> points;
    for (const auto& col : car.colliders) {
        if (col.kind == assets::DynamicsCollider::Kind::Mesh) hullId_ = col.id;
        if (col.kind == assets::DynamicsCollider::Kind::MeshCollidee) {
            collideeMu_ = col.mu;
            collideeRestitution_ = col.restitution;
        }
        if (col.kind == assets::DynamicsCollider::Kind::Line) {
            points.push_back(toVec(col.point));
            points.push_back(toVec(col.end));
        }
    }
    for (const auto* shape : {&shapes_.hull, &shapes_.collidee}) {
        for (const auto& p : shape->points) points.push_back(toVec(p));
    }
    const auto grow = [](float v, float& low, float& high) {
        if (v < low) low = v;
        else if (v > high) high = v;
    };
    for (const Vec3& p : points) {
        grow(p.x, lo.x, hi.x);
        grow(p.y, lo.y, hi.y);
        grow(p.z, lo.z, hi.z);
    }
    if (!points.empty()) {
        boundsCentre_ = (lo + hi) * 0.5f;
        for (const Vec3& p : points) boundsRadius_ = std::max(boundsRadius_, length(p - boundsCentre_));
    }
    place({0, 0, 0}, 0.0f);
}

void Vehicle::place(Vec3 originCm, float heading) {
    state_ = State{};
    state_.orientation = {std::cos(heading * 0.5f), 0.0f, std::sin(heading * 0.5f), 0.0f};
    const Quat& q = state_.orientation;
    state_.position = originCm * 0.01f + rotation(q.w, q.x, q.y, q.z) * centreOfGravity_;
    heldAt_ = state_.position;
    heldOrientation_ = state_.orientation;
    state_.engine = engine_.idleSpeed();
    clutch_.open();
    shiftTimer_ = 0.0f;
    nitroLeft_ = upgrades_.nitroAmount;
    gearbox_.reset();
    setGear(2);
    contacts_.clear();
    for (Wheel& w : wheels_) w.info = {};
    updateWheelCentres();
}

void Vehicle::setTyreLateralMu(float mu) {
    for (Tyre& t : tyres_) t.model.setLateralMu(mu);
}

void Vehicle::setBrakeMu(float mu) {
    for (Wheel& w : wheels_) w.params.brakeMu = mu;
}

float Vehicle::uniformBrakeMu() const {
    if (wheels_.empty()) return -1.0f;
    for (const Wheel& w : wheels_) {
        if (w.params.brakeMu != wheels_.front().params.brakeMu) return -1.0f;
    }
    return wheels_.front().params.brakeMu;
}

float Vehicle::uniformTyreLateralMu() const {
    if (tyres_.empty()) return -1.0f;
    for (const Tyre& t : tyres_) {
        if (t.model.lateralMu != tyres_.front().model.lateralMu) return -1.0f;
    }
    return tyres_.front().model.lateralMu;
}

void Vehicle::holdInPlace() {
    state_.position.x = heldAt_.x;
    state_.position.z = heldAt_.z;
    state_.angularMomentum = {};
    state_.orientation = heldOrientation_;
    updateWheelCentres();
}

void Vehicle::setGear(int gear) {
    if (!gearbox_.select(gear)) return;
    clutch_.shifted();  // every shift re-slips the clutch
    if (shift_.from != 0.0f || shift_.to != 0.0f) {
        shiftDraw_ ^= shiftDraw_ << 13;
        shiftDraw_ ^= shiftDraw_ >> 17;
        shiftDraw_ ^= shiftDraw_ << 5;
        shiftExtra_ = shift_.from + (shift_.to - shift_.from) * float(shiftDraw_ >> 8) * (1.0f / 16777216.0f);
    }
}

float Vehicle::clutchRate() const {
    // The clutch takes up over 0.2 s from standstill or after a downshift,
    // 0.4 s after an upshift; J1CustomCars' ShiftTime is the upshift's, the
    // others half of it, each with its drawn extra (0.02..2 s).
    const int gear = gearbox_.gear();
    const bool quick = gear == 2 || gearbox_.previousGear() > gear;
    if (shift_.seconds == 0.0f && shift_.from == 0.0f && shift_.to == 0.0f) return quick ? 5.0f : 2.5f;
    const float base = shift_.seconds > 0.0f ? shift_.seconds : 0.4f;
    return 1.0f / std::clamp((quick ? 0.5f * base : base) + shiftExtra_, 0.02f, 2.0f);
}

core::Mat4 Vehicle::placement() const {
    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    const Vec3 origin = (state_.position - r * centreOfGravity_) * 100.0f;
    core::Mat4 m = core::Mat4::identity();
    for (int row = 0; row < 3; ++row) {
        m.m[row * 4 + 0] = r.r[row].x;
        m.m[row * 4 + 1] = r.r[row].y;
        m.m[row * 4 + 2] = r.r[row].z;
    }
    m.m[3] = origin.x;
    m.m[7] = origin.y;
    m.m[11] = origin.z;
    return m;
}

Vec3 Vehicle::velocity() const {
    return state_.momentum * invMass_;
}

void Vehicle::moveBy(Vec3 cm) {
    state_.position = state_.position + cm * 0.01f;
    updateWheelCentres();
}

void Vehicle::pullTo(Vec3 centreM, float qx, float qy, float qz, float qw, float weight) {
    state_.position = state_.position + (centreM - state_.position) * weight;
    // Slerp from the orientation towards the key, the short way round.
    Quat a = state_.orientation;
    Quat b{qw, qx, qy, qz};
    float d = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
    if (d < 0.0f) {
        b = {-b.w, -b.x, -b.y, -b.z};
        d = -d;
    }
    float ka = 1.0f - weight, kb = weight;
    if (d < 0.9995f) {
        const float angle = std::acos(std::min(d, 1.0f)), s = std::sin(angle);
        ka = std::sin((1.0f - weight) * angle) / s;
        kb = std::sin(weight * angle) / s;
    }
    Quat q{ka * a.w + kb * b.w, ka * a.x + kb * b.x, ka * a.y + kb * b.y, ka * a.z + kb * b.z};
    const float n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    if (n > 0.0f) q = {q.w / n, q.x / n, q.y / n, q.z / n};
    state_.orientation = q;
    updateWheelCentres();
}

void Vehicle::setSpins(const std::array<float, 4>& wheels, float engineRpm) {
    for (size_t w = 0; w < 4 && w < wheels_.size(); ++w) {
        state_.wheel[w] = wheels[w];
        wheels_[w].info.spin = wheels[w];
    }
    state_.engine = engineRpm * 0.10471976f;
}

Vehicle::Motion Vehicle::motion() const {
    const Quat& q = state_.orientation;
    return {state_.position, localVelocity(), localAngularVelocity(), {q.x, q.y, q.z, q.w}};
}

void Vehicle::setMotion(const Motion& m) {
    state_.position = m.centre;
    Quat q{m.orientation[3], m.orientation[0], m.orientation[1], m.orientation[2]};
    const float n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    q = n > 0.0f ? Quat{q.w / n, q.x / n, q.y / n, q.z / n} : Quat{};
    state_.orientation = q;
    const auto r = rotation(q.w, q.x, q.y, q.z);
    state_.momentum = r * (m.localVelocity * mass_);
    const auto inertia = [](float inv) { return inv > 0.0f ? 1.0f / inv : 0.0f; };
    const Vec3 w = m.localAngularVelocity;
    state_.angularMomentum =
        r * Vec3{w.x * inertia(invInertia_.x), w.y * inertia(invInertia_.y), w.z * inertia(invInertia_.z)};
    updateWheelCentres();
}

void Vehicle::setDriveState(const DriveState& s) {
    gearbox_.select(s.gear);
    clutch_.setEngagement(s.clutch);
    shiftTimer_ = 0.0f;
    if (s.brakeMu >= 0.0f) setBrakeMu(s.brakeMu);
    if (s.tyreLateralMu >= 0.0f) setTyreLateralMu(s.tyreLateralMu);
    setMotion(s.motion);
    setSpins(s.wheels, s.rpm);
}

std::array<float, 4> Vehicle::wheelSpins() const {
    std::array<float, 4> out{};
    for (size_t w = 0; w < 4 && w < wheels_.size(); ++w) out[w] = state_.wheel[w];
    return out;
}

Vec3 Vehicle::centre() const {
    return state_.position * 100.0f;
}

core::Vec3 Vehicle::localAngularVelocity() const {
    const Quat& q = state_.orientation;
    const Vec3 lb = rotation(q.w, q.x, q.y, q.z).transposed(state_.angularMomentum);
    return {lb.x * invInertia_.x, lb.y * invInertia_.y, lb.z * invInertia_.z};
}

core::Vec3 Vehicle::localVelocity() const {
    const Quat& q = state_.orientation;
    return rotation(q.w, q.x, q.y, q.z).transposed(velocity());
}

void Vehicle::scaleLocalVelocity(Vec3 factors) {
    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    const Vec3 local = r.transposed(state_.momentum);
    state_.momentum = r * Vec3{local.x * factors.x, local.y * factors.y, local.z * factors.z};
}

void Vehicle::setLocalVelocity(Vec3 velocity) {
    const Quat& q = state_.orientation;
    state_.momentum = rotation(q.w, q.x, q.y, q.z) * (velocity * mass_);
}

float Vehicle::forwardSpeed() const {
    const Quat& q = state_.orientation;
    return core::dot(rotation(q.w, q.x, q.y, q.z).transposed(velocity()), {0, 0, 1});
}

float Vehicle::maxSteerAngle() const {
    float lock = 0.0f;
    for (const Wheel& w : wheels_) lock = std::max(lock, w.params.maxSteerAngle);
    return lock;
}

float Vehicle::curveBottomRpm() const {
    return engine_.idleSpeed() / kRadianPerRpm;
}

float Vehicle::curveTopRpm() const {
    return engine_.topSpeed() / kRadianPerRpm;
}

float Vehicle::rpm() const {
    return state_.engine * kRpmPerRadian;
}

Vehicle::BodyContactCounts Vehicle::bodyContacts() const {
    BodyContactCounts n;
    float forward = 0.0f;
    for (const BodyContact& c : contacts_) {
        const bool rigid = c.params->kind == assets::DynamicsContact::Kind::Rigid;
        (rigid ? n.rigid : n.spring) += 1;
        if (c.other) {
            ++n.withCars;
            n.otherVelocity = c.other->velocity();
        }
        if (rigid) {
            forward += c.arm.z;
            n.rigidPoint = n.rigidPoint + c.point;
            n.lastRigidOnCar = c.other != nullptr;
            n.lastRigidOtherVelocity = c.other ? c.other->velocity() : Vec3{0, 0, 0};
        }
        n.point = n.point + c.point;
    }
    if (n.rigid > 0) {
        n.end = forward > 0.0f ? 1 : 2;
        n.rigidPoint = n.rigidPoint * (1.0f / float(n.rigid));
    }
    if (!contacts_.empty()) n.point = n.point * (1.0f / float(contacts_.size()));
    return n;
}

size_t Vehicle::rigidContactCount() const {
    size_t n = 0;
    for (const BodyContact& c : contacts_) n += c.params->kind == assets::DynamicsContact::Kind::Rigid;
    return n;
}

Vehicle::BodyContactDetail Vehicle::rigidContactDetail(size_t index) const {
    for (size_t i = 0; i < contacts_.size(); ++i) {
        if (contacts_[i].params->kind != assets::DynamicsContact::Kind::Rigid) continue;
        if (index-- == 0) return contactDetail(i);
    }
    return {};
}

Vehicle::BodyContactDetail Vehicle::contactDetail(size_t index) const {
    const BodyContact& c = contacts_[index];
    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    return {c.arm * 100.0f, r.transposed(c.normal), c.other};
}

Vec3 Vehicle::inverseInertiaWorld(Vec3 v) const {
    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    const Vec3 b = r.transposed(v);
    return r * Vec3{b.x * invInertia_.x, b.y * invInertia_.y, b.z * invInertia_.z};
}

Vec3 Vehicle::pointVelocity(Vec3 point) const {
    const Vec3 omega = inverseInertiaWorld(state_.angularMomentum);
    return state_.momentum * invMass_ + core::cross(omega, point - state_.position);
}

Vec3 Vehicle::modelToWorld(Vec3 p) const {
    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    return (state_.position + r * (p * 0.01f - centreOfGravity_)) * 100.0f;
}

Vec3 Vehicle::worldToModel(Vec3 p) const {
    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    return (r.transposed(p * 0.01f - state_.position) + centreOfGravity_) * 100.0f;
}

void Vehicle::updateWheelCentres() {
    // A wheel sits on its ray: at the ray's End when hanging, raised by the
    // compression on the ground, its centre one radius above that.
    for (const Tyre& t : tyres_) {
        Wheel& w = wheels_[size_t(t.wheel)];
        const float lift = (w.info.contact ? w.info.compression : 0.0f) + w.params.radius;
        w.info.centre = (t.end + centreOfGravity_ + Vec3{0, lift, 0}) * 100.0f;
        // Drawn at the model's wheel node: the physics files share wheel
        // positions between cars (the MX-5 has the GT-R's), the models do not.
        w.info.lift = ((w.info.contact ? w.info.compression : 0.0f) + w.params.baseHeight) * 100.0f;
        w.info.steer = w.params.maxSteerAngle * steering_;
    }
}

void Vehicle::castRays(const CollisionMesh* ground) {
    // The game casts each LineCollider from Point to End and makes a tyre
    // contact where it hits; how it casts is not decoded. Here: the ray's hit gives the ground plane, and the
    // compression is how far End sits below it.
    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    tyreHits_ = 0;
    for (Tyre& t : tyres_) {
        t.hit = false;
        t.listIndex = -1;
        t.other = nullptr;
        if (!ground) continue;
        const Vec3 from = (state_.position + r * t.point) * 100.0f;
        const Vec3 to = (state_.position + r * t.end) * 100.0f;
        const Vec3 d = to - from;
        const float len = length(d);
        if (len <= 0) continue;
        const Vec3 dir = d * (1.0f / len);
        const float o[3] = {from.x, from.y, from.z}, dv[3] = {dir.x, dir.y, dir.z};
        RayHit hit;
        if (!ground->raycast(o, dv, len, hit)) continue;
        const Vec3 normal{hit.normal[0], hit.normal[1], hit.normal[2]};
        // Soft surfaces (grass, gravel) sit lower than their triangles, as the game's track query has them;
        // the hit's depth (the ray's length past the triangle) plus that offset must stay above 0.
        const assets::CollisionSurface& surface = ground->surface(hit.surface);
        const float offset = surface.groundOffset();
        if (!((len - hit.distance) + offset > 0.0f)) continue;
        const Vec3 groundPoint = Vec3{hit.point[0], hit.point[1], hit.point[2]} + normal * offset;
        t.hit = true;
        t.listIndex = tyreHits_++;
        t.groundNormal = normal;
        t.surfaceMu = surface.mu;  // the contact's mu is the tyre's times the surface's
        t.surfaceType = int(surface.type);
        t.groundPoint = groundPoint * 0.01f;
    }
    // The game's walk of the track for this car, once a step: the tyres'
    // and the hull's hits come in its order.
    orderedTriangles_.clear();
    if (ground && ground->hasIndex()) {
        const Vec3 c = modelToWorld(boundsCentre_);
        const float rad = boundsRadius_;
        ground->gatherInOrder(c.x - rad, c.z - rad, c.x + rad, c.z + rad, gatherStart_, orderedTriangles_,
                              seenTriangles_);
        if (tyreHits_ > 0) orderTyreHits(*ground);
    }
}

// The game meets a car's tyre hits in its track walk's order: each gathered
// triangle in turn, every wheel ray against it, so a tyre takes its place in
// the hit list at the first triangle its ray crosses (docs/formats/
// car-dynamics.md, "Tyre model"), over the triangles castRays gathered
// (the bounding sphere's square, as for the hull).
void Vehicle::orderTyreHits(const CollisionMesh& ground) {
    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    struct Ray {
        float from[3], to[3];
    };
    std::array<Ray, kMaxWheels> rays{};
    for (size_t i = 0; i < tyres_.size() && i < rays.size(); ++i) {
        const Vec3 from = (state_.position + r * tyres_[i].point) * 100.0f;
        const Vec3 to = (state_.position + r * tyres_[i].end) * 100.0f;
        rays[i] = {{from.x, from.y, from.z}, {to.x, to.y, to.z}};
        tyres_[i].listIndex = -1;
    }
    int next = 0;
    for (uint32_t triangle : orderedTriangles_) {
        if (next == tyreHits_) break;
        for (size_t i = 0; i < tyres_.size() && i < rays.size(); ++i) {
            Tyre& t = tyres_[i];
            if (!t.hit || t.listIndex >= 0) continue;
            if (ground.segmentCrosses(triangle, rays[i].from, rays[i].to)) t.listIndex = next++;
        }
    }
    // A hit the walk did not meet (outside the box) comes after, in file order.
    for (Tyre& t : tyres_) {
        if (t.hit && t.listIndex < 0) t.listIndex = next++;
    }
    tyreHits_ = next;
}

void Vehicle::collide(const CollisionMesh* ground, const std::vector<Vehicle*>& others) {
    contacts_.clear();
    if (shapes_.hull.nodes.empty()) return;
    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    const auto collect = [&](const Triangle& t, float offset, float mu, float restitution, Vehicle* other) {
        hits_.clear();
        hullAgainstTriangle(shapes_.hull, t, visited_, hits_);
        for (const HullHit& h : hits_) {
            const float depth = h.depth + offset;
            if (depth > 0.0f) addBodyHit(h.point + t.normal * offset, t.normal, depth, mu, restitution, other);
        }
    };

    // The track: what lies under the bounding sphere's square.
    if (ground) {
        const Vec3 c = modelToWorld(boundsCentre_);
        const float rad = boundsRadius_;
        ground->gather(c.x - rad, c.z - rad, c.x + rad, c.z + rad, nearTriangles_, nearWalls_);
        // With the game's quadtree, its triangles in its order (castRays
        // walked it this step): the hits, and so which contact a knock dents
        // from, come in the game's order. Walls stay in the port's.
        const std::vector<uint32_t>& triangles = ground->hasIndex() ? orderedTriangles_ : nearTriangles_;
        const assets::TrackCollision& data = ground->data();
        for (uint32_t i : triangles) {
            const assets::CollisionTriangle& tri = data.triangles[i];
            const assets::CollisionSurface& surface = ground->surface(tri.surface);
            Triangle t;
            for (int k = 0; k < 3; ++k) t.v[k] = worldToModel(toVec(data.vertices[tri.vertices[size_t(k)]]));
            t.normal = r.transposed(toVec(tri.normal));
            collect(t, surface.groundOffset(), surface.mu, surface.restitution, nullptr);
        }
        // Walls: each segment as two triangles from low to high. The game
        // keeps the last ground triangle's offset here (an apparent slip);
        // the port uses none.
        for (uint32_t i : nearWalls_) {
            const Wall& w = ground->walls()[i];
            const assets::CollisionSurface& surface = ground->surface(w.surface);
            const Vec3 from = toVec(w.from), to = toVec(w.to);
            const Vec3 low{0, surface.low, 0}, high{0, surface.high, 0};
            const Vec3 n = r.transposed(toVec(w.normal));
            const Vec3 corners[4] = {worldToModel(from + low), worldToModel(to + low), worldToModel(from + high),
                                     worldToModel(to + high)};
            collect({{corners[0], corners[1], corners[2]}, n}, 0.0f, surface.mu, surface.restitution, nullptr);
            collect({{corners[2], corners[1], corners[3]}, n}, 0.0f, surface.mu, surface.restitution, nullptr);
        }
    }

    // Other cars: this hull against the faces of their box
    // that face this car's centre of gravity.
    const Vec3 cog = centreOfGravity_ * 100.0f;
    for (Vehicle* b : others) {
        if (!b || b == this || b->shapes_.collidee.empty()) continue;
        const Vec3 d = worldToModel(b->modelToWorld(b->boundsCentre_)) - boundsCentre_;
        const float reach = boundsRadius_ + b->boundsRadius_;
        if (core::dot(d, d) > reach * reach) continue;
        const Quat& qb = b->state_.orientation;
        const Mat3 rb = rotation(qb.w, qb.x, qb.y, qb.z);
        for (uint32_t i = 0; i < b->shapes_.collidee.triangles.size(); ++i) {
            Triangle t = shapeTriangle(b->shapes_.collidee, i);
            for (Vec3& v : t.v) v = worldToModel(b->modelToWorld(v));
            t.normal = r.transposed(rb * t.normal);
            if (core::dot(t.v[0] - cog, t.normal) > 0.0f) continue;
            collect(t, 0.0f, b->collideeMu_, b->collideeRestitution_, b);
            tyresOnCar(t, b);
        }
    }

    // Rigid contacts on the track share the car's weight.
    int rigid = 0;
    for (const BodyContact& c : contacts_) rigid += c.params->kind == assets::DynamicsContact::Kind::Rigid;
    if (rigid > 0) {
        const float share = localGravity_ * gravityMass_ * 10.0f / float(rigid);
        for (BodyContact& c : contacts_) {
            if (c.params->kind != assets::DynamicsContact::Kind::Rigid) continue;
            c.weight = (c.normal.y > 0.0f && !c.other) ? share * c.normal.y : 0.0f;
        }
    }
}

void Vehicle::tyresOnCar(const Triangle& face, Vehicle* other) {
    // docs/formats/car-dynamics.md, "Other cars": each wheel ray that crosses
    // the face is a tyre contact as on the ground, with the box's Mu; a
    // wheel keeps the deeper of its track and car hits.
    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    for (Tyre& t : tyres_) {
        const Vec3 from = (t.point + centreOfGravity_) * 100.0f;
        const Vec3 to = (t.end + centreOfGravity_) * 100.0f;
        const Vec3 d = to - from;
        const float along = core::dot(d, face.normal);
        if (along >= 0.0f) continue;  // going into the face only
        const float s = core::dot(face.v[0] - from, face.normal) / along;
        if (s < 0.0f || s > 1.0f) continue;
        const Vec3 at = from + d * s;
        if (!insideTriangle(face, at)) continue;
        const float depth = core::dot(face.v[0] - to, face.normal) * 0.01f;  // m: the ray's end below the face
        if (t.hit) {
            const Vec3 end = state_.position + r * t.end;
            if (!(depth > core::dot(t.groundPoint - end, t.groundNormal))) continue;
        } else {
            t.listIndex = tyreHits_++;  // a deeper hit keeps its place in the list
        }
        t.hit = true;
        t.groundPoint = modelToWorld(at) * 0.01f;
        t.groundNormal = r * face.normal;
        t.surfaceMu = other->collideeMu_;
        t.surfaceType = 0;
        t.other = other;
        t.otherRestitution = other->collideeRestitution_;
    }
}

void Vehicle::addBodyHit(Vec3 point, Vec3 normal, float depth, float mu, float restitution, Vehicle* other) {
    // The first contact block for the hull whose clipping plane the point is
    // in front of: on the 350Z, hits above 30 cm are rigid, below springs.
    const BodyContactParams* params = nullptr;
    for (const BodyContactParams& p : bodyParams_) {
        if (p.id != hullId_) continue;
        if (p.hasPlane && core::dot(point - p.planePoint, p.planeNormal) <= 0.0f) continue;
        params = &p;
        break;
    }
    if (!params || params->kind == assets::DynamicsContact::Kind::Tyre) return;
    int same = 0;
    for (const BodyContact& c : contacts_) same += c.params->kind == params->kind;
    if (same >= kMaxBodyContacts) return;

    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    BodyContact c;
    c.params = params;
    c.mu = params->mu * mu;
    c.restitution = params->restitution * restitution;
    c.arm = point * 0.01f - centreOfGravity_;
    c.point = state_.position + r * c.arm;
    c.normal = r * normal;
    c.depth = depth * 0.01f;
    c.other = other;
    contacts_.push_back(c);
}

Vehicle::BodyContactForce Vehicle::bodyContactForces(const BodyContact& c, const State& s) const {
    const Quat& q = s.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    const Vec3 lb = r.transposed(s.angularMomentum);
    const Vec3 omega = r * Vec3{lb.x * invInertia_.x, lb.y * invInertia_.y, lb.z * invInertia_.z};
    const Vec3 arm = r * c.arm;
    const Vec3 p = s.position + arm;
    const Vec3& n = c.normal;

    BodyContactForce f;
    f.compression = c.depth - core::dot(p - c.point, n);  // the point moves, the surface stays
    Vec3 vc = s.momentum * invMass_ + core::cross(omega, arm);
    if (c.other) vc = vc - c.other->pointVelocity(p);
    f.normalVelocity = core::dot(vc, n);

    const BodyContactParams& cp = *c.params;
    const float x = std::clamp(f.compression, 0.0f, cp.maxCompression);
    float load;
    if (cp.kind == assets::DynamicsContact::Kind::Rigid) {
        const float ratio = cp.maxCompression > 0.0f ? x / cp.maxCompression : 1.0f;
        load = std::clamp((1.1f * ratio - 0.01f * f.normalVelocity) * c.weight, 0.0f, 1.1f * c.weight);
    } else {
        load = std::clamp(x * cp.stiffness - cp.damping * f.normalVelocity, 0.0f, cp.maxCompression * cp.stiffness);
    }
    f.normal = n * load;

    // Coulomb friction, plus a drag that grows with depth on steep faces.
    const Vec3 vt = vc - n * f.normalVelocity;
    const float l = length(vt);
    float friction = -(load * c.mu + (1.0f - std::fabs(n.y)) * f.compression * c.mu * 1000.0f);
    if (l < 1.0f) friction *= l;
    f.friction = vt * (friction / (l + kEpsilon));
    return f;
}

void Vehicle::collisionImpulses(float dt) {
    // Contacts with other cars first, then the track; only those already
    // deeper than MaxCompression, and never springs with Restitution -1.
    const Vec3 omega = inverseInertiaWorld(state_.angularMomentum);
    for (int pass = 0; pass < 2; ++pass) {
        for (const BodyContact& c : contacts_) {
            if ((pass == 0) != (c.other != nullptr)) continue;
            if (!(c.depth > c.params->maxCompression) || c.restitution < 0.0f) continue;
            const BodyContactForce f = bodyContactForces(c, state_);
            Vec3 linear{0, 0, 0}, angular{0, 0, 0};
            if (c.params->kind == assets::DynamicsContact::Kind::Rigid) {
                linear = f.friction * dt;  // friction again, as an impulse
                angular = c.normal * (std::clamp(-core::dot(omega, c.normal), -1.0f, 1.0f) * dt);
            }
            float approach = f.normalVelocity, restitution = c.restitution;
            if (pass == 0 && approach > 0.0f && approach < 1.0f) {
                // Separating slowly but still too deep: push apart at up to 0.3 m/s.
                approach = std::max(c.params->maxCompression - c.depth, -0.3f);
                restitution = 1.0f;
            }
            impulse(c, approach, restitution, linear, angular);
        }
        if (pass != 0) continue;
        // A tyre on another car deeper than its MaxCompression: a two-body
        // normal impulse (no friction or spin part).
        const Quat& q = state_.orientation;
        const Mat3 r = rotation(q.w, q.x, q.y, q.z);
        for (const Tyre& t : tyres_) {
            if (!t.hit || !t.other) continue;
            const Vec3 end = state_.position + r * t.end;
            const Vec3& n = t.groundNormal;
            const float compression = core::dot(t.groundPoint - end, n);
            float restitution = t.restitution * t.otherRestitution;
            if (!(compression > t.maxCompression) || restitution < 0.0f) continue;
            BodyContact c;
            c.normal = n;
            c.point = end + n * compression;
            c.depth = compression;
            c.other = t.other;
            float approach = core::dot(pointVelocity(c.point) - t.other->pointVelocity(c.point), n);
            if (approach > 0.0f && approach < 1.0f) {
                approach = std::max(t.maxCompression - compression, -0.3f);
                restitution = 1.0f;
            }
            impulse(c, approach, restitution, {0, 0, 0}, {0, 0, 0});
        }
    }
}

void Vehicle::impulse(const BodyContact& c, float v, float restitution, Vec3 linear, Vec3 angular) {
    // A hit's impulse. Bounces only above 2 m/s (fully from 5 m/s); hits turn the
    // car with a tenth of their torque (a twentieth above 6 m/s).
    if (v >= 0.0f) return;
    const float turn = v < -6.0f ? 0.05f : 0.1f;
    const float j = -(ramp(2.0f, -v, 5.0f) * restitution + 1.0f) * v;
    const Vec3& n = c.normal;
    const Vec3 ra = c.point - state_.position;
    float mass = core::dot(n, core::cross(inverseInertiaWorld(core::cross(ra, n)), ra)) + invMass_;
    if (!c.other) {
        const Vec3 push = n * (j / mass) + linear;
        state_.momentum = state_.momentum + push;
        state_.angularMomentum = state_.angularMomentum + core::cross(ra, push * turn) + angular;
        return;
    }
    Vehicle& b = *c.other;
    const Vec3 rb = c.point - b.state_.position;
    mass += core::dot(n, core::cross(b.inverseInertiaWorld(core::cross(rb, n)), rb)) + b.invMass_;
    const float J = j / mass;
    Vec3 pa = n * J + linear;
    Vec3 pb = -(n * J) - linear;
    // Hard hits throw both cars up.
    if (J > 30000.0f) {
        pa.y += 4500.0f;
        pb.y += 4500.0f;
    } else if (J > 10000.0f) {
        pa.y += 0.15f * J;
        pb.y += 0.15f * J;
    }
    state_.momentum = state_.momentum + pa;
    b.state_.momentum = b.state_.momentum + pb;
    state_.angularMomentum = state_.angularMomentum + core::cross(ra, pa * turn) + angular;
    b.state_.angularMomentum = b.state_.angularMomentum + core::cross(rb, pb * turn) - angular;
}

void Vehicle::projectOutOfContacts() {
    // The deepest track contact past its MaxCompression moves the car out
    // by half the excess, along its normal.
    const BodyContact* deepest = nullptr;
    float excess = 0.0f;
    for (const BodyContact& c : contacts_) {
        if (c.other || c.restitution < 0.0f) continue;
        const float x = bodyContactForces(c, state_).compression - c.params->maxCompression;
        if (x > 0.0f && x > excess) {
            excess = x;
            deepest = &c;
        }
    }
    if (deepest) state_.position = state_.position + deepest->normal * (0.5f * excess);
}

Vehicle::State Vehicle::advance(const State& s, const Derivative& d, float h) {
    State r = s;
    r.position = s.position + d.velocity * h;
    r.orientation = {s.orientation.w + d.spin.w * h, s.orientation.x + d.spin.x * h, s.orientation.y + d.spin.y * h,
                     s.orientation.z + d.spin.z * h};
    r.momentum = s.momentum + d.force * h;
    r.angularMomentum = s.angularMomentum + d.torque * h;
    r.engine = s.engine + d.engine * h;
    for (int i = 0; i < kMaxWheels; ++i) r.wheel[size_t(i)] = s.wheel[size_t(i)] + d.wheel[size_t(i)] * h;
    return r;
}

Vec3 limitSpin(Vec3 angularMomentum, Vec3 invInertia, float qw, float qx, float qy, float qz) {
    if (!(invInertia.x > 0 && invInertia.y > 0 && invInertia.z > 0)) return angularMomentum;
    constexpr float kRollPitch = 12.566371f, kYaw = 4.712389f;
    const Mat3 r = rotation(qw, qx, qy, qz);
    const Vec3 lb = r.transposed(angularMomentum);
    Vec3 w = r * Vec3{lb.x * invInertia.x, lb.y * invInertia.y, lb.z * invInertia.z};
    w = {std::clamp(w.x, -kRollPitch, kRollPitch), std::clamp(w.y, -kYaw, kYaw),
         std::clamp(w.z, -kRollPitch, kRollPitch)};
    const Vec3 wb = r.transposed(w);
    return r * Vec3{wb.x / invInertia.x, wb.y / invInertia.y, wb.z / invInertia.z};
}

void Vehicle::fix(State& s, const Quat& inertiaFrame) const {
    // Engine speed between the first and last torque curve points; nitro
    // raises the limit 1.45x.
    if (engine_.hasCurve()) s.engine = std::clamp(s.engine, engine_.idleSpeed(), engine_.limit(nitroOn_));
    // Momentum limits: +-150 m/s sideways, -100..+20 m/s vertically.
    s.momentum.x = std::clamp(s.momentum.x, -150.0f * mass_, 150.0f * mass_);
    s.momentum.y = std::clamp(s.momentum.y, -100.0f * mass_, 20.0f * mass_);
    s.momentum.z = std::clamp(s.momentum.z, -150.0f * mass_, 150.0f * mass_);
    Quat& q = s.orientation;
    const float n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
    if (n > 0) q = {q.w / n, q.x / n, q.y / n, q.z / n};
    // As the game does, through the world inertia of the state evaluated
    // last, not this one's own orientation.
    const Quat& f = inertiaFrame;
    s.angularMomentum = limitSpin(s.angularMomentum, invInertia_, f.w, f.x, f.y, f.z);
    Coupling::lockWheels(clutch_, gearbox_, drivenWheels_, s.engine, s.wheel.data());
}

namespace {

// The body at one evaluation: its rotation and motion (world).
struct BodyMotion {
    Mat3 rotation;
    Vec3 position, velocity, angularVelocity;
};

// One tyre on the ground (docs/formats/car-dynamics.md, "Tyre contacts" and
// "Tyre model"): the suspension's push along the ground normal and the tyre's
// grip, with what the wheel effects read.
struct TyrePatch {
    Vec3 contact;  // world (m)
    Vec3 arm;      // from the centre of gravity, world
    Vec3 pointVelocity;
    float compression = 0;  // the spring's, clamped (m)
    float load = 0;         // N, along the ground normal
    Vec3 grip;              // the tyre's force, body frame (N)
    Vec3 slipVelocity;      // body frame
    float slip = 0, groundSpeed = 0;
};

TyrePatch tyrePatch(const TyreContact& t, const assets::DynamicsWheel& wheel, float spin, float steer,
                    const BodyMotion& body, float localGravity, float drivenThrottle, Vec3 groundVelocity) {
    TyrePatch p;
    const Mat3& r = body.rotation;
    const float radius = wheel.radius;
    const Vec3 n = t.groundNormal;
    const Vec3 end = body.position + r * t.end;
    const float compression = core::dot(t.groundPoint - end, n);
    p.contact = end + n * std::max(0.0f, compression);
    p.arm = p.contact - body.position;
    p.pointVelocity = body.velocity + core::cross(body.angularVelocity, p.arm) - groundVelocity;

    // Spring and damper along the ground normal.
    p.compression = std::clamp(compression, 0.0f, t.maxCompression);
    p.load = std::clamp(p.compression * t.stiffness - t.damping * core::dot(p.pointVelocity, n), 0.0f,
                        t.maxCompression * t.stiffness);

    // The tyre's force, in the body frame: the Magic Formula while it grips,
    // sliding friction for the rest, faded between them.
    const Vec3 nb = r.transposed(n);
    Vec3 fb{0, 0, 0};
    const float lg = localGravity, invLg = lg != 0 ? 1.0f / lg : 0.0f;
    const float fn = p.load * invLg;
    const bool reverse = spin < 0.0f;
    float fade = 0.0f, kappa = 0.0f, groundSpeed = 0.0f;
    if (nb.y > 0.0f) {
        Vec3 axisX{1, 0, 0}, axisZ{0, 0, 1};
        if (steer != 0.0f) {
            axisX = core::normalize(projectOnPlane({std::cos(steer), 0, -std::sin(steer)}, nb));
            axisZ = core::normalize(projectOnPlane({std::sin(steer), 0, std::cos(steer)}, nb));
        }
        const Vec3 vt = projectOnPlane(r.transposed(p.pointVelocity), nb);
        const float speed = length(vt);
        fade = ramp(8.0f, speed, 10.0f);
        const float heading = steer != 0.0f ? std::atan2(axisZ.x, axisZ.z) : 0.0f;
        float alpha;
        if (!reverse) {
            alpha = heading - std::atan2(vt.x, vt.z);
            groundSpeed = speed * std::cos(alpha);
            kappa = longitudinalSlip(spin, radius, speed, alpha);
        } else {
            alpha = heading - std::atan2(-vt.x, -vt.z);
            groundSpeed = -speed * std::cos(alpha);
            kappa = longitudinalSlip(-spin, radius, speed, alpha);
        }
        const float flat = n.y;  // how level the ground is
        if (fade > 0.0f) {
            fade *= 1.0f - ramp(0.3f, std::fabs(alpha), 1.0f);
            fade *= kappa > 0.0f ? 1.0f - ramp(0.7f, kappa, 1.0f) : ramp(-0.9f, kappa, -0.6f);
            fade = flat <= 0.8f ? 0.0f : (flat - 0.8f) * 5.0f * fade;
            if (fade > 0.0f) {
                const TyreForce f = tyreForce(t.model, kappa, alpha, fn + kEpsilon);
                const float s2 = reverse ? -1.0f : 1.0f;
                if (steer == 0.0f) {
                    fb.x += s2 * f.lateral * fade;
                    fb.z += s2 * f.longitudinal * fade;
                    // As the game has it: reversing on an unsteered wheel
                    // cancels the longitudinal force again.
                    if (reverse) fb.z += f.longitudinal * fade;
                } else {
                    fb = fb + (axisX * f.lateral + axisZ * f.longitudinal) * (s2 * fade);
                }
            }
        }
        // Sliding friction for what the Magic Formula does not cover.
        p.slipVelocity = steer == 0.0f ? vt - Vec3{0, 0, spin * radius} : vt - axisZ * (spin * radius);
        if (fade < 1.0f) {
            const float l = length(p.slipVelocity);
            const Vec3 dir = p.slipVelocity * (1.0f / (l + kEpsilon));
            float f = -(fn * t.mu * t.surfaceMu);
            if (kappa < -0.9f || speed < 8.0f) {
                f *= 0.4f;
            } else if (kappa > 1.0f && drivenThrottle > 0.5f) {
                f *= 0.1f;
            }
            if (l < 1.0f) f *= l;
            fb = fb + dir * (f * (1.0f - fade));
        }
        fb = fb * lg;
        if (flat < 0.1f) fb = {0, 0, 0};
    }
    p.grip = fb;
    p.slip = kappa;
    p.groundSpeed = groundSpeed;
    return p;
}

// Within one step a wheel's torque may not carry it past standing still
// (when its brakes outweigh the tyre) or past rolling freely with the ground
// (when the tyre outweighs them): the torque is cut to what reaches that.
float limitWheelTorque(float total, float resistance, float fromTyre, float spin, float rollingSpin, float step) {
    const float target = std::fabs(resistance) >= std::fabs(fromTyre) ? 0.0f : rollingSpin;
    const float change = step * total;
    if (change == 0.0f) return 0.0f;
    const float f = (target - spin) / change;
    if (f >= 0.0f && f < 1e-7f) return 0.0f;
    if (f > 0.0f && f < 1.0f) return total * f;
    return total;
}

} // namespace

Vehicle::Derivative Vehicle::evaluate(const State& s, float dt) {
    const Quat& q = s.orientation;
    BodyMotion body;
    body.rotation = rotation(q.w, q.x, q.y, q.z);
    const Mat3& r = body.rotation;
    body.position = s.position;
    body.velocity = s.momentum * invMass_;
    const Vec3 lb = r.transposed(s.angularMomentum);
    body.angularVelocity = r * Vec3{lb.x * invInertia_.x, lb.y * invInertia_.y, lb.z * invInertia_.z};
    const Vec3 v = body.velocity;

    // The body's force and torque, world: gravity (10 m/s^2 x LocalGravity)
    // and the external push, then each contact's at its arm.
    Vec3 force{0, -10.0f * localGravity_ * gravityMass_, 0};
    Vec3 torque{0, 0, 0};
    force = force + r * externalForce_;
    torque = torque + r * externalTorque_;
    auto apply = [&](Vec3 f, Vec3 arm, float weight) {
        force = force + f;
        torque = torque + core::cross(arm, f) * weight;
    };

    // Each wheel's torques: from the tyre on the ground, and the brakes and
    // axle friction resisting its spin.
    std::array<float, kMaxWheels> fromTyre{}, resistance{}, wheelTorque{};

    for (Wheel& w : wheels_) {
        w.info.contact = false;
        w.info.load = w.info.lateralForce = w.info.compression = 0.0f;
        w.info.flat = w.info.contactSpeed = 0.0f;
        w.info.slipVelocity = {0, 0, 0};
    }
    for (Tyre& t : tyres_) {
        if (!t.hit) continue;
        const size_t i = size_t(t.wheel);
        Wheel& w = wheels_[i];
        const float steer = w.params.maxSteerAngle * steering_;
        // On another car the ground moves: the tyre works on the speed
        // between them.
        Vec3 groundVelocity{0, 0, 0};
        if (t.other) {
            const Vec3 end = body.position + r * t.end;
            groundVelocity = t.other->pointVelocity(
                end + t.groundNormal * std::max(0.0f, core::dot(t.groundPoint - end, t.groundNormal)));
        }
        // The throttle reaches this tyre's grip if the wheel at its place in
        // the hit list is driven (docs/formats/car-dynamics.md, "Tyre model").
        const float drivenThrottle = listDriven(t) ? throttle_ : 0.0f;
        const TyrePatch p =
            tyrePatch(t, w.params, s.wheel[i], steer, body, localGravity_, drivenThrottle, groundVelocity);
        apply(t.groundNormal * p.load, p.arm, 1.0f);
        apply(r * p.grip, p.arm, 0.5f);  // tyre forces turn the body with half their torque
        // The tyre's push along the wheel slows or speeds the wheel.
        fromTyre[i] -= (std::sin(steer) * p.grip.x + std::cos(steer) * p.grip.z) * w.params.radius;

        t.slip = p.slip;
        t.groundSpeed = p.groundSpeed;
        w.info.flat = t.groundNormal.y;
        w.info.contactSpeed = length(p.pointVelocity);
        w.info.slipVelocity = p.slipVelocity;
        w.info.contactPoint = p.contact;
        w.info.contact = true;
        w.info.surfaceType = t.surfaceType;
        w.info.load = p.load;
        w.info.slip = p.slip;
        w.info.lateralForce = std::cos(steer) * p.grip.x - std::sin(steer) * p.grip.z;
        w.info.compression = p.compression;
    }

    // Body contacts: their normal force and friction, full torque.
    for (const BodyContact& c : contacts_) {
        const BodyContactForce f = bodyContactForces(c, s);
        apply(f.normal + f.friction, r * c.arm, 1.0f);
    }

    // Airfoils: their force x |v|^2 at their point, both turning with the
    // car; their drag adds to the car's. Air drag: -v/|v| x |v|^2 x the drag
    // x the slipstream factor, at the centre of gravity.
    const float speed2 = core::dot(v, v);
    float drag = drag_;
    for (const Airfoil& a : airfoils_) {
        apply(r * (a.force * speed2), r * a.arm, 1.0f);
        drag += a.drag;
    }
    force = force - v * (speed2 * drag * slipstream_ / (length(v) + kEpsilon));

    // The wheels: the tyre's torque plus what resists the spin.
    for (size_t i = 0; i < wheels_.size(); ++i) {
        const Wheel& w = wheels_[i];
        resistance[i] -=
            (w.params.brakeMu * w.brake + w.params.handbrakeMu * w.handbrake + w.params.axleMu) * sign(s.wheel[i]);
        wheelTorque[i] = fromTyre[i] + resistance[i];
    }

    // The engine (it burns fuel unless the clutch is slipping in gear) and
    // the drivetrain between it and the driven wheels.
    Engine::Demand demand;
    demand.throttle = throttle_;
    demand.combustion = !clutch_.slipping() || !gearbox_.inGear();
    demand.turbo = upgrades_.turbo;
    demand.nitro = nitroOn_;
    demand.nitroFactor = upgrades_.nitroTorque;
    demand.nitroLeft = nitroLeft_ > 0.0f;
    float engineTorque = engine_.torque(s.engine, demand);
    engineTorque_ = engineTorque;
    Coupling::transmit(clutch_, gearbox_, drivenWheels_, s.engine, s.wheel.data(), engineTorque, wheelTorque.data());

    for (const Tyre& t : tyres_) {
        if (!t.hit) continue;
        const size_t i = size_t(t.wheel);
        const Wheel& w = wheels_[i];
        wheelTorque[i] = limitWheelTorque(wheelTorque[i], resistance[i], fromTyre[i], s.wheel[i],
                                          t.groundSpeed / w.params.radius, dt * w.invInertia);
    }

    // Derivatives.
    Derivative d;
    d.velocity = v;
    const Vec3& omega = body.angularVelocity;
    const Quat w0{0, omega.x, omega.y, omega.z};  // q' = 1/2 (0, omega) q
    d.spin = {0.5f * (w0.w * q.w - w0.x * q.x - w0.y * q.y - w0.z * q.z),
              0.5f * (w0.w * q.x + w0.x * q.w + w0.y * q.z - w0.z * q.y),
              0.5f * (w0.w * q.y - w0.x * q.z + w0.y * q.w + w0.z * q.x),
              0.5f * (w0.w * q.z + w0.x * q.y - w0.y * q.x + w0.z * q.w)};
    d.force = force;
    d.torque = torque;
    d.engine = Coupling::engineAcceleration(clutch_, gearbox_, engine_, drivenWheels_, engineTorque);
    for (size_t i = 0; i < wheels_.size(); ++i) d.wheel[i] = wheelTorque[i] * wheels_[i].invInertia;
    return d;
}

bool Vehicle::listDriven(const Tyre& t) const {
    return t.listIndex >= 0 && size_t(t.listIndex) < wheels_.size() && wheels_[size_t(t.listIndex)].params.drive;
}

void Vehicle::drivingAids(float dt, const VehicleControls& c) {
    const Vec3 v = velocity();
    const float speed2 = core::dot(v, v);
    float throttle = c.throttle;

    // Brakes, with ABS releasing a wheel that locks (slip below -0.15).
    absActive_ = false;
    if (!abs_ || speed2 <= 200.0f || c.brake <= 0.0f) {
        for (Wheel& w : wheels_) w.brake = c.brake;
    } else {
        for (const Tyre& t : tyres_) {
            if (!t.hit) continue;
            Wheel& w = wheels_[size_t(t.wheel)];
            if (t.slip < -0.15f) {
                w.brake = 0.0f;
                absActive_ = true;
            } else {
                w.brake += (c.brake - w.brake) * dt * 15.0f;
            }
            w.brake = std::max(std::clamp(w.brake, 0.0f, 1.0f), 0.05f);
        }
    }
    for (Wheel& w : wheels_) w.handbrake = c.handbrake;

    // Driven wheels that spin get braked off throttle (always, not ASR).
    // The largest slip is read by place in the hit list, as the tyre grip
    // reads "driven".
    float maxSlip = 0.0f;
    for (const Tyre& t : tyres_) {
        if (!t.hit) continue;
        if (listDriven(t)) maxSlip = std::max(maxSlip, t.slip);
        Wheel& w = wheels_[size_t(t.wheel)];
        if (!w.params.drive) continue;
        if (t.slip > 0.05f) w.brake = std::max(w.brake, 1.0f - throttle);
        w.brake *= 1.0f - 0.5f * throttle;
    }

    // ASR: cut the throttle as the driven wheels spin. Off when steering
    // hard at low speed. (The game has a second mode, threshold 0.6, for a
    // game mode not used here.)
    asrActive_ = false;
    if (asr_ && speed2 > 1.0f && throttle > 0.0f && asrFactor_ > 0.0f &&
        !(std::fabs(steering_) >= 0.75f && forwardSpeed() <= 8.94f)) {
        if (maxSlip > (1.0f - asrFactor_) * 3.0f + 0.2f) {
            asrActive_ = true;
            throttle = std::min(throttle, 1.0f - std::min(maxSlip, 1.0f));
        }
    }
    throttle_ = throttle;
    if (maxSlip < 0.8f) automaticGearbox(dt);
}

void Vehicle::automaticGearbox(float dt) {
    if (!automatic) return;
    const float rpmNow = rpm();
    const float vz = forwardSpeed();
    const int gear = gearbox_.gear();
    const float top = engine_.powerRangeMax();
    shiftTimer_ = std::max(shiftTimer_ - dt, 0.0f);
    if (throttle_ > 0.0f && gear != 0 && clutch_.locked()) {
        if (rpmNow > top * 1.02f && gear < gearCount() - 1) {
            if (gear == 2 && std::fabs(steering_) > 0.5f && vz < 12.0f) return;  // no 1->2 turning slowly
            shiftTimer_ = 1.5f;
            if (vz > 0.894f || gear < 2) setGear(gear + 1);
        } else if (throttle_ > 0.6f && rpmNow < 0.75f * top && gear > 2 && shiftTimer_ == 0.0f) {
            setGear(gear - 1);  // kick-down
        }
    } else if (throttle_ < 0.1f && rpmNow < 0.6f * top && gear > 2 && clutch_.locked() && shiftTimer_ == 0.0f) {
        shiftTimer_ = 0.5f;
        setGear(gear - 1);
    }
}

void Vehicle::limitTilt() {
    // The angles as the game keeps them, R = Ry(yaw) Rx(pitch) Rz(roll):
    // pitch about the car's side axis (> 0 nose down), roll about its nose.
    const Quat& q = state_.orientation;
    const Mat3 r = rotation(q.w, q.x, q.y, q.z);
    float pitch = -std::asin(std::clamp(r.r[1].z, -1.0f, 1.0f));
    const float yaw = std::atan2(r.r[0].z, r.r[2].z);
    float roll = std::atan2(r.r[1].x, r.r[1].y);
    constexpr float kPi = 3.14159265f;
    // The roll spring, -40000 N m per pi radians, in the car's frame (the
    // game's pitch term, -40000 max(0, (pitch/pi)^2 - 0.3), cannot act: an
    // arcsine stays within pi/2).
    addExternalForce({0, 0, 0}, {0, 0, -40000.0f * roll / kPi});
    constexpr float kLimit = 1.0471976f;  // 60 degrees
    const bool pitchOver = pitch > kLimit || pitch < -kLimit;
    const bool rollOver = roll > kLimit || roll < -kLimit;
    if (!pitchOver && !rollOver) return;
    pitch = std::clamp(pitch, -kLimit, kLimit);
    roll = std::clamp(roll, -kLimit, kLimit);
    // The world angular momentum's x (pitch) or z (roll) part zeroed.
    if (pitchOver) state_.angularMomentum.x = 0;
    if (rollOver) state_.angularMomentum.z = 0;
    // Rebuilt as qx(pitch) qy(yaw) qz(roll), Rx Ry Rz: not the order the
    // angles were read in, so pitch and roll mix unless pitch or yaw is 0
    // (the game's own, in 1.0 and 1.1).
    const auto mul = [](const Quat& a, const Quat& b) {
        return Quat{a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z, a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                    a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w};
    };
    const Quat qx{std::cos(pitch * 0.5f), std::sin(pitch * 0.5f), 0, 0};
    const Quat qy{std::cos(yaw * 0.5f), 0, std::sin(yaw * 0.5f), 0};
    const Quat qz{std::cos(roll * 0.5f), 0, 0, std::sin(roll * 0.5f)};
    Quat n = mul(mul(qx, qy), qz);
    const float len = std::sqrt(n.w * n.w + n.x * n.x + n.y * n.y + n.z * n.z);
    n = {n.w / len, n.x / len, n.y / len, n.z / len};
    state_.orientation = n;
    updateWheelCentres();
}

void Vehicle::scrape(float seconds) {
    const bool track = std::any_of(contacts_.begin(), contacts_.end(), [](const BodyContact& c) { return !c.other; });
    if (!track) return;
    const float speed = length(state_.momentum * invMass_);
    if (!(speed > 20.0f)) return;
    const float cut = std::clamp(30.0f * seconds, 0.0f, speed);
    state_.momentum = state_.momentum * ((speed - cut) / (speed + 1.1920929e-7f));
}

void Vehicle::step(float seconds, const VehicleControls& controls, const CollisionMesh* ground,
                   const std::vector<Vehicle*>& others) {
    const float dt = seconds * timeFactor_;
    if (dt <= 0.0f) return;
    steering_ = std::clamp(controls.steering, -1.0f, 1.0f);
    brakePedal_ = std::clamp(controls.brake, 0.0f, 1.0f);
    nitroOn_ = controls.nitro && nitroLeft_ > 0.0f;
    if (nitroOn_) nitroLeft_ = std::max(nitroLeft_ - dt * 2.5f, 0.0f);

    drivingAids(dt, controls);
    castRays(ground);
    collide(ground, others);
    collisionImpulses(dt);

    // RK4, the car's integrator method 2; every stage gets
    // the full step.
    // Each stage's limits use the orientation evaluated before it.
    const State s0 = state_;
    const Derivative k1 = evaluate(s0, dt);
    State s1 = advance(s0, k1, dt * 0.5f);
    fix(s1, s0.orientation);
    const Derivative k2 = evaluate(s1, dt);
    State s2 = advance(s0, k2, dt * 0.5f);
    fix(s2, s1.orientation);
    const Derivative k3 = evaluate(s2, dt);
    State s3 = advance(s0, k3, dt);
    fix(s3, s2.orientation);
    const Derivative k4 = evaluate(s3, dt);
    Derivative sum;
    sum.velocity = (k1.velocity + (k2.velocity + k3.velocity) * 2.0f + k4.velocity);
    sum.spin = {
        k1.spin.w + 2 * (k2.spin.w + k3.spin.w) + k4.spin.w, k1.spin.x + 2 * (k2.spin.x + k3.spin.x) + k4.spin.x,
        k1.spin.y + 2 * (k2.spin.y + k3.spin.y) + k4.spin.y, k1.spin.z + 2 * (k2.spin.z + k3.spin.z) + k4.spin.z};
    sum.force = k1.force + (k2.force + k3.force) * 2.0f + k4.force;
    sum.torque = k1.torque + (k2.torque + k3.torque) * 2.0f + k4.torque;
    sum.engine = k1.engine + 2 * (k2.engine + k3.engine) + k4.engine;
    for (size_t i = 0; i < kMaxWheels; ++i) sum.wheel[i] = k1.wheel[i] + 2 * (k2.wheel[i] + k3.wheel[i]) + k4.wheel[i];
    state_ = advance(s0, sum, dt / 6.0f);
    fix(state_, s3.orientation);
    projectOutOfContacts();
    // The creep killer: below 0.3 m/s the body loses 2 m/s^2 of its speed
    // (its spin kept); slower than one step of that, it turns round with
    // what is left over, as the game codes it. docs/formats/car-dynamics.md,
    // "Contacts".
    {
        const float s = length(state_.momentum * invMass_);
        if (s < 0.3f) state_.momentum = state_.momentum * ((s - 2.0f * dt) / (s + 1.1920929e-7f));
    }
    for (size_t i = 0; i < wheels_.size(); ++i) wheels_[i].info.spin = state_.wheel[i];
    updateWheelCentres();
    externalForce_ = externalTorque_ = {0, 0, 0};

    // The clutch (clutchRate); it opens off the throttle near idle revs
    // (below 1.01 x the curve's first point).
    const float rate = clutchRate();
    const bool idling = engine_.hasCurve() && rpm() < engine_.idleSpeed() * 9.64479f;
    clutch_.update(throttle_ > 0.0f, idling, rate, dt);
}

} // namespace physics
