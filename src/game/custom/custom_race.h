#pragma once

// Custom race (docs/formats/game-modes.md, "Custom race"): the choices its
// screens make, the order of its setup pages, what each page offers, and
// the race they build. The game's one single-player race outside arcade
// and career; it unlocks nothing.

#include "game/arcade/arcade_unlocks.h"
#include "game/race/race_spec.h"

#include <functional>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace game {

// FreeRoam: SOLO over a whole district (docs/port/free-roam.md), where a
// mod's config/free-roam.toml says `offered = true`.
// Elimination: likewise, a race (docs/port/elimination.md) where a mod's
// config/elimination.toml says so; its cars set its laps.
// Championship: likewise, several races for points (docs/port/championship.md,
// config/championship.toml), each on its own route.
enum class CustomType { Race, Sprint, ShowOff, Solo, FreeRoam, Elimination, Championship };
struct FreeRoamSettings {
    bool offered = false;
    float nitrousWait = 5, nitrousFill = 15;  // seconds: RaceSession::setNitrousRefill
};
FreeRoamSettings readFreeRoamSettings();

// The setup wizard's pages. Go: the race starts.
// Races: a championship's, its first page (last: the LAN game sends the pages by number).
enum class CustomPage { District, Route, Laps, TimeOfDay, Weather, Cars, Go, Races };

// A route's kind by its world's name: "cruise" a Show Off route, "sprint"
// a sprint, "_p2p" a point-to-point, else a circuit (any case).
enum class RouteKind { Circuit, PointToPoint, Sprint, Cruise };
RouteKind routeKind(const std::string& world);
bool routeReversed(const std::string& world);  // "_rev" (any case)

struct CustomChoices {
    int group = 0;    // 0..7 (GROUP G .. GROUP A, ALL CARS)
    std::string car;  // a car id
    int paint = -1;   // the palette's colour (cardefs.txt), the car screen's UP / DOWN; -1: `colour`
    bool hasColour = false;
    assets::Paint colour;  // the car's own (arcadecollection.txt), shown until UP / DOWN
    // The HUD colours (a [DialColour] of cardefs.txt) each UP / DOWN draws
    // at random for the car; -1: its record's own (entry 5, the blue).
    int dialColour = -1;
    int modLevel = 0;  // 0 stock, 2 AUTO-MOD (parts of level 2), 4 PROTOTYPE-MOD (the best)
    CustomType type = CustomType::Race;
    std::string district;  // a track archive's name, e.g. "Engstrom District"
    std::string route;     // its world without .wld
    int laps = 3;          // 1..6 (race; each of a championship's)
    int races = 3;         // a championship's
    int timeOfDay = 1;     // 1 morning, 2 afternoon, 3 evening, 4 night
    bool wet = false;
    int opponents = 5;  // race 1..5, sprint 1..3
    // Split screen (docs/formats/split-screen.md, "Setup"): two players,
    // always RACE, no opponents; `car` .. `modLevel` above are player 1's,
    // `second` player 2's.
    int players = 1;
    struct Car {
        std::string car;
        int paint = -1;
        bool hasColour = false;
        assets::Paint colour;
        int dialColour = -1;
        int modLevel = 0;
    };
    Car second;
};

// The page SELECT moves to from `page`; a race on a point-to-point route
// skips its laps; two players have no opponents page.
CustomPage nextCustomPage(CustomType type, CustomPage page, bool pointToPoint, int players = 1);
// The page BACK moves to; none: back to the race-type screen.
std::optional<CustomPage> previousCustomPage(CustomType type, CustomPage page);

// The cars page offers 1..this many opponents: 5 (3 for a sprint), 3 at
// night or in the wet.
int maxCustomOpponents(CustomType type, int timeOfDay, bool wet);
// As the setup opens: 3 laps for a race, 2 for a championship's; 5 opponents for a race, 3 for a
// sprint, none for the others.
void resetCustomSetup(CustomChoices& choices);

// The district `worlds` (its .tdf's routes, without .wld) has an unlocked
// route for the type: a sprint route, a cruise route, else a circuit or
// point-to-point.
bool districtOffers(const std::vector<std::string>& worlds, CustomType type, const ArcadeUnlocks& unlocks);
// The route page's list: the unlocked circuits and point-to-points (no
// point-to-point for SOLO), in the .tdf's order.
std::vector<std::string> customRoutes(const std::vector<std::string>& worlds, CustomType type,
                                      const ArcadeUnlocks& unlocks);
// Sprint and Show Off take the district's first route of their kind.
std::optional<std::string> firstRouteOf(const std::vector<std::string>& worlds, RouteKind kind);

// The race the choices make, as an arcade race (number 0, `custom`; two
// players: their two cars alone, both the players' (driver 0); a
// show off always morning and dry; SOLO type "Solo", 99999 laps, alone):
// the player's
// car, then the opponents, each a random car of `groupCars` (any lock
// state, the same car allowed twice) driven by crew 1, 2, ... (their
// leaders); stock when the player's car is stock, all the best parts when
// it has the prototype mod, else parts of a random level 0..2; a random
// palette colour of `paints`. A car more than 1 bhp above the player's is
// drawn again, 20 times at most in all. `bhp(car, modLevel, partsLevel)`
// gives a car's power with such parts.
using CustomBhp = std::function<int(const std::string& car, int modLevel, int partsLevel)>;
RaceSpec buildCustomRace(const CustomChoices& choices, const std::vector<std::string>& groupCars, int paints,
                         const CustomBhp& bhp, std::minstd_rand& random);

} // namespace game
