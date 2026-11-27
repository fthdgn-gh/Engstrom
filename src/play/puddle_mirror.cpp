#include "play/puddle_mirror.h"

#include <cmath>
#include <cstdint>

namespace play {

namespace {

constexpr uint32_t kSize = 256;  // the display settings' defaults

} // namespace

PuddleMirror::PuddleMirror(gfx::Device& device) : device_(device) {
    texture_ = device_.createRenderTexture(kSize, kSize);
}

PuddleMirror::~PuddleMirror() {
    if (texture_) device_.destroyTexture(texture_);
}

bool PuddleMirror::render(const gfx::FrameParams& main, float aspect, const scene::TrackModel& track,
                          const physics::CollisionMesh* ground, bool drawTrack,
                          const std::function<void(gfx::Device&)>& streaks) {
    gfx::FrameParams frame = main;
    frame.target = {};
    frame.target.texture = texture_;
    // The main view's lens, squeezed into the square (the puddles undo it).
    frame.fovX = main.fovX > 0.0f ? main.fovX : 2.0f * std::atan(std::tan(main.fovY * 0.5f) * aspect);
    for (float& c : frame.clearColour) c = 0.0f;
    frame.environmentMap = 0;
    frame.water = {};
    frame.mirrored = true;

    // The plane: the highest ground on the camera's vertical (the game casts
    // from 1e6 cm; here from 500 m above the camera, as far
    // as the port's ray goes); the far plane: the route's reflection distance.
    float h = 0.0f;
    const core::Vec3 eye = main.cameraPosition;
    const bool plane = ground && ground->groundHeight(eye.x, eye.z, eye.y + 50000.0f, h);
    // With ground and a reflection distance (wet): the sky, and the track
    // unless the REFLECTION option is 0.
    const bool draw = plane && track.reflectionDistance() > 0.0f;
    if (draw) frame.zFar = std::max(frame.zNear * 2.0f, track.reflectionDistance());
    if (!device_.beginFrame(frame)) return plane;
    if (draw) track.drawMirrored(device_, h, drawTrack);
    // Then the wet-road streaks of the light flares, while the
    // mirror is still the target.
    if (streaks) streaks(device_);
    device_.endFrame();
    return plane;
}

} // namespace play
