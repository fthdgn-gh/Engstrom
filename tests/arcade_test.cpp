// Tests for arcade mode's progress (series of five, locks, unlocks, the
// pass rules) and custom race's rules (its pages, lists and grid), on race
// lists made here (no game files).

#include "assets/frontend/car_groups.h"
#include "game/arcade/arcade_progress.h"
#include "game/arcade/arcade_unlocks.h"
#include "game/custom/custom_race.h"

#include <cstdio>
#include <string>

using game::ArcadeProgress;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

// Three normal series, one developer, one Extreme Nitrous: 25 races.
assets::ArcadeRaces races() {
    assets::ArcadeRaces r;
    for (int i = 0; i < 25; ++i) {
        assets::ArcadeRace race;
        race.number = 100 + i;  // not used for the order
        race.type = i % 5 == 2 ? "Sprint" : "Circuit";
        race.developer = i >= 15 && i < 20;
        race.extremeNitro = i >= 20;
        race.location = "route" + std::to_string(i);
        assets::ArcadeRaceCar player;
        player.car = "car" + std::to_string(i);
        race.cars.push_back(player);
        r.races.push_back(race);
    }
    for (int i = 0; i < 3; ++i) {
        assets::ArcadeUnlock u;
        u.level = i + 1;
        u.tracks = {"track" + std::to_string(i)};
        u.bonusTracks = {"bonus" + std::to_string(i)};
        r.unlocks.push_back(u);
    }
    return r;
}

void testFresh() {
    const assets::ArcadeRaces list = races();
    ArcadeProgress p(list);
    check(p.seriesCount() == 5, "races fill series of five in file order");
    check(p.kind(3) == ArcadeProgress::Kind::Developer && p.kind(4) == ArcadeProgress::Kind::ExtremeNitro,
          "developer and Extreme Nitrous series");
    check(!p.locked(0, 0) && !p.locked(0, 3) && p.locked(0, 4), "fresh: series 1's races 1-4 open, race 5 locked");
    check(p.open(0) && !p.open(1), "only series 1 can be entered");
    check(p.shown(1) && !p.shown(3) && !p.shown(4), "the special series are hidden until opened");
    check(p.firstToPlay(0) == 0 && p.completedCount(0) == 0, "the list starts on race 1");
}

void testWins() {
    const assets::ArcadeRaces list = races();
    ArcadeProgress p(list);
    ArcadeProgress::News n = p.won(0, 0);
    check(!n.any() && p.completed(0, 0) && p.firstToPlay(0) == 1, "race 1 won: ticked, the list moves to race 2");
    p.won(0, 1);
    n = p.won(0, 2);
    check(n.newSeries && p.open(1) && !p.locked(1, 3) && p.locked(1, 4), "3 of 5: the next series' races 1-4 open");
    n = p.won(0, 3);
    check(n.finalRaceUnlocked && !p.locked(0, 4) && !n.newSeries, "races 1-4 done: race 5 opens (once)");
    n = p.won(0, 4);
    check(n.seriesComplete && p.completedCount(0) == 5, "race 5 won: series complete");
    n = p.won(0, 4);
    check(!n.any(), "winning again brings no news");
    for (int s = 1; s < 3; ++s) {
        for (int r = 0; r < 4; ++r) p.won(s, r);
        n = p.won(s, 4);
        check(n.seriesComplete, "the next series");
    }
    check(n.arcadeComplete && p.shown(3) && p.open(3) && !p.shown(4), "every normal race: the developer series opens");
    check(!p.open(4), "the developer series do not open Extreme Nitrous");
}

void testPassed() {
    assets::ArcadeRace circuit;
    circuit.type = "Circuit";
    ArcadeProgress::Result r;
    r.finished = true;
    r.place = 1;
    check(ArcadeProgress::passed(circuit, r), "a circuit won in first place");
    r.place = 2;
    check(!ArcadeProgress::passed(circuit, r), "second place does not count");
    assets::ArcadeRace sprint;
    sprint.type = "Sprint";
    r.sprintStanding = 1;
    check(ArcadeProgress::passed(sprint, r), "a sprint first in the standings");
    assets::ArcadeRace show;
    show.type = "ShowOff";
    show.challenge = 25000;
    r.showOffScore = 25000.9f;
    check(!ArcadeProgress::passed(show, r), "Show Off: exactly the target is not enough");
    r.showOffScore = 25001.0f;
    check(ArcadeProgress::passed(show, r), "one point above passes");
    assets::ArcadeRace lap;
    lap.type = "TimedLap";
    ArcadeProgress::Result c;
    c.finished = true;
    check(ArcadeProgress::passed(lap, c), "a challenge's lap done passes");
    c.challengeFailed = true;
    check(!ArcadeProgress::passed(lap, c), "a failed challenge does not");
}

} // namespace

void testUnlocks() {
    const assets::ArcadeRaces list = races();
    ArcadeProgress p(list);
    {
        const game::ArcadeUnlocks u(p, list);
        check(u.routeUnlocked("ROUTE0") && u.routeUnlocked("route3") && !u.routeUnlocked("route4") &&
                  u.routeUnlocked("track0") && !u.routeUnlocked("bonus0") && !u.routeUnlocked("track1"),
              "fresh: series 1's races 1-4 routes and its Track routes");
        check(u.carUnlocked("car0") && u.carUnlocked("car3") && !u.carUnlocked("car4") && !u.carUnlocked("car5"),
              "fresh: the player cars of series 1's races 1-4");
    }
    for (int i = 0; i < 5; ++i) p.won(0, i);
    const game::ArcadeUnlocks u(p, list);
    check(u.routeUnlocked("route4") && u.routeUnlocked("bonus0") && u.carUnlocked("car4"),
          "race 5: its route, the BonusTracks once won, the car driven");
    check(u.routeUnlocked("route5") && u.routeUnlocked("track1") && u.carUnlocked("car8") && !u.carUnlocked("car9"),
          "the next series open: its races 1-4 and its Track routes");
}

void testCustomRace() {
    using game::CustomPage;
    using game::CustomType;
    check(game::routeKind("Engstrom_R1") == game::RouteKind::Circuit &&
              game::routeKind("Downtown_P2P") == game::RouteKind::PointToPoint &&
              game::routeKind("Angel_North_Cruise01") == game::RouteKind::Cruise &&
              game::routeKind("anderson_sprint") == game::RouteKind::Sprint && game::routeReversed("Engstrom_R2_rev"),
          "route kinds by name");
    // RACE: district, route, laps, time, weather, cars; a point-to-point skips the laps.
    check(game::nextCustomPage(CustomType::Race, CustomPage::Route, false) == CustomPage::Laps &&
              game::nextCustomPage(CustomType::Race, CustomPage::Route, true) == CustomPage::TimeOfDay &&
              game::nextCustomPage(CustomType::Race, CustomPage::Cars, false) == CustomPage::Go &&
              game::previousCustomPage(CustomType::Race, CustomPage::TimeOfDay) == CustomPage::Laps &&
              !game::previousCustomPage(CustomType::Race, CustomPage::District),
          "race pages");
    check(game::nextCustomPage(CustomType::Sprint, CustomPage::District, false) == CustomPage::TimeOfDay &&
              game::nextCustomPage(CustomType::Solo, CustomPage::Weather, false) == CustomPage::Go &&
              game::nextCustomPage(CustomType::ShowOff, CustomPage::District, false) == CustomPage::Go,
          "sprint, solo and show off pages");
    check(game::maxCustomOpponents(CustomType::Race, 1, false) == 5 &&
              game::maxCustomOpponents(CustomType::Race, 4, false) == 3 &&
              game::maxCustomOpponents(CustomType::Race, 2, true) == 3 &&
              game::maxCustomOpponents(CustomType::Sprint, 1, false) == 3,
          "cars: up to 6, 4 for a sprint, at night or in the wet");

    const assets::ArcadeRaces list = races();
    const ArcadeProgress p(list);
    const game::ArcadeUnlocks u(p, list);
    const std::vector<std::string> worlds = {"route0", "route1_p2p", "route2_sprint", "route3_cruise", "route9"};
    check(game::customRoutes(worlds, CustomType::Race, u) == std::vector<std::string>{"route0"} &&
              game::districtOffers(worlds, CustomType::Race, u) &&
              !game::districtOffers({"route9"}, CustomType::Race, u),
          "routes: unlocked circuits and point-to-points, no sprint or cruise");

    // The grid: the player, then the opponents by crew; cars over the
    // player's bhp + 1 drawn again.
    game::CustomChoices c;
    c.car = "slow";
    c.modLevel = 2;
    c.opponents = 3;
    c.route = "route0";
    std::minstd_rand random(5);
    const auto bhp = [](const std::string& car, int, int) { return car == "fast" ? 300 : 100; };
    const assets::ArcadeRace race = game::buildCustomRace(c, {"slow", "fast"}, 30, bhp, random);
    bool slowOnly = race.cars.size() == 4;
    for (size_t i = 1; i < race.cars.size(); ++i) {
        slowOnly = slowOnly && race.cars[i].car == "slow" && race.cars[i].driver == int(i) &&
                   race.cars[i].partsLevel >= 0 && race.cars[i].partsLevel <= 2 && race.cars[i].paint >= 0;
    }
    check(slowOnly && race.cars[0].driver == 0 && race.type == "Circuit" && race.laps == 3,
          "the grid: crews 1..n, faster cars drawn again, parts of a level 0..2 behind a modded car");

    const assets::CarGroups groups =
        assets::parseCarGroups("; list\nLevel ; H\nCar punto\nCar corsa\n\nLevel\nCar golf ; comment\n", "test");
    check(groups.size() == 2 && groups[0].size() == 2 && groups[1] == std::vector<std::string>{"golf"},
          "ArcadeUnlock.txt: cars by group");
}

int main() {
    testFresh();
    testWins();
    testPassed();
    testUnlocks();
    testCustomRace();
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
