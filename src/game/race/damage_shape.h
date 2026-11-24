#pragma once

// Reads the meshes a car's deformer registers (game::DamageShape) from its
// stock model: the chassis, the stock bumpers, bonnet and skirts at their
// attachment points, and the sponsor decal.

#include "core/game_files.h"
#include "game/race/car_damage.h"

#include <string>

namespace game {

// `files` must have scripts.dat (cardefs.txt), the mesh archives and the
// car's archive mounted. An empty shape (no damage) if the model is missing.
DamageShape loadDamageShape(core::GameFiles& files, const std::string& car);

} // namespace game
