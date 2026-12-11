// The LAN session over the in-memory network: players met and known, the
// host's set-up, stages, the launch count, the roster as each machine sees
// it, late joiners and leavers.

#include "net/lan/lan_session.h"
#include "net/lan/lan_packets.h"
#include "net/lan/lan_transport.h"
#include "test_network.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

namespace L = net::lan;
using L::LanSession;
using L::LanTransport;
using L::SessionEvent;
using test::Network;

struct Machine {
    Network::Endpoint search, game;
    std::unique_ptr<LanTransport> lan;
    std::unique_ptr<LanSession> session;
    std::vector<SessionEvent> events;

    Machine(Network& n, uint32_t ip, uint32_t seed) {
        for (auto* e : {&search, &game}) e->network = &n;
        search.self = {ip, L::kSearchPort};
        game.self = {ip, L::kGamePort};
        n.endpoints[{ip, L::kSearchPort}] = &search;
        n.endpoints[{ip, L::kGamePort}] = &game;
        auto random = [seed]() mutable { return seed = seed * 1103515245u + 12345u; };
        LanTransport::Hooks hooks;
        hooks.localAddressToward = [ip](uint32_t) { return ip; };
        hooks.random = random;
        lan = std::make_unique<LanTransport>(search, game, hooks);
        session = std::make_unique<LanSession>(*lan, LanSession::Hooks{random});
    }
    void tick(float seconds) {
        session->update(seconds);
        for (auto& e : session->takeEvents()) events.push_back(e);
    }
    int count(SessionEvent::Kind k) const {
        return int(std::count_if(events.begin(), events.end(), [k](const SessionEvent& e) { return e.kind == k; }));
    }
    const L::SessionPlayer* named(const std::string& name) const {
        for (const auto& p : session->players()) {
            if (p.name == name) return &p;
        }
        return nullptr;
    }
    bool allKnown() const {
        return std::all_of(session->players().begin(), session->players().end(),
                           [](const L::SessionPlayer& p) { return p.known; });
    }
};

void run(std::vector<Machine*> ms, float seconds, float step = 0.1f) {
    for (float t = 0; t < seconds; t += step) {
        for (Machine* m : ms) m->tick(step);
    }
}

L::LocalPlayer local(const std::string& name, const std::string& carId) {
    L::LocalPlayer p;
    p.name = name;
    p.car.carId = carId;
    return p;
}

L::FoundGame searchAndFind(Machine& m, std::vector<Machine*> all) {
    m.lan->startSearch();
    run(all, 1.5f);
    return m.lan->games().empty() ? L::FoundGame{} : m.lan->games().front();
}

constexpr uint32_t kA = 0x0a000001, kB = 0x0a000002, kC = 0x0a000003, kD = 0x0a000004;

const SessionEvent* lastOf(const Machine& m, SessionEvent::Kind k) {
    for (auto it = m.events.rbegin(); it != m.events.rend(); ++it) {
        if (it->kind == k) return &*it;
    }
    return nullptr;
}

L::CarState at(float distance) {
    L::CarState s;
    s.raceDistance = distance;
    return s;
}

bool near(float a, float b, float within = 1e-3f) {
    return std::fabs(a - b) <= within;
}

// --- A remote car's arithmetic ---
void remoteCarTests() {
    L::CarState s;
    s.velocity = {1, 0, 0};
    auto e = L::extrapolate(s, 0.5f);
    check(near(e.position[0], 0.5f) && near(e.position[2], 0), "remote car: moved on by its velocity");
    const float h = std::sqrt(0.5f);
    s.orientation = {0, h, 0, h};  // a quarter turn about y: the car's x is the world's -z
    e = L::extrapolate(s, 0.5f);
    check(near(e.position[0], 0) && near(e.position[2], -0.5f), "remote car: the velocity is in the car's frame");
    L::CarState spin;
    spin.angularVelocity = {0, 1, 0};
    e = L::extrapolate(spin, 0.1f);
    check(near(e.orientation[1], 0.05f, 2e-3f) && near(e.orientation[3], 1.0f, 2e-3f),
          "remote car: turned by its spin");

    L::RemoteCar r;
    L::CarState still;
    still.position = {5, 0, 5};
    check(r.receive(1.0f, still) && r.takeJump() && !r.takeJump(), "remote car: the first state jumps there");
    check(!r.receive(1.0f, still) && !r.receive(0.9f, still), "remote car: an older state dropped");
    L::CarState moving = still;
    moving.velocity = {10, 0, 0};
    r.step(0.5f);  // half a second ahead of the sender
    r.receive(1.1f, moving);
    check(near(r.target().position[0], 5 + 10 * 0.1f * 0.96f),
          "remote car: moved on by the lag, at most 0.1 s, x 0.96");
    L::CarState back = moving;
    back.putBack = true;
    check(r.receive(1.2f, back) && r.takeJump(), "remote car: put back on the track jumps");

    L::BodyMotion body;
    L::CarState target;
    target.position = {10, 1, 40};
    target.velocity = {1, 0, 0};
    const auto b = L::blendTowards(body, target);
    check(near(b.position[0], 0.7f) && near(b.position[1], 0.21f) && near(b.position[2], 40) &&
              near(b.velocity[0], 0.07f),
          "remote car: blended 7 % (height 21 %), a jump past 30 m");
}

// --- A race: loading, the start clock, states, places, the leader, finishes, the end ---
void raceTests() {
    Network n;
    Machine a(n, kA, 5), b(n, kB, 6), c(n, kC, 7);
    std::vector<Machine*> abc = {&a, &b, &c};
    a.session->host(u"Race night", {local("Ann", "NISSAN_350Z")});
    b.session->join(searchAndFind(b, abc), {local("Bo", "SUBARU_IMPREZA"), local("Bea", "HONDA_S2000")});
    run(abc, 1.0f);
    c.session->join(searchAndFind(c, abc), {local("Cy", "MAZDA_RX8")});
    run(abc, 3.0f);
    const uint32_t bId = a.named("Bo")->machine;

    a.session->setStage(L::stage::kCarChoice);
    run(abc, 0.5f);
    for (Machine* m : abc) {
        for (uint32_t i = 0; i < m->session->players().size(); ++i) {
            if (m->session->player(LanTransport::kThisMachine, i)) m->session->setReady(i, true);
        }
    }
    run(abc, 1.0f);
    check(
        a.session->stage() == L::stage::kLoading && c.session->stage() == L::stage::kLoading && !c.session->watchOnly(),
        "race: every player ready, launched");

    b.session->raceBegins();
    c.session->raceBegins();
    run(abc, 1.0f);
    check(b.session->stage() == L::stage::kLoaded && a.session->stage() == L::stage::kLoading,
          "race: loaded clients wait for the host");
    a.session->raceBegins();
    float clientBehind = 0;
    bool sawClock = false;
    for (int i = 0; i < 20; ++i) {
        run(abc, 0.1f);
        if (a.session->stage() == L::stage::kStartClock && b.session->stage() == L::stage::kStartClock) {
            sawClock = true;
            clientBehind = std::max(clientBehind, std::fabs(a.session->startClock() - b.session->startClock()));
        }
    }
    check(sawClock && clientBehind < 0.25f, "race: every machine loaded, the start clock kept with the host's");
    run(abc, 2.0f);
    check(a.session->stage() == L::stage::kRace && b.session->stage() == L::stage::kRace &&
              c.session->stage() == L::stage::kRace,
          "race: 3 s later, racing everywhere");

    // States: positions and distances. Bo leads, then Bea, Ann, Cy.
    auto drive = [&](float ann, float bo, float bea, float cy) {
        a.session->setCarState(0, at(ann));
        L::CarState boState = at(bo);
        boState.position = {1, 2, 3};
        b.session->setCarState(0, boState);
        b.session->setCarState(1, at(bea));
        c.session->setCarState(0, at(cy));
    };
    drive(100, 300, 200, 50);
    run(abc, 1.5f);
    const L::RemoteCar* boOnA = a.session->remoteCar(bId, 0);
    check(boOnA && boOnA->has() && near(boOnA->target().position[0], 1, 0.01f) &&
              a.named("Bo")->values.raceDistance == 300,
          "race: another machine's car state arrives (0x14)");
    check(b.named("Bo")->values.place == 1 && b.named("Bea")->values.place == 2 && c.named("Cy")->values.place == 4 &&
              a.named("Ann")->values.place == 3,
          "race: the host's places reach each player's machine (0x17)");
    std::vector<std::string> order;
    for (const auto* p : c.session->order()) order.push_back(p->name);
    check(order == std::vector<std::string>{"Bo", "Bea", "Ann", "Cy"}, "race: every machine sorts the places");

    // A new leader after 10 s: everyone told.
    run(abc, 9.0f);
    drive(500, 300, 200, 50);
    run(abc, 1.5f);
    const auto* leader = lastOf(b, SessionEvent::Kind::Leader);
    check(leader && leader->value == 1 && leader->machine == LanTransport::kHost && leader->index == 0 &&
              lastOf(a, SessionEvent::Kind::Leader),
          "race: a new leader past 10 s, told everyone (0x18)");

    // Ann finishes, then Bo; the race ends 63 s after the first finish.
    a.session->finish(0, 95.5f, 30.25f);
    run(abc, 0.5f);
    const auto* fin = lastOf(c, SessionEvent::Kind::Finished);
    check(fin && fin->value == 1 && c.named("Ann")->values.finished && near(c.named("Ann")->values.raceTime, 95.5f) &&
              c.session->countdownRunning(),
          "race: a finish reaches everyone, the race-ends count starts");
    b.session->finish(0, 99.0f, 31.0f);
    run(abc, 4.0f);
    const auto* ends = lastOf(b, SessionEvent::Kind::RaceEndsIn);
    check(ends && ends->value == 60, "race: \"Race ends in 60 seconds\"");
    run(abc, 60.0f);
    check(a.session->stage() == L::stage::kLobby && b.session->stage() == L::stage::kLobby &&
              c.session->stage() == L::stage::kLobby,
          "race: 63 s after the first finish, back to the lobby");
    bool pointsEverywhere = true;
    for (Machine* m : abc) {
        pointsEverywhere = pointsEverywhere && m->named("Ann")->values.points == 10 &&
                           m->named("Bo")->values.points == 6 && m->named("Bea")->values.points == 0 &&
                           m->named("Cy")->values.races == 1 && m->named("Ann")->values.races == 1;
    }
    check(pointsEverywhere, "race: points by place for the finishers, a race for every racer, on every machine");

    // A second race where everyone finishes: back 10 s after.
    a.session->setStage(L::stage::kCarChoice);
    run(abc, 0.5f);
    for (Machine* m : abc) {
        for (uint32_t i = 0; i < 2; ++i) {
            if (m->session->player(LanTransport::kThisMachine, i)) m->session->setReady(i, true);
        }
    }
    run(abc, 1.0f);
    for (Machine* m : abc) m->session->raceBegins();
    run(abc, 4.0f);
    check(a.session->stage() == L::stage::kRace, "race: the second race under way");
    c.session->leave();
    run({&a, &b}, 0.5f);
    check(a.named("Cy") && a.named("Cy")->values.gone, "race: a leaver stays in the race, gone");
    a.session->finish(0, 50, 25);
    b.session->finish(0, 51, 25);
    b.session->finish(1, 52, 25);
    run({&a, &b}, 9.0f);
    check(a.session->stage() == L::stage::kRace, "race: everyone done, still 10 s of results");
    run({&a, &b}, 2.0f);
    check(a.session->stage() == L::stage::kLobby && b.session->stage() == L::stage::kLobby && !a.named("Cy") &&
              a.named("Ann")->values.points == 20 && b.named("Bea")->values.points == 4,
          "race: everyone finished or gone, back to the lobby; the gone dropped");
}

// --- An online career game's rules ---
void careerTests() {
    // A team race of two: A's Ann and a crew mate, B's Bo and one.
    {
        Network n;
        Machine a(n, kA, 8), b(n, kB, 9);
        std::vector<Machine*> ab = {&a, &b};
        const L::CareerRules team{true, 2, false};
        a.session->setCareer(team);
        b.session->setCareer(team);
        a.session->host(u"Crews", {local("Ann", "NISSAN_350Z"), local(":CPU1", "MAZDA_RX8")}, 6);
        b.session->join(searchAndFind(b, ab), {local("Bo", "SUBARU_IMPREZA"), local(":CPU1", "HONDA_S2000")});
        run(ab, 3.0f);
        a.session->setStage(L::stage::kCarChoice);
        run(ab, 0.5f);
        for (Machine* m : ab) {
            for (uint32_t i = 0; i < 2; ++i) m->session->setReady(i, true);
        }
        run(ab, 1.0f);
        for (Machine* m : ab) m->session->raceBegins();
        run(ab, 5.0f);
        check(a.session->stage() == L::stage::kRace && a.session->players().size() == 4, "career team: racing, 4 cars");
        a.session->finish(0, 60.0f, 20.0f);
        run(ab, 0.5f);
        check(!a.session->countdownRunning() && !b.session->countdownRunning(),
              "career team: a first finisher alone does not start the race's end");
        b.session->finish(0, 61.0f, 20.0f);
        b.session->finish(1, 62.0f, 20.0f);
        run(ab, 0.5f);
        check(a.session->countdownRunning() && b.session->countdownRunning(),
              "career team: one machine's crew all home starts it");
        a.session->finish(1, 63.0f, 20.0f);
        run(ab, 0.5f);
        const L::SessionPlayer* boMate = a.session->player(a.named("Bo")->machine, 1);
        check(a.named("Bo")->values.points == 10 && boMate && boMate->values.points == 10 &&
                  b.named("Ann")->values.points == 6 && a.named("Ann")->values.points == 6,
              "career team: the crews' points 10 and 6 on each driver, by the last car home");
        run(ab, 12.0f);
        check(a.session->stage() == L::stage::kLobby && a.named("Ann")->values.points == 6,
              "career team: no points by place on top");
    }
    // A pink slip: no launch count; two players race.
    {
        Network n;
        Machine a(n, kA, 18), b(n, kB, 19);
        std::vector<Machine*> ab = {&a, &b};
        const L::CareerRules slip{true, 1, true};
        a.session->setCareer(slip);
        b.session->setCareer(slip);
        a.session->host(u"Slip", {local("Ann", "NISSAN_350Z")}, 2);
        run(ab, 0.5f);
        a.session->setStage(L::stage::kCarChoice);
        a.session->setReady(0, true);
        run(ab, 1.0f);
        check(!a.session->countdownRunning() && a.session->stage() == L::stage::kCarChoice,
              "pink slip: the host's ready starts no count, alone it does not launch");
        a.session->setStage(L::stage::kLobby);
        b.session->join(searchAndFind(b, ab), {local("Bo", "SUBARU_IMPREZA")});
        run(ab, 3.0f);
        a.session->setStage(L::stage::kCarChoice);
        run(ab, 0.5f);
        a.session->setReady(0, true);
        b.session->setReady(0, true);
        run(ab, 1.0f);
        check(a.session->stage() == L::stage::kLoading && !b.session->watchOnly(), "pink slip: both ready, launched");
    }
    // A Sprint: the first four ready race.
    {
        Network n;
        Machine a(n, kA, 28), b(n, kB, 29);
        std::vector<Machine*> ab = {&a, &b};
        const L::CareerRules solo{true, 1, false};
        a.session->setCareer(solo);
        b.session->setCareer(solo);
        a.session->host(u"Sprint", {local("Ann", "NISSAN_350Z"), local("Al", "MAZDA_RX8")});
        b.session->join(searchAndFind(b, ab),
                        {local("Bo", "SUBARU_IMPREZA"), local("Bea", "HONDA_S2000"), local("Bix", "HONDA_S2000")});
        run(ab, 3.0f);
        a.session->setStage(L::stage::kCarChoice);
        a.session->setCarGroup(1);  // Sprint
        run(ab, 0.5f);
        for (uint32_t i = 0; i < 2; ++i) a.session->setReady(i, true);
        for (uint32_t i = 0; i < 3; ++i) b.session->setReady(i, true);
        run(ab, 1.0f);
        int racing = 0;
        for (const auto& p : b.session->players()) racing += p.values.notRacing == 0 ? 1 : 0;
        check(a.session->stage() == L::stage::kLoading && racing == 4 && a.named("Bix")->values.notRacing,
              "career sprint: four of five race, the fifth ready left out");
    }
}

} // namespace

int main() {
    Network n;
    Machine a(n, kA, 11), b(n, kB, 22), c(n, kC, 33), d(n, kD, 44);
    std::vector<Machine*> abc = {&a, &b, &c};

    // --- Meeting: A hosts one player, B brings two, C one ---
    a.session->host(u"Garage night", {local("Ann", "NISSAN_350Z")});
    b.session->join(searchAndFind(b, abc), {local("Bo", "SUBARU_IMPREZA"), local("Bea", "HONDA_S2000")});
    run(abc, 1.0f);
    c.session->join(searchAndFind(c, abc), {local("Cy", "MAZDA_RX8")});
    run(abc, 3.0f);

    check(a.session->players().size() == 4 && b.session->players().size() == 4 && c.session->players().size() == 4,
          "meet: every machine has the four players");
    check(a.allKnown() && b.allKnown() && c.allKnown(), "meet: every player's info came (0x00 / 0x01)");
    const L::SessionPlayer* annOnB = b.named("Ann");
    const L::SessionPlayer* beaOnC = c.named("Bea");
    check(annOnB && annOnB->machine == LanTransport::kHost && annOnB->index == 0,
          "meet: the host's player is machine 0");
    check(beaOnC && beaOnC->index == 1 && beaOnC->machine == a.named("Bea")->machine,
          "meet: a client's second player, the host's id for its machine on every machine");
    check(b.named("Bo")->mine() && !b.named("Cy")->mine(), "meet: a machine's own players are its own");
    check(annOnB->car.carId == "NISSAN_350Z" && c.named("Bo")->car.carId == "SUBARU_IMPREZA",
          "meet: each machine's first car sent to a newcomer (0x02)");
    check(b.session->stage() == L::stage::kLobby && c.session->stage() == L::stage::kLobby,
          "meet: in the lobby (0x0a)");

    // --- The set-up ---
    a.session->setDistrict("WEST_ANDERSON");
    a.session->setRoute("WEST_ANDERSON_R2");
    a.session->setLaps(3);
    a.session->setWeather(2);
    a.session->setTimeLimit(5);
    run(abc, 0.5f);
    check(b.session->setUp().district == "WEST_ANDERSON" && c.session->setUp().route == "WEST_ANDERSON_R2" &&
              c.session->setUp().laps == 3 && b.session->setUp().weather == 2 && b.session->setUp().timeLimit == 5,
          "set-up: the host's choices reach every machine");
    b.session->setLaps(9);
    run(abc, 0.5f);
    check(a.session->setUp().laps == 3, "set-up: a client cannot change it");

    a.session->setStage(4);
    run(abc, 0.5f);
    a.session->setStage(L::stage::kCarChoice);
    run(abc, 0.5f);
    check(b.session->stage() == L::stage::kCarChoice && c.session->stage() == L::stage::kCarChoice,
          "stages: the clients follow the host");

    // A stale state (an older sequence) is not applied.
    {
        L::SessionState old;
        old.stage = 3;
        old.sequence = 1;
        a.lan->send(LanTransport::kEveryone, L::sessionState(old), true);
        run(abc, 0.5f);
        check(b.session->stage() == L::stage::kCarChoice, "stages: an older 0x0a ignored");
    }

    // --- The car choice: a client's ready starts nothing; the host's starts the count ---
    L::CarBlock boCar;
    boCar.carId = "SUBARU_IMPREZA";
    boCar.neon = 0xff00ff00;
    b.session->chooseCar(0, boCar);
    b.session->setReady(0, true);
    b.session->setReady(1, true);
    run(abc, 1.0f);
    check(a.named("Bo")->values.ready && c.named("Bea")->values.ready && a.named("Bo")->car.neon == 0xff00ff00,
          "car choice: ready and the car reach every machine (0x02, 0x0b)");
    check(!a.session->countdownRunning() && !c.session->countdownRunning(),
          "car choice: a client's ready starts no count");

    a.session->setReady(0, true);
    run(abc, 0.5f);
    check(a.session->countdownRunning() && b.session->countdownRunning() && c.session->countdownRunning(),
          "car choice: the host player's ready starts the count everywhere");
    a.session->setReady(0, false);
    run(abc, 0.5f);
    check(!a.session->countdownRunning() && !b.session->countdownRunning(), "car choice: turning back stops it");
    a.session->setReady(0, true);
    run(abc, 20.0f);
    check(a.session->stage() == L::stage::kCarChoice && a.session->countdownRunning() &&
              a.session->countdownLeft() < 10.5f && a.session->countdownLeft() > 9.0f,
          "car choice: the count runs 30 s (re-sent readies do not restart it)");

    // --- The launch: Cy never readies, so after 30 s Ann, Bo and Bea race and C watches ---
    run(abc, 11.0f);
    check(a.session->stage() == L::stage::kLoading && b.session->stage() == L::stage::kLoading &&
              c.session->stage() == L::stage::kLoading,
          "launch: after 30 s, every machine loading (the roster)");
    check(!b.session->watchOnly() && c.session->watchOnly(), "launch: a machine with no racer only watches");
    {
        bool same = true;
        std::set<int> slots;
        for (const char* name : {"Ann", "Bo", "Bea"}) {
            const int slot = a.named(name)->values.gridSlot;
            slots.insert(slot);
            same = same && b.named(name)->values.gridSlot == slot && c.named(name)->values.gridSlot == slot &&
                   !a.named(name)->values.notRacing && !b.named(name)->values.notRacing &&
                   !c.named(name)->values.notRacing;
        }
        check(same && slots == std::set<int>{0, 1, 2}, "launch: three racers, one grid, as every machine sees it");
        check(a.named("Cy")->values.notRacing && c.named("Cy")->values.notRacing, "launch: the unready one left out");
        check(a.session->players().size() == 4 && b.session->players().size() == 4 && c.session->players().size() == 4,
              "launch: the roster names known players (no one added twice)");
        check(b.named("Bo")->mine() && b.named("Ann")->machine == LanTransport::kHost &&
                  c.named("Bo")->machine == a.named("Bo")->machine && b.named("Bo")->car.neon == 0xff00ff00,
              "launch: the roster's machine column as each receiver knows it");
    }

    // --- A late joiner watches ---
    d.session->join(searchAndFind(d, {&a, &b, &c, &d}), {local("Dee", "TOYOTA_SUPRA")});
    run({&a, &b, &c, &d}, 3.0f);
    check(d.session->stage() == L::stage::kLoading && d.session->watchOnly() && d.named("Bo") &&
              !d.named("Bo")->values.notRacing && d.named("Dee")->values.notRacing,
          "late joiner: the roster as to a watcher");

    // --- Leaving: a racer's machine leaves the race (gone), a watcher's goes ---
    c.session->leave();
    b.session->leave();
    run({&a, &d}, 0.5f);
    check(!a.named("Cy") && a.named("Bo") && a.named("Bo")->values.gone && a.named("Bea")->values.gone &&
              !a.named("Bo")->values.timedOut,
          "leave: racers stay, gone; a watcher is removed");
    check(c.session->players().size() == 1 && c.session->stage() == L::stage::kLobby, "leave: the leaver is alone");

    a.session->setStage(L::stage::kLobby);
    run({&a, &d}, 0.5f);
    check(a.session->players().size() == 2 && !a.named("Bo"), "leave: the gone go with the race's end");

    // Every player ready: the launch at once, no 30 s.
    a.session->setStage(L::stage::kCarChoice);
    run({&a, &d}, 0.5f);
    d.session->setReady(0, true);
    a.session->setReady(0, true);
    run({&a, &d}, 1.0f);
    check(a.session->stage() == L::stage::kLoading && d.session->stage() == L::stage::kLoading &&
              !d.session->watchOnly() && !d.named("Dee")->values.notRacing,
          "launch: every player ready, at once");

    a.session->setStage(L::stage::kLobby);
    run({&a, &d}, 0.5f);
    d.session->leave();
    run({&a}, 0.5f);
    check(!a.named("Dee"), "leave: outside a race, removed");

    // --- The host goes: the session ends ---
    b.session->join(searchAndFind(b, {&a, &b}), {local("Bo", "SUBARU_IMPREZA")});
    run({&a, &b}, 2.0f);
    a.session->leave();
    run({&b}, 0.5f);
    check(b.count(SessionEvent::Kind::Ended) == 1 && !b.session->inSession() && b.session->players().size() == 1,
          "host left: the session ends");

    remoteCarTests();
    raceTests();
    careerTests();

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}
