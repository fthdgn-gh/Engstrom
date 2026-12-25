// Tests for config/city.toml (assets::readCityLayout): the districts' places,
// and what counts as a district's far view.

#include "assets/track/city_layout.h"
#include "core/layers.h"

#include <cmath>
#include <cstdio>
#include <filesystem>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

} // namespace

int main() {
    core::Layers layers;
    layers.portDir = std::filesystem::path(ENGSTROM_CONFIG_DIR).parent_path().string();
    core::setLayers(layers);

    const assets::CityLayout layout = assets::readCityLayout();
    check(layout.districts.size() == 8, "eight districts");
    check(layout.streets.size() == 3, "three streets the model has not");
    check(layout.ways.size() >= 15, "the intersections");

    const auto* westside = layout.find("Angel Westside");
    check(westside && westside == layout.find("West Anderson"), "West Anderson is Angel Westside's place");
    check(!layout.find("nowhere"), "no place for another track");

    // Campbell Hills is turned a quarter: its x runs along the city's z.
    if (const auto* hills = layout.find("Campbell Hills")) {
        const core::Vec3 o = hills->place.transformPoint({0, 0, 0}), x = hills->place.transformPoint({100, 0, 0});
        check(std::fabs(o.x - 401874.0f) < 1.0f && std::fabs(o.z + 401169.0f) < 1.0f, "Campbell Hills' place");
        check(std::fabs(x.x - o.x) < 0.1f && std::fabs(x.z - o.z - 100.0f) < 0.1f, "and its turn");
    } else {
        check(false, "Campbell Hills' place");
    }

    check(layout.isBackdrop("Far_Hills01"), "hills are far view");
    check(!layout.isBackdrop("road_patch"), "the ground is not");
    check(layout.isGround("road_patch"), "a patch is ground");
    return failures ? 1 : 0;
}
