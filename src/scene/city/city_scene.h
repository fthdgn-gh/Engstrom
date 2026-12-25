#pragma once

// The whole city round the district free roam starts in: the other
// districts' tracks at their places, and the city model's own streets and
// buildings between them (CityGround). docs/port/free-roam.md.

#include "assets/track/city_layout.h"
#include "assets/track/district.h"
#include "core/game_files.h"
#include "gfx/device.h"
#include "scene/city/city_ground.h"
#include "scene/environment.h"
#include "scene/frustum.h"
#include "scene/prop_materials.h"
#include "scene/track/tree_wind.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace scene {

class TrackModel;

class CityScene {
public:
    struct Part {
        std::string track;
        size_t route = 0;           // the one drawn whole (Show Off's)
        assets::District district;  // its routes joined
    };

    // `parts`: the districts, the one started in first. Makes the ground
    // and leads the streets through every district (District::setStreets), so
    // the start's track is to be loaded after this, with district(). Throws
    // std::runtime_error when the city's model or place is missing.
    CityScene(gfx::Device& device, const std::string& installDir, assets::CityLayout layout, std::vector<Part> parts);
    ~CityScene();
    CityScene(const CityScene&) = delete;
    CityScene& operator=(const CityScene&) = delete;

    const assets::District& district() const { return parts_[0].district; }  // the start's
    const assets::CityLayout& layout() const { return layout_; }
    const CityGround& ground() const { return *ground_; }

    // The other districts' tracks and the city's meshes. What they hold
    // (lamps, flares, effects, zones) is added to the start's.
    void load(TrackModel& start, const std::string& timeOfDay, bool wet, const std::string& atmosphere);

    void update(double seconds);
    void animate(float seconds);
    void setDistanceCulling(bool on);
    void setDetail(float scale, float renderer);
    // The frame `start` set up: its light, fog and camera.
    void setView(const gfx::FrameParams& frame);
    // Everything, the start's track too: the farthest first.
    void draw(gfx::Device& device, const TrackModel& start) const;
    // Round `centre`, into a car's reflection.
    void drawEnvironment(gfx::Device& device, const core::Vec3& centre, const CubeFace& face) const;

private:
    struct Mesh {
        gfx::DrawCall call;
        core::Vec3 centre;
        float radius = 0;
        std::optional<TreeWind> wind;
    };
    struct Placed {
        std::unique_ptr<TrackModel> track;
        core::Vec3 centre;
    };
    gfx::TextureId barrierTexture_ = 0;
    void makeMeshes();
    void drawMeshes(gfx::Device& device, bool blended) const;

    gfx::Device& device_;
    std::string installDir_;
    core::GameFiles files_;
    assets::CityLayout layout_;
    std::vector<Part> parts_;
    std::unique_ptr<CityGround> ground_;
    PropMaterials materials_;
    std::vector<Mesh> meshes_;
    std::vector<Placed> tracks_;
    Frustum frustum_;
    core::Vec3 camera_{0, 0, 0};
};

} // namespace scene
