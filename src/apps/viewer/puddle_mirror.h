#pragma once

// The puddles' mirror (docs/formats/effects.md,
// "Water"): each frame, before the main view, the scene is drawn reflected
// about the ground under the camera, as the main view's camera sees it,
// into a 256 x 256 texture cleared to black: the track, the sky and the
// lights' streaks (no cars: the game has none). The puddles
// (gfx::Shading::Water) read it back at their own screen place.

#include "gfx/device.h"
#include "physics/collision_mesh.h"
#include "scene/track/track_model.h"

#include <functional>

namespace viewer {

class PuddleMirror {
public:
    explicit PuddleMirror(gfx::Device& device);
    ~PuddleMirror();
    PuddleMirror(const PuddleMirror&) = delete;
    PuddleMirror& operator=(const PuddleMirror&) = delete;

    // Renders it for the main frame `main` (camera, lens, atmosphere set up;
    // `aspect` the window's width over height). When the track has a
    // reflection distance (wet) and there is ground under the camera: the
    // sky flipped, and with `drawTrack` (the game's REFLECTION option not 0)
    // the track mirrored about that ground (TrackModel::drawMirrored).
    // False when there is no ground to mirror about (no `ground`: a track
    // viewed without a race); the mirror is black then.
    // `streaks` draws the lights' wet-road streaks into it afterwards (the
    // game draws them whatever the option and the ground).
    bool render(const gfx::FrameParams& main, float aspect, const scene::TrackModel& track,
                const physics::CollisionMesh* ground, bool drawTrack, const std::function<void(gfx::Device&)>& streaks);

    gfx::TextureId texture() const { return texture_; }

private:
    gfx::Device& device_;
    gfx::TextureId texture_ = 0;
};

} // namespace viewer
