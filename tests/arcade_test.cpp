// Tests for arcade mode's progress (series of five, locks, unlocks, the
// pass rules), on a race list made here (no game files).

#include "game/arcade/arcade_progress.h"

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
        r.races.push_back(race);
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

int main() {
    testFresh();
    testWins();
    testPassed();
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
