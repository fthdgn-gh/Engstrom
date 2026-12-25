#pragma once

// The race HUD's map (hud_race's MAP3D element): the route's map model
// (models.dat ui_<world>_map.boh, a white ribbon of the road in track
// space) and a ui_map_car marker on every car, seen from the game's map
// camera. Format and camera: docs/formats/ui-windows.md, "The race map".

#include "assets/car/boh_model.h"
#include "core/game_files.h"
#include "core/math.h"
#include "gfx/device.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace scene {

class RaceMap {
public:
    // `world`: the route's world without ".wld", e.g. "campbell_R1".
    // Throws std::runtime_error when the route has no map model.
    RaceMap(gfx::Device& device, const std::string& installDir, const std::string& world);
    // Free roam's: ribbons along these lines (assets::District::roadLines).
    RaceMap(gfx::Device& device, const std::string& installDir,
            const std::vector<std::vector<std::array<float, 3>>>& roads);
    ~RaceMap();
    RaceMap(const RaceMap&) = delete;
    RaceMap& operator=(const RaceMap&) = delete;

    struct Marker {
        core::Vec3 position;          // track space, cm
        float colour[3] = {1, 0, 0};  // the car's paint
    };

    // Draws into the rectangle (x, y, width, height in pixels of a
    // screenWidth x screenHeight screen), clipped to it. `aspect`: the
    // view's width over height as the layout means it (4:3 units). The
    // camera follows `player` (cm), facing the way it does (`forward`, any
    // length; only x and z count). Markers are drawn in order, so the
    // player's goes last, on top, as in the game.
    void draw(gfx::Device& device, const float rect[4], float screenWidth, float screenHeight, float aspect,
              core::Vec3 player, core::Vec3 forward, const std::vector<Marker>& markers) const;

    // The scene's lights (the track's atmosphere), which light the markers:
    // their material, Coloured Spec ABlend, is lit (docs/formats/ui-windows.md).
    void setLights(const gfx::Atmosphere& atmosphere);

private:
    struct Part {
        gfx::MeshId mesh = 0;
        uint32_t indexCount = 0;
        gfx::TextureId texture = 0;
        float colour[4] = {1, 1, 1, 1};
        // Lit by the scene's lights (Coloured Spec ABlend): the vertices are
        // kept to bake the lighting into their colours (setLights).
        bool lit = false;
        std::vector<gfx::Vertex> vertices;
        std::vector<uint16_t> indices;
        core::Mat4 transform = core::Mat4::identity();  // the model's nodes
    };
    // A model's meshes (models.dat <name>.boh, mesh.dat <mesh>.d8m) with
    // their materials (mats\<group>.pmd). Throws when the model is missing.
    std::vector<Part> loadModel(const std::string& name);
    void openFiles();
    Part ribbons(const std::vector<std::vector<std::array<float, 3>>>& roads);
    void addNode(const assets::BohNode& node, const core::Mat4& parent, std::vector<Part>& parts);
    gfx::TextureId texture(const std::string& path);

    gfx::Device& device_;
    core::GameFiles files_;
    float height_ = 0;  // the camera's, over the ground
    std::vector<Part> map_;
    std::vector<Part> marker_;
    std::map<std::string, gfx::TextureId> textures_;
};

} // namespace scene
