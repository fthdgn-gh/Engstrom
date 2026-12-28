#pragma once

// What a race draws over the scene: its HUD window (hud_sprint for sprints,
// hud_cruise for Show Off, hud_solo for challenges, else hud_race) with the
// race map in its MAP3D element and the game's HUD values (game::RaceHud),
// then the finish and results windows; or the viewer's debug HUD, or any
// ui.dat window the viewer names.

#include "assets/car/car_defs.h"
#include "game/hud/race_hud.h"
#include "game/race/championship.h"
#include "game/race/race_spec.h"
#include "input/actions.h"
#include "play/hud.h"
#include "play/hud_window.h"
#include "play/race_driver.h"
#include "play/screen_settings.h"
#include "scene/track/track_model.h"
#include "scene/ui/district_map.h"
#include "scene/ui/race_map.h"
#include "scene/ui/ui_screen.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace play {

// A sprint's heats (docs/formats/game-modes.md, "Sprint"): three offline,
// one in a network session; each car's points (6 / 4 / 2 for the first
// three) and race time carried from heat to heat.
struct SprintSeries {
    int heat = 0, heats = 3;
    std::vector<int> points;   // per car, the heats before this one
    std::vector<float> times;  // seconds, likewise
};

class RaceScreen {
public:
    // `track`, `driver` and `race` may be null.
    // `series`: a sprint's heats so far (null: not a sprint); `respect`: a
    // career race's respect (null: none).
    RaceScreen(gfx::Device& device, const ScreenSettings& o, const scene::TrackModel* track, RaceDriver* driver,
               const game::RaceSpec* race, const SprintSeries* series = nullptr, game::RespectFeed* respect = nullptr);

    // The player's options changed (the pause's OPTIONS): UNITS, TRACK MAP
    // and DRIVER AID INFO take effect on the HUD.
    void setOptions(bool kph, bool trackMap, bool driverAids);

    // A results window that has just opened, once (the game's lap-record
    // check runs as it opens): the race's, a sprint heat's or Show Off's
    // (a challenge's checks none).
    enum class Results { None, Race, Sprint, ShowOff };
    Results takeResultsOpened() {
        const Results r = resultsJustOpened_;
        resultsJustOpened_ = Results::None;
        return r;
    }
    // A career race: the results' menu has no RETRY (docs/formats/race-hud.md, "The finish").
    void setCareer(bool career) { career_ = career; }
    // A LAN race (docs/formats/front-end.md, "LAN"): the results' one row,
    // the host's "End Race" (2007), a client's "Leave Session" (2008); its
    // SELECT is Choice::Continue, which the race asks about first.
    void setLan(bool host) { lan_ = host ? 1 : 2; }
    // The UI sounds the finish's respect lines play (null: none).
    void setSound(std::function<void(const std::string&)> sound) { sound_ = std::move(sound); }
    // english.txt's lines (empty if missing).
    const std::vector<std::string>& strings() const { return strings_; }
    // A notice on every player's HUD (a LAN race's), queued after the one showing.
    void notice(const std::string& text, float seconds) {
        if (raceHud_) raceHud_->notice(text, seconds);
        if (secondHud_) secondHud_->notice(text, seconds);
    }
    // The HUD's colours (0..1): its panels' and its readouts' (the car's).
    const float* hudPanel() const { return hudPanel_; }
    const float* hudText() const { return hudText_; }
    // The window, if there is one (the intro's caption is drawn with it).
    scene::UiScreen* window() { return screen_.get(); }

    // Updates the HUD's values from the race and draws. `showHud` (H) hides
    // a race's HUD; `hideWindow` hides the window (the game hides the HUD
    // during the track intro); `opened` is seconds since the viewer started
    // (the window's animations).
    void draw(gfx::Device& device, bool showHud, bool hideWindow, float opened);

    // Free roam's whole map over the drive, in the HUD's place, opened or closed (none in a race).
    void toggleDistrictMap() { mapOpen_ = !mapOpen_ && districtMap_; }

    // The results window's menu (hud_race_results' MENU): the UI map's
    // LEFT / RIGHT move along it, SELECT picks an item, by its action
    // (docs/formats/race-hud.md, "The finish"): RETRY restarts the race, REPLAY plays
    // it back, CONTINUE quits. None until the window is open and an item
    // is picked.
    // Standings: a championship race's CONTINUE; its standings are next
    // (showStandings), whose own CONTINUE leaves.
    enum class Choice { None, Retry, Replay, Continue, NextHeat, Standings };
    // A championship's race (docs/port/championship.md; null: none): its
    // number at the go; every car's place now; the table with them counted.
    void setChampionship(const game::Championship* championship) { championship_ = championship; }
    std::vector<int> places() const;
    void showStandings(const std::vector<int>& places);
    // This heat's points (6 / 4 / 2 by place) and finish times, per car.
    std::vector<int> heatPoints() const;
    std::vector<float> heatTimes() const;
    Choice menu(const input::Actions& ui);
    // A finger's tap at x, y (pixels of the layout area) while the results
    // are up: a row of their menu taken, or chosen if it was; a sprint's
    // results (no rows): their OK. Taken by the next menu().
    // A tap on the results' row: taken, then chosen once shown (one tap);
    // on the taken row, chosen.
    void tap(float x, float y);
    // The mouse over a results row: it is taken.
    void hover(float x, float y);
    bool resultsUp() const { return results_ != nullptr; }

private:
    void openRaceHud(const ScreenSettings& o, const scene::TrackModel& track, const game::RaceSpec* race);
    void hideMap();  // TRACK MAP off: every element with "MAP" in its name
    bool aidArrow(bool driverAids) const;
    bool aidText(bool driverAids) const;
    // After the player's finish (docs/formats/race-hud.md, "The finish"):
    // hud_race_complete for 5 s, then hud_race_results.
    void finish(gfx::Device& device, float opened);
    void fillResults();
    std::unique_ptr<scene::UiScreen> openRaceResults();
    void fillSprintResults();
    const SprintSeries* series_ = nullptr;
    // A career race's respect, and hud_race_complete's lines of it
    // (docs/formats/race-hud.md, "Respect at the finish"): the total shown,
    // the best car's and the collection's still to fly in, each one's
    // hold, the delay before the first, the blink clock, the final total.
    game::RespectFeed* respect_ = nullptr;
    bool career_ = false;
    const game::Championship* championship_ = nullptr;
    bool championshipTold_ = false, standingsUp_ = false;
    int lan_ = 0;           // 1 host, 2 client
    bool watcher_ = false;  // a LAN watcher's hud_spectator
    std::function<void(const std::string&)> sound_;
    bool respectAtFinish_ = false;
    float respectTotal_ = 0, respectBestCar_ = 0, respectCollection_ = 0;
    float bestCarHold_ = 0, collectionHold_ = 0, respectDelay_ = 0, respectBlink_ = 0;
    bool bestCarLine_ = false, collectionLine_ = false;
    int respectFinal_ = 0;
    float respectClock_ = 0;                                // the race time the lines last moved at
    bool respectLines(float seconds);                       // true while the lines still fly in
    void showFinishRespect(scene::UiScreen& s, int value);  // a results window's counter
    bool nextHeatShown_ = false;                            // the first OK shows NEXT HEAT, the second starts it

    RaceDriver* driver_;
    float width_, height_;
    std::unique_ptr<scene::UiScreen> screen_;
    // Split screen's blank_split: the divider alone, while the HUD is hidden
    // (the intro and the pre-start; docs/formats/split-screen.md, "HUD").
    std::unique_ptr<scene::UiScreen> blank_;
    std::unique_ptr<scene::RaceMap> raceMap_;
    core::Mat4 toMap_ = core::Mat4::identity();        // from the race's world to the district map's
    std::unique_ptr<scene::DistrictMap> districtMap_;  // free roam's
    std::string districtName_;                         // its title
    bool mapOpen_ = false;
    void drawDistrictMap(gfx::Device& device);
    std::unique_ptr<HudWindow> hudWindow_;
    std::unique_ptr<game::RaceHud> raceHud_;
    float hudPanel_[3] = {38 / 255.0f, 39 / 255.0f, 194 / 255.0f},
          hudText_[3] = {182 / 255.0f, 182 / 255.0f, 253 / 255.0f};
    // Split screen: player 2's half of hud_split (raceHud_ is player 1's).
    std::unique_ptr<game::SeatWindow> secondWindow_;
    std::unique_ptr<game::RaceHud> secondHud_;
    bool split() const;
    std::unique_ptr<Hud> debugHud_;
    float hudTime_ = 0;  // the race time the HUD last saw
    // The finish: its windows, when the player finished (race time), and
    // what the windows need (the game's text, the cars' names).
    gfx::Device* device_ = nullptr;
    std::string gameDir_;
    ScreenSettings options_;
    std::string raceType_;                // the race's type ("Sprint", ...); empty: none
    bool freeRoam_ = false;               // a whole district, no race
    std::vector<std::string> mapHidden_;  // the MAP elements TRACK MAP off hid
    std::vector<std::string> strings_;
    std::unique_ptr<assets::CarDefs> carDefs_;
    std::unique_ptr<scene::UiScreen> complete_, results_;
    float finishedAt_ = -1.0f, completeOpened_ = 0.0f, resultsOpened_ = 0.0f;
    float hudOpened_ = 0.0f;  // draw()'s clock
    bool leftHeld_ = true, rightHeld_ = true, upHeld_ = true, downHeld_ = true,
         selectHeld_ = true;         // a press, not a hold
    bool tapSelect_ = false;         // tap()'s SELECT
    int tapRow_ = -1;                // a row a tap took, chosen once drawn
    mutable bool tapDrawn_ = false;  // ... it has been
    Results resultsJustOpened_ = Results::None;
};

} // namespace play
