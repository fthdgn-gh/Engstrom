#pragma once

// The career's grid walk (`CMSGridWalk`; docs/formats/career.md, "The grid
// walk"): the grid's six slots, each car on its own small turntable, the
// drivers' meters, and the way to the side bets and the start.

#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career_meeting.h"
#include "play/front_end_window.h"
#include "play/turntable_view.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class CareerGridWalk {
public:
    CareerGridWalk(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings, bool widescreen);
    ~CareerGridWalk();

    // `race`: a championship's race to come, "2/3" (empty: its first, or none).
    void open(play::FrontEndWindow& w, game::career::Career& career, game::career::Meeting& meeting,
              const std::string& race = {});
    void close();
    // Lets the cars on their turntables go (a race is loading: the Vita's heap needs the room);
    // the next opening makes them again.
    void releaseViews();
    // (Testing: --keys `start`) the focus on START RACE.
    void focusStart(play::FrontEndWindow& w);

    enum class Choice {
        None,
        Leave,     // BACK on the buttons: the question first
        Bet,       // a side bet with the slot's leader: the leader's scene
        Watch,     // a stake on the slot's crew: the betting slip
        Race,      // START RACE: the race
        Challenge  // START RACE: a leader challenges (or a pink slip): the scene
    };
    Choice step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // Each frame drawn: the cars turn, BET blinks, the focused slot pulses.
    void animate(play::FrontEndWindow& w, float seconds);
    // BACK's question: 89 (driving), 90 (watching with a stake), else the
    // meeting's leave question.
    int leaveLine() const;
    // The crew of the slot chosen for a bet.
    int chosenCrew() const { return chosenCrew_; }

    // --- The betting slip (`CMSBet`, watching): a stake on the chosen crew.
    void openSlip(play::FrontEndWindow& w);
    enum class SlipChoice { None, Ask, Back };
    SlipChoice stepSlip(play::FrontEndWindow& w, frontend::UiCode code, const frontend::UiKeys& held, float seconds,
                        frontend::UiSounds& sounds);
    // "Place Bet?" answered YES: the stake taken.
    void placeSlip();
    // The slip closed: the grid's stakes and BET labels again.
    void slipClosed(play::FrontEndWindow& grid) { refresh(grid); }

private:
    std::string line(int n) const;
    void refresh(play::FrontEndWindow& w);
    // `afford`: also its middle offer under the money (the BET label's test).
    bool canBet(int slot, bool afford = true);
    void showButtons(play::FrontEndWindow& w, bool on);
    game::career::CarRecord carOf(const game::career::Meeting::GridEntry& g) const;

    gfx::Device& device_;
    std::string gameDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_;
    game::career::Career* career_ = nullptr;
    game::career::Meeting* meeting_ = nullptr;
    std::unique_ptr<frontend::ButtonFocus> focus_;
    std::array<std::unique_ptr<play::TurntableView>, 6> views_;
    std::vector<int> betSlots_;  // the slots BET blinks on
    bool choosing_ = false;      // BET chosen: the slots have the focus
    int chosenCrew_ = 0;
    float blink_ = 0, pulse_ = 1;
    int slipStake_ = 0, slipMoney_ = 0;
    float repeatTimer_ = 0, repeatInterval_ = 0.2f;
    void showSlip(play::FrontEndWindow& w);
};

} // namespace engstrom
