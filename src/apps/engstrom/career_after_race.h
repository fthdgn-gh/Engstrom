#pragma once

// The career's screens after the results (docs/formats/career.md, "After
// the results"): the race summary (`CMSMeetingSummary`), the respect update
// (`CMSRespectChanges`) and the respect popup (`CMSRespectMsg`).

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "play/front_end_window.h"

#include <array>
#include <functional>
#include <string>
#include <vector>

namespace engstrom {

class CareerAfterRace {
public:
    explicit CareerAfterRace(const std::vector<std::string>& strings) : strings_(strings) {}
    // The leader's line as each respect note shows (the UI speech bank's
    // entry; -1 stops it).
    void setSpeaker(std::function<void(int entry)> speak) { speak_ = std::move(speak); }

    // --- The race summary: one award at a time; true once past the last.
    void openSummary(play::FrontEndWindow& w, game::career::Career& career);
    bool stepSummary(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    // --- The respect update; true once NEXT is pressed after the last note.
    // Steps on the front end's 1/60 s tick.
    void openRespect(play::FrontEndWindow& w, game::career::Career& career);
    bool stepRespect(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    // --- The popup: a change made at once (`before` the crew's respect then).
    void setPopup(int crew, int before, int change, std::string comment);
    void openPopup(play::FrontEndWindow& w, game::career::Career& career);
    bool stepPopup(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

private:
    std::string line(int n) const;
    void showAward(play::FrontEndWindow& w);
    void showNote(play::FrontEndWindow& w);
    void stepNote(play::FrontEndWindow& w);
    void finishNote(play::FrontEndWindow& w);

    const std::vector<std::string>& strings_;
    game::career::Career* career_ = nullptr;

    // The summary.
    size_t award_ = 0;

    // The respect update.
    struct Chip {
        int value = 0;
        bool noted = false;  // a note set it (else the chip has no text)
        float timer = 0;     // < 0 waiting, 0..1 flying, 1 home
        float homeX = 0, homeY = 0, w = 0, h = 0;
    };
    std::array<std::array<Chip, 2>, game::career::kCrews> chips_{};
    float startX_ = 0, startY_ = 0;
    float pool_ = 0;
    float intro_ = 0, pause_ = 0, blink_ = 0, blink2_ = 0;
    bool skipAll_ = true, endMode_ = false, started_ = false;
    size_t note_ = 0;
    float shown_ = 0, left_ = 0, delay_ = 0, titleBlink_ = 0;

    // The popup.
    int popupCrew_ = 0;
    float popupShown_ = 0, popupLeft_ = 0, popupFinal_ = 0, popupDelay_ = 0, popupHold_ = 0;
    bool popupOut_ = false;
    std::string popupComment_;
    std::function<void(int)> speak_;
};

} // namespace engstrom
