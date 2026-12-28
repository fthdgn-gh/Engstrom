#include "game/career/career_race_respect.h"

#include "game/career/career_respect.h"
#include "game/race/show_off.h"

#include <algorithm>
#include <numeric>

namespace game::career {

namespace {

// docs/formats/career.md, "Respect in the race".
constexpr float kStart = 10.0f, kSprintStart = 5.0f;  // race time before the readout
constexpr float kMessagesStart = 10.0f;               // ... and the messages (sprints too)
constexpr float kGapCooldown = 5.0f, kDamageCooldown = 3.0f;
// english.txt: the messages, and the places' suffixes "th", "st", "nd", "rd".
constexpr size_t kGainedPlace = 1777, kLostPlace = 1778, kImprovingLead = 1779, kPackGaining = 1780, kCatchingUp = 1781,
                 kDroppingBack = 1782, kWinningBet = 1783, kLosingBet = 1784, kDamageCaused = 1785;
constexpr size_t kSuffixSt = 37, kSuffixTh = 40;

using respect::Cat;

bool sprintRace(const Meeting& meeting) {
    return meeting.event().race.type == int(EventType::Sprint);
}

} // namespace

RaceRespect::RaceRespect(const Career& career, const Meeting& meeting, std::vector<std::string> strings,
                         std::string crewName)
    : career_(career), meeting_(meeting), strings_(std::move(strings)), crewName_(std::move(crewName)) {
    sprint_ = sprintRace(meeting);
}

bool RaceRespect::runs(const Meeting& meeting) {
    // Entered (the player's crew races, the player driving or not) or driven.
    return meeting.entered() || meeting.playerDrives();
}

int RaceRespect::gapBeforeFinish(const Career& career, const Meeting& meeting,
                                 const std::vector<RaceSession::Standing>& cars, float raceTime) {
    const Event& e = meeting.event();
    if (!runs(meeting) || career.state().player.introPending || e.crewChallenge || e.pinkSlip) return 0;
    if (cars.empty() || raceTime < (sprintRace(meeting) ? kSprintStart : kStart)) return 0;
    const int last = int(e.race.crewCount) - 1;
    const int place = respect::crewPlace(cars, 0, meeting.driversPerCrew());
    return respect::gap(cars, place < 0 ? last : place, last);
}

void RaceRespect::start() {
    shown_ = false;
    estimate_ = 0;
    lastPlace_ = -1;
    lastGap_ = 0;
    winningBet_ = false;
    knocks_.fill(0);
    gapCooldown_ = damageCooldown_ = 0;
    messages_.clear();
}

std::string RaceRespect::text(size_t line) const {
    return line < strings_.size() ? strings_[line] : std::string();
}

void RaceRespect::say(size_t line, bool good, bool clear) {
    messages_.push_back({text(line), good, clear});
}

std::vector<RespectFeed::Message> RaceRespect::takeMessages() {
    std::vector<Message> out;
    out.swap(messages_);
    return out;
}

bool RaceRespect::shownAtFinish() const {
    return runs(meeting_) && !career_.state().player.introPending;
}

float RaceRespect::earned(respect::Cat category, float change) const {
    return career_.data().options.respect(category, change);
}

int RaceRespect::bestCar() const {
    return int(earned(Cat::BestCar, respect::bestCar(career_).value));
}

int RaceRespect::collection() const {
    return int(earned(Cat::CarCollection, respect::collection(career_).value));
}

int RaceRespect::playerPlace(const std::vector<RaceSession::Standing>& cars,
                             const std::vector<int>* seriesPoints) const {
    if (!sprint_) return respect::crewPlace(cars, 0, meeting_.driversPerCrew());
    // A sprint's standing: the points so far plus 6 / 4 / 2 for the first
    // three now; ties keep the grid order.
    std::vector<int> order(cars.size());
    std::iota(order.begin(), order.end(), 0);
    const auto key = [&](int i) {
        const int before = seriesPoints && size_t(i) < seriesPoints->size() ? (*seriesPoints)[size_t(i)] : 0;
        const int place = cars[size_t(i)].place;
        return before + (place >= 1 && place <= 3 ? 8 - 2 * place : 0);
    };
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) { return key(a) > key(b); });
    for (size_t k = 0; k < order.size(); ++k) {
        if (cars[size_t(order[k])].crew == 0) return int(k);
    }
    return 0;
}

int RaceRespect::sum(const RaceSession& session, const std::vector<RaceSession::Standing>& cars, int place) {
    const Event& e = meeting_.event();
    const EventRace& q = e.race;
    const int crews = q.crewCount, last = crews - 1;
    const int p = place < 0 ? last : place;
    if (e.crewChallenge) return 0;
    // The gap's bonus follows the race until a car finishes (or is out of an
    // elimination), then holds.
    const int crewPlace = respect::crewPlace(cars, 0, meeting_.driversPerCrew());
    const bool showOff = e.type == int(EventType::ShowOff);
    if (session.finishers() == 0 && session.outs() == 0 && !e.pinkSlip && !showOff) {
        const int g = respect::gap(cars, crewPlace < 0 ? last : crewPlace, last);
        if (sprint_)
            sprintBonus_ = respect::sprintGapBonus(g);
        else
            circuitBonus_ = respect::circuitGapBonus(g);
    }
    const std::array<int, 9>& knocks = session.crewContacts();
    const float score = session.showOff() ? float(int(session.showOff()->score())) : 0.0f;
    int total = 0;
    for (int c = 1; c < kCrews; ++c) {
        if (e.pinkSlip)
            total += int(earned(Cat::Illegal, respect::illegal(career_, c, p, e.host)));
        else if (showOff)
            total += int(earned(Cat::Cruise, respect::showOff(career_, c, score, e.host)));
        else if (sprint_)
            total += int(earned(Cat::Sprint, respect::sprint(career_, c, p, crews, sprintBonus_)));
        else
            total += int(earned(Cat::Circuit, respect::circuit(career_, c, p, crews,
                                                               q.type == int(EventType::PointToPoint), circuitBonus_)));
        // A race the player drives without having entered it (open).
        if (!meeting_.entered()) total += int(earned(Cat::Crew, respect::crewRace(career_, c, p, crews)));
        total += int(earned(Cat::Damage, respect::damage(career_, c, float(knocks[size_t(c)]))));
    }
    // A side bet, as it stands, with the seventh crew's respect alone.
    const SideBet& bet = meeting_.sideBet();
    if (bet.agreed && !bet.pinkSlip) {
        const bool winning = crewPlace < respect::crewPlace(cars, bet.rival, meeting_.driversPerCrew());
        total += int(earned(Cat::Bets, respect::sideBet(career_, 7, winning, meeting_.stakePercent())));
    }
    // Rounded to fives (toward 0) past 10.
    if (std::abs(total) > 10) total = 5 * (total / 5);
    return total;
}

void RaceRespect::update(const RaceSession& session, const std::vector<int>* seriesPoints, float seconds) {
    shown_ = false;
    if (session.raceTime() < (sprint_ ? kSprintStart : kStart)) return;
    const std::vector<RaceSession::Standing> cars = session.standings();
    const int place = playerPlace(cars, seriesPoints);
    if (!career_.state().player.introPending) {
        estimate_ = sum(session, cars, place);
        shown_ = true;
    }
    feed(session, cars, place, seconds);
}

void RaceRespect::feed(const RaceSession& session, const std::vector<RaceSession::Standing>& cars, int place,
                       float seconds) {
    const Event& e = meeting_.event();
    if (e.type == int(EventType::ShowOff) || session.raceTime() < kMessagesStart) return;
    // Quiet once the player's crew is placed.
    int finished = 0;
    for (int i = 0; i < session.carCount(); ++i) {
        if (session.car(i).crew == 0 && session.car(i).finished) ++finished;
    }
    if (finished >= std::max(1, meeting_.driversPerCrew())) return;

    // A place gained or lost: what was waiting goes, then the news and the
    // new place ("<crew> 2nd").
    if (place >= 0) {
        if (lastPlace_ >= 0 && place != lastPlace_) {
            const bool gained = place < lastPlace_;
            say(gained ? kGainedPlace : kLostPlace, gained, true);
            const int n = place + 1;
            const size_t suffix = n >= 1 && n <= 3 ? kSuffixSt + size_t(n - 1) : kSuffixTh;
            const std::string crew = crewName_.empty() ? text(108) : crewName_;
            messages_.push_back({crew + " " + std::to_string(n) + text(suffix), gained, false});
        }
        lastPlace_ = place;
    }

    // The gap, in steps of 100 m (a sprint's 20 m): in the lead and at the back.
    gapCooldown_ -= seconds;
    if (gapCooldown_ < 0.0f) {
        const int last = int(e.race.crewCount) - 1;
        const int crewPlace = respect::crewPlace(cars, 0, meeting_.driversPerCrew());
        const int gap = respect::gap(cars, crewPlace < 0 ? last : crewPlace, last);
        const int step = sprint_ ? gap / 20 : gap / 100;
        if (step != lastGap_) {
            const int was = lastGap_;
            if (was < 0 || step < 0) {
                say(step < was ? kImprovingLead : kPackGaining, step < was);
                gapCooldown_ = kGapCooldown;
            }
            if (was > 0 || step > 0) {
                say(step < was ? kCatchingUp : kDroppingBack, step < was);
                gapCooldown_ = kGapCooldown;
            }
            lastGap_ = step;
        }
    }

    // The side bet changing hands (a pink slip's too).
    const SideBet& bet = meeting_.sideBet();
    if (bet.agreed) {
        const int perCrew = meeting_.driversPerCrew();
        const bool winning = respect::crewPlace(cars, 0, perCrew) < respect::crewPlace(cars, bet.rival, perCrew);
        if (winning != winningBet_) {
            winningBet_ = winning;
            say(winning ? kWinningBet : kLosingBet, winning);
        }
    }

    // Damage caused to a rival crew's car (a knock seen during the cooldown passes quietly).
    damageCooldown_ -= seconds;
    const std::array<int, 9>& knocks = session.crewContacts();
    for (int c = 1; c < kCrews; ++c) {
        if (knocks[size_t(c)] == knocks_[size_t(c)]) continue;
        knocks_[size_t(c)] = knocks[size_t(c)];
        if (damageCooldown_ < 0.0f) {
            say(kDamageCaused, false);
            damageCooldown_ = kDamageCooldown;
        }
    }
}

} // namespace game::career
