#pragma once

// The workshop's part-by-part buying under CUSTOMIZE (docs/formats/career.md,
// "Buying parts"): the categories (`tuningmenu`), a category's levels
// (`performtype`: STOCK, LEVEL 1..3, PROTOTYPE), a level's makers
// (`performmod`, with the part's meters, `performance`), the purchase
// (`buymod`). Each replaces the last over a car's menu, whose PRICE box and
// car they use.

#include "career_garage_preview.h"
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
    void setPreview(GaragePreview* preview) { preview_ = preview; }
    void setInput(const frontend::UiKeys& held, float seconds) {
        held_ = held;
        seconds_ = seconds;
    }
    // The exhaust's level and maker (its makers' screen is the rims').
    int category() const { return category_; }
    int level() const { return level_; }
    void setSupplier(const std::string& supplier) { supplier_ = supplier; }

    // --- The categories. Opened: the power again; a prototype gained or
    // lost (its box line, 0 none).
    int openCategories(play::FrontEndWindow& w, play::FrontEndWindow& carMenu);
    enum class Choice { None, Back, Next, NotYet, Spec, Ask, Refused, Hint, Go, AskGears };
    const std::string& go() const { return go_; }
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

    // --- The drives under the categories: an exhaust by its maker
    // (`exhaustmenu`), the ride height (`suspensionmenu`), the engine chip
    // (`enginechip`), the gear ratios (`gearboxmenu`).
    void openDrive(const std::string& kind, play::FrontEndWindow& w, play::FrontEndWindow& carMenu);
    Choice stepDrive(const std::string& kind, play::FrontEndWindow& w, play::FrontEndWindow& carMenu,
                     frontend::UiCode code, frontend::UiSounds& sounds);
    // The gear ratios' own box: "NEW MOD PRICE $500 / ARE YOU SURE?"; YES.
    std::string gearsText() const;
    void buyGears();
    // J1CustomCars' gearbox variants: for a car with them GEARBOX lists
    // STOCK and the variants on the levels' page first (AskGears there: a
    // variant to buy, its box).
    std::string gearboxText() const;
    void buyGearbox();
    void showGearMeters(play::FrontEndWindow& meters);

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
    std::vector<assets::GearboxVariant> variants() const;
    void openGearboxes(play::FrontEndWindow& w);
    Choice stepGearboxes(const frontend::MenuItem* item, bool locked, frontend::UiCode code,
                         frontend::UiSounds& sounds);
    bool gearboxList() const { return category_ == int(assets::PartCategory::Gearbox); }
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
    // What is being bought, at what price.
    enum class Buying { Part, RideHeight, Chip };
    Buying buying_ = Buying::Part;
    int price_ = 0;
    GaragePreview* preview_ = nullptr;
    frontend::UiKeys held_;
    float seconds_ = 0;
    std::string go_, supplier_;
    // The drives' state.
    std::vector<int> parts_;  // exhaustmenu's
    int fitted_ = -1, shown_ = -1;
    float slider_ = 0.5f, entry_ = 0;
    float chipBhp_ = 0;  // the power with a neutral chip
    int bhpNow_ = 0;     // trunc(the power now)
    float newChip_ = 1.0f;
    int gearbox_ = 0;  // the variant being bought
};

} // namespace engstrom
