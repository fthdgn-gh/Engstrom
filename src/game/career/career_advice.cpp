// The career's advice: docs/formats/career.md, "Advice".

#include "game/career/career_advice.h"

#include <cmath>
#include <cstdint>
#include <cstring>

#include "game/career/career.h"
#include "game/career/career_phone.h"

namespace game::career::advice {

namespace {

using Kind = AdviceKind;
constexpr int kChoicePasses = 100;
// The order the advices are tried in on each pass.
constexpr Kind kOrder[] = {Kind::EarnCash, Kind::Host,        Kind::CrewChallenge, Kind::UrbanMaulerz,
                           Kind::Awb,      Kind::Vixens,      Kind::PrototypeMods, Kind::WildCats,
                           Kind::OmegaTau, Kind::PublicChaos, Kind::Lordz,         Kind::Legion,
                           Kind::BuyCar};

// The save's advice block: the power of each crew challenge's car last
// advised (27 words: crews 0..8, challenges 0..2; crew 0's are never used),
// then whether the player has opened HOST setup.
int16_t challengeWord(const CareerState& s, int crew, int challenge) {
    int16_t w = 0;
    std::memcpy(&w, s.adviceRaw.data() + 2 * (3 * crew + challenge), 2);
    return w;
}
void setChallengeWord(CareerState& s, int crew, int challenge, int value) {
    const int16_t w = int16_t(value);
    std::memcpy(s.adviceRaw.data() + 2 * (3 * crew + challenge), &w, 2);
}
constexpr size_t kHostedAt = 54;
bool hosted(const CareerState& s) {
    int32_t v = 0;
    std::memcpy(&v, s.adviceRaw.data() + kHostedAt, 4);
    return v != 0;
}

// The event search the advices share: the first open event the player can
// go to, of `host`'s (when `byHost`), of race type `raceType` (-1 any); one
// the player can only watch counts only when `watchToo`.
int findEvent(const Career& career, int host, int raceType, bool watchToo, bool byHost) {
    const CareerState& s = career.state();
    for (int slot = 0; slot < kEvents; ++slot) {
        const Event& e = s.events[size_t(slot)];
        if (!e.open()) continue;
        if (byHost && e.host != host) continue;
        if (raceType != -1 && !(e.racesMade > 0 && e.race.type == raceType)) continue;
        const Entry entry = career.entry(e);
        if (!entry.allowed) continue;
        if (!watchToo && (entry.reason == 0 || entry.reason == 1 || entry.reason == 7)) continue;
        return slot;
    }
    return -1;
}
int anyEvent(const Career& career, int raceType, bool watchToo = false) {
    return findEvent(career, 0, raceType, watchToo, false);
}

constexpr int kSprint = int(EventType::Sprint), kCircuit = int(EventType::Circuit);
constexpr int kPointToPoint = int(EventType::PointToPoint), kShowOff = int(EventType::ShowOff);

// A crew's priority by the rights the player has with it: without RACE,
// without PINK SLIP, without HOST, with all.
int byRights(const CareerState& s, int crew, int noRace, int noPink, int noHost, int all) {
    const CrewState& c = s.crews[size_t(crew)];
    if (!c.rights[1]) return noRace;
    if (!c.rights[2]) return noPink;
    if (!c.rights[3]) return noHost;
    return all;
}

// CREW CHALLENGE: the first crew challenge, of a crew in the phone's
// contacts and not yet won, whose car the player owns and whose power is
// above the last advised (or none was). Records what it found.
int crewChallenge(Career& career) {
    CareerState& s = career.state();
    const CareerData& d = career.data();
    AdviceSession& a = career.advice;
    const std::vector<int> contacts = phoneContactValues(s);
    for (int k = 1; k < kCrews; ++k) {
        bool inContacts = false;
        for (int value : contacts) inContacts |= value == k;
        for (int j = 0; j < assets::kCrewChallenges; ++j) {
            if (s.crews[size_t(k)].challengeWon[size_t(j)] || !inContacts) continue;
            const int car = d.crews[size_t(k)].challengeCar[size_t(j)];
            const CarRecord* owned = nullptr;
            for (const CarRecord& r : s.garage) {
                if (recordCar(r, d) == car) {
                    owned = &r;
                    break;
                }
            }
            if (!owned) continue;
            const int bhp = int(std::trunc(owned->bhp));
            const int last = challengeWord(s, k, j);
            if (last != 0 && bhp <= last) continue;
            a.challengeIndex = j;
            a.challengeCrew = k;
            a.challengeBhp = bhp;
            return last == 0 ? 5 : d.adviceOpen.challengeImproved;
        }
    }
    return 0;
}

// A performance part's level (3 = prototype); the category's first part
// when the index is past its list.
int partLevel(const CareerData& d, int category, int index) {
    const assets::PerformancePart* p = d.parts->catalogue.find(assets::PartCategory(category), index);
    if (!p) p = d.parts->catalogue.find(assets::PartCategory(category), 0);
    return p ? p->level : 0;
}

// PROTOTYPE MODS: the first event with a parts prize the player can race,
// for which a garage car of its class has no prototype part in the prize's
// category.
int prototypeMods(const Career& career, int& event) {
    const CareerState& s = career.state();
    const CareerData& d = career.data();
    for (int slot = 0; slot < kEvents; ++slot) {
        const Event& e = s.events[size_t(slot)];
        if (!e.open() || !e.partsPrizeOn) continue;
        const Entry entry = career.entry(e);
        if (!entry.allowed || entry.reason == 0 || entry.reason == 1 || entry.reason == 7) continue;
        const int category = e.prizeCategory;
        for (const CarRecord& r : s.garage) {
            if (d.classOf(r.bhp) != e.carClass) continue;
            const int part = category >= 0 && category < kSlots ? r.parts[size_t(category)] : -1;
            if (part == -1 || partLevel(d, category, part) != 3) {
                event = slot;
                return d.adviceOpen.prototypeMods;
            }
        }
    }
    return 0;
}

int kindPriority(Career& career, Kind kind, int& event) {
    CareerState& s = career.state();
    const CareerData& d = career.data();
    const PlayerState& p = s.player;
    event = -1;
    switch (kind) {
        case Kind::EarnCash:
            event = findEvent(career, 1, kPointToPoint, false, true);
            if (event < 0) event = findEvent(career, 1, kCircuit, false, true);
            return event >= 0 && p.money < 10000 ? 6 : 0;
        case Kind::Host:
            if (hosted(s)) return 0;
            return float(p.money) > 100000.0f ? 6 : float(p.money) > 50000.0f ? 5 : 0;
        case Kind::CrewChallenge:
            return crewChallenge(career);
        case Kind::UrbanMaulerz:
            event = anyEvent(career, kCircuit);
            if (event < 0) event = anyEvent(career, kPointToPoint);
            return event < 0 ? 0 : byRights(s, 1, 4, 4, 3, 1);
        case Kind::Awb:
            if (s.crews[2].respect < 350) event = anyEvent(career, kCircuit);
            if (event < 0) event = anyEvent(career, kSprint);
            return event < 0 ? 0 : byRights(s, 2, 4, 3, 2, 1);
        case Kind::Vixens:
            event = anyEvent(career, kShowOff);
            return event < 0 ? 0 : byRights(s, 3, 4, 3, 2, 0);
        case Kind::PrototypeMods:
            return prototypeMods(career, event);
        case Kind::WildCats:
            event = anyEvent(career, kCircuit);
            if (event < 0 || p.mateCount <= 1) return 0;
            return byRights(s, 4, 4, 3, 2, 0);
        case Kind::OmegaTau:
            if (p.unknown4f8 + 5000 > p.bestCarCheck) return 0;
            event = anyEvent(career, -1);
            return event < 0 ? 0 : byRights(s, 5, d.adviceOpen.noRaceRight, d.adviceOpen.noPinkRight, 2, 0);
        case Kind::PublicChaos:
            if (p.garageSellValue + 5000 > p.collectionCheck) return 0;
            event = anyEvent(career, -1);
            return event < 0 ? 0 : byRights(s, 6, d.adviceOpen.noRaceRight, d.adviceOpen.noPinkRight, 2, 0);
        case Kind::Lordz:
            event = anyEvent(career, kCircuit, true);
            if (event < 0) event = anyEvent(career, kSprint, true);
            if (event < 0) event = anyEvent(career, kPointToPoint, d.adviceOpen.lordzThirdAny != 0);
            if (event < 0 || p.money < 15000) return 0;
            return byRights(s, 7, 4, 3, 2, 1);
        case Kind::Legion:
            if (s.garage.size() < 3) return 0;
            for (int k = 1; k < kCrews; ++k) {
                const CrewState& c = s.crews[size_t(k)];
                if (c.rights[2] && c.pinkSlips < 3) {
                    career.advice.pinkCrew = k;
                    return byRights(s, 8, 4, 3, 2, 1);
                }
            }
            return 0;
        case Kind::BuyCar:
            return s.garage.empty() ? 6 : 0;
        case Kind::None:
            break;
    }
    return 0;
}

// The advices with no event to go to.
bool eventless(Kind kind) {
    return kind == Kind::Host || kind == Kind::CrewChallenge || kind == Kind::Legion || kind == Kind::BuyCar;
}

} // namespace

int priority(Career& career, AdviceKind kind, int& event) {
    return kindPriority(career, kind, event);
}

AdviceKind choose(Career& career) {
    AdviceSession& a = career.advice;
    Kind chosen = Kind::None;
    int best = 0, event = -1;
    a.toPhone = false;
    for (int pass = 0; pass < kChoicePasses; ++pass) {
        for (Kind kind : kOrder) {
            // Each advice is tried on one draw in ten, the one followed last
            // never; a later one replaces an earlier only when higher.
            int found = -1;
            const int p = kindPriority(career, kind, found);
            const bool lucky = career.random().next() % 10 == 5;
            if (!lucky || p == 0 || kind == a.lastFollowed || p <= best) continue;
            best = kindPriority(career, kind, found);
            chosen = kind;
            event = eventless(kind) ? -1 : found;
        }
    }
    if (a.forced) {
        setChallengeWord(career.state(), a.challengeCrew, a.challengeIndex, a.challengeBhp);
        chosen = Kind::CrewChallenge;
        a.forced = false;
        event = -1;
    }
    a.current = chosen;
    a.event = event;
    a.shown = true;
    return chosen;
}

bool opensByItself(Career& career) {
    AdviceSession& a = career.advice;
    a.forced = crewChallenge(career) > 0;
    if (!a.forced || career.state().player.racesJudged <= 3) return false;
    choose(career);
    return true;
}

void answer(Career& career, bool follow) {
    AdviceSession& a = career.advice;
    // (No advice chosen: FOLLOW does nothing either.)
    if (!follow || a.current == Kind::None) {
        a.current = Kind::None;
        a.event = -1;
        return;
    }
    switch (a.current) {
        case Kind::Legion:
        case Kind::CrewChallenge:
            a.toPhone = true;
            break;
        case Kind::Host:
            a.toHost = true;
            break;
        case Kind::BuyCar:
            a.toDealer = true;
            break;
        default:
            a.toCalendar = true;
            break;
    }
}

void meetingOpened(Career& career, int slot) {
    AdviceSession& a = career.advice;
    a.lastFollowed = a.event >= 0 && a.event == slot ? a.current : Kind::None;
    a.event = -1;
    a.current = Kind::None;
}

void phoneClosed(Career& career) {
    AdviceSession& a = career.advice;
    if (a.current != Kind::CrewChallenge && a.current != Kind::Legion) return;
    a.lastFollowed = a.current;
    a.current = Kind::None;
    a.event = -1;
}

void challengeOffered(Career& career) {
    const AdviceSession& a = career.advice;
    setChallengeWord(career.state(), a.challengeCrew, a.challengeIndex, a.challengeBhp);
}

void hostSetupOpened(Career& career) {
    const int32_t one = 1;
    std::memcpy(career.state().adviceRaw.data() + kHostedAt, &one, 4);
}

namespace {
// Lines 1679.., 1694.., 1709..: one per advice, with the unused UPGRADE YOUR
// CAR texts before HOST's.
int lineOf(int first, AdviceKind kind) {
    const int k = int(kind);
    return first + k + (kind == Kind::Host ? 1 : 0);
}
} // namespace

int bodyLine(AdviceKind kind) {
    return kind == Kind::None ? 0 : lineOf(1679, kind);
}
int titleLine(AdviceKind kind) {
    return kind == Kind::None ? 0 : lineOf(1694, kind);
}
int tipLine(AdviceKind kind) {
    return kind == Kind::None ? 0 : lineOf(1709, kind);
}

int shownCrew(const Career& career, AdviceKind kind) {
    const int k = int(kind);
    if (k >= 0 && k <= 7) return k + 1;
    if (kind == Kind::CrewChallenge) return career.advice.challengeCrew > 0 ? career.advice.challengeCrew : -1;
    if (kind == Kind::Host) return 0;
    return -1;
}

} // namespace game::career::advice
