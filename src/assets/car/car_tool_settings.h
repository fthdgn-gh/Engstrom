#pragma once

// The car settings of the J1CustomCars mod tool for the original game
// (docs/port/modding.md, "Cars from the modding tools"): text files in the
// install's plugins/J1CustomCars/ folder.
//
//   custom_cars.ini           the cars it adds, ids 53, 54, ... in block order
//   default_cars.ini          changes to the game's own cars
//   custom_manufacturers.ini  makes it adds, ids 18, 19, ... in block order
//
// A block is `[BeginCar] <id>` ... `[EndCar]` (`[BeginManufacturer] <id>`
// ... `[EndManufacturer]`); a line is a key and a value, apart by spaces or
// `=`, keys in any case; `#` and `;` start a comment.

#include "assets/car/car_defs.h"
#include "assets/car/car_dynamics.h"
#include "assets/frontend/car_groups.h"

#include <optional>
#include <string>
#include <vector>

namespace core {
class GameFiles;
}

namespace assets {

struct ToolCar {
    std::string id;
    std::optional<std::string> name;       // Name "...": an added car's name
    std::optional<CarDef::Drive> drive;    // Drive FWD | RWD | 4WD | AWD
    std::optional<int> careerUnlockRaces;  // CareerUnlockRaces <races>
    std::optional<bool> usedByCareerAI;    // UsedByCareerAI true | false
};

struct ToolManufacturer {
    std::string id;  // as cardefs.txt's MANUFACTURER, ui/textures/ui_<id> the logo
    std::string name;
};

struct CarToolSettings {
    std::vector<ToolCar> customCars;   // custom_cars.ini, in its order
    std::vector<ToolCar> defaultCars;  // default_cars.ini
    std::vector<ToolManufacturer> manufacturers;
};

// One file's [BeginCar] blocks; what is wrong goes to `problems` as
// "<source> line N: ..." and the line is left out.
std::vector<ToolCar> parseToolCars(const std::string& text, const std::string& source,
                                   std::vector<std::string>* problems = nullptr);
std::vector<ToolManufacturer> parseToolManufacturers(const std::string& text, const std::string& source,
                                                     std::vector<std::string>* problems = nullptr);

// The install's files (any missing: none of its settings); problems logged.
CarToolSettings readCarToolSettings(const core::GameFiles& files);

// Applies the settings to the cars: custom_cars.ini's to cars that are not
// the game's (`stock`: the game's car ids, any case), default_cars.ini's to
// the game's, as the tool does. Names only for added cars.
void applyCarToolSettings(CarDefs& defs, const CarToolSettings& settings, const std::vector<std::string>& stock);

// cardefs.txt with the mods' cars (readCarDefsText) and the install's tool
// settings applied: what the menus and races read. Null without cardefs.txt.
std::optional<CarDefs> loadCarDefs(core::GameFiles& files);

// The game's own car ids (config/car-table.toml's places 0 .. 52, NONE's
// included: cardefs.txt has a block for it).
std::vector<std::string> stockCarIds();

// Custom race's groups with the added cars (not `stock`), as OpenJuice
// lists them: one in no group joins the last (ALL CARS), unless
// custom_cars.ini lists it (J1CustomCars places its cars in
// arcadeunlock.txt itself, or leaves them out); one with ARCADE FALSE
// leaves every group.
void addToolCarGroups(CarGroups& groups, const CarDefs& defs, const std::vector<std::string>& stock);

// Sets the physics file's driven wheels as `drive` says (front 0, 1; rear
// 2, 3); Drive::File leaves them.
void applyDrive(CarDynamics& dynamics, CarDef::Drive drive);

} // namespace assets
