#include "game/career/career_results.h"

#include "game/career/career_cars.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace game::career {

namespace {

// docs/formats/career.md, "Respect": the place tables, by the crews in the
// race (2..6) and the player's place.
float placeValue(int table, int crews, int place) {
    static const std::array<std::array<float, 6>, 5> kCrew = {
        {{80, -20}, {80, 0, -20}, {80, 50, 0, -20}, {80, 50, 0, -10, -20}, {80, 50, 0, -8, -12, -20}}};
    static const std::array<std::array<float, 6>, 5> kCircuit = {
        {{80, -20}, {80, 0, -20}, {80, 50, 0, -20}, {80, 50, 0, -8, -20}, {80, 60, 0, -8, -15, -20}}};
    static const std::array<std::array<float, 6>, 5> kSprint = {
        {{80, -20}, {80, 0, -20}, {80, 50, 0, -20}, {80, 50, 0, -10, -20}, {80, 50, 0, -5, -10, -20}}};
    if (crews < 2 || crews > 6 || place < 0 || place >= crews) return 0;
    const auto& t = table == 0 ? kCrew : table == 1 ? kCircuit : kSprint;
    return t[size_t(crews - 2)][size_t(place)];
}

using Cat = assets::RespectCategory;
constexpr size_t cat(Cat c) {
    return size_t(c);
}

} // namespace

RaceResult::RaceResult(Career& career, Meeting& meeting, const RaceOutcome& outcome)
    : career_(career), meeting_(meeting), outcome_(outcome) {
    drivers_ = outcome.drivers;
    drivers_.resize(meeting.grid().size());
    // The player's crew's cars keep their damage (docs/formats/career.md,
    // "After the race"). Open: whether the rivals' cars keep theirs.
    auto& garage = career.state().garage;
    for (size_t j = 0; j < drivers_.size(); ++j) {
        const Meeting::GridEntry& g = meeting.grid()[j];
        if (g.crew == 0 && g.car >= 0 && size_t(g.car) < garage.size())
            addRaceDamage(garage[size_t(g.car)], drivers_[j].damage);
    }
    career.garageChanged();
    // The finishers in the order they crossed the line.
    std::vector<int> order;
    for (size_t j = 0; j < drivers_.size(); ++j) {
        if (drivers_[j].finished) order.push_back(int(j));
    }
    std::stable_sort(order.begin(), order.end(),
                     [&](int a, int b) { return drivers_[size_t(a)].time < drivers_[size_t(b)].time; });
    for (int j : order) addFinisher(j, drivers_[size_t(j)].time);
    finishOthers();
    judge();
}

void RaceResult::addFinisher(int driver, float time) {
    // A crew is placed when its last driver finishes (its first in a
    // single-driver race), with that driver's time.
    const int crew = meeting_.grid()[size_t(driver)].crew;
    const EventRace& q = meeting_.event().race;
    if (winner_ < 0) winner_ = driver;
    const int needed = q.driversPerCrew > 1 ? q.driversPerCrew : 1;
    if (++finishers_[size_t(crew)] == needed && places_.size() < 6) places_.push_back({crew, time});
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

    const auto level = [&](int c) {
        const int r = s.crews[size_t(c)].respect;
        return r > 700 ? 0.6f : r > 400 ? 0.8f : 1.0f;
    };
    const auto factor = [&](int c, Cat k) { return d.crews[size_t(c)].file.respectFactor[cat(k)]; };

    // A Show Off: the score against each crew's target.
    if (e.type == int(EventType::ShowOff)) {
        const int score = int(outcome_.showOffScore);
        for (int c = 0; c < kCrews; ++c) {
            CrewState& crew = s.crews[size_t(c)];
            const float target = crew.showOffTarget;
            if (float(score) >= target) {
                float v =
                    std::min((float(score) - target) * factor(c, Cat::Cruise) * 0.001f, 30.0f * float(e.host) + 20.0f);
                crew.pending[cat(Cat::Cruise)] += 2.0f * v * level(c);
                crew.showOffTarget = std::min(2.0f * target, 250000.0f);
            } else {
                crew.pending[cat(Cat::Cruise)] += (target - float(score)) * factor(c, Cat::Cruise) * -0.001f;
            }
        }
    }
    // The best car (Omega Tau) and the car collection (Public Chaos).
    if (!p.introPending) {
        CrewState& omega = s.crews[5];
        float best = 0;
        int bestValue = 0;
        for (const CarRecord& car : s.garage) {
            const float score = float(8 - d.classOf(car.bhp)) * float(cappedCarValue(car, d));
            if (score > best) {
                best = score;
                bestValue = cappedCarValue(car, d);
            }
        }
        float v = (best - omega.bestCarReference) * factor(5, Cat::BestCar);
        v *= v > 0 ? 0.002222f : 0.000444f;
        omega.pending[cat(Cat::BestCar)] += v;
        p.bestCarCheck = bestValue;
        omega.bestCarReference = best;

        CrewState& chaos = s.crews[6];
        int total = 0;
        for (const CarRecord& car : s.garage) total += cappedCarValue(car, d);
        chaos.pending[cat(Cat::CarCollection)] +=
            (float(total) - chaos.collectionReference) * factor(6, Cat::CarCollection) * 0.001f;
        p.collectionCheck = total;
        chaos.collectionReference = float(total);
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
                if (i == 0) crew.pending[cat(Cat::Illegal)] += 20.0f * float(e.host + 1) * factor(k, Cat::Illegal);
                if (i == 1) crew.pending[cat(Cat::Illegal)] += -30.0f * factor(k, Cat::Illegal);
                continue;
            }
            if (q.teamRace)
                crew.pending[cat(Cat::Crew)] += placeValue(0, crews, int(i)) * level(k) * factor(k, Cat::Crew);
            if (q.type == int(EventType::PointToPoint) || q.type == int(EventType::Circuit)) {
                float v = placeValue(1, crews, int(i));
                if (q.type == int(EventType::PointToPoint) && v > 0) v *= 0.5f;
                v *= level(k);
                if (k != 1) {
                    if (crew.respect >= 350)
                        v = 0;
                    else if (v < 0)
                        v *= 0.8f;
                }
                crew.pending[cat(Cat::Circuit)] += v * factor(k, Cat::Circuit);
            } else if (q.type == int(EventType::Sprint)) {
                crew.pending[cat(Cat::Sprint)] += placeValue(2, crews, int(i)) * level(k) * factor(k, Cat::Sprint);
            }
        }
    }

    // The stake on the winning crew pays.
    if (!places_.empty()) {
        const int winner = places_.front().crew;
        const Meeting::Odds& o = meeting_.odds()[size_t(winner)];
        const int stake = meeting_.stakes()[size_t(winner)];
        if (stake != 0 && o.den != 0) payout_ = float(stake) * (float(o.num) / float(o.den) + 1.0f);
        if (winner == 0) {
            ++career_.stats().wins;
            ++s.crews[e.host].winsAtHost;
        }
    }
    sideBet();
    crewMates();
    // Knocks cost respect with every rival.
    for (int c = 1; c < kCrews; ++c) {
        CrewState& crew = s.crews[size_t(c)];
        crew.pending[cat(Cat::Damage)] = outcome_.contactDamage[size_t(c)] * factor(c, Cat::Damage) * -0.3f;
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

void RaceResult::sideBet() {
    // docs/formats/career.md, "After the race": the first of the player's
    // crew and the rival crew decides the side bet.
    SideBet& bet = meeting_.sideBet();
    if (!bet.agreed) return;
    CareerState& s = career_.state();
    bool won = false;
    for (const Place& p : places_) {
        if (p.crew == 0 || p.crew == bet.rival) {
            won = p.crew == 0;
            break;
        }
    }
    sideBetWon_ = won;
    bet.won = won;
    const CareerData& d = career_.data();
    const auto level = [&](int c) {
        const int r = s.crews[size_t(c)].respect;
        return r > 700 ? 0.6f : r > 400 ? 0.8f : 1.0f;
    };
    const auto factor = [&](int c, Cat k) { return d.crews[size_t(c)].file.respectFactor[cat(k)]; };
    CrewState& rival = s.crews[size_t(bet.rival)];
    rival.wonLastSideBet = won ? 0 : 1;
    rival.sideBetStake = std::max(rival.sideBetStake * (won ? 0.8f : 1.2f), 2500.0f);
    if (bet.pinkSlip) return;
    const float b = meeting_.stakePercent();
    const float v = won ? (b > 7.5f ? 50.0f : b > 3.0f ? 25.0f : 10.0f) : (b > 7.5f ? 10.0f : b > 3.0f ? 5.0f : -20.0f);
    for (int k = 0; k < kCrews; ++k) s.crews[size_t(k)].pending[cat(Cat::Bets)] += v * level(k) * factor(k, Cat::Bets);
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
            winnings += float(q.prizes[i]);
            s.player.winnings += q.prizes[i];
        }
        if (meeting_.stakes()[size_t(c)] != 0 && i == 0) {
            winnings += payout_;
            career_.stats().betPayouts += int(std::lround(payout_));
            s.player.betPrizes += q.prizes[i];
        }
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
    const int prize = career_.data().crews[e.host].challenges[e.challenge].reward;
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
