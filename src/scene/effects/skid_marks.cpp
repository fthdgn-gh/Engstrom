#include "scene/effects/skid_marks.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>

namespace scene {

namespace {

constexpr size_t kShortRibbon = 4;  // ageing drops a ribbon cut shorter than this

constexpr float kSpacing2 = 5000.0f;       // a point every 70.7 cm of horizontal travel (squared, cm²)
constexpr float kLift = 10.0f;             // ribbons sit this far above the contact point (cm)
constexpr size_t kRibbonPoints = 26;       // points a ribbon holds at most
constexpr int kRibbonsPerWheel = 240;      // shared by the race's cars
constexpr float kWidthBase = 117.0f;       // half-width before START_SIZE: 117 ..
constexpr float kWidthJitter = 10.0f;      // .. 127
constexpr float kBoundsPad = 200.0f;       // a ribbon's bounding sphere's pad (cm)
constexpr float kLodScale = 1.0e6f;        // LOD_OFF_MUL's unit: a horizontal distance squared (cm²)
constexpr float kPartnerInAir = 0.5f;      // added to a wheel whose axle partner is off the ground
constexpr int kPartner[4] = {1, 0, 3, 2};  // the other wheel on the axle
constexpr bool kLeftSide[4] = {true, false, true, false};

uint8_t toByte(float strength) {
    return uint8_t(std::trunc(255.0f * std::clamp(strength, 0.0f, 1.0f)));
}

float horizontalDistance2(const core::Vec3& a, const core::Vec3& b) {
    const float dx = a.x - b.x, dz = a.z - b.z;
    return dx * dx + dz * dz;
}

} // namespace

SkidMarks::SkidMarks(const assets::EffectDef& tarmac, DefinitionFor definitionFor, int cars, uint32_t seed)
    : definitionFor_(std::move(definitionFor)), random_(seed ? seed : 1) {
    cars = std::max(1, cars);
    // NUM_POINTS shared by the cars, less the one step the game's history
    // never uses (docs/formats/effects.md, "Skid marks").
    keep_ = size_t(std::max(2, tarmac.points / cars - 1));
    maxRibbons_ = size_t(std::max(1, kRibbonsPerWheel / cars));
    for (Laying& wheel : wheels_) wheel.look = wheel.ground = &tarmac;
}

float SkidMarks::random01() {
    return float(random_() - random_.min()) / (float(random_.max() - random_.min()) + 1.0f);
}

size_t SkidMarks::points() const {
    size_t n = 0;
    for (const Laying& wheel : wheels_) {
        for (const Ribbon& ribbon : wheel.ribbons) n += ribbon.marks.size();
    }
    return n;
}

void SkidMarks::openRibbon(Laying& wheel, const Mark& first) {
    if (wheel.ribbons.size() == maxRibbons_) wheel.ribbons.pop_front();
    Ribbon ribbon;
    ribbon.def = wheel.look;
    ribbon.marks.push_back(first);
    wheel.ribbons.push_back(std::move(ribbon));
    wheel.open = true;
}

void SkidMarks::forgetOld() {
    // A car keeps its last `keep_` points' worth of marks; a ribbon that
    // ageing cuts below kShortRibbon points goes whole.
    for (Laying& wheel : wheels_) {
        while (!wheel.ribbons.empty()) {
            Ribbon& oldest = wheel.ribbons.front();
            bool cut = false;
            while (!oldest.marks.empty() && oldest.marks.front().laid + keep_ <= laid_) {
                oldest.marks.pop_front();
                cut = true;
            }
            const bool beingLaid = wheel.open && wheel.ribbons.size() == 1;
            const size_t least = cut && !beingLaid ? kShortRibbon : 2;
            if (oldest.marks.size() >= least || (beingLaid && !oldest.marks.empty())) break;
            if (beingLaid) wheel.open = false;
            wheel.ribbons.pop_front();
        }
    }
}

void SkidMarks::update(const std::array<Wheel, 4>& wheels, bool laying) {
    // A new ground: its definition takes over the marks a frame later, and
    // the mark being laid goes on as a new ribbon in the new look.
    std::array<bool, 4> newLook{};
    for (size_t w = 0; w < 4; ++w) {
        Laying& lay = wheels_[w];
        if (lay.switching) {
            lay.switching = false;
            newLook[w] = lay.ground != lay.look;
            lay.look = lay.ground;
        }
        const Wheel& wheel = wheels[w];
        if (wheel.contact && wheel.surface >= 0 && wheel.surface != lay.surface) {
            lay.surface = wheel.surface;
            if (const assets::EffectDef* def = definitionFor_(wheel.surface)) lay.ground = def;
            lay.switching = lay.ground != lay.look;
        }
    }

    // How hard each wheel marks: its slide and spin; the edge towards its
    // axle partner shares the partner's when that one is in the air or
    // sliding, and a wheel whose partner is in the air marks harder.
    std::array<float, 4> amount{};
    for (size_t w = 0; w < 4; ++w) {
        const Wheel& wheel = wheels[w];
        amount[w] = wheel.contact ? std::clamp(wheel.slide + wheel.spin, 0.0f, 1.0f) : 0.0f;
    }
    std::array<float, 4> left{}, right{};
    std::array<bool, 4> on{};
    bool addPoint = false;
    for (size_t w = 0; w < 4; ++w) {
        const Wheel& wheel = wheels[w];
        Laying& lay = wheels_[w];
        float own = amount[w], shared = amount[w];
        const Wheel& partner = wheels[size_t(kPartner[w])];
        if (!partner.contact || partner.slide != 0.0f) {
            shared = (amount[size_t(kPartner[w])] + own) * 0.5f;
            if (!partner.contact) own += kPartnerInAir;
        }
        left[w] = kLeftSide[w] ? own : shared;
        right[w] = kLeftSide[w] ? shared : own;
        on[w] = laying && wheel.contact && left[w] + right[w] >= lay.look->triggerLevel;
        // A point is added for the whole car when a mark starts or stops, or
        // a marking wheel has gone 70.7 cm since its last one.
        if (on[w] != lay.open) addPoint = true;
        if (on[w] && lay.open && horizontalDistance2(wheel.point, lay.lastPoint) > kSpacing2) addPoint = true;
    }

    auto strengths = [&](size_t w, Mark& m) {
        const Laying& lay = wheels_[w];
        const float trigger = lay.look->triggerLevel;
        const float scale = trigger < 1.0f ? 1.0f / (1.0f - trigger) : 0.0f;
        m.left = toByte((left[w] + lay.look->minAmount - trigger) * scale * lay.brightness[0]);
        m.right = toByte((right[w] + lay.look->minAmount - trigger) * scale * lay.brightness[1]);
    };
    auto newPoint = [&](size_t w) {
        // A point's own shading and width: BRIGHTNESS_RANGE darkens each edge
        // at random, the width varies 117..127 (x START_SIZE).
        Laying& lay = wheels_[w];
        const float range = lay.look->brightnessRange;
        lay.brightness[0] = 1.0f - range + range * random01();
        lay.brightness[1] = 1.0f - range + range * random01();
        Mark m;
        m.at = wheels[w].point;
        m.halfWidth = kWidthBase + kWidthJitter * random01();
        m.laid = laid_;
        strengths(w, m);
        return m;
    };

    if (addPoint) ++laid_;
    for (size_t w = 0; w < 4; ++w) {
        Laying& lay = wheels_[w];
        if (!on[w]) {
            lay.open = false;  // the mark ends where it was last laid
            continue;
        }
        if (!lay.open) {
            // A mark starts: its first point fades in (MIN_AMOUNT), the second
            // follows the wheel.
            Mark first = newPoint(w);
            first.left = first.right = uint8_t(std::clamp(std::round(lay.look->minAmount), 0.0f, 255.0f));
            openRibbon(lay, first);
            lay.ribbons.back().marks.push_back(newPoint(w));
            lay.lastPoint = wheels[w].point;
            continue;
        }
        // The mark goes on: its newest point follows the wheel.
        Ribbon* ribbon = &lay.ribbons.back();
        Mark& tip = ribbon->marks.back();
        tip.at = wheels[w].point;
        strengths(w, tip);
        if (newLook[w] || (addPoint && ribbon->marks.size() >= kRibbonPoints)) {
            // A new look, or a full ribbon: carry on in a new one from here.
            const Mark from = tip;
            openRibbon(lay, from);
            ribbon = &lay.ribbons.back();
        }
        if (addPoint) {
            ribbon->marks.back().laid = laid_;
            ribbon->marks.push_back(newPoint(w));
            lay.lastPoint = wheels[w].point;
        }
    }
    forgetOld();
}

void SkidMarks::ribbons(const core::Vec3& eye, std::vector<SkidRibbon>& out) const {
    for (size_t w = 0; w < 4; ++w) {
        for (const Ribbon& ribbon : wheels_[w].ribbons) {
            const std::deque<Mark>& marks = ribbon.marks;
            if (marks.size() < 2 || !ribbon.def) continue;
            const assets::EffectDef& def = *ribbon.def;

            // Within LOD_OFF_MUL of the camera, by the ribbon's bounding
            // sphere (padded 200 cm), horizontally.
            core::Vec3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
            for (const Mark& m : marks) {
                lo = {std::min(lo.x, m.at.x), std::min(lo.y, m.at.y), std::min(lo.z, m.at.z)};
                hi = {std::max(hi.x, m.at.x), std::max(hi.y, m.at.y), std::max(hi.z, m.at.z)};
            }
            const core::Vec3 centre = (lo + hi) * 0.5f, half = (hi - lo) * 0.5f;
            const float radius = std::sqrt(core::dot(half, half)) + kBoundsPad;
            if (horizontalDistance2(eye, centre) - radius * radius > def.lodOffMul * kLodScale) continue;

            // Each point lifted 10 cm, its edges across the travel there; the
            // right edge's strength on the + side. Alpha = strength x
            // COLOUR_START's alpha.
            SkidRibbon out1;
            out1.def = ribbon.def;
            const float alphaScale = def.colourStart[3] / 255.0f;
            core::Vec3 travel{0, 0, 1};
            for (size_t j = 0; j < marks.size(); ++j) {
                const core::Vec3& a = marks[j > 0 ? j - 1 : 0].at;
                const core::Vec3& b = marks[j + 1 < marks.size() ? j + 1 : j].at;
                const float d2 = horizontalDistance2(b, a);
                if (d2 > 1e-6f) {
                    const float inv = 1.0f / std::sqrt(d2);
                    travel = {(b.x - a.x) * inv, 0.0f, (b.z - a.z) * inv};
                }
                const Mark& m = marks[j];
                const float width = m.halfWidth * def.startSize;
                const core::Vec3 across{travel.z * width, 0.0f, -travel.x * width};
                const core::Vec3 p = m.at + core::Vec3{0.0f, kLift, 0.0f};
                SkidRibbon::Point point;
                point.plus = p + across;
                point.minus = p - across;
                point.alphaPlus = uint8_t(std::lround(m.right * alphaScale));
                point.alphaMinus = uint8_t(std::lround(m.left * alphaScale));
                point.u = float(j % 2);
                out1.points.push_back(point);
            }
            out.push_back(std::move(out1));
        }
    }
}

SkidMarkRenderer::~SkidMarkRenderer() {
    for (gfx::MeshId mesh : meshes_) device_.destroyMesh(mesh);
}

void SkidMarkRenderer::draw(const std::vector<SkidRibbon>& ribbons) {
    // Batched by material: two vertices a point, v 0 on the + edge.
    std::map<std::string, std::pair<std::vector<gfx::Vertex>, std::vector<uint16_t>>> batches;
    for (const SkidRibbon& ribbon : ribbons) {
        auto& [vertices, indices] = batches[ribbon.def->material];
        for (size_t j = 0; j < ribbon.points.size(); ++j) {
            const SkidRibbon::Point& point = ribbon.points[j];
            if (vertices.size() + 2 > 0xffff) break;
            const uint16_t base = uint16_t(vertices.size());
            for (int side = 0; side < 2; ++side) {
                gfx::Vertex v{};
                const core::Vec3& q = side == 0 ? point.plus : point.minus;
                v.position[0] = q.x, v.position[1] = q.y, v.position[2] = q.z;
                v.normal[1] = 1;
                for (int c = 0; c < 3; ++c) v.colour[c] = uint8_t(std::trunc(ribbon.def->colourStart[size_t(c)]));
                v.colour[3] = side == 0 ? point.alphaPlus : point.alphaMinus;
                v.uv[0] = point.u, v.uv[1] = float(side);
                vertices.push_back(v);
            }
            if (j > 0) {
                for (int i : {-2, -1, 0, 0, -1, 1}) indices.push_back(uint16_t(base + i));
            }
        }
    }
    // One stream mesh a batch, refilled each frame (more made as needed).
    size_t used = 0;
    for (auto& [material, batch] : batches) {
        if (batch.second.empty()) continue;
        if (used == meshes_.size()) meshes_.push_back(device_.createStreamMesh());
        gfx::DrawCall call = materials_.get(material);
        call.mesh = meshes_[used++];
        device_.updateStreamMesh(call.mesh, batch.first, batch.second);
        call.indexCount = uint32_t(batch.second.size());
        device_.draw(call);
    }
}

} // namespace scene
