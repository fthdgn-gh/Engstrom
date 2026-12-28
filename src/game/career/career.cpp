#include "game/career/career.h"

#include "core/log.h"
#include "game/career/career_added_cars.h"
#include "game/career/career_cars.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace game::career {

namespace {

// J1CustomCars leaves an added car out of the rivals' pool when the game's
// random decal (the DECAL list less the crews' 9) would divide by zero or
// run wild: 1..9 decals.
bool poolSafe(const CareerCar& c) {
    const int decals = c.visualParts[8];
    return c.def && (decals == 0 || decals >= 10);
}

constexpr int kIntroRoute = 0;      // the intro event runs on Urban Maulerz' first circuit (Engstrom_R1)
constexpr int kOpenEvents = 20;     // "Keeping the list full"
constexpr int kCalendarEvents = 6;  // "The calendar's own events"

bool classFits(int carClass, int eventClass) {
    return eventClass == 8 || eventClass == -1 || carClass == eventClass;
}

void copyName(std::array<char, 25>& slot, const std::string& name) {
    slot.fill(0);
    std::memcpy(slot.data(), name.data(), std::min(name.size(), slot.size() - 1));
}

} // namespace

Career::Career(std::shared_ptr<const CareerData> data, core::CrtRandom& random)
    : data_(std::move(data)), random_(random) {}

// ---------------------------------------------------------------- a new career

void Career::startNew(const std::string& playerName) {
    // docs/formats/career.md, "A new career", in its order. The phone's
    // model, chosen as the driver was made, is kept.
    const int32_t phoneModel = state_.phone.model;
    state_ = CareerState{};
    state_.phone.model = phoneModel;
    advice = AdviceSession{};
    messages_.clear();
    firstMessageWait_ = float(random_.next()) * 10.0f / 32767.0f + 5.0f;
    buildPool();
    fillStartingGarage();
    resetCrews();
    resetMates();
    resetPlayer();
    state_.player.money = data_->options.startingMoney;
    restock();
    addMate(0, playerName);
    // The player's crew: ATTEND, RACE and HOST, respect 5000; Urban Maulerz 400.
    CrewState& own = state_.crews[0];
    own.rights = {1, 1, 0, 1};
    own.respect = 5000;
    state_.crews[1].respect = 400;
    for (int c = 1; c < kCrews; ++c) applyRights(c);
    setUpIntro();
    topUp();
    sampleHistory();
}

void Career::load(CareerState state, const AddedCarsSave& added) {
    state_ = std::move(state);
    fitCarTables(state_.player, *data_);
    applyAddedCars(state_, *data_, added);
    dropUnknownCars();
    advice = AdviceSession{};
    messages_.clear();
    buildPool();
    garageChanged();
}

void Career::buildPool() {
    // "The rival car pool": stock (with nitro part 1), Street, Sports,
    // Competition, best; 52 cars each.
    pool_.clear();
    poolRecords_.clear();
    // The added cars' five passes after the game's (J1CustomCars appends
    // them: a meeting keeps its rivals by place in the pool).
    std::vector<int> added;
    for (int car = kCarTable; car < int(data_->cars.size()); ++car) {
        if (data_->cars[size_t(car)].rivals && poolSafe(data_->cars[size_t(car)])) added.push_back(car);
    }
    pool_.reserve(5 * (kCarTable - 1 + added.size()));
    poolRecords_.reserve(pool_.capacity());
    std::vector<int> game;
    for (int car = 1; car < kCarTable && car < int(data_->cars.size()); ++car) game.push_back(car);
    for (const std::vector<int>* cars : {&game, &added}) {
        for (int pass = 0; pass < 5; ++pass) {
            for (const int car : *cars) {
                CarRecord r = newCarRecord(*data_, car);
                if (pass == 0) {
                    r.parts[size_t(assets::PartCategory::Nitro)] = 1;
                } else {
                    randomiseRecord(r, *data_, pass == 4, pass == 4 ? -1 : pass - 1, random_);
                }
                computePower(r, *data_);
                pool_.push_back(
                    {car, data_->classOf(r.bhp), prototypeParts(r.parts, *data_), r.bhp, carValue(r, *data_)});
                poolRecords_.push_back(std::move(r));
            }
        }
    }
}

void Career::fillStartingGarage() {
    auto argb = [](const float rgb[3]) {
        auto c = [](float v) { return uint32_t(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); };
        return 0xff000000u | c(rgb[0]) << 16 | c(rgb[1]) << 8 | c(rgb[2]);
    };
    for (const auto& [id, paint] : data_->startingGarage) {
        const int car = data_->carIndex(id);
        if (car == 0) continue;
        CarRecord r = newCarRecord(*data_, car);
        r.base = argb(paint.base);
        r.metallic = argb(paint.metallic);
        r.pearl = argb(paint.pearlescent);
        state_.garage.push_back(r);
    }
    // The first car's parts as a fully random car; every car's power.
    if (!state_.garage.empty()) randomiseRecord(state_.garage.front(), *data_, false, -1, random_);
    for (CarRecord& r : state_.garage) computePower(r, *data_);
    garageChanged();
}

void Career::garageChanged() {
    garageCars_.clear();
    for (const CarRecord& r : state_.garage)
        garageCars_.push_back(
            {recordCar(r, *data_), data_->classOf(r.bhp), prototypeParts(r.parts, *data_), r.bhp, carValue(r, *data_)});
}

void Career::resetCrews() {
    for (int i = 0; i < kCrews; ++i) {
        CrewState c;
        c.sideBetStake = data_->sideBetStakes[size_t(i)];
        state_.crews[size_t(i)] = c;
    }
}

void Career::resetMates() {
    for (int i = 0; i < kMates; ++i) {
        const assets::CrewMateFile& f = data_->mates[size_t(i)];
        MateState m;
        m.joinCrew = f.joinCrew;
        m.ability = f.ability;
        m.recover = f.recover;
        m.learnRate = f.learnRate;
        m.forgetRate = f.forgetRate;
        state_.mates[size_t(i)] = m;
    }
}

void Career::resetPlayer() {
    PlayerState p;
    p.partUnlocks.clear();
    p.visualUnlocks.clear();
    p.paintUnlock.clear();
    p.unlockPlace.clear();
    fitCarTables(p, *data_);
    state_.player = p;
}

bool Career::addMate(int mate, const std::string& playerName) {
    PlayerState& p = state_.player;
    if (p.mateCount >= kMates || mate < 0 || mate >= kMates) return false;
    const int slot = p.mateCount;
    p.mates[size_t(slot)] = mate;
    MateState& m = state_.mates[size_t(mate)];
    m.joined = 1;
    m.races = m.wins = m.daysSinceRace = 0;
    m.slot = slot;
    m.joinedMonth = state_.clock.today.month;
    CrewState& own = state_.crews[0];
    const std::string name = mate == 0 ? playerName : data_->mates[size_t(mate)].shortName;
    copyName(own.names[size_t(slot)], name);
    copyName(own.shortNames[size_t(slot)], name);
    ++p.mateCount;
    return true;
}

void Career::applyRights(int crew) {
    // A new career: the levels Urban Maulerz' 400 gives (ATTEND, RACE).
    respectAfter_[size_t(crew)] = state_.crews[size_t(crew)].respect;
    CrewState& c = state_.crews[size_t(crew)];
    for (int k = 0; k < 3; ++k) {
        const bool reached = c.respect >= data_->rightsRespect[size_t(k)];
        if (reached != (c.rights[size_t(k)] != 0)) {
            c.rights[size_t(k)] = reached ? 1 : 0;
            c.unknown2d4 = c.unknown2d8 = 0;
        }
    }
}

void Career::applyRespect(int crew) {
    // docs/formats/career.md, "Respect": the pending changes, the minimum,
    // the rights.
    CrewState& c = state_.crews[size_t(crew)];
    int after = c.respect;
    for (int k = 0; k < assets::kRespectCategories; ++k) {
        const float v = data_->options.respect(assets::RespectCategory(k), c.pending[size_t(k)]);
        if (v == 0.0f) continue;
        if (std::fabs(v) >= 1.0f)
            notes_.push_back({v > 0 ? RespectNote::Kind::Up : RespectNote::Kind::Down, k, crew, v, c.respect});
        after = int(float(after) + v);
        c.pending[size_t(k)] = 0;
    }
    int floor = 0;
    for (int32_t won : c.challengeWon) floor += won ? 50 : 0;
    if (crew == 1) floor = 310;
    after = std::max(after, floor);
    const auto setRight = [&](int r, bool on) {
        c.rights[size_t(r)] = on ? 1 : 0;
        c.unknown2d4 = c.unknown2d8 = 0;
        notes_.push_back({on ? RespectNote::Kind::Granted : RespectNote::Kind::Revoked, r, crew, 0, c.respect});
    };
    for (int r = 0; r < 3; ++r) {
        const bool held = c.rights[size_t(r)] != 0;
        const bool reached = after >= data_->rightsRespect[size_t(r)];
        if (!held && reached) setRight(r, true);
        if (held && !reached) setRight(r, false);
    }
    // HOST: offered by a call at 1000, granted by winning the host
    // challenge, taken back (respect down to 950 at once) by losing it.
    if (!c.rights[3] && after >= data_->rightsRespect[3] && !c.hostOffered) {
        messages_.push_back({CareerMessage::Kind::HostChallenge, 321, crew});
    }
    if (!c.rights[3] && c.hostWon) setRight(3, true);
    if (c.hostLost) {
        if (c.rights[3]) setRight(3, false);
        after = std::clamp(after, 0, data_->rightsRespect[3] - 50);
        c.respect = after;
    }
    c.hostOffered = c.hostWon = c.hostLost = 0;
    respectAfter_[size_t(crew)] = after;
}

void Career::commitRespect() {
    for (int c = 1; c < kCrews; ++c) state_.crews[size_t(c)].respect = respectAfter_[size_t(c)];
    awards_.clear();
    notes_.clear();
    sampleHistory();
}

void Career::changeRespect(int crew, int amount) {
    CrewState& c = state_.crews[size_t(crew)];
    c.respect = std::max(0, c.respect + amount);
    respectAfter_[size_t(crew)] = c.respect;
}

void Career::addMoney(int amount) {
    if (amount > 0)
        stats_.earned += amount;
    else
        stats_.spent -= amount;
    state_.player.money = std::max(0, state_.player.money + amount);
}

void Career::sampleHistory() {
    History& h = state_.history;
    h.series[0][size_t(h.next)] = float(state_.player.money);
    for (int c = 1; c < kCrews; ++c) h.series[size_t(c)][size_t(h.next)] = float(state_.crews[size_t(c)].respect);
    h.next = (h.next + 1) % kHistorySamples;
}

const CarRecord* Career::pickPartsPrizeCar() {
    // Up to 20 rounds: a class drawn, then up to 50 garage cars drawn; the
    // first of that class with a category unlocked for parts (2) wins. A
    // class no garage car has costs a whole round (docs/formats/career.md,
    // "Making an event").
    const int n = int(state_.garage.size());
    if (n == 0) return nullptr;
    for (int round = 0; round < 20; ++round) {
        const int carClass = random_.next() & 7;
        for (int tries = 0; tries < 50; ++tries) {
            const CarRecord& car = state_.garage[size_t(random_.below(n))];
            if (data_->classOf(car.bhp) != carClass) continue;
            const auto& unlocks = state_.player.partUnlocks[size_t(recordCar(car, *data_))];
            for (int k = 0; k < kSlots; ++k) {
                if (unlocks[size_t(k)] == 2) return &car;
            }
        }
    }
    return nullptr;
}

void Career::setUpIntro() {
    // "The intro event".
    PlayerState& p = state_.player;
    p.introPending = 1;
    Event e;
    e.date = {0, 0};
    e.host = e.location = 1;
    e.type = int32_t(EventType::Circuit);
    e.attending[0] = e.attending[1] = 1;
    // The class of the garage's highest bhp (the lent cars, as just
    // randomised); an empty garage gives 7.
    float best = 0;
    for (const CarRecord& r : state_.garage) best = std::max(best, r.bhp);
    e.carClass = data_->classOf(best);
    e.purse = 5000;
    fillRace(e);
    e.race.laps = 2;
    e.race.prizes = {5000, 0, 0};
    const auto& circuits = data_->crews[1].circuits;
    e.race.routeId = circuits.empty() ? 0 : circuits[kIntroRoute].id;
    e.race.routeIndex = kIntroRoute;
    e.currentRace = 0;
    e.timeOfDay = 4;
    e.weather = 1;
    addToList(e);
}

// ---------------------------------------------------------------- the dealer

void Career::dropUnknownCars() {
    const int cars = int(data_->cars.size());
    const auto unknown = [&](int car) { return car <= 0 || car >= cars || data_->cars[size_t(car)].id.empty(); };
    Dealer& d = state_.dealer;
    const size_t before = d.stock.size();
    d.stock.erase(std::remove_if(d.stock.begin(), d.stock.end(), [&](const StockCar& s) { return unknown(s.car); }),
                  d.stock.end());
    if (d.stock.size() != before) {
        for (size_t i = 0; i < d.stock.size(); ++i) d.stock[i].slot = int32_t(i);
        core::logWarning("career: " + std::to_string(before - d.stock.size()) +
                         " dealer cars dropped (cars this install does not have)");
    }
    for (Event& e : state_.events) {
        if (e.model != 0 && unknown(e.model)) e.model = 0;
    }
}

void Career::restock() {
    // "The car dealer".
    Dealer& d = state_.dealer;
    d.stock.clear();
    bool raised = false;
    for (int car = 1; car < int(data_->cars.size()); ++car) {
        if (!data_->cars[size_t(car)].dealer) continue;
        const int tier = data_->cars[size_t(car)].tier;
        if (3 * tier > state_.player.racesJudged) continue;
        if (tier > d.topTier) {
            d.topTier = tier;
            raised = true;
        }
        d.stock.push_back(makeStockCar(car));
        if (random_.next() & 1) d.stock.push_back(makeStockCar(car));
        if (random_.next() & 1) d.stock.push_back(makeStockCar(car));
    }
    if (d.stock.size() > size_t(kStockSlots)) d.stock.resize(size_t(kStockSlots));
    std::stable_sort(d.stock.begin(), d.stock.end(),
                     [](const StockCar& a, const StockCar& b) { return a.bhp > b.bhp; });
    for (size_t i = 0; i < d.stock.size(); ++i) d.stock[i].slot = int32_t(i);
    if (raised) messages_.push_back({CareerMessage::Kind::DealerStock, 487 + (random_.next() & 3), 0});
}

StockCar Career::makeStockCar(int car) {
    const CareerCar& c = data_->cars[size_t(car)];
    StockCar s;
    s.car = car;
    s.used = c.soldUsed ? 1 : 0;
    s.price = c.value + 100 * random_.below(5);
    if (!s.used && random_.below(100) > 50) s.used = 1;
    s.mileage = s.used ? random_.below(50000) + 5000 : random_.below(15);
    if (s.used && !c.soldUsed) s.price = int(float(int(float(s.price) * 0.8f)) - float(s.mileage) * 0.1f);
    s.condition = s.mileage > 20000 ? 1 : 0;
    s.drive = c.drive;
    if (s.used && random_.below(100) > 60) {
        s.condition = 2;
        s.damagePattern = random_.below(3) + 1;
        s.price = int(float(s.price) * 0.9f);
    }
    if (!data_->palette.empty()) {
        s.base = data_->palette[size_t(random_.below(int(data_->palette.size())))];
        s.metallic = s.pearl = s.base;
    }
    const std::array<int8_t, kSlots> stock{-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
    s.bhp = int(data_->power(car, stock, 1.0f));
    return s;
}

// ---------------------------------------------------------------- time

void Career::advanceDay() {
    // "Time": each day that passes.
    Clock& clock = state_.clock;
    ++clock.dayCount;
    for (Event& e : state_.events) {
        if (e.used && e.date == clock.today) {
            e.closed = 1;
            e.used = 0;
            break;
        }
    }
    const int month = clock.today.month;
    clock.today = addDays(clock.today, 1);
    clock.monthCopy = clock.today.month;
    if (clock.today.month != month) restock();
    dailyMateCheck();
    topUp();
}

void Career::travelTo(int slot) {
    // "Time": the clock walks day by day to the event's date.
    const Date date = state_.events[size_t(slot)].date;
    for (int guard = 0; state_.clock.today.before(date) && guard < 10000; ++guard) advanceDay();
}

void Career::dailyMateCheck() {
    // "Crew mates".
    for (int i = 0; i < kMates; ++i) {
        MateState& m = state_.mates[size_t(i)];
        if (m.joined) {
            ++m.daysSinceRace;
            continue;
        }
        if (state_.player.mateCount >= kMates) continue;
        if (m.joinCrew < 0 || m.joinCrew >= kCrews) continue;
        if (state_.crews[size_t(m.joinCrew)].respect <= data_->mates[size_t(i)].joinThreshold) continue;
        if (++m.joinCounter > 5 * i + 30) {
            messages_.push_back({CareerMessage::Kind::JoinOffer, 315, i});
            for (MateState& other : state_.mates) other.joinCounter = 0;
        }
    }
}

void Career::topUp() {
    // "Keeping the list full". The game tries without end; the port stops
    // after many failures (none seen with the shipped files).
    constexpr int kMostTries = 100000;
    int tries = 0;
    for (; openEventCount() < kOpenEvents && tries < kMostTries; ++tries) {
        Date latest{0, 0};
        for (const Event& e : state_.events) {
            if (e.used && latest.before(e.date)) latest = e.date;
        }
        tryAddEvent(addDays(latest, (random_.next() & 3) + 1), false);
    }
    if (tries == kMostTries) core::logWarning("career: the event list could not be filled");
}

bool Career::openCalendar() {
    // "The calendar's own events".
    if (!state_.garage.empty()) {
        const auto enterable = [&] {
            int n = 0;
            for (const Event& e : state_.events) {
                if (!e.open() || e.type == int32_t(EventType::ShowOff)) continue;
                const Entry x = entry(e);
                n += x.allowed && (x.reason == 4 || x.reason == 6) ? 1 : 0;
            }
            return n;
        };
        int collisions = 0;
        for (int tries = 0; enterable() < kCalendarEvents && tries <= 101; ++tries) {
            Date d;
            for (;;) {
                d = addDays(addDays(state_.clock.today, 2), random_.below(20));
                if (collisions > 100 || !eventOn(d)) break;
                ++collisions;  // over 100 in a visit: the date is no longer checked here
            }
            tryAddEvent(d, true);
        }
    }
    // "The end of the career".
    if (!state_.player.completed && progress() >= 1.0f) {
        state_.player.completed = 1;
        for (auto& car : state_.player.partUnlocks) car.fill(3);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- events

int Career::openEventCount() const {
    int n = 0;
    for (const Event& e : state_.events) n += e.open() ? 1 : 0;
    return n;
}

const Event* Career::eventOn(Date date) const {
    for (const Event& e : state_.events) {
        if (e.used && e.date == date) return &e;
    }
    return nullptr;
}

bool Career::addToList(const Event& event) {
    // The first free slot takes the whole new record (the game copies a
    // record made from zeros).
    for (Event& slot : state_.events) {
        if (slot.used) continue;
        slot = event;
        slot.raw.fill(0);
        slot.used = 1;
        return true;
    }
    return false;
}

int Career::countCars(int crew, const Event& e, int country, int make, int model) const {
    // A zero criterion passes (the game answers 100).
    if (country == 0 && make == 0 && model == 0) return 100;
    int n = 0;
    for (const CrewCar& c : crewCars(crew)) {
        const CareerCar& info = data_->cars[size_t(c.car)];
        if (!classFits(c.carClass, e.carClass)) continue;
        if (country && info.country != country) continue;
        if (make && info.make != make) continue;
        if (model && c.car != model) continue;
        ++n;
    }
    return n;
}

int Career::countProto(int crew, int carClass) const {
    int n = 0;
    for (const CrewCar& c : crewCars(crew)) n += c.prototypeParts > 3 && classFits(c.carClass, carClass) ? 1 : 0;
    return n;
}

int Career::countOfClass(int crew, int carClass) const {
    int n = 0;
    for (const CrewCar& c : crewCars(crew)) n += classFits(c.carClass, carClass) ? 1 : 0;
    return n;
}

Entry Career::entry(const Event& e) const {
    // "Entering".
    const CrewState& host = state_.crews[size_t(e.host)];
    const int mates = state_.player.mateCount;
    const bool showOff = e.type == int32_t(EventType::ShowOff);
    if (e.closed) return {false, 5};
    if (state_.garage.empty() && showOff) return {false, 2};
    const bool anyCrew = e.pinkSlip && data_->options.pinkSlipsAnyCrew;
    if (!host.rights[0] && !anyCrew && !e.crewChallenge && !(showOff && e.host <= 4)) return {false, 3};
    if (e.race.driversPerCrew > mates) return {true, 7};
    if (state_.player.money < feeOf(e)) return {true, 4};
    if (!host.rights[1] && !anyCrew && !e.crewChallenge) return {true, host.rights[0] && !showOff ? 0 : 6};
    const int drivers = e.race.driversPerCrew;
    // (A hosted pink slip's criterion is the rival's car's: career-options.md.)
    if (!e.pinkSlip && (countCars(0, e, e.country, 0, 0) < drivers || countCars(0, e, 0, e.make, 0) < drivers ||
                        countCars(0, e, 0, 0, e.model) < drivers))
        return {true, 1};
    // Open: the game's tests on prototype cars and on cars of the class run
    // hidden code; the port takes a failure as reason 1.
    if (e.prototype && countProto(0, e.carClass) < drivers) return {true, 1};
    if (countOfClass(0, e.carClass) < drivers) return {true, 1};
    return {true, 6};
}

int Career::pickClass(int crew) {
    // "Picking a class".
    const std::vector<CrewCar>& cars = crewCars(crew);
    if (cars.empty()) return random_.below(7);
    if (state_.player.introPending) return random_.unit() <= 0.25f ? 6 : 7;
    std::array<bool, 9> has{};
    for (const CrewCar& c : cars) has[size_t(c.carClass)] = true;
    int carClass = 7;
    for (int round = 0; round < 100; ++round) {
        do {
            carClass = random_.below(9);
        } while (!has[size_t(carClass)]);
        if (carClass >= 1 && carClass <= 7 && random_.below(5) == 1) --carClass;
        if (carClass <= data_->classLimits[size_t(crew)]) break;
    }
    return carClass;
}

bool Career::comesTo(int crew, const Event& e) {
    // "Coming to an event".
    if (crew == 0) return false;
    if (crew == 3 && e.type == int32_t(EventType::ShowOff)) return true;
    if (countCars(crew, e, e.country, 0, 0) == 0 || countCars(crew, e, 0, e.make, 0) == 0 ||
        countCars(crew, e, 0, 0, e.model) == 0 || countOfClass(crew, e.carClass) == 0)
        return false;
    if (e.prototype && countProto(crew, e.carClass) == 0) return false;
    const bool attends = data_->crews[size_t(crew)].file.attends[size_t(e.host)];
    if (e.partsPrizeOn) return attends;
    return attends && random_.unit() > 0.25f;
}

void Career::fillRace(Event& e) {
    // "The race of an event".
    const CrewData& host = data_->crews[size_t(e.host)];
    EventRace& q = e.race;
    q.used = 1;
    q.unknown1 = 0;
    q.partsPrize = 0;
    q.type = e.type;
    const auto pickRoute = [&](const std::vector<RouteRef>& routes) -> RouteRef {
        if (routes.empty()) return {};
        q.routeIndex = random_.below(int(routes.size()));
        q.routeId = routes[size_t(q.routeIndex)].id;
        return routes[size_t(q.routeIndex)];
    };
    switch (EventType(e.type)) {
        case EventType::CrewChallenge: {
            q.driversPerCrew = 1;
            q.maxCrews = 1;
            q.laps = 1;
            const auto& ch = host.challenges[size_t(std::min<int>(e.challenge, assets::kCrewChallenges - 1))];
            if (ch.type == assets::CrewChallengeFile::Type::Cruise) {
                q.laps = 127;
                if (!host.cruises.empty()) q.routeId = host.cruises[0].id;
                q.km = 1.0f;
            } else if (ch.type != assets::CrewChallengeFile::Type::Unknown && ch.circuit >= 0 &&
                       ch.circuit < int(host.circuits.size())) {
                q.routeIndex = ch.circuit;
                q.routeId = host.circuits[size_t(ch.circuit)].id;
                q.km = host.circuits[size_t(ch.circuit)].km;
            }
            break;
        }
        case EventType::ShowOff:
            q.driversPerCrew = 1;
            q.maxCrews = 1;
            q.laps = 127;
            pickRoute(host.cruises);
            q.km = 1.0f;
            break;
        case EventType::PointToPoint:
            q.driversPerCrew = uint8_t(e.pinkSlip || e.hostChallenge ? 1 : random_.below(3) + 1);
            q.maxCrews = 6;
            q.laps = 1;
            q.km = pickRoute(host.p2p).km;
            break;
        case EventType::Circuit: {
            q.driversPerCrew =
                uint8_t(e.pinkSlip || e.hostChallenge || state_.player.introPending ? 1 : random_.below(3) + 1);
            q.maxCrews = 6;
            const RouteRef r = pickRoute(host.circuits);
            float length = float(16 - e.carClass);
            if (e.prototype) length = (random_.next() & 1) ? 15.0f : 10.0f;
            const int laps = r.km > 0 ? int(std::nearbyint(length / r.km)) : 2;
            q.laps = uint8_t(std::max(laps, 2));
            q.km = float(q.laps) * r.km;
            break;
        }
        case EventType::Sprint:
            q.driversPerCrew = 1;
            q.maxCrews = 4;
            q.laps = 1;
            q.km = pickRoute(host.sprints).km;
            break;
    }
    // Drivers per crew.
    if (q.driversPerCrew >= 4) q.driversPerCrew = 3;
    if (q.driversPerCrew > state_.player.mateCount && random_.unit() < 0.5f)
        q.driversPerCrew = uint8_t(state_.player.mateCount);
    if (random_.unit() < 0.25f) q.driversPerCrew = 1;
    q.teamRace = q.driversPerCrew > 1 ? 1 : 0;
    // Crews racing.
    q.crews.fill(0);
    q.crewCount = q.cars = 0;
    for (int i = 0; i < 1000; ++i) {
        const int k = random_.below(kCrews);
        if (!e.attending[size_t(k)] || q.crews[size_t(k)]) continue;
        if (q.cars >= 6 || q.crewCount >= q.maxCrews) break;
        q.crews[size_t(k)] = 1;
        ++q.crewCount;
        q.cars = uint8_t(q.cars + q.driversPerCrew);
    }
    // Prizes.
    const std::array<int, 3>& money = host.file.prizes;
    switch (q.crewCount) {
        case 2:
        case 3:
            q.prizes = {money[0], 0, 0};
            break;
        case 4:
            q.prizes = {money[0], money[2], 0};
            break;
        case 5:
        case 6:
            q.prizes = {money[0], money[1], money[2]};
            break;
        default:
            break;
    }
    if (e.pinkSlip || e.crewChallenge) q.prizes = {0, 0, 0};
    const float factor = data_->classPrizeFactors[size_t(std::clamp<int>(e.carClass, 0, 8))];
    for (int32_t& p : q.prizes) {
        p = int32_t(float(p) * factor);
        if (e.partsPrizeOn) p *= 2;
        if (e.prototype) p *= 3;
    }
    e.purse += q.prizes[0] + q.prizes[1] + q.prizes[2];
    ++e.racesMade;
}

void Career::setConditions(Event& e) {
    // "Time of day and weather".
    if (e.pinkSlip) {
        e.timeOfDay = 3 + (random_.next() & 1);
        e.weather = random_.below(5) == 2 ? 2 : 1;
    } else if (e.type == int32_t(EventType::ShowOff) || e.type == int32_t(EventType::CrewChallenge)) {
        e.weather = 1;
        e.timeOfDay = random_.below(3) + 1;
    } else {
        e.weather = (random_.next() & 1) ? 1 : 2;
        e.timeOfDay = (random_.next() & 3) + 1;
    }
}

bool Career::tryAddEvent(Date date, bool fromCalendar) {
    // "Making an event", step by step.
    if (eventOn(date)) return false;
    Event e;
    e.date = date;
    const int host = (random_.next() & 7) + 1;
    e.host = e.location = uint8_t(host);
    const CrewData& hc = data_->crews[size_t(host)];
    const int judged = state_.player.racesJudged;

    // Parts prize: a garage car with a category unlocked for parts
    // (pickPartsPrizeCar), then one of its categories.
    if (!state_.garage.empty() && (random_.next() & 7) == 1) {
        int parts = 0;
        for (const Event& o : state_.events) parts += o.open() && o.partsPrizeOn ? 1 : 0;
        const CarRecord* picked = nullptr;
        if ((judged > 12 && parts <= 5) || (judged > 5 && judged <= 12 && parts <= 3)) {
            picked = pickPartsPrizeCar();
        }
        if (picked) {
            const CarRecord& car = *picked;
            const int index = recordCar(car, *data_);
            const auto& catalogue = data_->parts->catalogue;
            int category = random_.below(kSlots);
            bool found = false;
            for (int tries = 0; tries < 51; ++tries) {
                if (!catalogue.parts[size_t(category)].empty() &&
                    state_.player.partUnlocks[size_t(index)][size_t(category)] == 2) {
                    found = true;
                    break;
                }
                category = random_.below(kSlots);
            }
            if (found) {
                e.partsPrizeOn = 1;
                e.prizeCategory = category;
                e.prizePart = random_.below(int(catalogue.parts[size_t(category)].size()));
                e.carClass = data_->classOf(car.bhp);
            }
        }
    }
    // Prototype.
    if (!e.partsPrizeOn && countProto(host, 8) != 0 && random_.unit() > 0.8f) e.prototype = 1;
    // Type: three draws, the later hit wins.
    e.type = int32_t(EventType::Circuit);
    if (random_.unit() < hc.file.probP2P) e.type = int32_t(EventType::PointToPoint);
    if (random_.unit() < hc.file.probCruising && !e.partsPrizeOn && !e.prototype) e.type = int32_t(EventType::ShowOff);
    if (random_.unit() < hc.file.probSprint) e.type = int32_t(EventType::Sprint);
    // Class.
    if (e.type == int32_t(EventType::ShowOff)) {
        e.partsPrizeOn = 0;
        e.carClass = 8;
    } else if (!e.partsPrizeOn) {
        const int d = random_.next();
        e.carClass = pickClass((d & 3) == 0 || host >= 4 ? host : 0);
    }
    // Attendance.
    int coming = 0;
    for (int c = 0; c < kCrews; ++c) {
        e.attending[size_t(c)] = comesTo(c, e) ? 1 : 0;
        coming += e.attending[size_t(c)];
    }
    e.attending[size_t(host)] = 1;
    if (coming < 3) return false;
    // Fee.
    e.fee = hc.file.entranceFee;
    if (e.partsPrizeOn) e.fee *= 2;
    if (e.prototype) e.fee *= 3;
    if (e.type == int32_t(EventType::ShowOff)) e.fee = 0;
    // Criteria. Open: the class the game takes with a country criterion; the
    // port, the first such car's.
    if (e.type != int32_t(EventType::ShowOff) && !e.prototype && !e.partsPrizeOn) {
        const std::vector<CrewCar>& cars = crewCars(host);
        if (!cars.empty()) {
            int carClass = 0;
            bool criterion = false;
            if (random_.unit() < hc.file.probTerritory) {
                criterion = true;
                e.country = data_->cars[size_t(cars[size_t(random_.below(int(cars.size())))].car)].country;
                carClass = -1;
                for (const CrewCar& c : cars) {
                    if (data_->cars[size_t(c.car)].country == e.country) {
                        carClass = c.carClass;
                        break;
                    }
                }
            } else if (random_.unit() < hc.file.probMake) {
                criterion = true;
                e.make = data_->cars[size_t(cars[size_t(random_.below(int(cars.size())))].car)].make;
                carClass = -1;
                for (const CrewCar& c : cars) {
                    if (data_->cars[size_t(c.car)].make == e.make) {
                        carClass = c.carClass;
                        break;
                    }
                }
            }
            if (criterion) e.carClass = carClass;
            if (e.carClass == -1) {
                e.carClass = 7;
                e.country = e.make = 0;
            }
        }
    }
    fillRace(e);
    if (e.partsPrizeOn) e.race.partsPrize = 1;
    e.currentRace = 0;
    setConditions(e);

    // Accept or drop.
    if (state_.garage.empty()) return addToList(e);
    if (e.type == int32_t(EventType::ShowOff)) {
        int shows = 0;
        for (const Event& o : state_.events) shows += o.open() && o.type == int32_t(EventType::ShowOff) ? 1 : 0;
        if (shows > 1) return false;
    }
    const Entry x = entry(e);
    if (!x.allowed) {
        int blocked = 0;
        for (const Event& o : state_.events) blocked += o.open() && !entry(o).allowed ? 1 : 0;
        if (!(judged >= 6 && !fromCalendar && blocked < 1)) return false;
    }
    const bool limitedReason = x.reason == 0 || x.reason == 1 || x.reason == 7;
    int limited = 0;
    if (!fromCalendar && judged >= 4) {
        for (const Event& o : state_.events) {
            if (!o.open()) continue;
            const Entry ox = entry(o);
            limited += ox.allowed && (ox.reason == 0 || ox.reason == 1 || ox.reason == 7) ? 1 : 0;
        }
    }
    if (state_.player.introPending || (!fromCalendar && judged >= 4 && limited < 2) || !limitedReason)
        return addToList(e);
    return false;
}

// ---------------------------------------------------------------- the phone's events

Date Career::nextFreeDay() const {
    Date d = state_.clock.today;
    do {
        d = addDays(d, 1);
    } while (eventOn(d));
    return d;
}

int Career::addSpecialEvent(Special kind, int host, Date date, int challenge) {
    // docs/formats/career.md, "Events the phone books".
    if (eventOn(date) || host < 1 || host >= kCrews) return -1;
    Event e;
    e.date = date;
    e.host = e.location = uint8_t(host);
    e.attending[0] = e.attending[size_t(host)] = 1;
    const CrewData& hc = data_->crews[size_t(host)];
    if (kind == Special::CrewChallenge) {
        e.crewChallenge = 1;
        e.type = int32_t(EventType::CrewChallenge);
        e.challenge = uint8_t(std::clamp(challenge, 0, assets::kCrewChallenges - 1));
        e.model = hc.challengeCar[e.challenge];
        e.carClass = 8;
    } else {
        if (kind == Special::HostChallenge) {
            e.hostChallenge = 1;
            state_.crews[size_t(host)].hostOffered = 1;
        } else {
            e.pinkSlip = 1;
        }
        // The class of the player's garage's highest bhp, as the intro's
        // (not the host's).
        float best = 0;
        for (const CarRecord& r : state_.garage) best = std::max(best, r.bhp);
        e.carClass = data_->classOf(best);
        e.type = int32_t(EventType::Circuit);
        if (random_.unit() < hc.file.probP2P) e.type = int32_t(EventType::PointToPoint);
        if (random_.unit() < hc.file.probSprint) e.type = int32_t(EventType::Sprint);
    }
    fillRace(e);
    if (kind == Special::CrewChallenge) {
        const int won = state_.crews[size_t(host)].challengeWon[e.challenge];
        e.race.prizes = {won ? 0 : hc.challenges[e.challenge].reward, 0, 0};
    }
    e.currentRace = 0;
    setConditions(e);
    for (int slot = 0; slot < kEvents; ++slot) {
        if (state_.events[size_t(slot)].used) continue;
        addToList(e);
        return slot;
    }
    return -1;
}

// ---------------------------------------------------------------- the garage

void Career::openGarage() {
    if (!state_.player.introPending) return;
    state_.introDone = 1;
    state_.player.introPending = 0;
    state_.garage.clear();
    garageChanged();
    sampleHistory();
}

void Career::viewStock(int stock) {
    const Dealer& d = state_.dealer;
    viewedStock_ = stock;
    viewedDamage_ = {};
    if (stock < 0 || stock >= int(d.stock.size())) return;
    viewedDamage_ = poorCarDamage(d.stock[size_t(stock)].damagePattern, random_);
}

Career::Deal Career::buyCar(int stock) {
    // docs/formats/career.md, "The car dealer": at its price; the garage
    // holds 55; a Poor car with the damage drawn as it was viewed.
    Dealer& d = state_.dealer;
    if (stock < 0 || stock >= int(d.stock.size())) return Deal::NoMoney;
    const StockCar s = d.stock[size_t(stock)];
    const int cost = price(s.price);
    if (state_.player.money < cost) return Deal::NoMoney;
    if (state_.garage.size() >= size_t(kGarageSize)) return Deal::GarageFull;
    CarRecord r = newCarRecord(*data_, s.car);
    r.base = r.metallic = r.pearl = s.base;
    computePower(r, *data_);
    if (stock == viewedStock_) addRaceDamage(r, viewedDamage_);
    r.invested += float(cost);
    state_.player.carSpending += cost;
    addMoney(-cost);
    state_.garage.push_back(r);
    d.stock.erase(d.stock.begin() + stock);
    viewedStock_ = -1;
    for (size_t i = 0; i < d.stock.size(); ++i) d.stock[i].slot = int32_t(i);
    garageChanged();
    return Deal::Done;
}

void Career::sellCar(int index) {
    if (index < 0 || index >= int(state_.garage.size())) return;
    const CarRecord& car = state_.garage[size_t(index)];
    addMoney(sellValue(car, *data_, repairCost(car, *data_, bodyDamage(car))));
    state_.garage.erase(state_.garage.begin() + index);
    garageChanged();
}

Career::Deal Career::repairCar(int index) {
    if (index < 0 || index >= int(state_.garage.size())) return Deal::NoMoney;
    CarRecord& car = state_.garage[size_t(index)];
    const float cost = repairCost(car, *data_, bodyDamage(car));
    if (cost > float(state_.player.money)) return Deal::NoMoney;
    car.invested += cost;
    state_.player.carSpending = int(float(state_.player.carSpending) + cost);
    addMoney(-int(cost));
    game::career::repairCar(car);
    garageChanged();
    return Deal::Done;
}

// ---------------------------------------------------------------- the hub

int Career::hubOpened() {
    PlayerState& p = state_.player;
    // The bail-out.
    if (state_.garage.empty()) {
        // (A mod's lower start: no more than a new career has.)
        const int enough = std::min(30000, data_->options.startingMoney);
        if (p.money >= enough) return 0;
        p.money = enough;
        return 1955 + (random_.next() & 3);
    }
    // The free repair: a car fit to race, or one the player can afford to
    // repair, and nothing happens.
    for (const CarRecord& car : state_.garage) {
        const bool ready = bodyDamage(car) == 0.0f && car.tyreWear <= 0.1f && car.brakeWear <= 0.1f &&
                           (car.parts[size_t(assets::PartCategory::Nitro)] == -1 || car.nitroTank == 15.0f);
        if (ready) return 0;
        if (float(p.money) > repairCost(car, *data_, bodyDamage(car))) return 0;
    }
    const int line = 1960 + (random_.next() & 3);
    for (CarRecord& car : state_.garage) game::career::repairCar(car);
    return line;
}

// ---------------------------------------------------------------- the end

float Career::progress() const {
    // "The end of the career".
    float s = 0;
    bool complete = true;
    for (int c = 1; c < kCrews; ++c) {
        const CrewState& crew = state_.crews[size_t(c)];
        s += float(std::min(crew.respect, 1000));
        for (int32_t won : crew.challengeWon) {
            s += won ? 40.0f : 0.0f;
            complete &= won != 0;
        }
        complete &= crew.respect >= 1000;
    }
    if (complete) return 1.0f;
    return std::min(std::clamp(s / 8960.0f, 0.0f, 1.0f), 0.99f);
}

std::string Career::crewLogo(int crew) const {
    // The player's: the logo chosen (ui_chooselogo_01..18, then 20 for the
    // 19th; docs/formats/career.md, "The screens"); a crew's: its flyer's Logo.
    if (crew == 0) {
        const int logo = playerCrew_.logo;
        if (logo < 0 || logo > 18) return {};
        char name[24];
        std::snprintf(name, sizeof name, "ui_chooselogo_%02d", logo == 18 ? 20 : logo + 1);
        return name;
    }
    return crew > 0 && crew < kCrews ? data_->crewLogos[size_t(crew)] : std::string();
}

} // namespace game::career
