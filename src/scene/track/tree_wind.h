#pragma once

// The Tree-Standard program's wind and lighting. A tree
// material holds four sway vectors whose components are sin(time x speed
// + phase) x magnitude, with magnitudes, speeds and phases drawn at random
// between its properties' minima and maxima when it loads. Each object
// mixes the four by its own random weights (C_VSC_RANDOM), and the vertex
// shader moves each vertex by its distance from the object's origin x its
// colour x that mix (gfx::Shading::Tree). The weights also pick the
// object's light: diffuse = Min + w.x (Max - Min), ambient likewise by w.y.
// Docs: docs/formats/material-programs.md, "Tree-Standard".

#include "core/math.h"

#include <array>
#include <cstdint>

namespace scene {

struct TreeWind {
    // From the properties: colours 0-1 as stored (B, G, R bytes / 255) for
    // Diffuse 2x Min/Max and Ambient 4x Min/Max; magnitudes as written
    // (x 0.01 here); speeds in radians a second. `seed` picks the table
    // (the game uses rand(); its values cannot be matched).
    struct Properties {
        float diffuseMin[3], diffuseMax[3], ambientMin[3], ambientMax[3];
        float minXZ, maxXZ, minY, maxY, minSpeed, maxSpeed;
    };
    static TreeWind make(const Properties& p, uint32_t seed);

    // This instant's sway vectors (C_VSC_USER c56..c59), model space.
    void sway(double seconds, float out[4][3]) const;
    // An object's light factors from its weights.
    void light(const float weights[4], float diffuse[3], float ambient[3]) const;
    // Whether it moves at all (many tree materials have every magnitude 0).
    bool moves() const;

    std::array<std::array<float, 3>, 4> magnitude{}, speed{}, phase{};
    float diffuseMin[3] = {1, 1, 1}, diffuseRange[3] = {}, ambientMin[3] = {1, 1, 1}, ambientRange[3] = {};
};

// An object's four weights in 0..1 (C_VSC_RANDOM). The game draws them with
// rand() / 32767 for each instance as it loads a layer and uploads them
// with the instance's draw for effects marked USERANDOM; they differ from load to load.
// Here they come from the instance's position, so each tree keeps its own.
std::array<float, 4> treeWeights(const core::Vec3& position);

} // namespace scene
