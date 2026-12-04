#pragma once

// The leader's scene (`character`; docs/formats/career.md, "Side bets"):
// the leader's Bink clips one after another, the menus, the two cars, the
// money; the rules are game::career::BetTalk's.

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career_bets.h"
#include "play/front_end_window.h"
#include "play/movie_player.h"
#include "play/turntable_view.h"

#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class CareerBetScene {
public:
    CareerBetScene(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings, bool widescreen);
    ~CareerBetScene();

    void open(play::FrontEndWindow& w, game::career::Career& career, game::career::Meeting& meeting);
    void close();
    // Lets the leader's and the player's cars go (a race is loading: the Vita's heap needs the room);
    // the next opening makes them again.
    void releaseViews();

    // What the front end is to do next.
    enum class Choice { None, Ask, Popup, Contact, Save, CarStats, End };
    Choice step(play::FrontEndWindow& w, play::MoviePlayer& movies, frontend::UiCode code, frontend::UiSounds& sounds,
                float seconds);
    void animate(play::FrontEndWindow& w, float seconds);

    // Choice::Ask: the box's lines, then answer().
    std::vector<int> askLines() const;
    void answer(play::FrontEndWindow& w, bool yes);
    // Choice::Popup / Contact: the box's text.
    const std::string& note() const { return note_; }
    // Choice::CarStats: the rival leader's car (CHECK CAR shows its spec).
    game::career::CarRecord rivalCar() const;
    // Choice::Popup: the respect change (CMSRespectMsg's).
    int popupCrew() const { return popupCrew_; }
    int popupAmount() const { return popupAmount_; }
    // Choice::Save: the career is saved, then saved().
    void saved() { talk_->saved(); }
    game::career::BetTalk::End end() const { return talk_ ? talk_->end() : game::career::BetTalk::End::None; }

private:
    std::string line(int n) const;
    void showMenu(play::FrontEndWindow& w);
    void showCarViews(play::FrontEndWindow& w, const game::career::Meeting& meeting);
    void showCars(play::FrontEndWindow& w);

    gfx::Device& device_;
    std::string gameDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_;
    game::career::Career* career_ = nullptr;
    game::career::Meeting* meeting_ = nullptr;
    std::unique_ptr<game::career::BetTalk> talk_;
    std::unique_ptr<play::TurntableView> leaderCar_, playerCar_;
    std::string clip_;    // playing (movies/<clip>)
    int clipFrames_ = 0;  // frames since it was asked for
    bool menuOnScreen_ = false, carsOnScreen_ = false;
    game::career::BetTalk::Ask ask_ = game::career::BetTalk::Ask::None;
    std::string note_;
    int popupCrew_ = 0, popupAmount_ = 0;
    float fade_ = 1.0f;  // SKIPFADE

public:
    // --- After the race (`characterPostRace`): the outcome, the pot, the
    // leader's reaction; SELECT goes on.
    void openAftermath(play::FrontEndWindow& w, game::career::Career& career, game::career::Meeting& meeting);
    // True when SELECT ends it (the pink slip handed over, the bet over).
    bool stepAftermath(play::FrontEndWindow& w, play::MoviePlayer& movies, frontend::UiCode code,
                       frontend::UiSounds& sounds);
    // The intro's repair bill just charged (its box: "Repair bill for T.K.'s
    // car " and the amount), once; 0 none.
    int takeRepairBill() {
        const int b = repairBill_;
        repairBill_ = 0;
        return b;
    }

private:
    std::unique_ptr<game::career::BetAftermath> after_;
    float pot_ = 0, cashShown_ = 0, potDelay_ = 0;
    int repairBill_ = 0;
};

} // namespace engstrom
