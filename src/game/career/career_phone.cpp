#include "game/career/career_phone.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <algorithm>
#include <cstring>

namespace game::career {

namespace {

// Game text lines (docs/formats/career.md, "The phone").
constexpr int kYes = 105, kNo = 106, kEndCall = 313, kJoinMyCrew = 319, kTakeChallenge = 331, kRaceForPinks = 327;
constexpr int kLetJoin = 315, kHostChallenge = 321, kPinkSlip = 324, kDelete = 335, kChallengeNames = 372;
constexpr int kLetsDoIt = 328, kNoWay = 329, kOkay = 333, kNeedCar = 334;
constexpr size_t kContactSize = 0x48;

} // namespace

CareerPhone::CareerPhone(Career& career, const std::vector<std::string>& strings) : career_(career), strings_(strings) {
    wait_ = career.firstMessageWait() > 0 ? career.firstMessageWait() : 0;
    if (wait_ <= 0) drawWait();
}

std::string CareerPhone::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

std::string CareerPhone::crewCaller(int crew) const {
    // "<leader's short name> (<crew>)"
    const CareerData& d = career_.data();
    const auto& members = d.crews[size_t(crew)].file.members;
    return (members.empty() ? std::string() : members[0].shortName) + " (" + d.crewNames[size_t(crew)] + ")";
}

void CareerPhone::drawWait() {
    wait_ = float(career_.random().next()) * 10.0f / 32767.0f + 5.0f;  // 5..15 s
}

void CareerPhone::post(const PhoneCall& c) {
    // No second message of the same kind from the same caller; ten at most.
    for (size_t k = 0; k < queue_.size(); ++k) {
        if (active_[k] && queue_[k].kind == c.kind && queue_[k].type == c.type && queue_[k].caller == c.caller) return;
    }
    for (size_t k = 0; k < queue_.size(); ++k) {
        if (active_[k]) continue;
        queue_[k] = c;
        active_[k] = true;
        return;
    }
}

void CareerPhone::deliverCareerMessages() {
    const CareerState& s = career_.state();
    const CareerData& d = career_.data();
    for (const CareerMessage& m : career_.messages()) {
        PhoneCall c;
        switch (m.kind) {
            case CareerMessage::Kind::DealerStock: {
                c.type = 2;
                c.caller = "Mr. Jeffs Motors";
                c.kind = PhoneCall::Dealer;
                c.text = core::fixedText(s.crews[0].names[0].data(), 25) + line(m.line);
                c.answers = {line(kDelete)};
                break;
            }
            case CareerMessage::Kind::JoinOffer:
                c.type = 1;
                c.caller = d.mates[size_t(m.mate)].name;
                c.kind = PhoneCall::MateOffer;
                c.speech = 0x24;
                c.text = line(kLetJoin);
                c.answers = {line(kYes), line(kNo)};
                c.value = m.mate;
                break;
            case CareerMessage::Kind::HostChallenge:
                c.type = 0;
                c.caller = crewCaller(m.mate);
                c.kind = PhoneCall::HostChallenge;
                c.speech = 1;
                c.speaker = m.mate;
                c.text = line(kHostChallenge);
                c.answers = {line(kYes), line(kNo)};
                c.value = m.mate;
                break;
        }
        post(c);
    }
    career_.messages().clear();
}

void CareerPhone::pinkSlipOffers() {
    // A crew with the PINK SLIP right offers one now and then.
    CareerState& s = career_.state();
    for (int i = 0; i < kCrews; ++i) {
        CrewState& c = s.crews[size_t(i)];
        if (!c.rights[2] || s.player.money <= 40000 || s.garage.size() <= 1 || s.garage.size() >= size_t(kGarageSize))
            continue;
        if (c.pinkSlipCounter <= 17 - i || c.pinkSlips >= 3) continue;
        c.pinkSlipCounter = 0;
        PhoneCall call;
        call.type = 0;
        call.caller = crewCaller(i);
        call.kind = PhoneCall::PinkSlip;
        call.speech = 4;
        call.speaker = i;
        call.text = line(kPinkSlip);
        call.answers = {line(kYes), line(kNo)};
        call.value = i;
        post(call);
    }
}

bool CareerPhone::step(float seconds, const std::string& screen) {
    deliverCareerMessages();
    pinkSlipOffers();
    // A newly shown screen takes no call for 2 s.
    if (screen != lastScreen_ && gate_ < 2.0f) {
        gate_ += seconds;
        return false;
    }
    gate_ = 0;
    lastScreen_ = screen;
    if (wait_ > 0) {
        wait_ -= seconds;
        return false;
    }
    if (state_ != 0) return false;
    for (size_t k = 0; k < queue_.size(); ++k) {
        if (!active_[k]) continue;
        active_[k] = false;
        call_ = queue_[k];
        if (call_.kind != PhoneCall::Dealer) addContact(call_.type, call_.caller, call_.value);
        state_ = 3;
        return true;
    }
    return false;
}

std::vector<CareerPhone::Contact> CareerPhone::contacts() const {
    const Phone& p = career_.state().phone;
    std::vector<Contact> out;
    for (int n = 0; n < p.contactCount && size_t(n + 1) * kContactSize <= p.contactsRaw.size(); ++n) {
        const uint8_t* at = p.contactsRaw.data() + size_t(n) * kContactSize;
        Contact c;
        std::memcpy(&c.type, at, 4);
        c.name = core::fixedText(reinterpret_cast<const char*>(at + 4), 0x40);
        std::memcpy(&c.value, at + 0x44, 4);
        out.push_back(c);
    }
    return out;
}

std::vector<int> phoneContactValues(const CareerState& state) {
    const Phone& p = state.phone;
    std::vector<int> out;
    for (int n = 0; n < p.contactCount && size_t(n + 1) * kContactSize <= p.contactsRaw.size(); ++n) {
        int value = 0;
        std::memcpy(&value, p.contactsRaw.data() + size_t(n) * kContactSize + 0x44, 4);
        out.push_back(value);
    }
    return out;
}

bool addPhoneContact(CareerState& state, int type, const std::string& name, int value) {
    Phone& p = state.phone;
    for (int n = 0; n < p.contactCount && size_t(n + 1) * kContactSize <= p.contactsRaw.size(); ++n) {
        const uint8_t* at = p.contactsRaw.data() + size_t(n) * kContactSize;
        if (core::toLower(core::fixedText(reinterpret_cast<const char*>(at + 4), 0x40)) == core::toLower(name))
            return false;
    }
    if (size_t(p.contactCount + 1) * kContactSize > p.contactsRaw.size()) return false;
    uint8_t* at = p.contactsRaw.data() + size_t(p.contactCount) * kContactSize;
    std::memcpy(at, &type, 4);
    std::memset(at + 4, 0, 0x40);
    std::memcpy(at + 4, name.data(), std::min<size_t>(name.size(), 0x3f));
    std::memcpy(at + 0x44, &value, 4);
    ++p.contactCount;
    return true;
}

int CareerPhone::advisedContact() const {
    const AdviceSession& a = career_.advice;
    const int crew = a.current == AdviceKind::CrewChallenge ? a.challengeCrew
                     : a.current == AdviceKind::Legion      ? a.pinkCrew
                                                            : -1;
    if (crew < 0) return -1;
    const std::vector<Contact> list = contacts();
    for (size_t n = 0; n < list.size(); ++n) {
        if (list[n].type == 0 && list[n].value == crew) return int(n);
    }
    return -1;
}

void CareerPhone::addContact(int type, const std::string& name, int value) {
    addPhoneContact(career_.state(), type, name, value);
}

void CareerPhone::dial(int n) {
    const std::vector<Contact> list = contacts();
    if (n < 0 || n >= int(list.size())) return;
    const Contact& c = list[size_t(n)];
    const CareerState& s = career_.state();
    ringOut_ = float(career_.random().next()) * 3.0f / 32767.0f + 4.0f;  // 4..7 s
    neverAnswers_ = false;
    call_ = PhoneCall{};
    call_.type = c.type;
    call_.caller = c.name;
    call_.value = c.value;
    if (c.type == 1) {
        if (c.value >= 0 && c.value < kMates && s.mates[size_t(c.value)].joined) {
            call_.kind = PhoneCall::Reply;  // a joined mate never answers
            call_.answers = {line(kEndCall)};
            neverAnswers_ = true;
        } else {
            call_.kind = PhoneCall::MateCall;
            call_.answers = {line(kJoinMyCrew), line(kEndCall)};
        }
    } else if (c.type == 0) {
        call_.kind = PhoneCall::LeaderCall;
        call_.speech = 0;
        call_.speaker = c.value;
        // Under a CREW CHALLENGE advice only the challenge (its car's power
        // recorded now), under IMPRESS LEGION only the pink slip.
        const AdviceKind advised = career_.advice.current;
        if (advised == AdviceKind::CrewChallenge) {
            call_.answers = {line(kTakeChallenge), line(kEndCall)};
            advice::challengeOffered(career_);
        } else if (advised == AdviceKind::Legion) {
            call_.answers = {line(kRaceForPinks), line(kEndCall)};
        } else if (s.garage.empty()) {
            call_.answers = {line(kTakeChallenge), line(kEndCall)};
        } else {
            call_.answers = {line(kTakeChallenge), line(kRaceForPinks), line(kEndCall)};
        }
    } else {
        return;
    }
    state_ = 2;
}

bool CareerPhone::stepRingOut(float seconds, bool selectPressed) {
    if (state_ != 2) return false;
    if (!neverAnswers_) {
        if (selectPressed) ringOut_ = -1.0f;
        ringOut_ -= seconds;
    }
    if (ringOut_ >= 0) return false;
    state_ = 4;
    return true;
}

void CareerPhone::answer() {
    if (state_ == 3) state_ = 4;
}

void CareerPhone::reply(int speech, int textLine) {
    const PhoneCall was = call_;
    call_ = PhoneCall{};
    call_.type = was.type;
    call_.caller = was.caller;
    call_.value = was.value;
    call_.kind = PhoneCall::Reply;
    call_.speech = speech;
    call_.speaker = was.speaker;
    call_.text = textLine > 0 ? line(textLine) : std::string();
    call_.answers = {line(kEndCall)};
}

bool CareerPhone::choose(int answer) {
    // docs/formats/career.md, "The phone": the answers.
    CareerState& s = career_.state();
    const int v = call_.value;
    switch (call_.kind) {
        case PhoneCall::MateOffer:
            if (answer == 0) career_.addMate(v);
            reply(answer == 0 ? 0x25 : 0x26, 0);
            return true;
        case PhoneCall::MateCall:
            if (answer != 0) break;
            career_.addMate(v);
            reply(0x22, 0);
            return true;
        case PhoneCall::HostChallenge:
            if (answer == 0) {
                booked_ = career_.addSpecialEvent(Career::Special::HostChallenge, v, career_.nextFreeDay());
                reply(2, 0);
            } else {
                // Refused: the respect falls to 900 at most.
                const int r = s.crews[size_t(v)].respect;
                respect_ = {v, float(std::clamp(r, 0, 900) - r), float(std::clamp(r, 0, 900))};
                respectPending_ = true;
                reply(3, 0);
            }
            return true;
        case PhoneCall::PinkSlip:
            if (answer == 0) {
                booked_ = career_.addSpecialEvent(Career::Special::PinkSlip, v, career_.nextFreeDay());
                reply(6, 0);
            } else {
                const int r = s.crews[size_t(v)].respect;
                const float lost = float(career_.data().options.respect(-25));
                respect_ = {v, lost, float(r) + lost};
                respectPending_ = true;
                reply(5, 0);
            }
            return true;
        case PhoneCall::LeaderCall: {
            // The answers mapped to the full list's: under IMPRESS LEGION both
            // (RACE FOR PINKS, END CALL) take the pink slip, as the game's
            // code does; under CREW CHALLENGE the second ends the call;
            // without cars there is no RACE FOR PINKS.
            const AdviceKind advised = career_.advice.current;
            int a = answer;
            if (advised == AdviceKind::Legion && answer == 0) a = 1;
            if (advised == AdviceKind::CrewChallenge && answer == 1) a = 2;
            if (s.garage.empty() && a == 1 && advised != AdviceKind::Legion) a = 2;
            if (a == 0) {
                call_.kind = PhoneCall::ChallengeList;
                call_.speech = 0x15;
                call_.text.clear();
                call_.answers.clear();
                const CrewData& cd = career_.data().crews[size_t(v)];
                if (advised == AdviceKind::CrewChallenge) {
                    // Only the advised challenge.
                    const int i = std::clamp(career_.advice.challengeIndex, 0, assets::kCrewChallenges - 1);
                    const int type = std::clamp(int(cd.challenges[size_t(i)].type), 0, 3);
                    call_.answers = {line(kChallengeNames + type), line(kEndCall)};
                    return true;
                }
                for (int i = 0; i < assets::kCrewChallenges; ++i) {
                    const int type = std::clamp(int(cd.challenges[size_t(i)].type), 0, 3);
                    call_.answers.push_back((s.crews[size_t(v)].challengeWon[size_t(i)] ? "*" : "") +
                                            line(kChallengeNames + type));
                }
                call_.answers.push_back(line(kEndCall));
                return true;
            }
            if (a == 1) {
                const CrewState& c = s.crews[size_t(v)];
                if (c.rights[2] && c.pinkSlips < 3 && s.garage.size() < size_t(kGarageSize)) {
                    booked_ = career_.addSpecialEvent(Career::Special::PinkSlip, v, career_.nextFreeDay());
                    reply(8, kLetsDoIt);
                } else {
                    reply(7, kNoWay);
                }
                return true;
            }
            break;
        }
        case PhoneCall::ChallengeList: {
            if (career_.advice.current == AdviceKind::CrewChallenge) {
                // The advised challenge's list: its one name, then END CALL.
                if (answer != 0) break;
                answer = std::clamp(career_.advice.challengeIndex, 0, assets::kCrewChallenges - 1);
            }
            if (answer >= assets::kCrewChallenges) break;
            // The challenge's car must be in the garage.
            const int car = career_.data().crews[size_t(v)].challengeCar[size_t(answer)];
            bool owned = false;
            for (const CrewCar& c : career_.crewCars(0)) owned |= c.car == car;
            if (!owned) {
                reply(10, kNeedCar);
                return true;
            }
            booked_ = career_.addSpecialEvent(Career::Special::CrewChallenge, v, career_.nextFreeDay(), answer);
            reply(9, kOkay);
            return true;
        }
        default:
            break;
    }
    hangUp();
    return false;
}

void CareerPhone::hangUp() {
    state_ = 0;
    drawWait();
}

int CareerPhone::takeBooked() {
    const int b = booked_;
    booked_ = -1;
    return b;
}

bool CareerPhone::takeRespectChange(RespectChange& out) {
    if (!respectPending_) return false;
    respectPending_ = false;
    out = respect_;
    career_.changeRespect(respect_.crew, int(respect_.change));
    return true;
}

} // namespace game::career
