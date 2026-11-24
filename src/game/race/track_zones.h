#pragma once

// The track's tunnel and reverb zones: .dlh marker nodes named tunnel* or
// reverb* (gathered as the track loads), a box or a sphere each.
// The camera asks every frame:
//   - is the camera in a tunnel? Then it is sheltered: no
//     rain, splashes or drops on the screen, the rain loop fades out and
//     the followed car's road noise takes the dry tarmac sample;
//   - is the followed car in a reverb zone, or the camera in a tunnel? Then
//     the car's sounds get a reverb send of 0.5 (0.75 in a tunnel). Not
//     ported: the port's mixer has no reverb.
// Downtown Angel City has two tunnels, East Angel Island two reverb zones.
// Docs: docs/formats/track.md, "Tunnels and reverb zones".

#include "assets/track/track_files.h"
#include "core/math.h"

#include <string>
#include <vector>

namespace game {

// A marker node's box or sphere, placed: whether a point is inside (a box in
// its own frame, corners included; a sphere by its distance to the placed
// centre, radius unscaled).
struct MarkerShape {
    assets::DlhMarker shape;
    core::Mat4 toLocal;  // box: world to the node's frame
    core::Vec3 centre;   // sphere: the centre in world space
    // False (and nothing made) unless the marker is a box or a sphere.
    static bool of(const assets::DlhMarker& shape, const core::Mat4& transform, MarkerShape& out);
    bool contains(core::Vec3 point) const;
};

class TrackZones {
public:
    enum class Kind { Tunnel, Reverb };

    // Adds a marker placed at `transform` (world space) if its name makes
    // it a zone (the game compares the first 6 letters, any case).
    void add(const std::string& name, const assets::DlhMarker& shape, const core::Mat4& transform);

    // Whether `point` (cm) is inside a zone of the kind: a box tests the
    // point in its own frame, corners included; a sphere its distance to the
    // placed centre, radius unscaled.
    bool inside(Kind kind, core::Vec3 point) const;

    size_t size() const { return zones_.size(); }

private:
    struct Zone {
        Kind kind;
        MarkerShape area;
    };
    std::vector<Zone> zones_;
};

} // namespace game
