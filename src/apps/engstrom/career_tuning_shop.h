#pragma once

// The workshop's TUNING SHOP (`modshop`; docs/formats/career.md, "The tuning
// shop"), over a car's menu: "ASSESSING..." for 3 s, then the upgrade packs
// (one per power class), each with its new power, class, price, four meters
// and the parts it fits (level and maker per row); OK buys the highlighted
// one.

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "game/career/career_tuning.h"
#include "play/front_end_window.h"

#include <string>
#include <vector>

namespace engstrom {

class CareerTuningShop {
public:
    explicit CareerTuningShop(const std::vector<std::string>& strings) : strings_(strings) {}

    // Opened on garage car `car`: the packs are built (they differ each
    // visit).
    void open(play::FrontEndWindow& w, game::career::Career& career, int car);
    enum class Choice { None, Close, NoPacks, AskBuy, NoCash };
    Choice step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds);

    // The boxes' texts.
    std::string noPacksText() const;
    std::string buyText() const;
    // YES: bought. True when the car has just become a prototype.
    bool buy();

private:
    std::string line(int n) const;
    void showPack(play::FrontEndWindow& w, int j);

    const std::vector<std::string>& strings_;
    game::career::Career* career_ = nullptr;
    int car_ = -1;
    std::vector<game::career::TuningPack> packs_;
    float analysis_ = 0;
    int beeps_ = 0;
    int shown_ = -1;
};

} // namespace engstrom
