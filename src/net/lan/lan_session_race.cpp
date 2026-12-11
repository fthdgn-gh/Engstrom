// The session's race (docs/formats/network.md, "Stages" 10 to 12, "Places"):
// loading, the start clock kept with the host's, the cars' states, finishes,
// places and the race's end.

#include "net/lan/lan_session.h"

#include <algorithm>
#include <cmath>

namespace net::lan {

namespace {

constexpr uint32_t kMe = LanTransport::kThisMachine;

std::vector<uint8_t> bare(uint8_t id) {
    return {id};
}

// The game's place order: finishers first by race time; then those still
// racing before the gone; then further first, the distances compared as
// unsigned numbers. A tie puts `a` after `b`.
bool placedBefore(const SessionPlayer& a, const SessionPlayer& b) {
    if (a.values.finished) return !b.values.finished || a.values.raceTime < b.values.raceTime;
    if (b.values.finished) return false;
    if (!a.values.gone != !b.values.gone) return !a.values.gone;
    return uint32_t(a.values.raceDistance) > uint32_t(b.values.raceDistance);
}

} // namespace

// --- This machine's side ---

// The race's first frame: loaded. A watcher goes straight to the race.
void LanSession::raceBegins() {
    if (stage_ < stage::kLoading) return;
    if (watchOnly_) {
        enterRace();
        return;
    }
    stage_ = stage::kLoaded;
    if (!transport_.hosting()) transport_.send(LanTransport::kHost, bare(msg::kLoaded), true);
    setCountdown(false);
    setCountdown(true);
    emit(SessionEvent::Kind::StageChanged);
}

void LanSession::setCarState(uint32_t index, const CarState& state) {
    SessionPlayer* p = find(kMe, index);
    if (!p) return;
    const bool putBack = p->state.putBack;  // kept until sent
    p->state = state;
    p->state.putBack = state.putBack || (p->hasState && putBack);
    p->hasState = true;
    p->values.raceDistance = int32_t(std::lround(state.raceDistance));
}

void LanSession::setLooseParts(uint32_t index, uint8_t bits) {
    if (SessionPlayer* p = find(kMe, index)) p->looseParts = bits;
}

void LanSession::finish(uint32_t index, float raceTime, float bestLap) {
    if (!find(kMe, index)) return;
    const Finished f{index, raceTime, bestLap};
    transport_.send(LanTransport::kEveryone, finished(f), true);
    onFinished(kMe, f);
}

void LanSession::showOffScore(uint32_t index, int32_t score) {
    SessionPlayer* p = find(kMe, index);
    if (!p) return;
    p->values.showOffScore = score;
    // Reliability Open in the game; often sent, so a loss heals.
    transport_.send(LanTransport::kEveryone, withPair(msg::kShowOffScore, index, uint32_t(score)), false);
}

void LanSession::showOffMove(uint32_t index, int32_t move) {
    if (!find(kMe, index)) return;
    transport_.send(LanTransport::kEveryone, withPair(msg::kShowOffMove, index, uint32_t(move)), true);
}

void LanSession::setPoints(uint32_t index, int32_t total) {
    SessionPlayer* p = find(kMe, index);
    if (!p) return;
    p->values.points = total;
    transport_.send(LanTransport::kEveryone, withPair(msg::kPoints, index, uint32_t(total)), true);
    emit(SessionEvent::Kind::PointsChanged, kMe, index, false, total);
}

RemoteCar* LanSession::remoteCar(uint32_t machine, uint32_t index) {
    SessionPlayer* p = find(machine, index);
    return p && !p->mine() ? &p->remote : nullptr;
}

// --- Stages ---

void LanSession::startTheClock() {
    transport_.send(LanTransport::kEveryone, bare(msg::kStartClock), true);
    stage_ = stage::kStartClock;
    startClock_ = 0;
    setCountdown(false);
    emit(SessionEvent::Kind::StageChanged);
}

void LanSession::enterRace() {
    stage_ = stage::kRace;
    startClock_ = raceClock_ = 0;
    allDoneTimer_ = placesTimer_ = leaderTimer_ = partsTimer_ = 0;
    emit(SessionEvent::Kind::StageChanged);
}

// The count of the stage: the loading's 60 s, the race's end with its two
// warnings. (The launch's 30 s is the host's, in hostUpdate.)
void LanSession::countdownUpdate(float seconds) {
    if (!countdown_) return;
    countdownTime_ += seconds;
    if (stage_ == stage::kLoaded && countdownTime_ > kLoadingWait) {
        if (transport_.hosting()) {
            startTheClock();
        } else {
            stage_ = stage::kStartClock;  // alone, without the host's word
            startClock_ = 0;
            setCountdown(false);
            emit(SessionEvent::Kind::StageChanged);
        }
    } else if (stage_ == stage::kRace) {
        const float left = kRaceEnds - countdownTime_;
        if (!warned60_ && left <= 60.0f) {
            warned60_ = true;
            emit(SessionEvent::Kind::RaceEndsIn, 0, 0, false, 60);
        }
        if (!warned10_ && left <= 10.0f) {
            warned10_ = true;
            emit(SessionEvent::Kind::RaceEndsIn, 0, 0, false, 10);
        }
        if (transport_.hosting() && countdownTime_ > kRaceEnds) setStage(stage::kLobby);
    }
}

// A client's start clock: its own, pulled towards the host's by 0x11/0x12.
void LanSession::clientClock(float seconds) {
    if (stage_ != stage::kStartClock) return;
    startClock_ += seconds;
    clockAskTimer_ += seconds;
    if (clockAskTimer_ >= kClockAskEvery) {
        clockAskTimer_ = 0;
        transport_.send(LanTransport::kHost, clockRequest(startClock_), false);
    }
    if (startClock_ > kStartClock) enterRace();
}

float LanSession::sendPeriod() const {
    const size_t n = players_.size();
    return n <= 3 ? 0.1f : n == 4 ? 0.12f : n == 5 ? 0.16f : 0.2f;
}

// Every machine in the race: the clock, its cars' states, their loose parts,
// the places each second, the leader every 20 s.
void LanSession::raceUpdate(float seconds) {
    raceClock_ += seconds;
    const float period = sendPeriod();
    partsTimer_ += seconds;
    const bool sendParts = partsTimer_ >= kLoosePartsEvery;
    if (sendParts) partsTimer_ = 0;
    for (auto& p : players_) {
        if (!p.mine() || p.values.notRacing) continue;
        if (p.hasState) {
            p.sendTimer += seconds;
            if (p.sendTimer > period) {
                p.sendTimer = 0;
                transport_.send(LanTransport::kEveryone, carState({p.index, raceClock_, p.state}), false);
                p.state.putBack = false;
            }
        }
        if (sendParts) {
            transport_.send(LanTransport::kEveryone, withPair(msg::kLooseParts, p.index, p.looseParts), false);
        }
    }

    placesTimer_ += seconds;
    if (placesTimer_ >= kPlacesEvery) {
        placesTimer_ = 0;
        sortPlaces();
    }
    leaderTimer_ += seconds;
    if (leaderTimer_ >= kLeaderEvery) {
        leaderTimer_ = 0;
        if (!order_.empty()) onLeader(order_.front().first, order_.front().second, false);
    }
}

// Every machine sorts; only the host's order counts: it tells each machine
// its own players' places, and everyone a new leader.
void LanSession::sortPlaces() {
    std::vector<SessionPlayer*> racers;
    for (auto& p : players_) {
        if (p.values.notRacing == 0) racers.push_back(&p);
    }
    // Insertion sort: a tie keeps the table's order (std::sort needs a
    // strict order, which the game's tie rule is not).
    for (size_t i = 1; i < racers.size(); ++i) {
        for (size_t j = i; j > 0 && placedBefore(*racers[j], *racers[j - 1]); --j) std::swap(racers[j], racers[j - 1]);
    }
    order_.clear();
    for (const SessionPlayer* p : racers) order_.emplace_back(p->machine, p->index);
    if (!transport_.hosting()) return;

    for (size_t k = 0; k < racers.size(); ++k) {
        SessionPlayer& p = *racers[k];
        const int32_t place = int32_t(k) + 1;
        if (p.values.place == place) continue;
        p.values.place = place;
        if (p.mine()) {
            emit(SessionEvent::Kind::PlaceChanged, kMe, p.index, false, place);
        } else if (!p.values.gone) {
            transport_.send(p.machine, withPair(msg::kPlace, p.index, uint32_t(place)), true);
        }
        if (place != 1 || anyFinished_ || raceClock_ <= kLeaderAfter) continue;
        for (const auto& to : players_) {
            if (to.mine() || to.values.gone) continue;
            const uint32_t machine = p.mine()                  ? LanTransport::kHost
                                     : p.machine == to.machine ? LanTransport::kThisMachine
                                                               : p.machine;
            transport_.send(to.machine, withPair(msg::kLeader, machine, p.index & 0xff), true);
        }
        onLeader(p.machine, p.index, true);
    }
}

void LanSession::onLeader(uint32_t machine, uint32_t index, bool changed) {
    if (!rules_.leaderNotices || stage_ != stage::kRace || anyFinished_ || raceClock_ <= kLeaderAfter) return;
    const SessionPlayer* p = player(machine, index);
    if (!p || p->values.gone) return;
    emit(SessionEvent::Kind::Leader, machine, index, false, changed ? 1 : 0);
}

void LanSession::onFinished(uint32_t machine, const Finished& f) {
    SessionPlayer* p = find(machine, f.index);
    if (!p) return;
    p->values.finished = 1;
    p->values.raceTime = f.raceTime;
    p->values.bestLap = f.bestLap;
    const bool first = !anyFinished_;
    anyFinished_ = true;
    if (career_.on && career_.team > 1) {
        // A team race: its end counts down once one machine's crew is home.
        crewFinished(machine);
    } else {
        startRaceEnds();
    }
    emit(SessionEvent::Kind::Finished, machine, f.index, false, first ? 1 : 0);
}

bool LanSession::crewHome(uint32_t machine) const {
    bool any = false;
    for (const SessionPlayer& p : players_) {
        if (p.machine != machine || p.values.notRacing) continue;
        if (!p.values.finished) return false;
        any = true;
    }
    return any;
}

// A team race's crew all home: the race's end counts down; the crew takes
// the next place, and this machine's crew its points (10, 6, 4) on each of
// its players, sent (0x1b). A crew is placed by its last car home.
void LanSession::crewFinished(uint32_t machine) {
    if (!crewHome(machine) || std::find(crewsHome_.begin(), crewsHome_.end(), machine) != crewsHome_.end()) return;
    startRaceEnds();
    const size_t place = crewsHome_.size();
    crewsHome_.push_back(machine);
    static constexpr int32_t kCrewPoints[] = {10, 6, 4};
    if (machine != kMe || place >= 3) return;
    for (const SessionPlayer& p : std::vector<SessionPlayer>(players_)) {
        if (p.mine()) setPoints(p.index, p.values.points + kCrewPoints[place]);
    }
}

void LanSession::startRaceEnds() {
    if (stage_ != stage::kRace || countdown_) return;
    warned60_ = warned10_ = false;
    setCountdown(true);
}

// --- The race's messages ---

void LanSession::onRaceMessage(uint32_t from, const std::vector<uint8_t>& m) {
    const bool host = transport_.hosting();
    switch (m[0]) {
        case msg::kLoaded:
            if (!host) break;
            if (std::find(loaded_.begin(), loaded_.end(), from) == loaded_.end()) loaded_.push_back(from);
            if (stage_ > stage::kLoaded) transport_.send(from, bare(msg::kStartClock), true);
            break;
        case msg::kStartClock:
            if (host || stage_ >= stage::kStartClock) break;
            stage_ = stage::kStartClock;
            startClock_ = 0;
            clockAskTimer_ = 0;
            setCountdown(false);
            emit(SessionEvent::Kind::StageChanged);
            break;
        case msg::kClockRequest:
            if (!host || stage_ != stage::kStartClock) break;
            if (auto asker = readClockRequest(m)) transport_.send(from, clockAnswer(*asker, startClock_), false);
            break;
        case msg::kClockAnswer:
            if (host || stage_ != stage::kStartClock) break;
            if (auto a = readClockAnswer(m)) {
                // Half the round trip on the host's clock, averaged with ours.
                startClock_ = ((startClock_ - a->first) * 0.5f + a->second + startClock_) * 0.5f;
            }
            break;
        case msg::kFinished:
            if (auto f = readFinished(m)) onFinished(from, *f);
            break;
        case msg::kCarState:
            if (auto cs = readCarState(m)) {
                SessionPlayer* p = find(from, cs->index);
                if (!p || p->values.gone) break;
                if (cs->state.putBack) emit(SessionEvent::Kind::PutBack, from, cs->index);
                if (p->remote.receive(cs->clock, cs->state)) {
                    p->values.raceDistance = int32_t(std::lround(cs->state.raceDistance));
                }
            }
            break;
        case msg::kLooseParts:
            if (auto v = readPair(m)) {
                SessionPlayer* p = find(from, v->first);
                const uint8_t bits = uint8_t(v->second);
                if (!p || p->looseParts == bits) break;
                p->looseParts = bits;
                emit(SessionEvent::Kind::LooseParts, from, v->first, false, bits);
            }
            break;
        case msg::kPlace:
            if (auto v = readPair(m)) {
                SessionPlayer* p = find(kMe, v->first);
                if (!p) break;
                p->values.place = int32_t(v->second);
                emit(SessionEvent::Kind::PlaceChanged, kMe, v->first, false, p->values.place);
            }
            break;
        case msg::kLeader:
            if (auto v = readPair(m)) onLeader(v->first, v->second & 0xff, true);
            break;
        case msg::kShowOffScore:
            if (auto v = readPair(m)) {
                if (SessionPlayer* p = find(from, v->first)) {
                    p->values.showOffScore = int32_t(v->second);
                    emit(SessionEvent::Kind::ShowOffScore, from, v->first, false, p->values.showOffScore);
                }
            }
            break;
        case msg::kShowOffMove:
            if (auto v = readPair(m)) emit(SessionEvent::Kind::ShowOffMove, from, v->first, false, int32_t(v->second));
            break;
        case msg::kPoints:
            if (auto v = readPair(m)) {
                if (SessionPlayer* p = find(from, v->first)) {
                    p->values.points = int32_t(v->second);
                    emit(SessionEvent::Kind::PointsChanged, from, v->first, false, p->values.points);
                }
            }
            break;
        default:
            break;  // ids the game ignores
    }
}

} // namespace net::lan
