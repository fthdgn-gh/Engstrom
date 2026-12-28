#pragma once

// What a career is made from and never saves (docs/formats/career.md, "Data
// files"): the crews, crew mates and challenges from scripts.dat, the first
// garage, the cars of the game's car table with their cardefs values, the
// part catalogue, and the tables of config/career.toml. Read once when a
// career is entered.

#include "assets/car/car_defs.h"
#include "assets/career/career_files.h"
#include "game/career/career_options.h"
#include "game/career/career_state.h"
#include "game/race/championship.h"
#include "game/race/race_car.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace game::career {

// A car of the game's car table (config/car-table.toml): index 1..52; an
// added car after them (docs/formats/career.md, "Added cars").
struct CareerCar {
    std::string id;
    const assets::CarDef* def = nullptr;  // null when cardefs lacks it
    int value = 0;
    bool soldUsed = false;
    int country = 0;                   // index in config/career.toml `countries` (0 NONE)
    int make = 0;                      // index in `makes`
    int drive = 0;                     // 0 FWD, 1 RWD, 2 4WD
    int tier = 0;                      // the dealer's
    bool dealer = true;                // sold at the dealer (an added car: with CareerUnlockRaces)
    bool rivals = true;                // in the rivals' pool (an added car: UsedByCareerAI)
    std::array<int, 9> visualParts{};  // each visual slot's list length (assets::partList)
};

struct UnlockEntry {
    enum class Kind { Part, Visual, Paint };
    Kind kind = Kind::Part;
    int slot = 0, level = 0;
};

// A crew route resolved: its route id (config/record-routes.toml slot) and km.
struct RouteRef {
    int id = 0;
    float km = 0;
};

struct CrewData {
    assets::CrewFile file;
    std::vector<RouteRef> circuits, p2p, cruises, sprints;
    std::array<assets::CrewChallengeFile, assets::kCrewChallenges> challenges{};
    std::array<int, assets::kCrewChallenges> challengeCar{};  // car table index of each
    int prefCountry = 0, prefMake = 0;                        // CarPref as indices
};

inline constexpr int kGameMakes = 18;  // config/career.toml's makes, NONE first

struct CareerData {
    std::array<CrewData, kCrews> crews;
    std::array<assets::CrewMateFile, kMates> mates{};
    std::vector<std::pair<std::string, assets::Paint>> startingGarage;

    // [0] = NONE, 1..52 the game's, then the added cars: those of
    // J1CustomCars' custom_cars.ini at its numbers (53 + its order), then
    // the others in cardefs.txt's order.
    std::vector<CareerCar> cars = std::vector<CareerCar>(kCarTable);
    int toolCars = 0;  // of them, custom_cars.ini's (53 .. 53 + toolCars - 1)
    std::shared_ptr<const PartsData> parts;
    std::vector<uint32_t> palette;  // cardefs [BeginColour] base colours, 0xAARRGGBB
    std::vector<uint32_t> neonColours, decalColours, wheelColours;

    // config/career.toml
    std::array<std::string, kCrews> crewNames;
    std::array<float, kCrews> sideBetStakes{};
    std::array<int, kCrews> classLimits{};
    std::array<int, kCrews> crewVinyls{};  // a rival crew's vinyl: the DECAL list's size less this
    std::array<float, 9> classPrizeFactors{};
    std::array<int, 7> classBhp{};
    std::array<int, 4> rightsRespect{};
    std::vector<UnlockEntry> unlocks;
    std::vector<std::string> countries, makes;  // makes: the game's, then custom_manufacturers.ini's
    std::vector<std::string> makeNames;         // a make's name when the game has no text for it, else ""
    std::vector<std::string> districts;         // by district number
    std::vector<int> hostTrackCosts, hostLaps;
    std::vector<int> phonePrices;  // by phone model 0..5
    std::vector<std::array<int, 3>> hostPrizeTiers;
    int eliminations = 0;                // one race in this many (config/elimination.toml); 0 none
    bool hostEliminations = false;       // HOST offers them
    ChampionshipSettings championships;  // likewise (config/championship.toml)
    CareerOptions options;               // config/career-options.toml (a mod's)
    // cmsflyers.txt: each crew's flyer text colour (0xAARRGGBB) and the
    // player's colours by crew logo.
    std::array<uint32_t, kCrews> flyerColours{};
    std::vector<uint32_t> playerFlyerColours;
    std::array<std::string, kCrews> crewLogos;  // cmsflyers.txt Logo, by crew
    // A track's district number (0 none).
    int districtOf(const std::string& track) const;
    std::map<std::string, int> dealerTiers;  // by lower-case car id
    // The advice's values the game computes in hidden code (config/career.toml
    // [advice-open]; docs/formats/career.md, "Advice").
    struct AdviceOpen {
        int challengeImproved = 5;  // a crew challenge's car beaten by a stronger one
        int prototypeMods = 4;      // PROTOTYPE MODS
        int noRaceRight = 4;        // OMEGA TAU / PUBLIC CHAOS without the crew's RACE right
        int noPinkRight = 3;        // ... with it, without PINK SLIP
        int lordzThirdAny = 0;      // THE LORDZ's third search takes any event status (non-zero)
    } adviceOpen;

    // A car's power as the record keeps it (bhp; game::carPower) with the
    // performance parts `parts` (indices per category, -1 stock) and the
    // engine chip (1 neutral).
    std::function<float(int car, const std::array<int8_t, kSlots>& parts, float chip)> power;
    // A car's J1CustomCars gearbox variants (its dynamics file's; empty
    // for none).
    std::function<std::vector<assets::GearboxVariant>(int car)> gearboxes;

    // A make's name: the game's text (`line(193 + make)`), or a
    // custom_manufacturers.ini make's own.
    template <typename Line>
    std::string makeText(int make, const Line& line) const {
        if (make > 0 && size_t(make) < makeNames.size() && !makeNames[size_t(make)].empty())
            return makeNames[size_t(make)];
        return line(193 + std::clamp(make, 0, kGameMakes - 1));
    }
    // A car's name: the game's text (`line(211 + car)`), or an added car's
    // own (its J1CustomCars or cardefs.txt name).
    template <typename Line>
    std::string carText(int car, const Line& line) const {
        if (car >= kCarTable && size_t(car) < cars.size()) {
            const CareerCar& c = cars[size_t(car)];
            return c.def ? c.def->displayName : c.id;
        }
        return line(211 + std::clamp(car, 0, kCarTable - 1));
    }

    // The car table index of `id` (any case); 0 when none.
    int carIndex(const std::string& id) const;
    std::map<std::string, int> carByName;  // lower-case id -> index
    // A power's class: 0..7 (docs/formats/career.md, "Events").
    int classOf(float bhp) const;
};

// config/career.toml's tables into `data` (`text` is the file, `source`
// its name). Throws core::ParseError on a malformed entry.
void readCareerConfig(CareerData& data, const std::string& text, const std::string& source);

// From the install's scripts.dat and the port's config files; mods' copies
// first. Throws std::runtime_error when a file is missing.
std::shared_ptr<const CareerData> loadCareerData(const std::string& installDir);

} // namespace game::career
