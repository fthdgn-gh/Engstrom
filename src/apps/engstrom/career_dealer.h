#pragma once

// The car dealer's screens (docs/formats/career.md, "The car dealer", "The
// workshop"): the dealership's list of the stock (`CMSCarDealership`), the
// purchase (`carbuy`), and the same list screen for the player's own cars
// (the workshop, `CMSCarCollection2`).

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "game/career/career_cars.h"
#include "play/front_end_window.h"
#include "play/showroom_view.h"
#include "play/turntable_view.h"

#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class CareerDealer {
public:
    CareerDealer(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings, bool widescreen);
    ~CareerDealer();

    // --- The list: the dealer's stock (OK buys the highlighted car) or the
    // workshop's own cars (OK opens the car, REPAIR CAR repairs it).
    enum class Mode { Dealer, Workshop };
    void openList(play::FrontEndWindow& w, game::career::Career& career, Mode mode);
    enum class Choice { None, Back, Buy, Open, Spec, AskRepair, NoCash };
    Choice stepList(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void animateList(play::FrontEndWindow& w, float seconds);
    // The money when the list opened (BACK saves when it changed).
    int moneyAtOpen() const { return moneyAtOpen_; }

    // --- The workshop's repair of the shown car.
    // "Repair this car for" + the cost.
    std::string repairText() const;
    // YES: charged and repaired, the list built again.
    void repair(play::FrontEndWindow& w);
    // The garage index of the car OK chose.
    int chosenCar() const { return chosen_; }

    // --- The purchase of the chosen stock car.
    void openBuy(play::FrontEndWindow& w);
    enum class BuyChoice { None, Back, AskBuy, NoCash, GarageFull, Leave };
    BuyChoice stepBuy(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void animateBuy(float seconds);
    // "Buy this car for" + the price: YES buys it (true: "Car purchased").
    std::string price() const;
    bool buy(play::FrontEndWindow& w);
    void closeBuy();

private:
    std::string line(int n) const;
    void fillMenu(play::FrontEndWindow& w);
    void showValues(play::FrontEndWindow& w);
    void load(play::FrontEndWindow& w, int k);
    game::career::CarRecord stockRecord(const game::career::StockCar& s) const;

    gfx::Device& device_;
    std::string gameDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_;
    game::career::Career* career_ = nullptr;
    std::unique_ptr<play::TurntableView> turntable_;
    std::unique_ptr<play::ShowroomView> showroom_;
    Mode mode_ = Mode::Dealer;
    std::vector<game::career::GarageRow> rows_;  // the workshop's list
    int shown_ = -1, lastItem_ = -1;
    int remembered_[2] = {0, 0};  // the row last used, per mode
    bool repairOffered_ = false;  // the shown car is damaged
    int chosen_ = -1;             // the stock car being bought; the garage car opened
    bool bought_ = false;
    int moneyAtOpen_ = 0;
};

} // namespace engstrom
