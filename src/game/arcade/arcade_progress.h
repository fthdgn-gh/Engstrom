#pragma once

// Arcade mode's progress (docs/formats/game-modes.md, "Arcade"): the races
// of arcaderaces.txt in series of five, in file order; which are locked and
// which completed; what a win unlocks, and the news it brings. Kept for the
// session (the player's own progress lives in the profile, not read yet).

#include "assets/frontend/arcade_races.h"
#include "assets/frontend/profile_save.h"

#include <initializer_list>
#include <vector>

namespace game {

class ArcadeProgress {
public:
    enum class Kind { Normal, Developer, ExtremeNitro };

    // Fresh: every race locked but the first series' races 1 to 4.
    // `chains`: a number for each series; those of one number open one after
    // another, the first of each from the start (empty: all in one chain, as
    // the arcade's). `kinds` (a mod's list): each series' kind, in place of
    // the races' own marks; its Extreme Nitrous series then open once every
    // other race is won, as there is no career to open them. `ladder` (likewise):
    // each race won opens the one after it, a series' last the next series.
    explicit ArcadeProgress(const assets::ArcadeRaces& races, const std::vector<int>& chains = {},
                            const std::vector<Kind>& kinds = {}, bool ladder = false);
    // The player's own progress (their profile's ArcadeUnlock.sav): each
    // race locked or not and completed or not, the special series open.
    // False (and nothing changed) when its series count is not the races'.
    bool load(const assets::ArcadeSave& save);
    // Its races and series into `save` (sized to the series; the locks
    // are the caller's: ArcadeUnlocks::store).
    void store(assets::ArcadeSave& save) const;

    int seriesCount() const { return int(series_.size()); }
    Kind kind(int series) const;
    // Shown in the series list: the normal ones always, the developer and
    // Extreme Nitrous series once open.
    bool shown(int series) const;
    // A series can be entered when its first race is unlocked.
    bool open(int series) const { return !locked(series, 0); }
    bool locked(int series, int race) const;
    bool completed(int series, int race) const;
    int completedCount(int series) const;  // of its five
    // The race the list starts on: the first neither completed nor locked
    // (the first when there is none).
    int firstToPlay(int series) const;
    const assets::ArcadeRace* race(int series, int race) const;

    // What a win brought, for the arcade results window (each set at most
    // once, in this order).
    struct News {
        bool seriesComplete = false;     // race 5 won for the first time
        bool finalRaceUnlocked = false;  // races 1-4 done: race 5 opens
        bool newSeries = false;          // 3 of 5 done: the next series opens
        bool arcadeComplete = false;     // every normal race done: the developer series open
        bool any() const { return seriesComplete || finalRaceUnlocked || newSeries || arcadeComplete; }
    };
    News won(int series, int race);
    // A career completed: the Extreme Nitrous series shown, races 1-4 of
    // each unlocked (docs/formats/career.md, "The end of the career").
    void openExtreme();

    // Whether a finished arcade race counts as won: a circuit or
    // point-to-point finished first; a sprint first in the standings after
    // its last heat; Show Off a score above the target; a challenge (timed
    // lap, perfect lap, speed) its lap completed without failing.
    struct Result {
        bool finished = false;
        int place = 0;           // 1 = first
        int sprintStanding = 0;  // after the last heat, 1 = first
        float showOffScore = 0;
        bool challengeFailed = false;  // a challenge's lap failed (over time, a knock, too slow)
    };
    static bool passed(const assets::ArcadeRace& race, const Result& result);

    // The unlock-all cheat: every race unlocked (none completed by it), the
    // developer and Extreme Nitrous series open.
    void unlockAll();

    // Every normal race completed (custom race then offers PROTOTYPE-MOD).
    bool allNormalDone() const { return allDone({Kind::Normal}); }

    int lastSeries() const { return lastSeries_; }  // the series list reopens on it
    void setLastSeries(int series) { lastSeries_ = series; }

private:
    struct Series;
    void openRaces(Series& s) const;    // a series opens: its races 1-4, a ladder's first
    int nextInChain(int series) const;  // the next normal one; -1: the last
    bool allDone(std::initializer_list<Kind> kinds) const;
    struct Race {
        const assets::ArcadeRace* data = nullptr;
        bool locked = true, completed = false;
    };
    struct Series {
        Kind kind = Kind::Normal;
        int chain = 0;
        std::vector<Race> races;
    };
    std::vector<Series> series_;
    bool developerOpen_ = false, extremeOpen_ = false;
    bool extremeLast_ = false;  // a mod's: the Extreme Nitrous series after all the others
    bool ladder_ = false;
    int lastSeries_ = 0;
};

} // namespace game
