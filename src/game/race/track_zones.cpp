#include "game/race/track_zones.h"

#include "core/text.h"

#include <cmath>

namespace game {

void TrackZones::add(const std::string& name, const assets::DlhMarker& shape, const core::Mat4& transform) {
    const std::string prefix = core::toLower(name.substr(0, 6));
    Kind kind;
    if (prefix == "tunnel") {
        kind = Kind::Tunnel;
    } else if (prefix == "reverb") {
        kind = Kind::Reverb;
    } else {
        return;
    }
    Zone z{kind, {}};
    if (MarkerShape::of(shape, transform, z.area)) zones_.push_back(z);
}

bool MarkerShape::of(const assets::DlhMarker& shape, const core::Mat4& transform, MarkerShape& out) {
    if (shape.kind != assets::DlhMarker::Box && shape.kind != assets::DlhMarker::Sphere) return false;
    out.shape = shape;
    out.toLocal = core::affineInverse(transform);
    out.centre = transform.transformPoint({shape.centre[0], shape.centre[1], shape.centre[2]});
    return true;
}

bool MarkerShape::contains(core::Vec3 point) const {
    if (shape.kind == assets::DlhMarker::Box) {
        const core::Vec3 p = toLocal.transformPoint(point);
        const float* lo = shape.min;
        const float* hi = shape.max;
        return lo[0] <= p.x && p.x <= hi[0] && lo[1] <= p.y && p.y <= hi[1] && lo[2] <= p.z && p.z <= hi[2];
    }
    const core::Vec3 d = point - centre;
    return std::sqrt(core::dot(d, d)) <= shape.radius;
}

bool TrackZones::inside(Kind kind, core::Vec3 point) const {
    for (const Zone& z : zones_) {
        if (z.kind == kind && z.area.contains(point)) return true;
    }
    return false;
}

} // namespace game
