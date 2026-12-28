// The LAN transport (src/net/lan, docs/formats/network.md): its bytes against
// the document, then three machines over an in-memory network: search, join,
// the full mesh, reliable delivery through loss, refusal, leaving, time-outs.

#include "net/lan/lan_packets.h"
#include "net/lan/lan_transport.h"
#include "net/lan/scramble.h"
#include "net/lan/session_messages.h"
#include "net/udp_socket.h"
#include "test_network.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

using net::Address;
using net::lan::FoundGame;
using net::lan::LanEvent;
using net::lan::LanTransport;
using test::Network;

struct Machine {
    Network::Endpoint search, game;
    std::unique_ptr<LanTransport> lan;
    std::vector<LanEvent> events;

    // (Other ports: a PS5's.)
    Machine(Network& n, uint32_t ip, uint32_t seed, uint16_t searchPort = net::lan::kSearchPort,
            uint16_t gamePort = net::lan::kGamePort) {
        for (auto* e : {&search, &game}) e->network = &n;
        search.self = {ip, searchPort};
        game.self = {ip, gamePort};
        n.endpoints[{ip, searchPort}] = &search;
        n.endpoints[{ip, gamePort}] = &game;
        LanTransport::Hooks hooks;
        hooks.localAddressToward = [ip](uint32_t) { return ip; };
        hooks.random = [seed]() mutable { return seed = seed * 1103515245u + 12345u; };
        hooks.gamePort = gamePort;
        lan = std::make_unique<LanTransport>(search, game, hooks);
    }
    void tick(float seconds) {
        lan->update(seconds);
        for (auto& e : lan->takeEvents()) events.push_back(std::move(e));
    }
    int count(LanEvent::Kind k) const {
        int n = 0;
        for (const auto& e : events) n += e.kind == k;
        return n;
    }
    const LanEvent* last(LanEvent::Kind k) const {
        for (auto it = events.rbegin(); it != events.rend(); ++it) {
            if (it->kind == k) return &*it;
        }
        return nullptr;
    }
};

void run(std::vector<Machine*> ms, float seconds, float step = 0.1f) {
    for (float t = 0; t < seconds; t += step) {
        for (Machine* m : ms) m->tick(step);
    }
}

constexpr uint32_t kA = 0x0a000001, kB = 0x0a000002, kC = 0x0a000003;

FoundGame found(Machine& m) {
    return m.lan->games().empty() ? FoundGame{} : m.lan->games().front();
}

} // namespace

int main() {
    // --- Bytes, as docs/formats/network.md writes them ---
    {
        std::vector<uint8_t> zeros(16, 0);
        net::lan::scramble(zeros.data(), zeros.size());
        const std::vector<uint8_t> stream = {0x0d, 0x7c, 0xcf, 0xf6, 0x21, 0xc0, 0x83, 0x5a,
                                             0x75, 0x44, 0x77, 0xfe, 0x09, 0x08, 0xab, 0xe2};
        check(zeros == stream, "scramble: the key stream");
        std::vector<uint8_t> clock = {0x11};
        net::lan::scramble(clock.data(), 1);
        check(clock[0] == 0x1c, "scramble: the start-clock request's first byte 0x1c");

        const auto join = net::lan::reliable(0x01020304, net::lan::numbered(0xdb, 1));
        check(join.size() == 19 && join[0] == 0xd5 && join[4] == 4 && join[7] == 1 && join[8] == 0xdb && join[0xc] == 1,
              "packets: the join, 19 bytes in its reliable wrapper");

        net::lan::GameReply r;
        r.nonce = {1, 2, 3, 4, 5, 6, 7, 8};
        r.name = u"Engstrom";
        r.players = 1;
        r.most = 6;
        r.host = {0xc0a8010f, 8667};
        const auto bytes = net::lan::searchReply(r);
        check(bytes.size() == 100 && bytes[0] == 0xdc && bytes[8] == 8 && bytes[0xc] == 'E' && bytes[0xd] == 0 &&
                  bytes[0x1c] == 0 && bytes[0x4c] == 1 && bytes[0x50] == 6,
              "packets: the search reply's name and counts");
        check(bytes[0x54] == 2 && bytes[0x55] == 0 && bytes[0x56] == 0x21 && bytes[0x57] == 0xdb &&
                  bytes[0x58] == 192 && bytes[0x5b] == 15,
              "packets: sockaddr_in (family little-endian, port big-endian, address in network order)");
        const auto back = net::lan::readSearchReply(bytes);
        check(back && back->name == u"Engstrom" && back->host == r.host && back->nonce == r.nonce,
              "packets: the reply read back");
        net::lan::GameReply longName = r;
        longName.name = std::u16string(40, u'x');
        const auto cut = net::lan::readSearchReply(net::lan::searchReply(longName));
        check(cut && cut->name.size() == 31, "packets: a name kept to 31 characters");
    }

    // --- Session messages, at the document's offsets ---
    {
        namespace L = net::lan;
        L::CarBlock c;
        c.carId = "SUBARU_IMPREZA";
        c.visual[0] = 2;
        c.performance[9] = 4;
        c.neon = 0x11223344;
        c.horn = 3;
        c.chip = 1.05f;
        const auto m = L::car(1, c);
        check(m.size() == 0x7c && m[0] == 2 && m[4] == 1 && m[8] == 'S' && m[8 + 0x18] == 2 && m[8 + 0x19] == 0xff &&
                  m[8 + 0x2b] == 4 && m[8 + 0x2c] == 0x44 && m[8 + 0x2f] == 0x11 && m[8 + 0x70] == 3,
              "session: the car block's fields at their offsets");
        const auto back = L::readCar(m);
        check(back && back->first == 1 && back->second.carId == "SUBARU_IMPREZA" && back->second.chip == 1.05f &&
                  back->second.pearlShine == 0.25f && back->second.dial2 == 0xc8a9f0ff,
              "session: the car block read back, defaults kept");
        check(!L::readCar(std::vector<uint8_t>(m.begin(), m.end() - 1)), "session: a short message refused");

        L::PlayerInfo p;
        p.index = 0;
        p.name = std::string(40, 'N');
        p.values.points = 16;
        p.values.races = 3;
        const auto info = L::playerInfo(p);
        check(info.size() == 0xdc && info[8 + 26] == 0 && info[0x24] == 1 && info[0x24 + 36] == 16 &&
                  info[0x24 + 40] == 3,
              "session: player info, the name at most 26 characters, the 13 values");
        auto unended = info;
        std::fill(unended.begin() + 8, unended.begin() + 0x24, uint8_t('Z'));
        const auto readBack = L::readPlayerInfo(unended);
        check(readBack && readBack->name.size() == 26, "session: a name without its end read to 26 characters");
        check(info[0x58] == 0 && readBack->profile == 0, "session: player info on a LAN has no account");
        p.profile = 0x01020304;
        const auto online = L::playerInfo(p);
        const auto onlineBack = L::readPlayerInfo(online);
        check(online[0x58] == 1 && online[0x60] == 4 && onlineBack && onlineBack->profile == 0x01020304,
              "session: online player info carries the profile id");

        L::Roster r;
        r.settings.district = "district1";
        r.settings.route = "route_p2p";
        r.settings.laps = 2;
        r.settings.timeLimit = 3;
        for (int k = 0; k < 3; ++k) {
            L::RosterPlayer rp;
            rp.machine = k == 0 ? 0 : k == 1 ? -1 : 7;
            rp.index = 0;
            rp.name = "P" + std::to_string(k);
            rp.gridSlot = 2 - k;
            r.players.push_back(rp);
        }
        const auto ro = L::roster(r);
        check(ro.size() == 0x444 && ro[1] == 'd' && ro[0x21] == 'r' && ro[0x44] == 2 && ro[0x54] == 3 &&
                  ro[0x5c] == 3 && ro[0x64] == 0xff && ro[0x68] == 7 && ro[0x90 + 26] == 'P' && ro[0x42c] == 2 &&
                  ro[0x430] == 1,
              "session: the roster's columns");
        const auto rb = L::readRoster(ro);
        check(rb && rb->players.size() == 3 && rb->players[1].machine == -1 && rb->players[2].name == "P2" &&
                  rb->settings.route == "route_p2p",
              "session: the roster read back");

        L::CarStateMessage cs;
        cs.index = 1;
        cs.clock = 12.5f;
        cs.state.position = {1, 2, 3};
        cs.state.velocity = {1.0f, -1.0f, 0};
        cs.state.throttle = 1.0f;
        cs.state.brake = 0.5f;
        cs.state.steering = -1.0f;
        cs.state.engine = 600.0f;
        cs.state.gear = 5;
        cs.state.nitro = true;
        cs.state.horn = true;
        const auto st = L::carState(cs);
        const int16_t vx = int16_t(st[0xc + 0xc] | st[0xc + 0xd] << 8);
        check(st.size() == 0x4c && st[0] == 0x14 && vx == 243 && st[0xc + 0x32] == 127 && st[0xc + 0x33] == 128 &&
                  st[0xc + 0x35] == 0x81 && st[0xc + 0x3d] == (5 | 0x40 | 0x80),
              "session: the car state quantised (velocity x 242.72, pedals, steering, bits)");
        const auto sb = L::readCarState(st);
        check(sb && sb->clock == 12.5f && std::fabs(sb->state.velocity[0] - 1.0f) < 0.005f &&
                  std::fabs(sb->state.engine - 600.0f) < 0.05f && sb->state.gear == 5 && sb->state.nitro &&
                  !sb->state.paused,
              "session: the car state read back");

        const auto fin = L::readFinished(L::finished({0, 95.25f, 31.5f}));
        check(fin && fin->raceTime == 95.25f && fin->bestLap == 31.5f, "session: a finish");
        const auto key = L::readKey(L::withKey(L::msg::kDistrict, std::string(40, 'k')));
        check(key && key->size() == 31, "session: a key at most 31 characters");
    }

    // --- Three machines ---
    Network n;
    Machine a(n, kA, 1), b(n, kB, 2), c(n, kC, 3);
    a.lan->host(u"Garage night", 1);
    b.lan->startSearch();
    run({&a, &b, &c}, 1.5f);
    check(b.lan->games().size() == 1 && found(b).name == u"Garage night" && found(b).players == 1 &&
              found(b).most == 6 && found(b).joinAt == Address{kA, 8667},
          "search: the host's game found");

    b.lan->join(found(b), 1);
    run({&a, &b, &c}, 1.0f);
    check(b.count(LanEvent::Kind::Joined) == 1 && b.lan->inGame(), "join: accepted");
    check(a.count(LanEvent::Kind::MachineJoined) == 1 && a.lan->players() == 2, "join: the host counts two");
    const uint32_t bId = a.last(LanEvent::Kind::MachineJoined)->machine;
    check(bId != LanTransport::kHost, "join: the joiner's id is not the host's");

    c.lan->startSearch();
    run({&a, &b, &c}, 1.5f);
    check(found(c).players == 2, "search: the count updated");
    c.lan->join(found(c), 1);
    run({&a, &b, &c}, 1.0f);
    check(c.lan->machines().size() == 2 && b.lan->machines().size() == 2 && a.lan->machines().size() == 2,
          "join: every machine knows the other two");

    // A session message to everyone, reliable, through loss: the first two
    // datagrams from B to A are lost; the resend gets through, once.
    int lost = 0;
    n.drop = [&](const Address& from, const Address& to, const std::vector<uint8_t>&) {
        return from.ip == kB && to.ip == kA && to.port == 8667 && lost++ < 2;
    };
    b.lan->send(LanTransport::kEveryone, {0x05, 0, 0, 0, 3, 0, 0, 0}, true);
    run({&a, &b, &c}, 7.0f);
    n.drop = nullptr;
    check(a.count(LanEvent::Kind::Message) == 1 && a.last(LanEvent::Kind::Message)->machine == bId &&
              a.last(LanEvent::Kind::Message)->message.size() == 8 && a.last(LanEvent::Kind::Message)->message[4] == 3,
          "reliable: through two losses, delivered once");
    check(c.count(LanEvent::Kind::Message) == 1 && c.last(LanEvent::Kind::Message)->machine == bId,
          "reliable: a client reaches another client directly");

    // The bytes on the wire, from the document's key stream rather than our
    // encoder: a reliable wrapper starts 0xd8, its ack 0xd9, and the
    // sequence in bytes 4..7 is XORed with 21 c0 83 5a.
    {
        std::vector<uint8_t> wrapper, ack;
        n.drop = [&](const Address& from, const Address& to, const std::vector<uint8_t>& bytes) {
            if (to.port != 8667 || bytes.size() < 8) return false;
            if (from.ip == kB && to.ip == kA && bytes[0] == 0xd8) wrapper = bytes;
            if (from.ip == kA && to.ip == kB && bytes[0] == 0xd9 && bytes.size() == 8) ack = bytes;
            return false;
        };
        b.lan->send(LanTransport::kHost, {0x07, 0, 0, 0, 1, 0, 0, 0}, true);
        run({&a, &b}, 0.3f);
        n.drop = nullptr;
        check(wrapper.size() == 19, "wire: a reliable 8-byte message is 19 bytes, starting 0xd8");
        check(ack.size() == 8 && wrapper.size() >= 8 && ack[4] == wrapper[4] && ack[5] == wrapper[5] &&
                  ack[6] == wrapper[6] && ack[7] == wrapper[7],
              "wire: the ack (0xd9) carries the same scrambled sequence");
        check(wrapper.size() > 8 && uint8_t(wrapper[8] ^ 0x75) == 0x07, "wire: the inner message from byte 8");
    }

    // Lost acks: the message comes again, is acked again, delivered once.
    lost = 0;
    n.drop = [&](const Address& from, const Address& to, const std::vector<uint8_t>&) {
        return from.ip == kA && to.ip == kB && to.port == 8667 && lost++ < 1;
    };
    const int before = a.count(LanEvent::Kind::Message);
    b.lan->send(LanTransport::kHost, {0x06, 0, 0, 0, 2, 0, 0, 0}, true);
    run({&a, &b, &c}, 5.0f);
    n.drop = nullptr;
    check(a.count(LanEvent::Kind::Message) == before + 1, "reliable: a duplicate is not delivered twice");

    // A stranger's session message is dropped.
    {
        Network::Endpoint stranger;
        stranger.network = &n;
        stranger.self = {0x0a000063, 8667};
        std::vector<uint8_t> msg = {0x05, 0, 0, 0, 9, 0, 0, 0};
        net::lan::scramble(msg.data(), msg.size());
        stranger.send({kA, 8667}, msg.data(), msg.size());
        const int had = a.count(LanEvent::Kind::Message);
        run({&a}, 0.2f);
        check(a.count(LanEvent::Kind::Message) == had, "receive: not from a machine of the game, dropped");
    }

    // C leaves cleanly.
    c.lan->leave();
    run({&a, &b}, 0.5f);
    check(a.last(LanEvent::Kind::MachineLeft) && !a.last(LanEvent::Kind::MachineLeft)->timedOut &&
              a.lan->players() == 2 && b.lan->machines().size() == 1,
          "leave: the others drop it at once");

    // A full game refuses.
    {
        Network m;
        Machine h(m, kA, 7), j1(m, kB, 8), j2(m, kC, 9);
        h.lan->host(u"Two", 1, 2);
        j1.lan->startSearch();
        j2.lan->startSearch();
        run({&h, &j1, &j2}, 1.5f);
        j1.lan->join(found(j1), 1);
        run({&h, &j1, &j2}, 1.0f);
        j2.lan->join(found(j2), 1);
        run({&h, &j1, &j2}, 1.0f);
        check(j1.lan->inGame() && j2.count(LanEvent::Kind::Refused) == 1 && !j2.lan->inGame(),
              "join: past the most players, refused");
    }

    // The host stops answering: after 25 s the clients' game is over.
    run({&b}, 26.0f, 0.5f);
    check(b.last(LanEvent::Kind::HostLeft) && b.last(LanEvent::Kind::HostLeft)->timedOut && !b.lan->inGame(),
          "time-out: the host unheard for 25 s");

    // Joining nobody gives up after 15 s.
    {
        Network m;
        Machine j(m, kB, 4);
        FoundGame ghost;
        ghost.joinAt = {kA, 8667};
        j.lan->join(ghost, 1);
        run({&j}, 16.0f, 0.5f);
        check(j.count(LanEvent::Kind::JoinTimedOut) == 1, "join: no answer for 15 s");
    }

    // A host whose reply names another adapter: the searcher joins the
    // reply's source, with the port written in it.
    {
        Network m;
        Machine s(m, kB, 5);
        std::vector<uint8_t> query;
        m.drop = [&](const Address&, const Address& to, const std::vector<uint8_t>& bytes) {
            if (to.port == 8666 && !bytes.empty() && bytes[0] == 0xdd) query = bytes;
            return false;
        };
        s.lan->startSearch();
        s.tick(1.1f);
        const bool sawSearch = query.size() == 9;
        check(sawSearch, "search: broadcast, 9 bytes");
        if (!sawSearch) return 1;
        net::lan::GameReply r;
        std::copy(query.begin() + 1, query.end(), r.nonce.begin());
        r.name = u"Original";
        r.players = 1;
        r.most = 6;
        r.host = {0xac100001, 8667};  // a virtual adapter's address
        const auto bytes = net::lan::searchReply(r);
        s.search.inbox.emplace_back(Address{kA, 8666}, bytes);
        s.tick(0.1f);
        check(found(s).joinAt == Address{kA, 8667}, "search: joins the reply's source address");
    }

    // A PS5, which may not have the game's ports: it hosts and it joins.
    {
        constexpr uint16_t kFree = 51234;
        Network net;
        Machine ps5(net, kA, 21, net::lan::kPs5SearchPort, kFree), pc(net, kB, 22), pc2(net, kC, 23);
        ps5.lan->host(u"PS5", 1);
        pc.lan->startSearch();
        pc2.lan->startSearch();
        run({&ps5, &pc, &pc2}, 1.5f);
        check(pc.lan->games().size() == 1 && found(pc).joinAt == Address{kA, kFree},
              "ps5: its game found, on the port it got");
        pc.lan->join(found(pc), 1);
        run({&ps5, &pc, &pc2}, 1.0f);
        pc2.lan->join(found(pc2), 1);
        run({&ps5, &pc, &pc2}, 1.0f);
        check(ps5.lan->players() == 3 && pc.lan->machines().size() == 2 && pc2.lan->machines().size() == 2,
              "ps5: hosting two others");
        ps5.lan->leave();
        pc.lan->leave();
        pc2.lan->leave();
        run({&ps5, &pc, &pc2}, 1.0f);
        pc.lan->host(u"PC", 1);
        ps5.lan->startSearch();
        pc2.lan->startSearch();
        run({&ps5, &pc, &pc2}, 1.5f);
        check(ps5.lan->games().size() == 1 && found(ps5).name == u"PC", "ps5: another's game found");
        pc2.lan->join(found(pc2), 1);
        run({&ps5, &pc, &pc2}, 1.0f);
        ps5.lan->join(found(ps5), 1);
        run({&ps5, &pc, &pc2}, 1.0f);
        pc2.lan->send(LanTransport::kEveryone, {0x05, 0, 0, 0, 3, 0, 0, 0}, true);
        run({&ps5, &pc, &pc2}, 1.0f);
        check(ps5.lan->machines().size() == 2 && ps5.count(LanEvent::Kind::Message) == 1,
              "ps5: joined, and reached by another client");
    }

    // Real sockets on the loopback (free ports, so no search: the joiner is
    // told the host's port), with the system's route lookup.
    {
        std::string why;
        auto hs = net::UdpSocket::open(0, true, &why), hg = net::UdpSocket::open(0, false, &why);
        auto js = net::UdpSocket::open(0, true, &why), jg = net::UdpSocket::open(0, false, &why);
        check(hs && hg && js && jg, "loopback: four sockets");
        if (hs && hg && js && jg) {
            constexpr uint32_t kLoopback = 0x7f000001;
            check(net::localAddressToward(kLoopback) == kLoopback, "loopback: the route to 127.0.0.1 is 127.0.0.1");
            LanTransport::Hooks hooks;
            hooks.localAddressToward = net::localAddressToward;
            uint32_t seed = 11;
            hooks.random = [&] { return seed = seed * 1103515245u + 12345u; };
            LanTransport host(*hs, *hg, hooks), joiner(*js, *jg, hooks);
            host.host(u"Loopback", 1);
            FoundGame g;
            g.joinAt = {kLoopback, hg->port()};
            joiner.join(g, 1);
            std::vector<LanEvent> got;
            for (int i = 0; i < 200 && got.empty(); ++i) {
                host.update(0.01f);
                joiner.update(0.01f);
                for (auto& e : joiner.takeEvents())
                    if (e.kind == LanEvent::Kind::Joined) got.push_back(e);
            }
            check(!got.empty() && host.players() == 2, "loopback: joined over real sockets");
            joiner.send(LanTransport::kHost, {0x05, 0, 0, 0, 2, 0, 0, 0}, true);
            bool message = false;
            for (int i = 0; i < 200 && !message; ++i) {
                joiner.update(0.01f);
                host.update(0.01f);
                for (auto& e : host.takeEvents()) message = message || e.kind == LanEvent::Kind::Message;
            }
            check(message, "loopback: a session message arrived");
        }
    }

    // --- A host whose Wi-Fi would sleep ---
    {
        Network net;
        Network::Endpoint host, game, router;
        const Address at{0x0a000001u, 9};
        for (auto* e : {&host, &game, &router}) e->network = &net;
        host.self = {0x0a000002u, net::lan::kSearchPort};
        router.self = at;
        net.endpoints[{at.ip, at.port}] = &router;
        LanTransport::Hooks hooks;
        hooks.stayAwakeBy = at;
        LanTransport lan(host, game, hooks);
        for (int i = 0; i < 60; ++i) lan.update(1.0f / 60);
        check(router.inbox.empty(), "idle, nothing is sent to stay awake");
        lan.host(u"AWAKE", 1);
        for (int i = 0; i < 120; ++i) lan.update(1.0f / 60);
        check(router.inbox.size() >= 10 && router.inbox.size() <= 14, "a host sends a byte about every 0.15 s");
    }

    std::printf(failures ? "%d failure(s)\n" : "passed (0 failure(s))\n", failures);
    return failures ? 1 : 0;
}
