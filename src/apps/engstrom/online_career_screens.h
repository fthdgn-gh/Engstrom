#pragma once

// The online career game's pages (docs/formats/front-end.md, "Online
// career"): CREATE (`online_career_create`) and SEARCH
// (`online_career_search`), whose values turn red when the player's career
// cannot enter such a game, and the career half of the results
// (`online_career_results`): a game's details, and whether its row can be
// chosen. The hosting, searching and joining are OnlineScreens'.

#include "assets/frontend/profile_save.h"
#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/online_career.h"
#include "net/online/game_search.h"
#include "play/front_end_window.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace game::career {
class Career;
}

namespace engstrom {

class OnlineCareerScreens {
public:
    explicit OnlineCareerScreens(const std::vector<std::string>& strings) : strings_(strings) {}

    // The profile's: the pages' choices (settings.dat), and its autosave
    // (a pink slip needs it on).
    struct Store {
        std::function<assets::OnlineCareerChoices()> load;
        std::function<bool(const assets::OnlineCareerChoices&)> save;
        std::function<bool()> autosave;
    };
    void setStore(Store store) { store_ = std::move(store); }
    // The career the pages read; null when the profile has none.
    void setCareer(game::career::Career* career) { career_ = career; }

    // ONLINE CAREER RACE chosen: the line of the box that refuses it (660 no
    // career, 665 no cars), or 0.
    int refused() const;

    // What a page asks: back, a box (`line`: english.txt's, or -1 the port's
    // pink-slip text), a game hosted with game(), or searched with search().
    struct Ask {
        enum class Kind { None, Back, Message, Host, Search };
        Kind kind = Kind::None;
        int line = 0;
    };
    void openCreate(play::FrontEndWindow& w);
    Ask stepCreate(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openSearch(play::FrontEndWindow& w);
    Ask stepSearch(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    const game::career::OnlineCareerGame& game() const { return game_; }
    const game::career::OnlineCareerSearch& search() const { return search_; }
    net::online::CareerCriteria criteria() const;

    // The results: a game's row can be chosen (the garage can enter it, the
    // pink slip aside); why joining it is refused (0: it is not); its
    // details (none: empty).
    bool rowEnabled(const net::online::FoundGame& g) const;
    int joinRefused(const net::online::FoundGame& g) const;
    void showDetails(play::FrontEndWindow& w, const net::online::FoundGame* g) const;
    // The settings of the game joined, for the race.
    static game::career::OnlineCareerGame settingsOf(const net::online::FoundGame& g);

private:
    std::string line(int n) const;
    game::career::OnlineGarage garage() const;
    std::string classText(int carClass, bool high) const;
    std::string teamText(int team) const;
    std::string criteriaTypeText(int type) const;
    std::string criteriaText(int type, int value) const;
    void showCreate(play::FrontEndWindow& w) const;
    void showSearch(play::FrontEndWindow& w) const;
    void fitClasses(int& lower, int& upper) const;
    void save() const;

    const std::vector<std::string>& strings_;
    Store store_;
    game::career::Career* career_ = nullptr;
    game::career::OnlineCareerGame game_;
    game::career::OnlineCareerSearch search_;
    std::unique_ptr<frontend::ButtonFocus> focus_;
};

} // namespace engstrom
