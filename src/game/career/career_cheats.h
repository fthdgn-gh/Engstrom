#pragma once
// The CHEATS page's career codes (docs/formats/front-end.md, "Extras"):
// what the game's cheat table does to the career it holds. The game's
// shipped table disables them (their first letter replaced by "1", which
// the page cannot enter); config/cheats.toml lists them by their original
// codes.

#include <string>

namespace game::career {

class Career;

// DOSH: the player's money set to 10,000,000.
void cheatMoney(Career& career);
// RESP: every rival crew at 2000 respect with the HOST right, its leader a
// phone contact; their respect applied (rights granted), the notes dropped.
void cheatRespect(Career& career);
// CARS: every car's upgrades and styling unlocked (performance parts to
// Prototype), and one new car of each model added until the garage holds 55.
void cheatAllCars(Career& career);
// CREW: every crew mate not yet in the crew joins.
void cheatFullCrew(Career& career, const std::string& playerName);
// ALL.: the arcade's unlock (the caller's), then the four above, and the
// rivals' skill offset at its maximum (0).
void cheatAll(Career& career, const std::string& playerName);

} // namespace game::career
