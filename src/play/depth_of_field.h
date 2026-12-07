#pragma once

// The game's depth of field (the DOF option; docs/formats/effects.md,
// "Depth of field"): only on the TV director's trackside shots and the
// replay's NEXT CAR hold. Not a smooth blur: the previous frame's image,
// shrunk to 512 x 256, is laid back over the scene in four hard steps by
// depth, two planes behind the focus and two in front of it, each by an
// alpha of its own. The focus is the followed car's point 1 m up.

#include "core/math.h"
#include "gfx/device.h"

namespace play {

class DepthOfField {
public:
    explicit DepthOfField(gfx::Device& device);
    ~DepthOfField();
    DepthOfField(const DepthOfField&) = delete;
    DepthOfField& operator=(const DepthOfField&) = delete;

    // Before the scene's frame: the previous frame's image (0: none, and
    // the frame gets no depth of field) shrunk into the small image.
    // Returns whether blend() may run this frame.
    bool prepare(gfx::TextureId previous);

    struct View {
        core::Mat4 matrix = core::Mat4::identity();  // world to view (left-handed, +z ahead)
        float fovX = 0, fovY = 0;                    // radians
        float zNear = 1, zFar = 1;                   // the frame's clip planes, cm
        core::Vec3 focus;                            // the point in focus, world cm
    };
    // Inside the scene's frame, after the scene (and the motion blur): the
    // small image over it, by depth.
    void blend(const View& view);

    // The view depth of each step's plane for a focus `focus` cm ahead, in
    // the order the game draws them (behind: k +10, +4.5; in front: -12,
    // -20), and its alpha; a depth of 0: the plane is nearer than the game's
    // near plane (the step touches nothing).
    struct Step {
        float depth;
        uint8_t alpha;
        bool nearer;  // the step blurs what is nearer than its plane
    };
    static void steps(float focus, Step out[4]);

private:
    gfx::Device& device_;
    gfx::TextureId small_ = 0;
    gfx::MeshId shrink_ = 0;  // the full-screen quad sampling 1/256 up and left
    gfx::MeshId planes_ = 0;  // the four planes' quads (stream mesh)
};

} // namespace play
