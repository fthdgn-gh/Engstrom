// Tests for arcade mode's progress (series of five, locks, unlocks, the
// pass rules) and custom race's rules (its pages, lists and grid), on race
// lists made here (no game files).

#include "assets/frontend/car_groups.h"
#include "assets/frontend/challenge_series.h"
#include "assets/frontend/profile_save.h"
#include "game/arcade/arcade_progress.h"
#include "game/arcade/arcade_unlocks.h"
#include "game/arcade/challenge_progress.h"
#include "game/custom/custom_race.h"
#include "game/race/race_spec.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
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
    p.openExtreme();
    check(p.shown(4) && p.open(4) && !p.locked(4, 3) && p.locked(4, 4),
          "a career completed: Extreme Nitrous shown, races 1-4 open");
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

// A series of the Challenge Series, as its file has it.
std::string challengeSeries(const std::string& id, const std::string& type, const std::string& target) {
    std::string text = "[[series]]\nid = \"" + id + "\"\nname = \"N\"\ntype = \"" + type + "\"\n";
    for (int i = 0; i < 5; ++i)
        text += "[[series.challenge]]\nroute = \"R" + std::to_string(i) +
                "\"\ncar = \"c\"\nmods = 1\ntarget = " + target + "\n";
    return text;
}

bool refused(const std::string& text) {
    assets::ChallengeList list;
    try {
        assets::addChallenges(list, text, "test");
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

void testChallenges() {
    assets::ChallengeList list;
    assets::addChallenges(list, challengeSeries("a", "TimedLap", "50") + challengeSeries("b", "SpeedSprint", "120"),
                          "test");
    const std::vector<assets::ArcadeRace>& r = list.races.races;
    check(list.series.size() == 2 && r.size() == 10 && list.id(7) == "b/3", "two series of five, ids by place");
    check(r[0].type == "TimedLap" && r[0].challenge == 50 && r[0].finishSpeed == 0, "a timed lap's target in seconds");
    check(r[5].type == "Sprint" && r[5].finishSpeed == 120 && r[5].challenge == 0 && !game::raceSpec(r[5]).heats(),
          "a speed sprint: a Sprint with a finish speed, in no heats");
    check(r[0].number > 75 && r[0].number != r[1].number && r[0].number == assets::challengeNumber("a/1"),
          "race numbers of their own, from the ids");
    assets::addChallenges(list, challengeSeries("a", "Speed", "60"), "mod");
    check(list.series.size() == 2 && list.races.races[0].type == "Speed" && list.races.races[5].type == "Sprint",
          "a mod's series of the same id takes its place");
    check(refused(challengeSeries("c", "Drift", "50")) && refused(challengeSeries("c", "Speed", "0")) &&
              refused(challengeSeries("c", "Speed", "50") +
                      "[[series.challenge]]\nroute = \"R\"\ncar = \"c\"\ntarget = 1\n"),
          "an unknown type, no target, six challenges: refused");

    assets::ArcadeRace sprint = list.races.races[5];
    ArcadeProgress::Result run;
    run.finished = true;
    run.sprintStanding = 1;
    check(ArcadeProgress::passed(sprint, run), "a speed sprint passed over the line fast enough");
    run.challengeFailed = true;
    check(!ArcadeProgress::passed(sprint, run), "too slow over the line does not");

    // The profile's section: the ids won bring the locks back, in any order;
    // a switched-off mod's are kept.
    const std::vector<std::string> won = {"a/5", "gone/2", "a/3", "a/1", "a/2", "a/4"};
    const std::vector<std::string> back = game::readChallengeSection(game::writeChallengeSection(won));
    check(back == won, "the section reads back");
    const ArcadeProgress p = game::challengeProgress(list, back);
    check(p.completedCount(0) == 5 && p.completedCount(1) == 0, "the ones won are won again");

    // A Show Off's target is a score.
    assets::ChallengeList stunts;
    assets::addChallenges(stunts, challengeSeries("so", "ShowOff", "25000"), "test");
    check(stunts.races.races.size() == 5 && stunts.races.races[0].type == "ShowOff" &&
              stunts.races.races[0].challenge == 25000.0f && stunts.races.races[0].finishSpeed == 0.0f,
          "a show off asks a score");
    check(stunts.races.races[0].decal < 0 && stunts.races.races[0].wheel < 0,
          "a challenge's car has no set vinyl (0 is PROTO) or rims");

    // The pictures: a kind's own table, a car's pose, a mistake named.
    assets::ChallengeList pictured;
    assets::addChallenges(pictured,
                          "[[kind]]\ntype = \"Speed\"\nseries = \"s\"\nart = \"a\"\ntitle = \"b\"\n"
                          "pose = { yaw = 150, distance = 500, lights = true }\n",
                          "test");
    check(pictured.kinds.size() == 1 && pictured.kinds[0].type == "Speed" && pictured.kinds[0].series == "s" &&
              pictured.kinds[0].picture.hasPose && pictured.kinds[0].picture.pose.yaw == 150.0f &&
              pictured.kinds[0].picture.pose.lights && pictured.kinds[0].picture.title == "b",
          "a kind's picture is read");
    bool refused = false;
    try {
        assets::addChallenges(pictured, "[[kind]]\ntype = \"Speed\"\npose = { yaww = 1 }\n", "test");
    } catch (const std::exception&) {
        refused = true;
    }
    check(refused, "a pose's unknown key is refused");

    // A kind's series open one after another, whatever the others do.
    assets::ChallengeList kinds;
    assets::addChallenges(kinds,
                          challengeSeries("t1", "TimedLap", "50") + challengeSeries("s1", "Speed", "50") +
                              challengeSeries("t2", "TimedLap", "50") + challengeSeries("s2", "Speed", "50"),
                          "test");
    ArcadeProgress k = game::challengeProgress(kinds, {});
    check(kinds.types().size() == 2 && k.open(0) && k.open(1) && !k.open(2) && !k.open(3),
          "each kind's first series is open from the start");
    k = game::challengeProgress(kinds, {"t1/4", "t1/2", "t1/1"});
    check(k.open(2) && !k.locked(2, 3) && k.locked(2, 4) && !k.open(3) && k.locked(0, 4),
          "three won open the kind's next series, not the other kind's");
    const std::vector<std::string> again = game::challengesWon(list, p, back);
    check(again.size() == 6 && again.back() == "gone/2", "saved again with the missing mod's");
    bool cut = false;
    try {
        std::vector<uint8_t> section = game::writeChallengeSection(won);
        section.resize(section.size() - 3);
        game::readChallengeSection(section);
    } catch (const std::exception&) {
        cut = true;
    }
    check(cut, "a section cut short is refused");
}

// A mod's arcade series: races of any type, each with its own opponents.
std::string arcadeSeries(const std::string& id, const std::string& fifth) {
    std::string text = "[[series]]\nid = \"" + id + "\"\nname = \"N\"\n";
    for (int i = 0; i < 4; ++i)
        text +=
            "[[series.race]]\ntype = \"Circuit\"\nroute = \"R\"\nlaps = 6\ncar = \"c\"\nskill = -10\n"
            "rivals = [{ crew = 3, car = \"d\", mods = 2 }, { crew = 8, car = \"e\" }]\n";
    return text + "[[series.race]]\nroute = \"R\"\ncar = \"c\"\n" + fifth;
}

void testArcadeSeries() {
    const std::string menu = "menu = \"MORE\"\n", stunt = "type = \"ShowOff\"\ntarget = 5000\n";
    assets::ChallengeList list;
    assets::addArcadeSeries(
        list, menu + arcadeSeries("a", stunt) + arcadeSeries("b", stunt + "extreme_nitrous = true\n"), "test");
    const assets::ArcadeRace& r = list.races.races[0];
    check(list.menu == "MORE" && list.series.size() == 2 && r.type == "Circuit" && r.laps == 6 && r.aiLevel == -10,
          "an arcade series' race: its type, laps and skill");
    check(r.cars.size() == 3 && r.player() && r.player()->car == "c" && r.cars[1].driver == 3 && r.cars[1].car == "d" &&
              r.cars[1].modLevel == 2 && r.cars[2].driver == 8 && r.cars[2].modLevel == 0,
          "its opponents, by crew");
    check(list.races.races[4].type == "ShowOff" && list.races.races[4].challenge == 5000,
          "a challenge among the races");
    ArcadeProgress p = game::challengeProgress(list, {"a/1", "a/2"});
    check(p.open(0) && !p.open(1) && p.shown(1), "one series after another");
    p = game::challengeProgress(list, {"a/1", "a/2", "a/3"});
    check(p.open(1) && p.kind(1) == ArcadeProgress::Kind::Normal, "three won open the next, Extreme Nitrous or not");

    // Bonus series appear once every normal race is won, the final one once
    // those are too; a normal series after them still follows the others.
    assets::ChallengeList whole;
    const auto opens = [&](const std::string& id, const std::string& when) {
        std::string text = arcadeSeries(id, stunt);
        return text.insert(text.find("[[series.race]]"), "opens = \"" + when + "\"\n");
    };
    assets::addArcadeSeries(
        whole,
        menu + arcadeSeries("n1", stunt) + opens("b1", "bonus") + opens("f1", "final") + arcadeSeries("n2", stunt),
        "test");
    std::vector<std::string> won;
    const auto winAll = [&](const std::string& id, int from) {
        for (int i = from; i <= 5; ++i) won.push_back(id + "/" + std::to_string(i));
    };
    p = game::challengeProgress(whole, won);
    check(p.shown(0) && !p.shown(1) && !p.shown(2) && !p.open(1) && !p.open(3), "the special series start hidden");
    winAll("n1", 1);
    p = game::challengeProgress(whole, won);
    check(p.open(3) && !p.shown(1), "the next normal series, past the special ones");
    winAll("n2", 2);
    p = game::challengeProgress(whole, won);
    check(!p.shown(1), "one normal race left: no bonus series");
    ArcadeProgress::News last = p.won(3, 0);
    check(last.arcadeComplete && !last.newSeries && p.shown(1) && p.open(1) && !p.shown(2),
          "the last one won: the bonus series");
    won.push_back("n2/1");
    for (int i = 0; i < 4; ++i) p.won(1, i);
    last = p.won(1, 4);
    check(last.newSeries && p.shown(2) && p.open(2) && p.locked(2, 4), "every bonus race won: the final series");
    winAll("b1", 1);
    p = game::challengeProgress(whole, won);
    check(p.shown(1) && p.completedCount(1) == 5 && p.shown(2) && p.open(2), "the same read back from the profile");
    whole.allOpen = true;
    p = game::challengeProgress(whole, {});
    check(p.shown(1) && p.open(1) && p.shown(2) && p.open(2), "all_open: the special ones too");
    check(ArcadeProgress(races()).open(0), "the arcade's own keep their marks");

    // The mod's option: a second file over it with only that.
    assets::addArcadeSeries(list, "all_open = true\n", "option");
    p = game::challengeProgress(list, {});
    check(list.series.size() == 2 && p.open(0) && p.open(1) && p.locked(1, 4), "all_open: every series, not its fifth");

    // Two mods: a list for each row; an option without a `menu` is for its own mod's.
    std::vector<assets::ChallengeList> lists;
    const std::string dressed = "crew_colours = true\nrivals = [{ crew = 2, member = 3, car = \"d\" }]\n";
    assets::addArcadeList(lists, {menu + arcadeSeries("a", stunt), "one: config/arcade-series.toml"});
    assets::addArcadeList(lists, {"menu = \"CREWS\"\n" + arcadeSeries("c", "type = \"P2P\"\n" + dressed),
                                  "two: config/arcade-series.toml"});
    assets::addArcadeList(lists, {"all_open = true\n", "one: (option) config/arcade-series.toml"});
    check(lists.size() == 2 && lists[0].menu == "MORE" && lists[1].menu == "CREWS" && lists[0].allOpen &&
              !lists[1].allOpen && lists[1].series.size() == 1,
          "each mod's series on a row of their own");
    const assets::ArcadeRace& crewRace = lists[1].races.races[4];
    check(crewRace.crewLooks && crewRace.cars[1].driver == 2 && crewRace.cars[1].member == 2 &&
              !lists[1].races.races[0].crewLooks && lists[1].races.races[0].cars[1].member == 0,
          "a crew's third driver, in its colours; by default the leader, in any");
    // A ladder: one race at a time, a series' last opens the next.
    assets::ChallengeList steps;
    assets::addArcadeSeries(steps, menu + "ladder = true\n" + arcadeSeries("a", stunt) + arcadeSeries("b", stunt),
                            "test");
    p = game::challengeProgress(steps, {});
    check(!p.locked(0, 0) && p.locked(0, 1) && p.locked(0, 4) && !p.open(1),
          "a ladder starts with its first race alone");
    for (int i = 0; i < 4; ++i) {
        last = p.won(0, i);
        check(!p.locked(0, i + 1) && (i == 3 || p.locked(0, i + 2)) && last.finalRaceUnlocked == (i == 3) &&
                  !last.newSeries && !p.open(1),
              "a win opens the race after it, not the next series");
    }
    last = p.won(0, 4);
    check(last.seriesComplete && last.newSeries && p.open(1) && p.locked(1, 1),
          "the last race won: the next series' first");
    p = game::challengeProgress(steps, {"a/1", "a/2"});
    check(!p.locked(0, 2) && p.locked(0, 3) && p.firstToPlay(0) == 2, "the same read back from the profile");
    steps.allOpen = true;
    p = game::challengeProgress(steps, {});
    check(p.open(1) && p.locked(1, 1), "all_open: every series, still a race at a time");

    // An elimination: a car a lap sets the laps; on a timer they are the race's.
    const std::string rivals =
        "rivals = [{ crew = 1, car = \"d\" }, { crew = 2, car = \"e\" }, { crew = 3, car = \"f\" }]\n";
    const auto oneRace = [&](const std::string& fifth) {
        assets::ChallengeList l;
        assets::addArcadeSeries(l, menu + arcadeSeries("e", fifth + rivals), "test");
        return l.races.races.back();
    };
    const assets::ArcadeRace byLap = oneRace("type = \"Circuit\"\nlaps = 9\nelimination = \"lap\"\n");
    const assets::ArcadeRace timed = oneRace("type = \"P2P\"\nelimination = 20\n");
    check(byLap.elimination && byLap.laps == 3 && byLap.eliminationSeconds == 0.0f, "elimination by the lap: its laps");
    check(timed.elimination && timed.eliminationSeconds == 20.0f, "elimination on a timer");
    for (const char* wrong : {"type = \"P2P\"\nelimination = \"lap\"\n", "type = \"Sprint\"\nelimination = 20\n",
                              "type = \"Circuit\"\nelimination = \"often\"\n"}) {
        bool refused = false;
        try {
            oneRace(wrong);
        } catch (const std::exception&) {
            refused = true;
        }
        check(refused, "elimination: refused without laps, in a sprint, and with an unknown rule");
    }

    // A ladder's hidden series: every normal race won opens its first race.
    assets::ChallengeList secret;
    assets::addArcadeSeries(secret, menu + "ladder = true\n" + arcadeSeries("a", stunt) + opens("b", "bonus"), "test");
    p = game::challengeProgress(secret, {"a/1", "a/2", "a/3", "a/4"});
    check(!p.shown(1) && !p.open(1), "a ladder's bonus series is hidden");
    last = p.won(0, 4);
    check(last.arcadeComplete && p.shown(1) && p.open(1) && !p.locked(1, 0) && p.locked(1, 1),
          "the last normal race won: the bonus series' first race opens");
    p.won(1, 0);
    check(!p.locked(1, 1) && p.locked(1, 2), "and it is a ladder too");

    bool unnamed = false;
    try {
        assets::addArcadeList(lists, {arcadeSeries("d", stunt), "three: config/arcade-series.toml"});
    } catch (const std::exception&) {
        unnamed = lists.size() == 2;
    }
    check(unnamed, "another mod's series without a menu: refused");

    const auto refusedSeries = [](const std::string& text) {
        assets::ChallengeList l;
        try {
            assets::addArcadeSeries(l, text, "test");
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    check(refusedSeries(arcadeSeries("a", stunt)), "no name for the menu's row: refused");
    check(refusedSeries(menu + arcadeSeries("a", "")) &&
              refusedSeries(menu + arcadeSeries("a", "type = \"Sprint\"\n")) &&
              refusedSeries(menu + arcadeSeries("a", "type = \"Speed\"\n")) &&
              refusedSeries(menu + arcadeSeries("a", stunt + "rivals = [{ crew = 1, car = \"d\" }]\n")) &&
              refusedSeries(menu + arcadeSeries("a", stunt + "laps = 0\n")),
          "no type, a race without rivals, a challenge without target or with rivals, no laps: refused");
}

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
    const game::RaceSpec race = game::buildCustomRace(c, {"slow", "fast"}, 30, bhp, random);
    bool slowOnly = race.cars.size() == 4;
    for (size_t i = 1; i < race.cars.size(); ++i) {
        slowOnly = slowOnly && race.cars[i].car == "slow" && race.cars[i].driver == int(i) &&
                   race.cars[i].partsLevel >= 0 && race.cars[i].partsLevel <= 2 && race.cars[i].paint >= 0;
    }
    check(slowOnly && race.cars[0].driver == 0 && race.type == "Circuit" && race.laps == 3,
          "the grid: crews 1..n, faster cars drawn again, parts of a level 0..2 behind a modded car");

    // Elimination (docs/port/elimination.md): a race without its laps page;
    // a car a lap until one is left.
    game::CustomChoices last = c;
    last.type = CustomType::Elimination;
    game::resetCustomSetup(last);
    check(last.opponents == 5 &&
              game::nextCustomPage(CustomType::Elimination, CustomPage::District, false) == CustomPage::Route &&
              game::nextCustomPage(CustomType::Elimination, CustomPage::Route, false) == CustomPage::TimeOfDay &&
              game::previousCustomPage(CustomType::Elimination, CustomPage::TimeOfDay) == CustomPage::Route &&
              game::nextCustomPage(CustomType::Elimination, CustomPage::Weather, false) == CustomPage::Cars &&
              game::nextCustomPage(CustomType::Elimination, CustomPage::Cars, false) == CustomPage::Go,
          "elimination pages: a race's without the laps");
    last.opponents = 3;
    const game::RaceSpec out = game::buildCustomRace(last, {"slow"}, 30, bhp, random);
    check(out.elimination && out.laps == 3 && out.cars.size() == 4 && out.type == "Circuit" && !race.elimination,
          "a custom elimination: as many laps as opponents");

    // Championship (docs/port/championship.md): the races first; the laps each race's.
    game::CustomChoices cup = c;
    cup.type = CustomType::Championship;
    game::resetCustomSetup(cup);
    check(game::nextCustomPage(CustomType::Championship, CustomPage::Races, true) == CustomPage::District &&
              game::nextCustomPage(CustomType::Championship, CustomPage::District, true) == CustomPage::Route &&
              game::nextCustomPage(CustomType::Championship, CustomPage::Route, false) == CustomPage::Laps &&
              game::nextCustomPage(CustomType::Championship, CustomPage::Route, true) == CustomPage::TimeOfDay &&
              game::nextCustomPage(CustomType::Championship, CustomPage::Cars, true) == CustomPage::Go &&
              !game::previousCustomPage(CustomType::Championship, CustomPage::Races) &&
              game::previousCustomPage(CustomType::Championship, CustomPage::District) == CustomPage::Races &&
              game::previousCustomPage(CustomType::Championship, CustomPage::Laps) == CustomPage::Route,
          "championship pages: how many races, then a race's");
    check(game::buildCustomRace(cup, {"slow"}, 30, bhp, random).cars.size() == 6, "a custom championship: its cars");

    // Split screen (docs/formats/split-screen.md, "Setup"): two players, no
    // opponents page, their two cars alone, a race whatever the type.
    check(game::nextCustomPage(CustomType::Race, CustomPage::Weather, false, 2) == CustomPage::Go &&
              game::nextCustomPage(CustomType::Race, CustomPage::Route, true, 2) == CustomPage::TimeOfDay,
          "split screen pages: no opponents, laps skipped on a point-to-point");
    game::CustomChoices two = c;
    two.players = 2;
    two.type = CustomType::Sprint;
    two.second.car = "fast";
    two.second.modLevel = 4;
    const game::RaceSpec split = game::buildCustomRace(two, {"slow", "fast"}, 30, bhp, random);
    check(split.cars.size() == 2 && split.cars[0].car == "slow" && split.cars[1].car == "fast" &&
              split.cars[1].driver == 0 && split.cars[1].modLevel == 4 && split.type == "Circuit",
          "split screen race: the two players' cars, no opponents");

    const assets::CarGroups groups =
        assets::parseCarGroups("; list\nLevel ; H\nCar punto\nCar corsa\n\nLevel\nCar golf ; comment\n", "test");
    check(groups.size() == 2 && groups[0].size() == 2 && groups[1] == std::vector<std::string>{"golf"},
          "ArcadeUnlock.txt: cars by group");
}

// A save set as the game writes juicey.dat: the sections, their directory,
// the checksum.
std::vector<uint8_t> saveSet(const std::vector<std::pair<std::string, std::vector<uint8_t>>>& sections) {
    std::vector<uint8_t> out(8);
    for (const auto& s : sections) out.insert(out.end(), s.second.begin(), s.second.end());
    const uint32_t count = uint32_t(sections.size()), directory = uint32_t(out.size());
    std::memcpy(out.data(), &count, 4);
    std::memcpy(out.data() + 4, &directory, 4);
    for (const auto& s : sections) {
        uint8_t entry[0x84] = {};
        std::memcpy(entry, s.first.data(), s.first.size());
        const uint32_t size = uint32_t(s.second.size());
        std::memcpy(entry + 0x80, &size, 4);
        out.insert(out.end(), entry, entry + sizeof entry);
    }
    const uint64_t sum = assets::saveChecksum(out.data() + 8, directory - 8);
    const auto* b = reinterpret_cast<const uint8_t*>(&sum);
    out.insert(out.end(), b, b + 8);
    return out;
}

void testSave() {
    // ArcadeUnlock.sav for five series: all locked, but series 1's first
    // race completed; the developer series open.
    std::vector<uint32_t> v;
    for (int s = 0; s < 5; ++s) {
        for (int r = 0; r < 5; ++r) {
            v.push_back(s == 0 && r < 4 ? 0 : 1);
            v.push_back(s == 0 && r == 0 ? 1 : 0);
        }
    }
    for (int i = 0; i < 53; ++i) v.push_back(i == 16 ? 0 : 1);   // the punto (car table place 16) unlocked
    for (int i = 0; i < 109; ++i) v.push_back(i == 13 ? 0 : 1);  // Campbell_R1 (route table slot 13)
    v.push_back(1);
    v.push_back(0);
    std::vector<uint8_t> arcade(v.size() * 4);
    std::memcpy(arcade.data(), v.data(), arcade.size());
    const std::vector<uint8_t> file = saveSet({{"CMSGlobal.sav", {1, 2, 3}}, {"ArcadeUnlock.sav", arcade}});
    const auto sections = assets::parseSaveSet(file);
    check(sections.size() == 2 && sections.at("ArcadeUnlock.sav").size() == arcade.size(),
          "juicey.dat: its sections by name");
    std::vector<uint8_t> broken = file;
    broken[9] ^= 1;
    bool refused = false;
    try {
        assets::parseSaveSet(broken);
    } catch (const std::exception&) {
        refused = true;
    }
    check(refused, "a changed byte fails the checksum");
    const assets::ArcadeSave save = assets::parseArcadeSave(sections.at("ArcadeUnlock.sav"));
    check(save.series.size() == 5 && save.series[0][0].completed && !save.series[0][3].locked &&
              save.series[0][4].locked && save.developerOpen && !save.extremeOpen,
          "ArcadeUnlock.sav: races, flags; the series count from its size");

    const assets::ArcadeRaces list = races();
    ArcadeProgress p(list);
    check(p.load(save) && p.completed(0, 0) && p.shown(3) && !p.shown(4), "the progress taken from the save");
    std::vector<std::string> carTable(53), routeTable(109);
    carTable[16] = "punto";
    routeTable[13] = "Campbell_R1";
    const game::ArcadeUnlocks u(p, list, save, carTable, routeTable);
    check(u.carUnlocked("PUNTO") && u.routeUnlocked("campbell_r1") && u.routeUnlocked("route0"),
          "the save's own car and route locks, beside the rules");
    check(assets::parseProfileName({0xd7, 0xa3, 0xb0, 0x3f, 'f', 0, 't', 0, 'h', 0, 0, 0}) == "fth",
          "USERDATA: the profile's name after its version");

    // Written back: the same bytes as the game's writer lays them out.
    check(assets::writeSaveSet(sections) == saveSet({{"ArcadeUnlock.sav", arcade}, {"CMSGlobal.sav", {1, 2, 3}}}) &&
              assets::writeArcadeSave(save) == arcade,
          "juicey.dat and ArcadeUnlock.sav written back as read (sections in name order)");
    // The progress and its unlocks into a save: a win shows.
    ArcadeProgress q(list);
    q.won(0, 0);
    assets::ArcadeSave out;
    q.store(out);
    game::ArcadeUnlocks(q, list).store(out, carTable, routeTable);
    check(out.series.size() == 5 && out.series[0][0].completed && !out.series[0][0].locked && out.series[1][0].locked &&
              out.carLocked.size() == 53 && out.carLocked[16] && out.locationLocked.size() == 109,
          "the progress and its unlocks stored into a save");
    // A new profile's USERDATA and folder.
    const std::vector<uint8_t> userData = assets::writeProfileName("test");
    check(userData == std::vector<uint8_t>{0xd7, 0xa3, 0xb0, 0x3f, 't', 0, 'e', 0, 's', 0, 't', 0, 0, 0} &&
              assets::parseProfileName(userData) == "test",
          "USERDATA: 1.38, the name in UTF-16, then 0");
    check(assets::profileFolderName("my crew") == "Pmy_crew" && assets::profileFolderName("abc") == "Pabc",
          "a profile's folder: P and the name, spaces as _");
    // A new driver's settings.dat: the game's defaults, the choices in place.
    const std::vector<uint8_t> settings = assets::newProfileSettings("Fifteen letters", 3, false);
    const auto at = [&](size_t k) {
        return uint32_t(settings[k]) | uint32_t(settings[k + 1]) << 8 | uint32_t(settings[k + 2]) << 16 |
               uint32_t(settings[k + 3]) << 24;
    };
    check(settings.size() == 0x30d && at(0x000) == 0x3f666666 && at(0x018) == 2 && at(0x020) == 3 && at(0x040) == 1 &&
              std::string(settings.begin() + 0x60, settings.begin() + 0x6f) == "Fifteen letters" && at(0x191) == 9999 &&
              at(0x23d) == 0x3f000000 && at(0x245) == 0xffffffffu && at(0x249) == 0xff000000u &&
              at(0x255) == 0x3dcccccd && std::string(reinterpret_cast<const char*>(&settings[0x28d])) == "none",
          "a new driver's settings.dat: volumes, cars, logo, MPH, crew name, lobbies, steering, scheme, voice");
    check(assets::newProfileSettings("x", 0, true)[0x040] == 0, "UNITS 0 (KPH) for a language other than English");
    // The online arcade choices: a new driver's, then kept.
    std::vector<uint8_t> own = settings;
    const assets::OnlineArcadeChoices fresh = assets::readOnlineArcade(own);
    check(fresh.access == 0 && fresh.group == 9999 && fresh.mods == 1 && fresh.collision == 1 &&
              fresh.minPlayers == 1 && fresh.status == 9999 && fresh.searchCollision == 9999,
          "a new driver's online arcade choices: public, any group, standard mods, collision; any game");
    assets::OnlineArcadeChoices mine{1, 3, 2, 0, 4, 0, 7, 0, 1};
    const bool written = assets::writeOnlineArcade(own, mine);
    const assets::OnlineArcadeChoices back = assets::readOnlineArcade(own);
    check(written && back.access == 1 && back.group == 3 && back.mods == 2 && back.collision == 0 &&
              back.minPlayers == 4 && back.status == 0 && back.searchGroup == 7 && back.searchMods == 0 &&
              back.searchCollision == 1 &&
              std::equal(own.begin() + 0x169, own.begin() + 0x189, settings.begin() + 0x169) && own[0x191] == 3 &&
              own[0x19d] == 4,
          "the online arcade choices are kept at 0x165 and 0x19d, the lobby name untouched");
}

int main() {
    testFresh();
    testSave();
    testWins();
    testPassed();
    testChallenges();
    testArcadeSeries();
    testUnlocks();
    testCustomRace();
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
