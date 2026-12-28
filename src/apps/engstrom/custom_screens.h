#pragma once

// Custom race's screens (docs/formats/game-modes.md, "Custom race"): the
// car group (`instant_manu`), the car (`instant_selcar`), the race type
// (`instant_seltype`), the setup wizard (`instant_setup`) and the loading
// screen (`custom_loader`); for split screen's two players the same group
// and setup, then their cars (`split_selcar`, custom_split_car.cpp). The
// choices build the race (game::buildCustomRace); what is unlocked follows
// the arcade's progress (game::ArcadeUnlocks).

#include "assets/car/car_defs.h"
#include "assets/frontend/arcade_races.h"
#include "assets/frontend/car_groups.h"
#include "core/game_files.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/arcade/arcade_progress.h"
#include "game/custom/custom_race.h"
#include "game/race/championship.h"
#include "game/race/loading_tips.h"
#include "game/race/race_car.h"
#include "play/front_end_window.h"
#include "play/route_preview.h"
#include "play/turntable_view.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace engstrom {

class CustomScreens {
public:
    // Lets the 3D views go (a race is loading: the Vita's memory); each
    // opening makes them again.
    void releaseViews();
    // The widescreen option changed (OPTIONS' DISPLAY): the car and map views' lenses.
    void setWidescreen(bool on) {
        widescreen_ = on;
        if (turntable_) turntable_->setWidescreen(on);
        if (map_) map_->setWidescreen(on);
    }
    // `progress`, `races`: the arcade's (what it has unlocked).
    CustomScreens(gfx::Device& device, const std::string& installDir, const std::vector<std::string>& strings,
                  bool widescreen, const game::ArcadeProgress& progress, const assets::ArcadeRaces& races);
    ~CustomScreens();

    // The display names of a car group's cars (0 = GROUP G .. 6 = GROUP A);
    // none past the groups.
    std::vector<std::string> groupCarNames(int group) const;
    // A car id's name as the game shows it (the id when unknown).
    std::string carName(const std::string& car) const;
    // District `district`'s route worlds (config/custom-race.toml's
    // districts, in the texts' order), read once.
    const std::vector<std::string>& routesOf(int district) { return districtRoutes(district); }

    // What a screen's step asks of the front end.
    enum class Choice {
        None,
        Back,        // the screen before
        Enter,       // on to the next screen
        Locked,      // the NO sound
        AskMod,      // the car screen asks AUTO-MOD CAR? (answerMod)
        Go,          // the setup is done: the race
        SecondLeft,  // split screen: player 2 let their device go (BACK while not ready)
    };

    // Two players (the multi menu's SPLITSCREEN) or one (the main menu's
    // CUSTOM RACE): split screen's setup and race (docs/formats/split-screen.md).
    void setPlayers(int players) {
        choices_.players = players;
        if (players > 1) choices_.type = game::CustomType::Race;  // always a race
    }
    int players() const { return choices_.players; }
    // Split screen's car screen: each player's car of the shared group,
    // colour, mods and READY; player 2's half covered (PRESS START) until
    // they join. Back: player 1's BACK while not ready; Go: both ready.
    void openSplitCar(play::FrontEndWindow& w);
    Choice stepSplitCar(play::FrontEndWindow& w, int player, frontend::UiCode code, frontend::UiSounds& sounds);
    void setSecondJoined(play::FrontEndWindow& w, bool joined);
    bool secondJoined() const { return joined_; }
    void stepSplitViews(play::FrontEndWindow& w, float seconds);

    // The LAN game's set-up (docs/formats/network.md, "Stages"): one race
    // (no race type, no opponents), every car and route open; the group and
    // the setup pages are the host's, and a client's screens follow what the
    // host sent (`follow...`). Off: the screens are the player's own.
    void setShared(bool shared);
    // An online career game's race type, the host's (a client's highlight
    // follows it; the setup's pages are the type's).
    void followType(play::FrontEndWindow& w, game::CustomType type);
    // A session's race back to the plain race (an online career's type gone).
    void resetType() { choices_.type = game::CustomType::Race; }
    bool shared() const { return shared_; }
    const game::CustomChoices& choices() const { return choices_; }
    game::CustomPage page() const { return page_; }
    void followGroup(play::FrontEndWindow& w, int group);
    // The host's page and values (`laps` 1..6, `timeOfDay` 1..4, `wet`).
    void followSetup(play::FrontEndWindow& w, game::CustomPage page, const std::string& district,
                     const std::string& route, int laps, int timeOfDay, bool wet);
    // The host's own: a time of day and weather of its choosing as the setup opens.
    void setConditions(int timeOfDay, bool wet) {
        choices_.timeOfDay = timeOfDay;
        choices_.wet = wet;
    }
    // The car the player would race in the group (the one the car screen
    // last showed, else the group's first): its entry and dress.
    std::pair<game::RaceEntry, assets::CarLook> sharedCar();
    // The car screen opened from the LAN car choice (CHANGE CAR) and left
    // again with BACK: the car before it.
    void keepCar() { keptCar_ = {carSlot_, choices_.group}; }
    void restoreCar() { std::tie(carSlot_, choices_.group) = keptCar_; }
    // As the screens show them: a district (its track archive's name), a car.
    std::string districtCaption(const std::string& district) const;
    std::string carCaption(const std::string& car) const;

    // The player's save (its own car and route locks besides the rules).
    void setSave(const assets::ArcadeSave* save) { save_ = save; }

    void openGroups(play::FrontEndWindow& w);
    Choice stepGroups(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openCar(play::FrontEndWindow& w);
    Choice stepCar(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // AUTO-MOD CAR? answered: yes mods the car and stays on the screen; no
    // goes on (Enter).
    Choice answerMod(play::FrontEndWindow& w, bool yes);
    void openType(play::FrontEndWindow& w);
    Choice stepType(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openSetup(play::FrontEndWindow& w);
    // VIEW SHOWOFF TUTORIAL?: asked as a Show Off's setup opens, once for
    // each time SHOWOFF is chosen; true when it is to be asked now.
    bool askTutorial();
    Choice stepSetup(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // The car screen's turntable and the setup's map, each frame drawn.
    void stepViews(play::FrontEndWindow& w, float seconds);
    void openLoading(play::FrontEndWindow& w, game::LoadingTips& tips);

    // The race the setup built (after Go).
    const game::RaceSpec* race() const { return race_ ? race_.get() : nullptr; }
    // The championship it is a race of (null: none). Its race left with each
    // car's place (none: abandoned, and the championship with it); true when
    // race() is now the next one.
    const game::Championship* championship() const { return championship_.get(); }
    bool championshipRaceEnded(const std::vector<int>& places);

private:
    std::string line(size_t n) const;
    const std::vector<std::string>& groupCars() const;
    void showGroup(play::FrontEndWindow& w);
    void showCar(play::FrontEndWindow& w);
    bool carLocked(const std::string& car) const;
    std::unique_ptr<game::ArcadeUnlocks> makeUnlocks() const;
    int carBhp(const std::string& car, int modLevel, int partsLevel);
    int driveClass(const std::string& car);           // 0 FWD, 1 RWD, 2 4WD
    std::string flagFor(const std::string& country);  // config/car-flags.toml (read once)
    bool hasLogo(const std::string& maker);           // ui.dat has ui_<maker> (looked up once)
    void showPage(play::FrontEndWindow& w);           // the setup page's items
    void pageChanged(play::FrontEndWindow& w);        // the highlighted item taken as the choice
    const std::vector<std::string>& districtRoutes(int district);
    assets::CarLook carLook();
    assets::CarLook lookOf(const game::CustomChoices::Car& car, uint32_t seed);  // as the race will dress it
    std::pair<game::RaceEntry, assets::CarLook> dressed(const game::CustomChoices::Car& car, uint32_t seed);
    void pickShown();  // the choices take the car the car screen shows (its colour, HUD colours, mods)
    void build();

    gfx::Device& device_;
    std::string installDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_ = true;
    const game::ArcadeProgress& progress_;
    const assets::ArcadeRaces& races_;
    const assets::ArcadeSave* save_ = nullptr;
    assets::CarGroups groups_;
    std::set<std::string> unsaved_;  // mods' cars past the save's places (never locked), lower case
    assets::CarDefs cars_;
    std::vector<std::string> districts_;                       // track archives (config/custom-race.toml)
    size_t racedDistricts_ = 0;                                // the first of them; the rest free roam's only
    std::map<int, std::vector<std::string>> routes_;           // by district: its .tdf's worlds
    std::unique_ptr<game::ArcadeUnlocks> unlocks_;             // as the group screen opens
    std::unique_ptr<game::PartsData> parts_;                   // read when first needed
    std::map<std::string, int> bhp_;                           // by car and parts
    std::map<std::string, int> classes_;                       // by car (driveClass)
    std::map<std::string, bool> logos_;                        // by maker (hasLogo)
    std::optional<std::map<std::string, std::string>> flags_;  // by country (flagFor)
    // The colour shown, by car (kept for the session): a palette entry once
    // UP / DOWN chose one, else the car's own (collection_).
    std::map<std::string, int> paint_;
    // The HUD colours drawn with each repaint, by car (kept as the colour).
    std::map<std::string, int> dials_;
    std::map<std::string, assets::Paint> collection_;  // arcadecollection.txt
    int colourIndex_ = 0;                              // UP / DOWN's place in the palette (0 as the screen opens)
    std::map<std::string, int> mods_;                  // the mod level, by car (stock when the groups open)
    game::CustomChoices choices_;
    bool firstVisit_ = true;
    bool prototypes_ = false;  // PROTOTYPE-MOD offered
    std::unique_ptr<play::TurntableView> turntable_;
    std::unique_ptr<play::RoutePreview> map_;
    std::string shownCar_;  // the turntable's (car and dress)
    // The setup: its page, the districts and routes it lists.
    game::CustomPage page_ = game::CustomPage::District;
    std::vector<int> listedDistricts_;
    std::vector<std::string> listedRoutes_;
    int lastDistrict_ = 0;  // the district page starts on it
    int lastSelected_ = -1;
    std::minstd_rand random_;
    core::GameFiles uiFiles_;  // ui.dat (the logos)
    std::unique_ptr<game::RaceSpec> race_;
    std::unique_ptr<game::Championship> championship_;
    // Its setup: each race's route and laps as chosen, and the one being chosen.
    std::vector<std::string> cupRoutes_;
    std::vector<int> cupLaps_;
    size_t cupRace_ = 0;
    uint32_t cupSeed_ = 1;   // draws the suggestions
    bool cupTitle_ = false;  // the title says which race
    void openCupRace(size_t race);
    int districtOf(const std::string& route);
    // Split screen's car screen, each player's (their own colours and mods
    // by car, as each has their own car list in the game).
    struct SplitPlayer {
        size_t slot = 0;
        int colourIndex = 0;
        bool ready = false;
        std::map<std::string, int> paint, dials, mods;
        uint32_t seed = 1;
        game::CustomChoices::Car pick;
        std::unique_ptr<play::TurntableView> turntable;
        std::string shown;
    };
    std::array<SplitPlayer, 2> split_;
    bool joined_ = false;
    void showSplitCar(play::FrontEndWindow& w, int player);
    bool tutorialAsked_ = false;
    bool shared_ = false;
    std::string followed_;                  // the host's setup last followed (page and values)
    std::pair<size_t, int> keptCar_{0, 0};  // (car slot, group)
    size_t carSlot_ = 0;                    // the car shown, in its group (kept when the group changes; 0 past its end)
    uint32_t seed_ = 1;                     // the player's car's draws (its dress and parts), new with each mod
};

} // namespace engstrom
