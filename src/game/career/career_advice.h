#pragma once

// The career's advice (docs/formats/career.md, "Advice"): which advice the
// hub's ADVICE offers, the crew challenge that opens it by itself, and what
// following or ignoring it does.

#include <string>

namespace game::career {

class Career;

// The advices, as the game numbers them (their texts follow this order).
enum class AdviceKind : int {
    UrbanMaulerz = 0,
    Awb = 1,
    Vixens = 2,
    WildCats = 3,
    OmegaTau = 4,
    PublicChaos = 5,
    Lordz = 6,
    Legion = 7,
    EarnCash = 8,
    CrewChallenge = 9,
    PrototypeMods = 10,
    BuyCar = 11,
    Host = 12,
    None = 13,
};

// The advice's state while the game runs (not saved; the saved part, the
// challenge cars' power and whether the player has hosted, is the save's
// advice block, CareerState::adviceRaw).
struct AdviceSession {
    AdviceKind current = AdviceKind::None;       // offered, not yet acted on
    AdviceKind lastFollowed = AdviceKind::None;  // never offered again straight away
    int event = -1;                              // the advised event's slot (-1 none)
    bool shown = false;                          // since the last choice; the calendar takes it
    // FOLLOW ADVICE's destination, taken by the hub (the calendar for the host).
    bool toPhone = false, toHost = false, toCalendar = false, toDealer = false;
    // A crew challenge's car beaten by a stronger one: the next choice is
    // CREW CHALLENGE.
    bool forced = false;
    // The crew challenge found last: its crew (1..8), which (0..2), the
    // car's power; IMPRESS LEGION's crew.
    int challengeCrew = 0, challengeIndex = 0, challengeBhp = 0;
    int pinkCrew = 0;
};

namespace advice {

// Chooses the advice to offer (the hub's ADVICE, and the advice that opens
// by itself): 1300 of the career's draws, always.
AdviceKind choose(Career& career);
// An advice's priority now (0: not offered) and its event (-1 none); a
// CREW CHALLENGE or IMPRESS LEGION records the crew it found.
int priority(Career& career, AdviceKind kind, int& event);
// The hub's and the calendar's check, each update: true when the advice is
// to open by itself (CREW CHALLENGE), having chosen it.
bool opensByItself(Career& career);
// FOLLOW ADVICE (true) or IGNORE ADVICE (false) on the advice screen.
void answer(Career& career, bool follow);
// A meeting opens at event `slot`: the advice it followed is remembered.
void meetingOpened(Career& career, int slot);
// The phone closes: a pending challenge or pink slip advice is done with.
void phoneClosed(Career& career);
// The phone offers TAKE A CHALLENGE under a CREW CHALLENGE advice: the
// challenge car's power is recorded (no advice for it until a stronger one).
void challengeOffered(Career& career);
// HOST setup opened: HOST YOUR OWN EVENTS is never offered again.
void hostSetupOpened(Career& career);

// The advice screen's lines (english.txt): body, title, tip.
int bodyLine(AdviceKind kind);
int titleLine(AdviceKind kind);
int tipLine(AdviceKind kind);
// The crew whose logo and leader the screen shows (-1 none).
int shownCrew(const Career& career, AdviceKind kind);

} // namespace advice

} // namespace game::career
