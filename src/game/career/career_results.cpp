#include "game/career/career_results.h"

#include "game/career/career_cars.h"
#include "game/career/career_race.h"
#include "game/career/career_respect.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace game::career {

namespace {

using Cat = assets::RespectCategory;
constexpr size_t cat(Cat c) {
    return size_t(c);
}

// The first of the player's crew and the rival crew over the line decides the
// side bet (docs/formats/career.md, "After the race"); neither: lost.
void decideSideBet(Career& career, Meeting& meeting, const std::vector<int>& crews) {
    SideBet& bet = meeting.sideBet();
    if (!bet.agreed) return;
    CareerState& s = career.state();
    const auto first = std::find_if(crews.begin(), crews.end(), [&](int c) { return c == 0 || c == bet.rival; });
    const bool won = first != crews.end() && *first == 0;
    bet.won = won;
    CrewState& rival = s.crews[size_t(bet.rival)];
    rival.wonLastSideBet = won ? 0 : 1;
    rival.sideBetStake = std::max(rival.sideBetStake * (won ? 0.8f : 1.2f), 2500.0f);
    if (bet.pinkSlip) return;
    for (int k = 0; k < kCrews; ++k)
        s.crews[size_t(k)].pending[cat(Cat::Bets)] += respect::sideBet(career, k, won, meeting.stakePercent());
}

// What a spectator's stake on the winning crew pays.
float stakePayout(const Meeting& meeting, const std::vector<int>& crews) {
    if (crews.empty()) return 0.0f;
    const Meeting::Odds& o = meeting.odds()[size_t(crews.front())];
    const int stake = meeting.stakes()[size_t(crews.front())];
    return stake != 0 && o.den != 0 ? float(stake) * (float(o.num) / float(o.den) + 1.0f) : 0.0f;
}

} // namespace

RaceResult::RaceResult(Career& career, Meeting& meeting, const RaceOutcome& outcome)
    : career_(career), meeting_(meeting), outcome_(outcome) {
    drivers_ = outcome.drivers;
    drivers_.resize(meeting.grid().size());
    // The player's crew's cars keep their damage, their wear and what is
    // left in their nitro tanks (docs/formats/career.md, "After the race").
    // Open: whether the rivals' cars keep their damage.
    auto& garage = career.state().garage;
    for (size_t j = 0; j < drivers_.size(); ++j) {
        const Meeting::GridEntry& g = meeting.grid()[j];
        if (g.crew != 0 || g.car < 0 || size_t(g.car) >= garage.size()) continue;
        CarRecord& car = garage[size_t(g.car)];
        addRaceDamage(car, drivers_[j].damage);
        keepRaceWear(car, drivers_[j].tyreWear, drivers_[j].brakeWear, drivers_[j].nitroTank);
    }
    career.garageChanged();
    // The finishers in the order they crossed the line.
    std::vector<int> order, outs;
    for (size_t j = 0; j < drivers_.size(); ++j) {
        if (drivers_[j].finished) (drivers_[j].out ? outs : order).push_back(int(j));
    }
    std::stable_sort(order.begin(), order.end(),
                     [&](int a, int b) { return drivers_[size_t(a)].time < drivers_[size_t(b)].time; });
    for (int j : order) addFinisher(j, drivers_[size_t(j)].time);
    finishOthers();
    // An elimination's cars that went out: the last to go first.
    std::stable_sort(outs.begin(), outs.end(),
                     [&](int a, int b) { return drivers_[size_t(a)].time > drivers_[size_t(b)].time; });
    for (int j : outs) addFinisher(j, drivers_[size_t(j)].time);
    judge();
}

void RaceResult::addFinisher(int driver, float time) {
    // A crew is placed when its last driver finishes (its first in a
    // single-driver race), with that driver's time.
    const int crew = meeting_.grid()[size_t(driver)].crew;
    const EventRace& q = meeting_.event().race;
    if (winner_ < 0) winner_ = driver;
    const int needed = q.driversPerCrew > 1 ? q.driversPerCrew : 1;
    if (++finishers_[size_t(crew)] == needed && places_.size() < 6)
        places_.push_back({crew, time, drivers_[size_t(driver)].out});
}

void RaceResult::finishOthers() {
    // docs/formats/career.md, "After the race": the drivers who did not
    // finish, shuffled, are timed after the last finisher; the rivals first.
    core::CrtRandom& random = career_.random();
    const Event& e = meeting_.event();
    std::vector<int> left;
    for (size_t j = 0; j < drivers_.size(); ++j) {
        if (!drivers_[j].finished) left.push_back(int(j));
    }
    if (e.type == int(EventType::ShowOff)) return;
    if (left.size() >= 2) {
        const int a = random.next(), b = random.next();
        const int laps = std::max<int>(1, e.race.laps);
        const int n = b % 6 + 2 * (a % laps);
        for (int i = 0; i < n; ++i) {
            const size_t r = size_t(random.below(int(left.size()) - 1));
            std::swap(left[r], left[r + 1]);
        }
    }
    if (left.empty()) return;
    float base = std::trunc(outcome_.recordTime);
    base = base < 10.0f ? 180.0f : base + float(random.below(15));
    for (const Place& p : places_) base = std::max(base, std::trunc(p.time));
    const auto time = [&](size_t k) { return base + 3.2f * float(k) + 0.1f * float(random.below(20)); };
    for (int pass = 0; pass < 2; ++pass) {
        for (size_t k = 0; k < left.size(); ++k) {
            const int j = left[k];
            const bool player = meeting_.grid()[size_t(j)].crew == 0;
            if (player != (pass == 1)) continue;
            drivers_[size_t(j)].time = time(k);
            addFinisher(j, drivers_[size_t(j)].time);
        }
    }
}

int RaceResult::playerPlace() const {
    for (size_t i = 0; i < places_.size(); ++i) {
        if (places_[i].crew == 0) return int(i);
    }
    return -1;
}

void RaceResult::judge() {
    // docs/formats/career.md, "After the race": the order's consequences.
    CareerState& s = career_.state();
    const CareerData& d = career_.data();
    Event& e = meeting_.event();
    const EventRace& q = e.race;
    PlayerState& p = s.player;
    const int crews = q.crewCount;
    notPlaced_ = playerPlace() < 0;
    if (!meeting_.watching() && !notPlaced_) ++career_.stats().racesEntered;

    // A Show Off: the score against each crew's target (beaten: the target doubles).
    if (e.type == int(EventType::ShowOff)) {
        const float score = float(int(outcome_.showOffScore));
        for (int c = 0; c < kCrews; ++c) {
            CrewState& crew = s.crews[size_t(c)];
            crew.pending[cat(Cat::Cruise)] += respect::showOff(career_, c, score, e.host);
            if (score >= crew.showOffTarget) crew.showOffTarget = std::min(2.0f * crew.showOffTarget, 250000.0f);
        }
    }
    // The best car (Omega Tau) and the car collection (Public Chaos).
    if (!p.introPending) {
        const respect::BestCar best = respect::bestCar(career_);
        CrewState& omega = s.crews[5];
        omega.pending[cat(Cat::BestCar)] += best.value;
        p.bestCarCheck = best.carValue;
        omega.bestCarReference = best.score;

        const respect::Collection all = respect::collection(career_);
        CrewState& chaos = s.crews[6];
        chaos.pending[cat(Cat::CarCollection)] += all.value;
        p.collectionCheck = all.total;
        chaos.collectionReference = float(all.total);
    }

    // The places.
    bool passed = false;
    for (size_t i = 0; i < places_.size() && int(i) < crews; ++i) {
        const int c = places_[i].crew;
        if (passed) ++p.crewBehind[size_t(c)];
        if (c != 0) continue;
        passed = true;
        ++p.racesJudged;
        for (CrewState& crew : s.crews) ++crew.pinkSlipCounter;
        if (i == 0) {
            if (e.type >= 0 && e.type < 7) ++p.winsByType[size_t(e.type)];
            ++p.winsByLocation[std::min<size_t>(e.location, kCrews - 1)];
            p.rivalSkill = std::min(p.rivalSkill + 0.04f, 0.0f);
        } else {
            ++p.racesLost;
        }
        if (e.hostChallenge) {
            CrewState& host = s.crews[e.host];
            (i == 0 ? host.hostWon : host.hostLost) = 1;
        }
        for (int k = 0; k < kCrews; ++k) {
            CrewState& crew = s.crews[size_t(k)];
            if (e.pinkSlip) {
                crew.pending[cat(Cat::Illegal)] += respect::illegal(career_, k, int(i), e.host);
                continue;
            }
            if (q.teamRace) crew.pending[cat(Cat::Crew)] += respect::crewRace(career_, k, int(i), crews);
            if (q.type == int(EventType::PointToPoint) || q.type == int(EventType::Circuit)) {
                crew.pending[cat(Cat::Circuit)] +=
                    respect::circuit(career_, k, int(i), crews, q.type == int(EventType::PointToPoint),
                                     respect::circuitGapBonus(outcome_.gap));
            } else if (q.type == int(EventType::Sprint)) {
                crew.pending[cat(Cat::Sprint)] +=
                    respect::sprint(career_, k, int(i), crews, respect::sprintGapBonus(outcome_.gap));
            }
        }
    }

    // The stake on the winning crew pays.
    if (!outcome_.abandoned) payout_ = stakePayout(meeting_, betOrder());
    if (!places_.empty() && places_.front().crew == 0) {
        ++career_.stats().wins;
        ++s.crews[e.host].winsAtHost;
    }
    decideSideBet(career_, meeting_, outcome_.abandoned ? std::vector<int>{} : betOrder());
    crewMates();
    // Knocks cost respect with every rival.
    for (int c = 1; c < kCrews; ++c) {
        CrewState& crew = s.crews[size_t(c)];
        crew.pending[cat(Cat::Damage)] = respect::damage(career_, c, outcome_.contactDamage[size_t(c)]);
    }
    // A won parts prize: the part fitted to each of the crew's cars.
    const bool won = !places_.empty() && places_.front().crew == 0;
    if (e.partsPrizeOn && q.partsPrize && won) {
        for (const Meeting::GridEntry& g : meeting_.grid()) {
            if (g.crew != 0 || g.car >= int(s.garage.size())) continue;
            CarRecord& car = s.garage[size_t(g.car)];
            car.parts[size_t(e.prizeCategory)] = int8_t(e.prizePart);
            computePower(car, d);
            career_.awards().push_back({Award::Kind::PrototypePart, e.prizePart, e.prizeCategory, g.carTable});
            p.partUnlocks[size_t(g.carTable)][size_t(e.prizeCategory)] = 3;
        }
        career_.garageChanged();
    }
    // The cars' race counters.
    for (const Meeting::GridEntry& g : meeting_.grid()) {
        if (g.crew != 0 || g.car >= int(s.garage.size())) continue;
        auto& n = s.garage[size_t(g.car)].raceCounts;
        const int type = e.type;
        if (type != int(EventType::ShowOff)) ++n[7];
        if (type == int(EventType::PointToPoint) || type == int(EventType::Circuit)) ++n[2];
        if (type == int(EventType::Sprint)) ++n[0];
        if (type == int(EventType::ShowOff)) ++n[4];
        if (e.pinkSlip) ++n[5];
        if (won) {
            ++n[6];
            if (type == int(EventType::PointToPoint) || type == int(EventType::Circuit)) ++n[3];
            if (type == int(EventType::Sprint)) ++n[1];
        }
    }
    unlocks();
}

std::vector<int> RaceResult::betOrder() const {
    if (!outcome_.raceOrder.empty()) return outcome_.raceOrder;
    std::vector<int> crews;
    for (const Place& p : places_) crews.push_back(p.crew);
    return crews;
}

int settleRaceBets(Career& career, Meeting& meeting, const std::vector<int>& raceOrder) {
    decideSideBet(career, meeting, raceOrder);
    const int paid = int(stakePayout(meeting, raceOrder));
    career.stats().betPayouts += paid;
    career.addMoney(paid);
    return paid;
}

void RaceResult::crewMates() {
    // Each driver of the player's crew: a race, a win, and what it learns.
    CareerState& s = career_.state();
    const bool won = !places_.empty() && places_.front().crew == 0;
    for (const Meeting::GridEntry& g : meeting_.grid()) {
        if (g.crew != 0 || g.member < 0 || g.member >= s.player.mateCount) continue;
        const int index = s.player.mates[size_t(g.member)];
        MateState& m = s.mates[size_t(index)];
        ++m.races;
        m.daysSinceRace = 0;
        if (won) ++m.wins;
        auto& changes = career_.stats().skillChanges[size_t(index)];
        m.ability += m.learnRate;
        if (m.ability > m.abilityLimit)
            m.ability = m.abilityLimit;
        else
            changes[0] += m.learnRate;
        m.recover += m.learnRate;
        if (m.recover > m.recoverLimit)
            m.recover = m.recoverLimit;
        else
            changes[2] += m.learnRate;
    }
}

void RaceResult::unlocks() {
    // Mods unlocked for the cars that raced: 4 (10 once more than ten races
    // are judged; 8 for a lost race).
    CareerState& s = career_.state();
    const Event& e = meeting_.event();
    const bool many = s.player.racesJudged > 10;
    int count = 0;
    if (e.crewChallenge) {
        if (outcome_.challengePassed) count = many ? 10 : 4;
    } else if (e.type == int(EventType::ShowOff)) {
        if (outcome_.showOffScore > std::trunc(s.crews[3].showOffTarget)) count = many ? 10 : 4;
    } else if (!s.player.introPending && !notPlaced_) {
        const bool won = !places_.empty() && places_.front().crew == 0;
        count = won ? (many ? 10 : 4) : (many ? 8 : 4);
    }
    if (count == 0) return;
    for (const Meeting::GridEntry& g : meeting_.grid()) {
        if (g.crew != 0) continue;
        if (giveUnlocks(s.player, g.carTable, count, career_.data()))
            career_.awards().push_back({Award::Kind::Unlocked, g.carTable, 0});
    }
}

int RaceResult::payOut() {
    // The results screen: the prizes of the player's crew's places and the
    // stake paid out.
    CareerState& s = career_.state();
    const EventRace& q = meeting_.event().race;
    float winnings = 0;
    for (size_t i = 0; i < places_.size() && i < 3 && int(i) < q.crewCount; ++i) {
        const int c = places_[i].crew;
        if (c == 0) {
            const int prize = prizeOf(career_, meeting_.event(), int(i));
            winnings += float(prize);
            s.player.winnings += prize;
        }
    }
    if (payout_ > 0.0f) {
        winnings += payout_;
        career_.stats().betPayouts += int(std::lround(payout_));
        s.player.betPrizes += prizeOf(career_, meeting_.event(), 0);
    }
    const int amount = int(winnings);
    career_.addMoney(amount);
    if (meeting_.playerDrives() || !meeting_.watching()) {
        for (const Meeting::GridEntry& g : meeting_.grid()) {
            if (g.crew == 0 && g.car < int(s.garage.size())) s.garage[size_t(g.car)].won += winnings;
        }
        s.player.carWinnings += amount;
    }
    return amount;
}

int RaceResult::payChallenge() {
    CareerState& s = career_.state();
    const Event& e = meeting_.event();
    if (!e.crewChallenge || !outcome_.challengePassed || e.host == 0 || e.challenge > 2) return 0;
    int32_t& won = s.crews[e.host].challengeWon[e.challenge];
    if (won) return 0;
    won = 1;
    const CareerData& d = career_.data();
    const int prize = d.options.prize(d.crews[e.host].challenges[e.challenge].reward);
    career_.addMoney(prize);
    for (const Meeting::GridEntry& g : meeting_.grid()) {
        if (g.crew == 0 && g.car < int(s.garage.size())) s.garage[size_t(g.car)].won += float(prize);
    }
    s.player.carWinnings += prize;
    return prize;
}

void RaceResult::close() {
    // The event closed; the bets' respect while the bets are ahead; then,
    // out of the intro, each rival's respect applied.
    CareerState& s = career_.state();
    const CareerData& d = career_.data();
    meeting_.event().closed = 1;
    SessionStats& st = career_.stats();
    if (st.betPayouts > st.staked) {
        const float atStake = meeting_.stakePercent();
        const float base = atStake > 7.5f ? 50.0f : atStake > 3.0f ? 25.0f : 10.0f;
        for (int c = 0; c < kCrews; ++c) {
            const int r = s.crews[size_t(c)].respect;
            const float level = r > 700 ? 0.6f : r > 400 ? 0.8f : 1.0f;
            s.crews[size_t(c)].pending[cat(Cat::Bets)] +=
                base * level * d.crews[size_t(c)].file.respectFactor[cat(Cat::Bets)];
        }
    }
    if (s.player.introPending) {
        career_.awards().clear();
        career_.respectNotes().clear();
        for (CrewState& c : s.crews) c.contactDamage = 0;
        return;
    }
    for (int c = 1; c < kCrews; ++c) career_.applyRespect(c);
    // The crew mates' skills.
    for (int m = 1; m < kMates; ++m) {
        auto& changes = st.skillChanges[size_t(m)];
        for (size_t i = 0; i < changes.size(); ++i) {
            if (notPlaced_ || changes[i] == 0.0f) continue;
            career_.awards().push_back({changes[i] > 0 ? Award::Kind::SkillUp : Award::Kind::SkillDown, m, int(i)});
        }
        // Open: when the game clears these; the port, once told.
        changes.fill(0);
    }
}

} // namespace game::career
