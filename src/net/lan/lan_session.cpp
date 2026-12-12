#include "net/lan/lan_session.h"

#include <algorithm>
#include <utility>

namespace net::lan {

namespace {

constexpr uint32_t kMe = LanTransport::kThisMachine;

} // namespace

LanSession::LanSession(LanTransport& transport, Hooks hooks) : transport_(transport), hooks_(std::move(hooks)) {}

void LanSession::host(std::u16string name, std::vector<LocalPlayer> players, int most) {
    locals_ = std::move(players);
    leftLost_ = false;
    transport_.host(std::move(name), int(locals_.size()), most);
    addLocals();
    sequence_ = 0;
    setStage(stage::kLobby);  // sequence 1: newer than a joiner's 0
}

void LanSession::join(const FoundGame& game, std::vector<LocalPlayer> players) {
    transport_.join(game, int(players.size()));
    joinStarted(std::move(players));
}

void LanSession::joinStarted(std::vector<LocalPlayer> players) {
    locals_ = std::move(players);
    leftLost_ = false;
    addLocals();
    sequence_ = 0;
    stage_ = stage::kLobby;
}

void LanSession::leave() {
    transport_.leave();
    endSession();
}

void LanSession::leaveLost() {
    leave();
    leftLost_ = true;
}

void LanSession::addLocals() {
    players_.clear();
    watchOnly_ = false;
    setCountdown(false);
    for (uint32_t i = 0; i < locals_.size(); ++i) {
        SessionPlayer p;
        p.machine = kMe;
        p.index = i;
        p.known = true;
        p.name = locals_[i].name.substr(0, kMostNameChars);
        p.car = locals_[i].car;
        p.profile = locals_[i].profile;
        players_.push_back(std::move(p));
    }
}

void LanSession::endSession() {
    players_.erase(std::remove_if(players_.begin(), players_.end(), [](const SessionPlayer& p) { return !p.mine(); }),
                   players_.end());
    stage_ = stage::kLobby;
    sequence_ = 0;
    watchOnly_ = false;
    career_ = {};  // the next game an arcade one unless its maker sets a career game's
    endStage();
    setCountdown(false);
}

const SessionPlayer* LanSession::player(uint32_t machine, uint32_t index) const {
    for (const auto& p : players_) {
        if (p.machine == machine && p.index == index) return &p;
    }
    return nullptr;
}

SessionPlayer* LanSession::find(uint32_t machine, uint32_t index) {
    return const_cast<SessionPlayer*>(std::as_const(*this).player(machine, index));
}

// The game's count shows only for the launch and the race's end.
float LanSession::countdownLeft() const {
    if (!countdown_) return 0.0f;
    if (stage_ == stage::kCarChoice) return std::max(0.0f, kLaunchAfter - countdownTime_);
    if (stage_ == stage::kRace) return std::max(0.0f, kRaceEnds - countdownTime_);
    return 0.0f;
}

std::vector<const SessionPlayer*> LanSession::order() const {
    std::vector<const SessionPlayer*> out;
    for (const auto& [machine, index] : order_) {
        if (const auto* p = player(machine, index)) out.push_back(p);
    }
    return out;
}

void LanSession::emit(SessionEvent::Kind kind, uint32_t machine, uint32_t index, bool timedOut, int32_t value) {
    SessionEvent e;
    e.kind = kind;
    e.machine = machine;
    e.index = index;
    e.timedOut = timedOut;
    e.value = value;
    events_.push_back(e);
}

std::vector<SessionEvent> LanSession::takeEvents() {
    return std::exchange(events_, {});
}

// --- Time ---

void LanSession::update(float seconds) {
    transport_.update(seconds);
    for (const auto& e : transport_.takeEvents()) onTransport(e);
    if (!transport_.inGame()) return;

    if (stage_ == stage::kRace) raceUpdate(seconds);
    retryTimer_ += seconds;
    if (retryTimer_ >= kAskEvery) {
        retryTimer_ = 0;
        retry();
    }
    countdownUpdate(seconds);
    if (transport_.hosting()) {
        hostUpdate(seconds);
    } else {
        clientClock(seconds);
    }
}

void LanSession::retry() {
    for (const auto& p : players_) {
        if (!p.known) transport_.send(p.machine, withValue(msg::kInfoRequest, p.index), true);
    }
    if (stage_ != stage::kCarChoice) return;
    for (const auto& p : players_) {
        if (p.mine()) transport_.send(LanTransport::kEveryone, carChoice(p.index, p.values.ready != 0, p.car), true);
    }
}

// The host's side of the stages: the launch (8), every machine loaded (10),
// the start clock (11), every racer done (12).
void LanSession::hostUpdate(float seconds) {
    switch (stage_) {
        case stage::kCarChoice: {
            bool allReady = std::all_of(players_.begin(), players_.end(),
                                        [](const SessionPlayer& p) { return p.values.ready != 0; });
            // A pink slip: its two players, no fewer.
            if (career_.on && career_.pinkSlip && players_.size() != size_t(kPinkSlipPlayers)) allReady = false;
            if ((countdown_ && countdownTime_ >= kLaunchAfter) || allReady) launch();
            break;
        }
        case stage::kLoaded: {
            bool all = true;
            for (uint32_t machine : transport_.machines()) {
                const bool races = std::any_of(players_.begin(), players_.end(), [&](const SessionPlayer& p) {
                    return p.machine == machine && p.values.notRacing == 0;
                });
                if (races && std::find(loaded_.begin(), loaded_.end(), machine) == loaded_.end()) all = false;
            }
            if (all) startTheClock();
            break;
        }
        case stage::kStartClock:
            startClock_ += seconds;
            if (startClock_ > kStartClock) enterRace();
            break;
        case stage::kRace: {
            const bool allDone = std::all_of(players_.begin(), players_.end(), [](const SessionPlayer& p) {
                return p.values.notRacing || p.values.finished || p.values.gone;
            });
            if (!allDone) break;
            allDoneTimer_ += seconds;
            if (allDoneTimer_ > kAllDoneWait) setStage(stage::kLobby);
            break;
        }
        default:
            break;
    }
}

// --- The transport's events ---

void LanSession::onTransport(const LanEvent& e) {
    using K = LanEvent::Kind;
    switch (e.kind) {
        case K::Joined:
            emit(SessionEvent::Kind::Joined);
            break;
        case K::Refused:
            emit(SessionEvent::Kind::Refused);
            endSession();
            break;
        case K::JoinTimedOut:
            emit(SessionEvent::Kind::JoinTimedOut);
            endSession();
            break;
        case K::HostLeft:
            endSession();
            emit(SessionEvent::Kind::Ended, 0, 0, e.timedOut);
            break;
        case K::MachineJoined:
            for (int i = 0; i < e.players; ++i) {
                if (find(e.machine, uint32_t(i))) continue;
                SessionPlayer p;
                p.machine = e.machine;
                p.index = uint32_t(i);
                players_.push_back(std::move(p));
                emit(SessionEvent::Kind::PlayerJoined, e.machine, uint32_t(i));
                transport_.send(e.machine, withValue(msg::kInfoRequest, uint32_t(i)), true);
            }
            break;
        case K::MachineLeft:
            onMachineLeft(e.machine, e.timedOut);
            break;
        case K::Message:
            if (!e.message.empty()) onMessage(e.machine, e.message);
            break;
    }
}

// A machine's players leave: those in the race stay, marked gone; the others
// go.
void LanSession::onMachineLeft(uint32_t machine, bool timedOut) {
    for (auto it = players_.begin(); it != players_.end();) {
        if (it->machine != machine) {
            ++it;
            continue;
        }
        const uint32_t index = it->index;
        if (it->values.notRacing == 0) {
            it->values.gone = 1;
            it->values.timedOut = timedOut ? 1 : 0;
            ++it;
        } else {
            it = players_.erase(it);
        }
        emit(SessionEvent::Kind::PlayerLeft, machine, index, timedOut);
    }
}

// --- Messages ---

void LanSession::onMessage(uint32_t from, const std::vector<uint8_t>& m) {
    switch (m[0]) {
        case msg::kInfoRequest:
            if (auto index = readValue(m)) {
                if (const auto* p = player(kMe, *index))
                    transport_.send(from, playerInfo({p->index, p->name, p->values, p->profile}), true);
            }
            break;
        case msg::kPlayerInfo:
            if (auto info = readPlayerInfo(m)) onPlayerInfo(from, *info);
            break;
        case msg::kCar:
            if (auto c = readCar(m)) {
                if (auto* p = find(from, c->first)) {
                    p->car = c->second;
                    emit(SessionEvent::Kind::CarChanged, from, c->first);
                }
            }
            break;
        case msg::kDistrict:
        case msg::kRoute:
            if (auto key = readKey(m)) {
                (m[0] == msg::kDistrict ? settings_.district : settings_.route) = *key;
                emit(SessionEvent::Kind::SetUpChanged);
            }
            break;
        case msg::kLaps:
        case msg::kTimeOfDay:
        case msg::kWeather:
        case msg::kCarGroup:
        case msg::kTimeLimit:
            if (auto v = readValue(m)) {
                const int32_t value = int32_t(*v);
                switch (m[0]) {
                    case msg::kLaps:
                        settings_.laps = value;
                        break;
                    case msg::kTimeOfDay:
                        settings_.timeOfDay = value;
                        break;
                    case msg::kWeather:
                        settings_.weather = value;
                        break;
                    case msg::kCarGroup:
                        settings_.carGroup = value;
                        break;
                    default:
                        settings_.timeLimit = value;
                        break;
                }
                emit(SessionEvent::Kind::SetUpChanged);
            }
            break;
        case msg::kSessionState:
            if (auto s = readSessionState(m)) onSessionState(*s);
            break;
        case msg::kCarChoice:
            if (auto c = readCarChoice(m)) onCarChoice(from, *c);
            break;
        case msg::kRoster:
            if (auto r = readRoster(m); r && !transport_.hosting()) onRoster(*r);
            break;
        default:
            onRaceMessage(from, m);  // the race's, and ids the game ignores
            break;
    }
}

// Taken once per player. The host then tells the newcomer where the session
// is: its state, or the roster as to a watcher when a race is under way.
// Every machine sends it its first player's car.
void LanSession::onPlayerInfo(uint32_t from, const PlayerInfo& info) {
    SessionPlayer* p = find(from, info.index);
    if (!p || p->known) return;
    p->known = true;
    p->name = info.name;
    p->values = info.values;
    p->profile = info.profile;
    emit(SessionEvent::Kind::PlayerKnown, from, info.index);

    if (transport_.hosting()) {
        if (stage_ < stage::kLoading) {
            transport_.send(from, stateMessage(), true);
        } else {
            transport_.send(from, rosterFor(from, true), true);
        }
    }
    if (const auto* first = player(kMe, 0)) transport_.send(from, car(0, first->car), true);
}

void LanSession::onSessionState(const SessionState& s) {
    if (s.sequence <= sequence_) return;
    endStage();
    sequence_ = s.sequence;
    stage_ = s.stage;
    settings_ = s.settings;
    emit(SessionEvent::Kind::SetUpChanged);
    emit(SessionEvent::Kind::StageChanged);
}

// A host player's ready starts the launch count; turning back stops it.
void LanSession::onCarChoice(uint32_t from, const CarChoice& c) {
    SessionPlayer* p = find(from, c.index);
    if (!p) return;
    const bool was = p->values.ready != 0;
    p->values.ready = c.ready ? 1 : 0;
    if (c.ready) {
        p->car = c.car;
        emit(SessionEvent::Kind::CarChanged, from, c.index);
    }
    if (was != c.ready) emit(SessionEvent::Kind::ReadyChanged, from, c.index);
    if (from == LanTransport::kHost) {
        if (!c.ready) {
            setCountdown(false);
        } else if (!was && countsDown()) {
            setCountdown(true);
        }
    }
}

// The launch as a client sees it: the racers, their cars and grid, the
// set-up; loading starts.
void LanSession::onRoster(const Roster& r) {
    settings_ = r.settings;
    watchOnly_ = r.watchOnly;
    stage_ = stage::kLoading;
    setCountdown(false);
    warned60_ = warned10_ = false;
    for (const auto& rp : r.players) {
        const uint32_t machine = uint32_t(rp.machine);
        SessionPlayer* p = find(machine, rp.index);
        if (!p) {
            // A player whose machine we have not met yet (it will be
            // announced): kept, so the race has every car.
            SessionPlayer added;
            added.machine = machine;
            added.index = rp.index;
            players_.push_back(std::move(added));
            p = &players_.back();
        }
        p->name = rp.name;
        p->car = rp.car;
        p->values.notRacing = 0;
        p->values.gone = rp.gone;
        p->values.raceTime = rp.raceTime;
        p->values.bestLap = rp.bestLap;
        p->values.gridSlot = rp.gridSlot;
    }
    emit(SessionEvent::Kind::SetUpChanged);
    emit(SessionEvent::Kind::StageChanged);
    emit(SessionEvent::Kind::Launched);
}

// --- Stages ---

// Every stage change, on every machine, before the new stage: leaving a race
// pays the lobby points by the last place order (finishers only) and counts
// a race for each racer; then the gone go, and every player is out of the
// race again.
void LanSession::endStage() {
    if (stage_ == stage::kRace) {
        outcome_ = {};
        outcome_.anyFinished = anyFinished_;
        for (const auto& [machine, index] : order_) {
            if (const SessionPlayer* p = find(machine, index)) {
                outcome_.places.push_back({p->mine(), p->profile, p->values.gone != 0, p->values.finished != 0});
            }
        }
        if (!watchOnly_) emit(SessionEvent::Kind::RaceEnded);
        static constexpr int32_t kPoints[] = {10, 6, 4, 3, 1};
        // (A career team race's points are its crews', as they come home.)
        if (rules_.placePoints && !(career_.on && career_.team > 1)) {
            for (size_t k = 0; k < order_.size() && k < 5; ++k) {
                SessionPlayer* p = find(order_[k].first, order_[k].second);
                if (!p || !p->values.finished) continue;
                p->values.points += kPoints[k];
                emit(SessionEvent::Kind::PointsChanged, p->machine, p->index, false, p->values.points);
            }
        }
        for (auto& p : players_) {
            if (p.values.notRacing == 0) ++p.values.races;
        }
    }
    players_.erase(std::remove_if(players_.begin(), players_.end(),
                                  [](const SessionPlayer& p) { return p.values.gone && !p.mine(); }),
                   players_.end());
    for (auto& p : players_) {
        p.values.notRacing = 1;
        p.values.ready = 0;
        p.values.raceDistance = 0;
        p.values.finished = 0;
        p.values.raceTime = 0;
        p.values.bestLap = 0;
        p.values.place = 0;
        p.remote.clear();
        p.hasState = false;
        p.looseParts = 0;
        p.sendTimer = 0;
    }
    order_.clear();
    crewsHome_.clear();
    loaded_.clear();
    startClock_ = raceClock_ = 0;
    allDoneTimer_ = 0;
    anyFinished_ = false;
}

void LanSession::setStage(int next) {
    if (!transport_.hosting()) return;
    endStage();
    stage_ = next;
    ++sequence_;
    setCountdown(false);
    transport_.send(LanTransport::kEveryone, stateMessage(), true);
    emit(SessionEvent::Kind::StageChanged);
}

// The host picks the racers (the ready players), shuffles the grid and sends
// each machine the roster as it knows the machines. The roster alone moves
// the clients to loading: a 0x0a would clear its racers again.
void LanSession::launch() {
    // A career game's: a pink slip races its two players or no one; a
    // Sprint the first four ready.
    if (career_.on && career_.pinkSlip && players_.size() != size_t(kPinkSlipPlayers)) return;
    const bool sprint = career_.on && careerRaceType(settings_.carGroup) == CareerRaceType::Sprint;
    const size_t most = sprint ? size_t(kSprintRacers) : size_t(kRosterSlots);
    std::vector<SessionPlayer*> racers;
    for (auto& p : players_) {
        if (p.values.ready && racers.size() < most) racers.push_back(&p);
    }
    setCountdown(false);
    if (racers.empty()) return;
    for (size_t i = racers.size(); i > 1; --i) {
        const size_t j = hooks_.random ? hooks_.random() % i : i - 1;
        std::swap(racers[i - 1], racers[j]);
    }
    for (size_t slot = 0; slot < racers.size(); ++slot) {
        racers[slot]->values.notRacing = 0;
        racers[slot]->values.gridSlot = int32_t(slot);
        racers[slot]->values.place = int32_t(slot) + 1;
    }
    stage_ = stage::kLoading;
    for (uint32_t machine : transport_.machines()) {
        const bool races = std::any_of(players_.begin(), players_.end(), [&](const SessionPlayer& p) {
            return p.machine == machine && p.values.notRacing == 0;
        });
        transport_.send(machine, rosterFor(machine, !races), true);
    }
    emit(SessionEvent::Kind::StageChanged);
    emit(SessionEvent::Kind::Launched);
}

// The racers in grid order; the machine column as `receiver` knows them.
std::vector<uint8_t> LanSession::rosterFor(uint32_t receiver, bool watchOnly) const {
    Roster r;
    r.settings = settings_;
    r.watchOnly = watchOnly;
    std::vector<const SessionPlayer*> racers;
    for (const auto& p : players_) {
        if (p.values.notRacing == 0) racers.push_back(&p);
    }
    std::stable_sort(racers.begin(), racers.end(), [](const SessionPlayer* a, const SessionPlayer* b) {
        return a->values.gridSlot < b->values.gridSlot;
    });
    for (const SessionPlayer* p : racers) {
        if (r.players.size() == size_t(kRosterSlots)) break;
        RosterPlayer rp;
        rp.machine = p->mine()                ? int32_t(LanTransport::kHost)
                     : p->machine == receiver ? int32_t(LanTransport::kThisMachine)
                                              : int32_t(p->machine);
        rp.index = p->index;
        rp.name = p->name;
        rp.car = p->car;
        rp.gone = p->values.gone;
        rp.raceTime = p->values.raceTime;
        rp.bestLap = p->values.bestLap;
        rp.gridSlot = p->values.gridSlot;
        r.players.push_back(std::move(rp));
    }
    return roster(r);
}

std::vector<uint8_t> LanSession::stateMessage() const {
    SessionState s;
    s.stage = stage_;
    s.sequence = sequence_;
    s.settings = settings_;
    return sessionState(s);
}

CareerRaceType careerRaceType(int32_t value) {
    // As the original's receivers read it: 1 Sprint, 2 Show Off, else a
    // circuit race (3, solo, is never offered online).
    return value == 1 ? CareerRaceType::Sprint : value == 2 ? CareerRaceType::ShowOff : CareerRaceType::Circuit;
}

void LanSession::setCountdown(bool on) {
    if (on == countdown_) return;
    countdown_ = on;
    countdownTime_ = 0;
    emit(SessionEvent::Kind::CountdownChanged);
}

// --- This machine's players ---

void LanSession::chooseCar(uint32_t index, const CarBlock& c) {
    SessionPlayer* p = find(kMe, index);
    if (!p) return;
    p->car = c;
    transport_.send(LanTransport::kEveryone, car(index, c), true);
    emit(SessionEvent::Kind::CarChanged, kMe, index);
}

void LanSession::setReady(uint32_t index, bool ready) {
    SessionPlayer* p = find(kMe, index);
    if (!p) return;
    const bool was = p->values.ready != 0;
    p->values.ready = ready ? 1 : 0;
    transport_.send(LanTransport::kEveryone, carChoice(index, ready, p->car), true);
    if (was != ready) emit(SessionEvent::Kind::ReadyChanged, kMe, index);
    if (transport_.hosting()) {
        if (!ready) {
            setCountdown(false);
        } else if (!was && countsDown()) {
            setCountdown(true);
        }
    }
}

// --- The host's set-up ---

void LanSession::sendSetting(std::vector<uint8_t> m) {
    if (!transport_.hosting()) return;
    transport_.send(LanTransport::kEveryone, m, true);
    emit(SessionEvent::Kind::SetUpChanged);
}

void LanSession::setDistrict(const std::string& key) {
    if (!transport_.hosting()) return;
    settings_.district = key.substr(0, 31);
    sendSetting(withKey(msg::kDistrict, settings_.district));
}

void LanSession::setRoute(const std::string& key) {
    if (!transport_.hosting()) return;
    settings_.route = key.substr(0, 31);
    sendSetting(withKey(msg::kRoute, settings_.route));
}

void LanSession::setLaps(int32_t laps) {
    if (!transport_.hosting()) return;
    settings_.laps = laps;
    sendSetting(withValue(msg::kLaps, uint32_t(laps)));
}

void LanSession::setTimeOfDay(int32_t value) {
    if (!transport_.hosting()) return;
    settings_.timeOfDay = value;
    sendSetting(withValue(msg::kTimeOfDay, uint32_t(value)));
}

void LanSession::setWeather(int32_t value) {
    if (!transport_.hosting()) return;
    settings_.weather = value;
    sendSetting(withValue(msg::kWeather, uint32_t(value)));
}

void LanSession::setCarGroup(int32_t value) {
    if (!transport_.hosting()) return;
    settings_.carGroup = value;
    sendSetting(withValue(msg::kCarGroup, uint32_t(value)));
}

void LanSession::setTimeLimit(int32_t minutes) {
    if (!transport_.hosting()) return;
    settings_.timeLimit = minutes;
    sendSetting(withValue(msg::kTimeLimit, uint32_t(minutes)));
}

} // namespace net::lan
