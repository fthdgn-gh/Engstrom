#pragma once

// The career's mobile phone screens (docs/formats/career.md, "The phone"):
// the phone (`CMSMobilePhone`: the caller, the call's text, ringing in and
// out), its contacts (`CMSMobilePhoneContacts`), the answers
// (`CMSMobilePhoneMenu`, with a challenge's details or a crew mate's
// meters) and buying another phone (`CMSMobileChoose`). The rules are
// game::career::CareerPhone's.

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career_phone.h"
#include "play/front_end_window.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class CareerPhoneScreens {
public:
    explicit CareerPhoneScreens(const std::vector<std::string>& strings) : strings_(strings) {}

    // The career the phone belongs to (a new phone for a new career).
    void use(game::career::Career* career);
    game::career::CareerPhone* phone() { return phone_.get(); }
    void setMiles(bool miles) { miles_ = miles; }
    // The caller's line, as the UI speech bank's entry, when a call's text
    // shows (-1: stop).
    void setSpeaker(std::function<void(int entry)> speak) { speak_ = std::move(speak); }

    // Each frame a screen that takes calls is on top (the hub, the
    // calendar): true when a call rings (the phone opens).
    bool deliver(float seconds, const std::string& screen);
    // The hub's MOBILE PHONE.
    void openByPlayer();

    // --- The phone.
    // Opened: true when the contacts open over it (the player opened it).
    bool openPhone(play::FrontEndWindow& w);
    enum class Choice { None, Close, Answers, Contacts };
    Choice stepPhone(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds);
    // Closed: a booked event's slot (-1 none) and the respect a refusal
    // cost (false none).
    int takeBooked();
    bool takeRespectChange(game::career::CareerPhone::RespectChange& out);

    // --- The contacts.
    void openContacts(play::FrontEndWindow& w);
    enum class ContactChoice { None, Dialled, ChangePhone, Back };
    ContactChoice stepContacts(play::FrontEndWindow& w, play::FrontEndWindow& phone, frontend::UiCode code,
                               frontend::UiSounds& sounds);

    // --- The answers. True when the host rights note shows first (once a
    // career).
    bool openAnswers(play::FrontEndWindow& w);
    // True when an answer was chosen (the menu closes).
    bool stepAnswers(play::FrontEndWindow& w, play::FrontEndWindow& phone, frontend::UiCode code,
                     frontend::UiSounds& sounds);

    // --- Another phone.
    enum class ChooseChoice { None, Close, AskBuy, NoCash };
    ChooseChoice stepChoose(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // "Buy this phone for " + this.
    std::string price() const;
    void buy();

private:
    std::string line(int n) const;
    void showPicture(play::FrontEndWindow& phone, int type, int value) const;
    void showModel(play::FrontEndWindow& phone) const;
    void hidePanel(play::FrontEndWindow& w) const;
    int priceOf(int model) const;

    const std::vector<std::string>& strings_;
    game::career::Career* career_ = nullptr;
    std::unique_ptr<game::career::CareerPhone> phone_;
    bool miles_ = false;
    float ringT_ = 0, blinkT_ = 0;
    int mate_ = -1;     // the crew mate whose meters the answers show
    int choosing_ = 0;  // the model the choose screen is on
    bool picHidden_ = false;
    std::function<void(int)> speak_;
    std::string spoken_;  // the call whose line was said
    void sayLine();
};

} // namespace engstrom
