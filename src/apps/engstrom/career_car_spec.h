#pragma once

// CAR SPEC (`car_stats2`, `car_stats2purple`; docs/formats/career.md, "Car
// spec"): a car's power, class, value, money spent and won, and an icon per
// performance and styling mod: fitted, available or locked. The player's
// own car shows its locks by the career's unlocks, the available mods
// pulsing, and TOGGLE LOGOS; another car (a rival's, a race result's) shows
// the fitted parts' makers' logos (`car_StatsLogos`, an overlay) at once.

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "play/front_end_window.h"

#include <string>
#include <vector>

namespace engstrom {

class CareerCarSpec {
public:
    explicit CareerCarSpec(const std::vector<std::string>& strings) : strings_(strings) {}

    // The car to show next, and whether it is the player's to manage (set by
    // the screen that opens it).
    void show(const game::career::Career& career, const game::career::CarRecord& car, bool own) {
        career_ = &career;
        car_ = car;
        own_ = own;
    }
    bool own() const { return own_; }

    // The window opened: its texts and icons. True when the logos overlay
    // opens with it (another car's view).
    bool open(play::FrontEndWindow& w);
    // The overlay opened: each fitted performance part's maker's logo, or
    // STOCK.
    void openLogos(play::FrontEndWindow& w) const;

    enum class Choice { None, Close, ShowLogos, HideLogos };
    Choice step(frontend::UiCode code, frontend::UiSounds& sounds);
    // The available mods' pulse (the player's own car only).
    void animate(play::FrontEndWindow& w, float seconds);

private:
    std::string line(int n) const;
    void fillIcons(play::FrontEndWindow& w);

    const std::vector<std::string>& strings_;
    const game::career::Career* career_ = nullptr;
    game::career::CarRecord car_;
    bool own_ = false;
    bool logos_ = false;                // the overlay is up
    std::vector<std::string> pulsing_;  // the icons that pulse
    std::vector<std::string> shownIcons_;
};

} // namespace engstrom
