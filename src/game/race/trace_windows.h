#pragma once

// The fidelity check's windows (docs/port/fidelity.md): from each sample of
// a drive trace, Engstrom's car is put in that sample's state, driven with
// the trace's controls for a short while, and compared with the trace's
// sample there. Short windows keep the comparison about the handling: a
// whole drive run open-loop drifts apart however good the physics is.

#include "game/race/drive_trace.h"
#include "physics/collision_mesh.h"
#include "physics/vehicle.h"

#include <string>
#include <vector>

namespace game {

struct WindowOptions {
    float length = 0.5f;        // seconds driven before comparing
    float stride = 0.25f;       // seconds between window starts
    float step = 1.0f / 60.0f;  // blended traces: their key gaps are split into steps this long
};

// What a window was doing, from the trace and the car at its start; the
// first that applies.
enum class WindowKind { Contact, Air, Braking, Cornering, Slow, Straight };
const char* windowKindName(WindowKind kind);

struct WindowError {
    float start = 0, length = 0;  // seconds (trace time)
    WindowKind kind = WindowKind::Straight;
    // At the window's end, Engstrom's car less the trace's:
    float position = 0;  // cm apart (the centres of gravity)
    float heading = 0;   // degrees, about the vertical
    float speed = 0;     // m/s along the nose
    float lateral = 0;   // m/s across (sideways slide)
    float yawRate = 0;   // degrees/s
    float rpm = 0;
};

// The car is made from `prototype` (as the race tunes it) for every window.
std::vector<WindowError> compareWindows(const DriveTrace& trace, const physics::Vehicle& prototype,
                                        const physics::CollisionMesh* ground, const WindowOptions& options = {});

// A summary per kind: the count and the median and 90th percentile of each
// error's size, as printed lines.
std::vector<std::string> summarizeWindows(const std::vector<WindowError>& windows);

} // namespace game
