#pragma once

// A race's side bet with a rival crew's leader and the leader's scene that
// makes it (docs/formats/career.md, "Side bets"): the offers, the scene's
// steps and their clips, the menus, the respect and the money. No drawing
// here: the app plays the clips and shows the menus and boxes.

#include "game/career/career.h"

#include <array>
#include <string>
#include <vector>

namespace game::career {

class Meeting;

struct SideBet {
    enum class By { Rival, PinkSlip, Player };  // who proposes it
    bool agreed = false;                        // a bet is on (or a pink slip)
    int rival = 0;                              // its crew
    float stake = 0;                            // agreed (paid when agreed)
    By by = By::Rival;
    bool pinkSlip = false;
    float base = 0;  // the crew's side-bet stake (2000 in the intro)
    struct Offer {
        int amount = 0;
        float chance = 0;
    };
    std::vector<Offer> offers;  // the player's choices (their own bet)
    std::array<bool, kCrews> asked{};
    bool rivalChallenged = false;  // a leader challenged the player at this event
    bool won = false;              // the race's outcome for it (the results set it)

    // The crew's seven offers: (0.4 + 0.2 j) x the base, down to 100.
    void buildOffers(const Career& career, int crew);
    // A bet with `crew` begins (its scene opens next).
    void begin(const Career& career, int crew, By who);
    void clear() { *this = SideBet{}; }
};

// The leader's scene.
class BetTalk {
public:
    BetTalk(Career& career, Meeting& meeting);

    // The clip folder and the file name's head ("TK", "TK\\TK").
    std::string folder() const;
    // The step to run once no clip plays: the clip it starts ("_GREETING1"),
    // empty for none.
    std::string advance();

    // What the scene shows.
    bool carsShown() const { return carsShown_; }
    bool menuShown() const { return menuShown_; }
    bool inMenu() const { return step_ == Step::Idle; }
    int shownStake() const;  // BET_CASH (0: none)
    int checkCarPrice() const { return career_.price(500 * (bet().rival + 2)); }

    struct Item {
        enum class Kind { Accept, Decline, Lower, Raise, CheckCar, BackOut, Offer, Yes };
        Kind kind = Kind::Accept;
        int line = 0;    // its caption's game text (Offer: none)
        int amount = 0;  // Offer: the amount; CheckCar: the price
        int offer = -1;  // Offer: its index
    };
    const std::vector<Item>& menu() const { return menu_; }

    // A menu item chosen: the question it asks first (or None: done now).
    enum class Ask { None, PlaceBet, Sure, PinkSlipWarning, QuitCareer };
    Ask choose(const Item& item);
    // BACK in the menu.
    Ask back();
    // The box's answer.
    void answer(bool yes);

    // SELECT outside the menu skips the clip.
    bool skippable() const { return step_ != Step::Idle; }

    // The respect changes to show (CMSRespectMsg), oldest first.
    struct Popup {
        int crew = 0;
        int amount = 0;
        int line = 0;  // the reason (439..444)
    };
    std::vector<Popup>& popups() { return popups_; }
    // The rival car's stats are to be shown (CHECK CAR), once.
    bool takeCarStats();
    // The career is to be saved now (a pink slip: with the car out); then
    // saved() hands the car back.
    bool takeSave();
    void saved();
    // A new phone contact (shown in a box), once.
    bool takeNewContact(std::string& name);

    enum class End { None, Race, Grid, EventClosed, Quit };
    End end() const { return end_; }

private:
    enum class Step {
        Greeting,
        CarComment,
        Suggest,
        RivalMenu,
        PlayerMenu,
        PinkMenu,
        Idle,
        Judge,
        SeeBonnet,
        CarStats,
        Okay,
        Accept,
        Refuse,
        Autosave,
        Start,
        Refused,
        Raise,
        RaiseJudged,
        Lower,
        LowerJudged,
        Done,
    };
    SideBet& bet() const;
    std::string pick3(const char* kind);
    void respect(int amount, int line);
    void agree(int stake);
    void buildRivalMenu();
    void buildPlayerMenu();
    std::string idleClip();

    Career& career_;
    Meeting& meeting_;
    Step step_;
    bool carsShown_ = false, menuShown_ = false;
    std::vector<Item> menu_;
    Item chosen_;
    Ask asked_ = Ask::None;
    bool lowered_ = false, raised_ = false, raiseRefused_ = false, lowerRefused_ = false;
    bool checkedCar_ = false;
    bool tryLeft_ = true;
    int idleClips_ = 0;
    std::vector<Popup> popups_;
    bool carStats_ = false, save_ = false, saveTaken_ = false, contact_ = false;
    std::string contactName_;
    CarRecord staked_;  // a pink slip's car while it is out of the garage
    bool carOut_ = false;
    End end_ = End::None;
};

// The leader after the race (docs/formats/career.md, "Side bets"): the
// side bet paid as it opens, the pink slip's car handed over as it closes.
class BetAftermath {
public:
    BetAftermath(Career& career, Meeting& meeting);

    std::string folder() const;
    // The clip to start once none plays: the leader's reaction first, then
    // idle clips.
    std::string advance();
    int outcomeLine() const;          // "BET WON" .. "PINK SLIP LOST" (425..428)
    int pot() const { return pot_; }  // 2 x the stake
    int moneyBefore() const { return before_; }
    bool won() const;
    // SELECT in the intro: the lent car's repair bill (at most 5000, if at
    // least 10 and not charged yet): its amount, charged now; 0 when there
    // is none (the scene then ends: the dealership).
    int introRepairBill();
    // Leaving: the pink slip's car changes hands; the bet is over.
    void close();

private:
    Career& career_;
    Meeting& meeting_;
    bool reacted_ = false, outro_ = false;
    int pot_ = 0, before_ = 0;
};

} // namespace game::career
