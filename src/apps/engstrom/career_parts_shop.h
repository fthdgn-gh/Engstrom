#pragma once

// The workshop's part-by-part buying under CUSTOMIZE (docs/formats/career.md,
// "Buying parts"): the categories (`tuningmenu`), a category's levels
// (`performtype`: STOCK, LEVEL 1..3, PROTOTYPE), a level's makers
// (`performmod`, with the part's meters, `performance`), the purchase
// (`buymod`). Each replaces the last over a car's menu, whose PRICE box and
// car they use.

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "play/front_end_window.h"

#include <string>
#include <vector>

namespace engstrom {

class CareerPartsShop {
public:
    explicit CareerPartsShop(const std::vector<std::string>& strings) : strings_(strings) {}
    void use(game::career::Career& career, int car);

    // --- The categories. Opened: the power again; a prototype gained or
    // lost (its box line, 0 none).
    int openCategories(play::FrontEndWindow& w, play::FrontEndWindow& carMenu);
    enum class Choice { None, Back, Next, NotYet, Spec, Ask, Refused, Hint };
    Choice stepCategories(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    // --- A category's levels.
    void openLevels(play::FrontEndWindow& w);
    Choice stepLevels(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    std::string removeText() const;  // "REMOVE MOD..."
    void remove();

    // --- A level's makers (PRICE on the car's menu; the meters overlay).
    void openMakers(play::FrontEndWindow& w);
    Choice stepMakers(play::FrontEndWindow& w, play::FrontEndWindow& carMenu, frontend::UiCode code,
                      frontend::UiSounds& sounds);
    void closeMakers(play::FrontEndWindow& carMenu);
    void showMeters(play::FrontEndWindow& meters);

    // --- The purchase: Ask (its text, title) or Refused ("INSUFFICIENT
    // CASH").
    bool canBuy() const;
    std::string buyText() const;
    bool classChanges() const;
    void buy();

    // The box line of the last Refused / Hint.
    int boxLine() const { return boxLine_; }

private:
    std::string line(int n) const;
    game::career::CarRecord& car() { return career_->state().garage[size_t(car_)]; }
    const game::career::CarRecord& car() const { return career_->state().garage[size_t(car_)]; }

    const std::vector<std::string>& strings_;
    game::career::Career* career_ = nullptr;
    int car_ = -1;
    int category_ = 0, level_ = 0;
    std::vector<std::string> makers_;
    int part_ = -1;     // the highlighted maker's part
    float newBhp_ = 0;  // with it (a power category), else 0
    bool wasPrototype_ = false;
    bool hintShown_ = false;  // "Remember to save some cash" (the session's)
    int boxLine_ = 0;
};

} // namespace engstrom
