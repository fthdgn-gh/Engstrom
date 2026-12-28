#pragma once

// Arcade mode's two lists (docs/formats/game-modes.md, "Series and
// progress"): the series list (`arcade_championship`) and the race list of
// the chosen series (`arcade_race`), filled from arcaderaces.txt and the
// session's progress.

#include "apps/engstrom/series_picture.h"
#include "assets/car/car_defs.h"
#include "assets/frontend/arcade_races.h"
#include "assets/frontend/challenge_series.h"
#include "frontend/ui_input.h"
#include "game/arcade/arcade_progress.h"
#include "game/race/loading_tips.h"
#include "game/race/race_car.h"
#include "play/front_end_window.h"
#include "play/route_preview.h"
#include "play/turntable_view.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace engstrom {

class ArcadeScreens {
public:
    // Lets the 3D views go (a race is loading: the Vita's memory); each
    // opening makes them again.
    void releaseViews();
    // The widescreen option changed (OPTIONS' DISPLAY): the car and map views' lenses.
    void setWidescreen(bool on) {
        widescreen_ = on;
        if (turntable_) turntable_->setWidescreen(on);
        if (map_) map_->setWidescreen(on);
        if (picture_) picture_->setWidescreen(on);
    }
    // `widescreen`: the game's option (the 3D views' lens).
    ArcadeScreens(gfx::Device& device, const std::string& installDir, const std::vector<std::string>& strings,
                  bool widescreen);
    // The same lists over the mods' Challenge Series or their arcade series
    // (docs/port/challenge-series.md, arcade-series.md) instead of the arcade's races.
    ArcadeScreens(gfx::Device& device, const std::string& installDir, const std::vector<std::string>& strings,
                  bool widescreen, assets::ChallengeList challenges);
    ~ArcadeScreens();

    // What a list's step asks of the front end.
    enum class Choice {
        None,
        Back,    // back: the window before
        Enter,   // an open entry chosen
        Locked,  // a locked one: the NO sound
    };

    // The Challenge Series' kinds, before the series: the series list's
    // window, an entry for each kind; the series list then shows its own.
    void openKinds(play::FrontEndWindow& w);
    Choice stepKinds(play::FrontEndWindow& w, frontend::UiCode code);
    void openSeries(play::FrontEndWindow& w);
    Choice stepSeries(play::FrontEndWindow& w, frontend::UiCode code);
    void openRaces(play::FrontEndWindow& w);
    Choice stepRaces(play::FrontEndWindow& w, frontend::UiCode code);
    // The race list's 3D views, one step of the game's frame (1/60 s): the
    // turntable's car and its fade (the window's FADEBOX), the route map.
    void stepRaceViews(play::FrontEndWindow& w, float seconds);

    // The loading screen (`arcade_loading`): the series' art and a tip by
    // the race's type. On the way back from a race (`afterRace`) the art is
    // the window's own (UI_ARCADE_LOADING); the tip is chosen again.
    void openLoading(play::FrontEndWindow& w, bool afterRace, game::LoadingTips& tips);
    // A race finished (its outcome by the arcade's rules): the progress, and
    // whether there is news for `arcade_results`.
    game::ArcadeProgress::News finishRace(const std::vector<game::ArcadeProgress::Result>& results);
    // The "win all races" cheat (WIN.): from now on, for this run of the
    // game, every arcade race left (finished or abandoned) is won.
    void setWinAll() { winAll_ = true; }
    // The results window (`arcade_results`): the news's title and comment.
    void openResults(play::FrontEndWindow& w);
    const game::ArcadeProgress::News& news() const { return news_; }
    // The last finishRace() won the race (at least one of its finishes).
    bool won() const { return won_; }

    int series() const { return series_; }
    int race() const { return race_; }
    const assets::ArcadeRace* chosenRace() const { return progress_ ? progress_->race(series_, race_) : nullptr; }
    game::ArcadeProgress* progress() { return progress_.get(); }
    const assets::ArcadeRaces& races() const { return races_; }
    // The Challenge Series' progress: the ids won, as the profile keeps them.
    void setChallengesWon(const std::vector<std::string>& won);
    std::vector<std::string> challengesWon() const;
    // Wins in another mod's list, kept in the same section: saved again with this one's.
    void setOtherWins(const std::vector<std::string>& won) { wonBefore_ = won; }
    std::string menuName() const;               // the main menu's row for the mods' series
    bool choose(const std::string& challenge);  // (testing) by its id, locked or not

private:
    std::string line(size_t n) const;
    std::string seriesName(int series) const;
    void showSeries(play::FrontEndWindow& w);
    void showKind(play::FrontEndWindow& w);
    // The series' picture: the arcade's own art, a challenge series' with its car.
    void showPicture(play::FrontEndWindow& w, int series);
    void showPicture(play::FrontEndWindow& w, const assets::ChallengePicture& picture, int series);
    std::string kindName(const std::string& type) const;
    void showRace(play::FrontEndWindow& w);
    int previewBhp(const assets::ArcadeRace& race);  // game::arcadePreviewBhp, kept per race
    // The race's dress for the car at `at` in its list, kept per car.
    const assets::CarLook& raceLook(const assets::ArcadeRace& race, size_t at);
    static size_t playerAt(const assets::ArcadeRace& race);

    const std::vector<std::string>& strings_;
    std::optional<assets::ChallengeList> challenges_;  // the Challenge Series' lists
    std::vector<std::string> wonBefore_;               // as last read
    std::unique_ptr<SeriesPicture> picture_;           // the challenges'
    std::string kind_;                                 // the kind chosen: a ChallengeSeries::type
    assets::ArcadeRaces races_;
    std::unique_ptr<game::ArcadeProgress> progress_;
    assets::CarDefs cars_;
    std::vector<std::string> routes_;  // the route table's worlds by slot
    std::vector<int> listed_;          // the series list's entries: series indices
    int series_ = 0, race_ = 0;
    game::ArcadeProgress::News news_;
    bool won_ = false;
    std::string installDir_;
    std::unique_ptr<game::PartsData> parts_;                   // read when first needed
    std::map<int, int> bhp_;                                   // by race number
    std::map<std::pair<int, size_t>, assets::CarLook> looks_;  // by race number and car
    gfx::Device& device_;
    bool widescreen_ = true;
    std::unique_ptr<play::TurntableView> turntable_;  // the race list's car, made as the list first opens
    std::unique_ptr<play::RoutePreview> map_;         // the race list's map, likewise
    int turntableRace_ = -1;                          // the race whose car and route were last shown
    bool winAll_ = false;
};

} // namespace engstrom
