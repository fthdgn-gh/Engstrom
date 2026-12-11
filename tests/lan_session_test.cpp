// The LAN session over the in-memory network: players met and known, the
// host's set-up, stages, the launch count, the roster as each machine sees
// it, late joiners and leavers.

#include "net/lan/lan_session.h"
#include "net/lan/lan_packets.h"
#include "net/lan/lan_transport.h"
#include "test_network.h"

#include <algorithm>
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

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? 1 : 0;
}
