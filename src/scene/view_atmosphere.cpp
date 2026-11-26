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
    atm.colour("FogColourFront", a.fogColour);
    a.fogNear = atm.number("FogNear");
    a.fogFar = atm.number("FogFar");
    a.fogNearAmount = atm.number("FogMin") / 255.0f;
    a.fogFarAmount = atm.number("FogMax") / 255.0f;
    return a;
}

} // namespace scene
