#include "play/lan_race.h"

#include "net/lan/remote_car.h"
#include "physics/vehicle.h"

#include <algorithm>

namespace play {

namespace {

constexpr uint32_t kMe = net::lan::LanTransport::kThisMachine;
constexpr float kRadPerRpm = 0.10471976f;

std::string line(const std::vector<std::string>& strings, size_t n) {
    return n < strings.size() ? strings[n] : std::string();
}

} // namespace

// Another machine's car: its state's controls each step, the body pulled
// towards its state after it (net::lan::blendTowards, a 1/60 s step).
class LanRace::Driver : public game::RemoteDriver {
public:
    Driver(net::lan::LanSession& session, Key key) : session_(session), key_(key) {}

    bool drive(physics::VehicleControls& c, int& gear, bool& horn) override {
        net::lan::RemoteCar* car = live();
        if (!car) return false;
        car->step(game::RaceSession::kStep);
        const net::lan::CarState& t = car->target();
        c.throttle = t.throttle;  // as sent: already shaped by its own machine
        c.brake = t.brake;
        c.handbrake = t.handbrake;
        c.steering = t.steering;
        c.nitro = t.nitro;
        gear = t.gear;
        horn = t.horn;
        return true;
    }

    void pull(physics::Vehicle& v) override {
        net::lan::RemoteCar* car = live();
        if (!car) return;
        const net::lan::CarState& t = car->target();
        physics::Vehicle::Motion m;
        if (car->takeJump()) {
            m.centre = {t.position[0], t.position[1], t.position[2]};
            m.orientation = t.orientation;
            m.localVelocity = {t.velocity[0], t.velocity[1], t.velocity[2]};
            m.localAngularVelocity = {t.angularVelocity[0], t.angularVelocity[1], t.angularVelocity[2]};
            v.setMotion(m);
            v.setSpins(t.wheelSpin, t.engine / kRadPerRpm);
            return;
        }
        const physics::Vehicle::Motion now = v.motion();
        net::lan::BodyMotion body;
        body.position = {now.centre.x, now.centre.y, now.centre.z};
        body.velocity = {now.localVelocity.x, now.localVelocity.y, now.localVelocity.z};
        body.angularVelocity = {now.localAngularVelocity.x, now.localAngularVelocity.y, now.localAngularVelocity.z};
        body.orientation = now.orientation;
        body.wheelSpin = v.wheelSpins();
        const net::lan::BodyMotion b = net::lan::blendTowards(body, t);
        m.centre = {b.position[0], b.position[1], b.position[2]};
        m.orientation = b.orientation;
        m.localVelocity = {b.velocity[0], b.velocity[1], b.velocity[2]};
        m.localAngularVelocity = {b.angularVelocity[0], b.angularVelocity[1], b.angularVelocity[2]};
        v.setMotion(m);
        v.setSpins(b.wheelSpin, t.engine / kRadPerRpm);
    }

private:
    // Its car while the player is in the race and has been heard from.
    net::lan::RemoteCar* live() {
        const net::lan::SessionPlayer* p = session_.player(key_.first, key_.second);
        if (!p || p->values.gone) return nullptr;
        net::lan::RemoteCar* car = session_.remoteCar(key_.first, key_.second);
        return car && car->has() ? car : nullptr;
    }

    net::lan::LanSession& session_;
    Key key_;
};

LanRace::LanRace(net::lan::LanSession& session, std::vector<Key> cars, game::RaceSession& race)
    : session_(session), cars_(std::move(cars)) {
    reported_.assign(cars_.size(), false);
    recovers_.assign(cars_.size(), 0);
    for (size_t i = 0; i < cars_.size() && int(i) < race.carCount(); ++i) {
        if (cars_[i].first == kMe) continue;
        drivers_.push_back(std::make_unique<Driver>(session_, cars_[i]));
        race.setRemote(int(i), drivers_.back().get());
    }
}

LanRace::~LanRace() = default;

void LanRace::beforeSteps(game::RaceSession& race) {
    if (!begun_) {
        begun_ = true;
        session_.raceBegins();
    }
    if (race.phase() != game::RaceSession::Phase::Countdown) return;
    const int stage = session_.stage();
    if (stage >= net::lan::stage::kRace) {
        race.startCountdown(0.0f);  // the go
    } else if (stage == net::lan::stage::kStartClock) {
        race.startCountdown(std::max(1e-4f, net::lan::LanSession::kStartClock - session_.startClock()));
    } else {
        race.startCountdown(kHeld);
    }
}

void LanRace::afterSteps(game::RaceSession& race, bool paused) {
    for (size_t i = 0; i < cars_.size() && int(i) < race.carCount(); ++i) {
        // Another machine's car: finished when its machine says.
        if (cars_[i].first != kMe) {
            const net::lan::SessionPlayer* p = session_.player(cars_[i].first, cars_[i].second);
            if (p && p->values.finished && !race.car(int(i)).finished) race.finishRemote(int(i), p->values.raceTime);
            continue;
        }
        const game::RaceSession::Car& car = race.car(int(i));
        const physics::Vehicle& v = *car.vehicle;
        const physics::Vehicle::Motion m = v.motion();
        net::lan::CarState s;
        s.position = {m.centre.x, m.centre.y, m.centre.z};
        s.velocity = {m.localVelocity.x, m.localVelocity.y, m.localVelocity.z};
        s.angularVelocity = {m.localAngularVelocity.x, m.localAngularVelocity.y, m.localAngularVelocity.z};
        s.orientation = m.orientation;
        s.wheelSpin = v.wheelSpins();
        s.throttle = v.throttle();  // after traction control, as the game sends it
        s.brake = car.controls.brake;
        s.handbrake = car.controls.handbrake;
        s.steering = car.controls.steering;
        s.engine = v.rpm() * kRadPerRpm;
        s.raceDistance = car.race.raceDistance();  // (its unit against the original's: Open)
        s.gear = std::clamp(v.gear(), 0, 7);
        s.clutch = v.clutchInUse();
        s.putBack = car.recovers != recovers_[i];
        recovers_[i] = car.recovers;
        s.paused = paused;
        s.horn = car.horn;
        s.nitro = v.nitroOn();
        session_.setCarState(cars_[i].second, s);
        // (Loose parts: nothing comes off in the port's damage yet, so the bits stay 0.)
        if (car.finished && !reported_[i]) {
            reported_[i] = true;
            session_.finish(cars_[i].second, car.finishTime, car.race.bestLap());
        }
    }
}

// The leader (english.txt 1633 "NEW LEADER", or "1" + 37 "st", then ": "
// and the name), the
// race's end (1616 "Race ends in " n 1617 " seconds"), each 3 s.
std::vector<std::string> LanRace::notices(const std::vector<net::lan::SessionEvent>& events,
                                          const std::vector<std::string>& strings) const {
    using K = net::lan::SessionEvent::Kind;
    std::vector<std::string> out;
    for (const auto& e : events) {
        if (e.kind == K::Leader) {
            const net::lan::SessionPlayer* p = session_.player(e.machine, e.index);
            if (!p) continue;
            out.push_back((e.value ? line(strings, 1633) : "1" + line(strings, 37)) + ": " + p->name);
        } else if (e.kind == K::RaceEndsIn) {
            out.push_back(line(strings, 1616) + std::to_string(e.value) + line(strings, 1617));
        }
    }
    return out;
}

int LanRace::nextToWatch(int current) const {
    if (current < 0 || size_t(current) >= cars_.size()) return -1;
    const std::vector<net::lan::SessionPlayer>& players = session_.players();
    const auto at = [&](const Key& key) {
        for (size_t i = 0; i < players.size(); ++i) {
            if (players[i].machine == key.first && players[i].index == key.second) return int(i);
        }
        return -1;
    };
    const int from = at(cars_[size_t(current)]);
    if (from < 0) return -1;
    const int n = int(players.size());
    for (int step = 1; step <= n; ++step) {
        const net::lan::SessionPlayer& p = players[size_t((from + step) % n)];
        if (p.values.notRacing || p.values.gone) continue;
        for (size_t car = 0; car < cars_.size(); ++car) {
            if (cars_[car] == Key{p.machine, p.index}) return int(car);
        }
    }
    return -1;
}

bool LanRace::gone(int car) const {
    if (car < 0 || size_t(car) >= cars_.size()) return false;
    const net::lan::SessionPlayer* p = session_.player(cars_[size_t(car)].first, cars_[size_t(car)].second);
    return !p || p->values.gone;
}

bool LanRace::networkLost() {
    lostFrames_ = session_.inSession() && session_.networkLost() ? lostFrames_ + 1 : 0;
    return lostFrames_ >= 2;
}

std::string LanRace::label(const game::RaceSession& race, int car, const std::vector<std::string>& strings) const {
    if (car < 0 || size_t(car) >= cars_.size() || car >= race.carCount()) return {};
    const Key& key = cars_[size_t(car)];
    const net::lan::SessionPlayer* p = session_.player(key.first, key.second);
    if (!p || p->values.gone) return {};
    if (key.first == kMe && !race.car(car).finished) return {};
    // The first 15 characters (UTF-8: a character's first byte is not 10xxxxxx).
    std::string text;
    int characters = 0;
    for (const char c : p->name) {
        if ((static_cast<unsigned char>(c) & 0xc0) != 0x80 && ++characters > 15) break;
        text += c;
    }
    if (text.empty()) return {};
    if (key.first != kMe && p->remote.has() && p->remote.target().paused && strings.size() > 53) text += strings[53];
    return text;
}

bool LanRace::waiting() const {
    const int stage = session_.stage();
    return session_.inSession() && stage >= net::lan::stage::kLoaded && stage <= net::lan::stage::kStartClock;
}

void LanRace::quit(bool leaveSession) {
    if (!session_.inSession()) return;
    if (session_.hosting() && !leaveSession) {
        session_.setStage(net::lan::stage::kLobby);
    } else {
        session_.leave();
    }
}

bool LanRace::over() const {
    return !session_.inSession() || session_.stage() < net::lan::stage::kLoading;
}

} // namespace play
