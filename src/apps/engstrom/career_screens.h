#pragma once

// The career's screens (docs/formats/career.md, "The screens"): CAREER on
// the main menu, CONTINUE / NEW GAME (`cmsnewcont`), the hub
// (`cmsmainmenu`) and the event calendar (`cmscalendar`). The career itself
// is game::career::Career; it is read from and saved to the profile in use
// (its Engstrom copy: docs/formats/saves.md, "The port").

#include "career_calendar.h"
#include "core/crt_random.h"
#include "game/career/career.h"
#include "play/front_end_window.h"

#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace engstrom {

class CareerScreens {
public:
    // `strings`: english.txt (by line).
    CareerScreens(std::string gameDir, const std::vector<std::string>& strings);

    // The profile in use: its career section (none: no career yet), how to
    // save one, and the player's name.
    struct Profile {
        std::function<std::optional<std::vector<uint8_t>>()> read;
        std::function<bool(const std::vector<uint8_t>&)> write;
        std::function<std::string()> name;
        std::function<game::career::PlayerCrew()> crew;  // the profile's crew name and logo
        // The crew's car scheme (the profile's settings.dat), and saving it.
        std::function<std::optional<std::vector<uint8_t>>()> readScheme;
        std::function<bool(const std::vector<uint8_t>&)> writeScheme;
        // The added cars' data (game::career::AddedCarsSave), and saving it.
        std::function<game::career::AddedCarsSave()> readAdded;
        std::function<bool(const game::career::AddedCarsSave&)> writeAdded;
    };
    std::optional<std::vector<uint8_t>> crewScheme() const {
        return profile_.readScheme ? profile_.readScheme() : std::nullopt;
    }
    bool saveCrewScheme(const std::vector<uint8_t>& scheme) const {
        return profile_.writeScheme && profile_.writeScheme(scheme);
    }
    void setProfile(Profile profile) { profile_ = std::move(profile); }

    // CAREER chosen: the profile's career read. Continue: it has one past its
    // intro (CONTINUE / NEW GAME is offered); Started: a new career began
    // (none, or its intro not over: the game starts again); Failed: the
    // career's files could not be read.
    enum class Entry { Continue, Started, Failed };
    Entry enter();
    // NEW GAME confirmed.
    void newGame();
    // A new driver's career section (CMSGlobal.sav): a new career with its
    // intro not begun and the phone chosen; empty when the career's files
    // cannot be read. (The game makes one again when CAREER is chosen:
    // docs/formats/saves.md.)
    std::vector<uint8_t> newProfileCareer(const std::string& name, const game::career::PlayerCrew& crew, int phone);
    // The career into the profile; false when it could not be written.
    bool save();
    // A cheat (game::career::cheatMoney...) on the profile's career: the one
    // open, else the one saved (none: nothing to change), then saved.
    // `playerName` is the profile's.
    bool cheat(const std::function<void(game::career::Career&, const std::string& playerName)>& apply);

    // The hub opened: its header, WORKSHOP only with cars; the day's rules
    // that run as it opens (the bail-out, the free repair). The line of the
    // notice they bring (0: none).
    int openHub(play::FrontEndWindow& w);

    // The line a career message box shows (bail-out, free repair).
    int noticeLine() const { return noticeLine_; }

    game::career::Career* career() { return career_.get(); }
    // The online career's view of the profile's career (docs/formats/
    // front-end.md, "Online career"): the one open, else the one saved;
    // null when the profile has none past its intro (the game's "no career
    // save game").
    game::career::Career* onlineCareer();
    CareerCalendar* calendar() { return calendar_.get(); }

    // The header: CASH and DATE as they are now.
    void showHeader(play::FrontEndWindow& w);

private:
    bool loadData();
    // The career open, else the profile's read; false when there is none.
    bool loadSaved();
    std::string line(int n) const;

    std::string gameDir_;
    const std::vector<std::string>& strings_;
    game::career::AddedCarsSave readAdded();
    bool hadGearboxes_ = false;  // the profile has a J1CustomCarsGearbox.sav (rewritten even when emptied)

    Profile profile_;
    std::shared_ptr<const game::career::CareerData> data_;
    core::CrtRandom random_;
    std::unique_ptr<game::career::Career> career_;
    std::string careerOf_;  // the profile career_ is of
    std::string profileName() const { return profile_.name ? profile_.name() : std::string(); }
    std::unique_ptr<CareerCalendar> calendar_;
    int noticeLine_ = 0;
};

} // namespace engstrom
