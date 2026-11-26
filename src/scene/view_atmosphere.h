#pragma once

// The lights and fog of an atmosphere file (.atm) for a 3D view of the menus
// (the race list's turntable and map; docs/formats/track.md, "`.atm`:
// atmosphere"): the ambient and the three lights as the file gives them,
// uploaded as value / 511 and doubled by the shaders, and the fog as the
// race's (exponential, 0.5 / FogFar). The track's renderer sorts its lights first (its own
// quirk); whether a menu view does too is open, and here they are taken in
// the file's order.

#include "assets/track/atmosphere.h"
#include "gfx/device.h"

namespace scene {

gfx::Atmosphere viewAtmosphere(const assets::AtmosphereFile& atm);

} // namespace scene
