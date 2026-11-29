#pragma once

// The car dealer's screens (docs/formats/career.md, "The car dealer"): the
// dealership's list of the stock (`CMSCarDealership`) and the purchase
// (`carbuy`).

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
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

    // --- The dealership: the stock; OK buys the highlighted car.
    void openList(play::FrontEndWindow& w, game::career::Career& career);
    enum class Choice { None, Back, Buy };
    Choice stepList(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void animateList(play::FrontEndWindow& w, float seconds);
    // The money when the dealership opened (BACK saves when it changed).
    int moneyAtOpen() const { return moneyAtOpen_; }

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
    void showValues(play::FrontEndWindow& w);
    game::career::CarRecord stockRecord(const game::career::StockCar& s) const;

    gfx::Device& device_;
    std::string gameDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_;
    game::career::Career* career_ = nullptr;
    std::unique_ptr<play::TurntableView> turntable_;
    std::unique_ptr<play::ShowroomView> showroom_;
    int shown_ = -1, lastItem_ = -1, remembered_ = 0;
    int chosen_ = -1;  // the stock car being bought
    bool bought_ = false;
    int moneyAtOpen_ = 0;
};

} // namespace engstrom
