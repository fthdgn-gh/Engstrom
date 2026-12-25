#pragma once

// Free roam over the whole city (docs/port/free-roam.md): which tracks it
// is made of, and their districts.

#include "gfx/device.h"
#include "scene/city/city_scene.h"

#include <memory>
#include <string>

namespace play {

// The city with `track` first, started on its route `route`. Null (with a
// line in the log) when a track has no place in it or files are missing: the
// district alone is driven then.
std::unique_ptr<scene::CityScene> loadCity(gfx::Device& device, const std::string& gameDir, const std::string& track,
                                           size_t route);

} // namespace play
