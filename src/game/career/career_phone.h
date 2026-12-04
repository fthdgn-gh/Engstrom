#pragma once

// The career's mobile phone (docs/formats/career.md, "The phone"): the
// messages that ring (a crew mate's offer, a host challenge, a pink slip,
// the dealer), the player's calls to their contacts, the answers and what
// they book, the respect a refusal costs. The waits and the queue are not
// saved (the game's are not either); the contacts and the model are.

#include "game/career/career.h"

#include <array>
#include <string>
#include <vector>

namespace game::career {

struct PhoneCall {
    // What the answers do.
    enum Kind {
        MateOffer = 0,      // a crew mate offers to join
        MateCall = 1,       // the player calls a crew mate
        HostChallenge = 2,  // a crew offers its host challenge
        PinkSlip = 5,       // a crew offers a pink slip race
        LeaderCall = 8,     // the player calls a crew leader
        ChallengeList = 9,  // a leader's three challenges
        Dealer = 10,        // the dealer's news
        Reply = 11,         // a reply: END CALL only
    };
    int type = 0;  // 0 a crew leader, 1 a crew mate, 2 the dealer
    std::string caller;
    int kind = Reply;
    int speech = -1, speaker = 0;  // the line the caller says (-1 none)
    std::string text;
    std::vector<std::string> answers;
    int value = -1;  // the crew or the mate
};

// Adds a contact (type, "name", value) unless one of that name is there
// (any case) or the list is full; true when added.
bool addPhoneContact(CareerState& state, int type, const std::string& name, int value);
// The contacts' values (a crew leader's crew, a mate's index), in order.
std::vector<int> phoneContactValues(const CareerState& state);

class CareerPhone {
public:
    CareerPhone(Career& career, const std::vector<std::string>& strings);

    // 0 idle, 1 the player opened the phone, 2 calling out, 3 ringing, 4 a
    // call on (its text and answers).
    int state() const { return state_; }
    const PhoneCall& call() const { return call_; }

    // Each 1/60 s while a screen that takes calls is on top (`screen` its
    // name): the career's new messages queued, the pink slip offers, and
    // when the wait is over the next message rings. True when it rings now
    // (the phone screen opens).
    bool step(float seconds, const std::string& screen);

    // The player opens the phone: the contacts.
    void open() { state_ = 1; }
    struct Contact {
        int type = 0;
        std::string name;
        int value = 0;
    };
    std::vector<Contact> contacts() const;
    // Under a CREW CHALLENGE or IMPRESS LEGION advice, the contact of the
    // advised crew's leader, which the contacts call by themselves (-1 none).
    int advisedContact() const;
    // Dialling contact `n`: it rings out 4..7 s (a joined crew mate never
    // answers).
    void dial(int n);
    // While calling out: true once answered (the call is on).
    bool stepRingOut(float seconds, bool selectPressed);
    // Ringing: answered.
    void answer();
    // An answer chosen; false when the call is over (hang up).
    bool choose(int answer);
    void hangUp();

    // A call booked an event: its slot (once; -1 none). The phone's close
    // takes the player there.
    int takeBooked();
    // A refusal's respect change, to show and apply (once).
    struct RespectChange {
        int crew = 0;
        float change = 0, newRespect = 0;
    };
    bool takeRespectChange(RespectChange& out);

private:
    void post(const PhoneCall& c);
    void deliverCareerMessages();
    void pinkSlipOffers();
    void reply(int speech, int textLine);
    void addContact(int type, const std::string& name, int value);
    void drawWait();
    std::string line(int n) const;
    std::string crewCaller(int crew) const;

    Career& career_;
    const std::vector<std::string>& strings_;
    std::array<PhoneCall, 10> queue_{};
    std::array<bool, 10> active_{};
    PhoneCall call_;
    int state_ = 0;
    float wait_ = 0;  // until the next message may ring, s
    float gate_ = 0;  // a new screen takes calls after 2 s
    std::string lastScreen_;
    float ringOut_ = 0;
    bool neverAnswers_ = false;
    int booked_ = -1;
    bool respectPending_ = false;
    RespectChange respect_;
};

} // namespace game::career
