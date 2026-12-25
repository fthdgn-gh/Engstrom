#include "play/free_roam_city.h"

#include "assets/track/city_layout.h"
#include "core/log.h"
#include "game/race/race_track.h"

#include <exception>
#include <utility>
#include <vector>

namespace play {

std::unique_ptr<scene::CityScene> loadCity(gfx::Device& device, const std::string& gameDir, const std::string& track,
                                           size_t route) {
    try {
        const assets::CityLayout layout = assets::readCityLayout();
        std::vector<scene::CityScene::Part> parts;
        for (game::CityDistrict& d : game::loadCityDistricts(gameDir, layout, track, route))
            parts.push_back({d.track, d.route, std::move(d.district)});
        if (parts.empty()) return nullptr;
        return std::make_unique<scene::CityScene>(device, gameDir, layout, std::move(parts));
    } catch (const std::exception& e) {
        core::logWarning(std::string("city: ") + e.what() + "; the district alone");
        return nullptr;
    }
}

} // namespace play
