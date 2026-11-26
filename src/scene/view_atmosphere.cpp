#include "scene/view_atmosphere.h"

#include <cmath>
#include <string>

namespace scene {

gfx::Atmosphere viewAtmosphere(const assets::AtmosphereFile& atm) {
    gfx::Atmosphere a;
    constexpr float kLightScale = 255.0f / 511.0f;
    constexpr float kRadiansPerDegree = 0.017452778f;
    atm.colour("AmbientColour", a.ambient);
    for (float& c : a.ambient) c *= kLightScale;
    for (int i = 0; i < 3; ++i) {
        const std::string n = std::to_string(i + 1);
        atm.colour("LightColour" + n, a.lights[i].colour);
        for (float& c : a.lights[i].colour) c *= kLightScale;
        float elevation = 90.0f, azimuth = 0.0f;
        atm.angles("LightDirection" + n, elevation, azimuth);
        const float e = elevation * kRadiansPerDegree, z = azimuth * kRadiansPerDegree;
        a.lights[i].direction = {std::cos(e) * std::sin(z), -std::sin(e), std::cos(e) * std::cos(z)};
    }
    // (Unsorted here already: the cars' colours are the same.)
    for (int i = 0; i < 2; ++i)
        for (int c = 0; c < 3; ++c) a.unsortedColour[i][c] = a.lights[i].colour[c];
    atm.colour("FogColourFront", a.fogColour);
    // Fog: exponential, 0.5 / FogFar per cm of view depth (the game's
    // FOGDENSITY); FogNear, FogMin and FogMax play no part. None when FogFar
    // is unset (FLT_MAX in the game).
    const float fogFar = atm.number("FogFar");
    a.fogDensity = fogFar > 0.0f && fogFar < 1.0e30f ? 0.5f / fogFar : 0.0f;
    return a;
}

} // namespace scene
