#pragma once

// The workshop's menu for one of the player's cars (`carsel`;
// docs/formats/career.md, "The workshop"): the car in the garage, its class,
// power and the money; REPAIR / MAINTAIN (only while the car needs it, and
// then the menu's ways to drive or change the car are shut), CAR SPEC, the
// shops and drives, SELL CAR, LEAVE WORKSHOP.

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "play/front_end_window.h"
#include "play/showroom_view.h"

#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class CareerCarMenu {
public:
    CareerCarMenu(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings, bool widescreen);
    ~CareerCarMenu();

    // Opened on garage car `garageIndex` (the window is built afresh).
    // `afterRace`: reached from a race's end (BACK reads CAREER MENU).
    void open(play::FrontEndWindow& w, game::career::Career& career, int garageIndex, bool afterRace = false);
    enum class Choice {
        None,
        Leave,      // LEAVE WORKSHOP or BACK: to the car collection
        Spec,       // CAR SPEC
        NotYet,     // a row the menu does not know (none in the game's ui.dat)
        AskRepair,  // "Repair this car for"
        NoCash,     // the repair costs more than the money
        AskSell,    // "Sell this car for"
        Shop,       // TUNING SHOP
        Customise,  // CUSTOMIZE
        Scheme,     // CREW CAR SCHEME
        TestDrive,  // TEST DRIVE
        Dyno,       // DYNAMOMETER
    };
    Choice step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void animate(float seconds);
    // A window opens on top (CAR SPEC): the menu and its bars hidden until
    // the menu is on top again.
    void hideMenu(play::FrontEndWindow& w);

    // The boxes' amounts: the repair cost, the sell value.
    std::string repairPrice() const;
    std::string sellPrice() const;
    // YES: repaired (the menu opens again on the clean car); sold.
    void repair(play::FrontEndWindow& w);
    void sell();
    // After a purchase on top: the money, class, power and the car shown
    // again (the cursor kept).
    void refresh(play::FrontEndWindow& w);
    bool needsRepair() const { return needsRepair_; }
    int car() const { return car_; }
    // The garage view (the styling shops' previews and camera).
    play::ShowroomView* view() { return view_.get(); }
    // Lets the garage view go (a race is loading: the Vita's memory); the
    // next opening makes it again. The shops given it must forget it too.
    void releaseView() { view_.reset(); }

private:
    std::string line(int n) const;
    const game::career::CarRecord& record() const;

    gfx::Device& device_;
    std::string gameDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_;
    game::career::Career* career_ = nullptr;
    int car_ = -1;  // the garage index
    std::unique_ptr<play::ShowroomView> view_;
    std::vector<frontend::MenuItem> allItems_;  // the .ui's (the window is kept between visits)
    bool needsRepair_ = false;
    bool priceShown_ = false;
    bool menuHidden_ = false;
};

} // namespace engstrom
