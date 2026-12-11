// The online services against stand-ins (docs/formats/online.md): the
// servers' names, the availability check, the hosting reports with a fake
// master (heartbeats, timings, the challenge, echoes, client messages).

#include "net/lan/lan_transport.h"
#include "net/online/accounts.h"
#include "net/online/availability.h"
#include "net/online/friends.h"
#include "net/online/gamespy.h"
#include "net/online/hosting_reports.h"
#include "net/online/http_get.h"
#include "net/online/matchmaking.h"
#include "net/online/nat_negotiation.h"
#include "net/online/online_login.h"
#include "net/online/online_play.h"
#include "net/online/online_stats.h"
#include "net/online/server_list.h"
#include "net/online/stats_connection.h"
#include "net/online/stats_report.h"
#include "test_network.h"

#include <cstdio>
#include <cstring>
#include <deque>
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
namespace O = net::online;

// The NUL-separated strings of a heartbeat after its 5-byte header.
std::vector<std::string> fields(const std::vector<uint8_t>& packet) {
    std::vector<std::string> out;
    std::string current;
    for (size_t i = 5; i < packet.size(); ++i) {
        if (packet[i] == 0) {
            out.push_back(current);
            current.clear();
        } else {
            current += char(packet[i]);
        }
    }
    return out;
}

// The value after `name` among the fields; "?" when missing.
std::string field(const std::vector<std::string>& f, const std::string& name) {
    for (size_t i = 0; i + 1 < f.size(); ++i) {
        if (f[i] == name) return f[i + 1];
    }
    return "?";
}

struct Sent {
    Address to;
    std::vector<uint8_t> data;
};

// The online parts' network, in memory: names by a table, sockets as
// endpoints of a test network, connections as stream pairs whose other ends
// the test plays the servers on.
struct FakeNetwork : O::Network {
    struct Known : net::NameLookup {
        uint32_t address = 0;
        bool done() const override { return true; }
        uint32_t ip() const override { return address; }
    };
    struct Socket : net::Datagrams {
        test::Network::Endpoint* endpoint;
        bool send(const Address& to, const uint8_t* data, size_t size) override {
            return endpoint->send(to, data, size);
        }
        bool receive(Address& from, std::vector<uint8_t>& data) override { return endpoint->receive(from, data); }
    };
    std::map<std::string, uint32_t> names;
    test::Network network;
    std::deque<test::Network::Endpoint> endpoints;
    uint32_t ourIp = 0x0a000002;
    uint16_t nextPort = 50000;
    std::vector<std::pair<Address, std::unique_ptr<net::Stream>>> connections;  // the servers' ends

    std::unique_ptr<net::NameLookup> lookUp(const std::string& host) override {
        auto k = std::make_unique<Known>();
        const auto it = names.find(host);
        k->address = it == names.end() ? 0 : it->second;
        return k;
    }
    std::unique_ptr<net::Datagrams> openDatagrams() override {
        endpoints.emplace_back();
        test::Network::Endpoint& e = endpoints.back();
        e.network = &network;
        e.self = {ourIp, nextPort++};
        network.endpoints[{e.self.ip, e.self.port}] = &e;
        auto s = std::make_unique<Socket>();
        s->endpoint = &e;
        return s;
    }
    std::unique_ptr<net::Stream> connect(const Address& to) override {
        auto [ours, theirs] = net::streamPair();
        connections.emplace_back(to, std::move(theirs));
        return std::move(ours);
    }
    // A server's endpoint at `at`.
    test::Network::Endpoint& serverAt(const Address& at) {
        endpoints.emplace_back();
        test::Network::Endpoint& e = endpoints.back();
        e.network = &network;
        e.self = at;
        network.endpoints[{at.ip, at.port}] = &e;
        return e;
    }
};

} // namespace

int main() {
    const O::Game game;

    // --- names ---
    check(O::stringHash("juicedpc") == 575721383u, "hash: juicedpc");
    const auto servers = O::Servers::forDomain(game, "example.net");
    check(servers.list == "juicedpc.ms3.example.net", "names: the list server");
    check(servers.master == "juicedpc.master.example.net" && servers.available == "juicedpc.available.example.net",
          "names: master and availability");
    check(servers.accounts == "gpcm.example.net" && servers.stats == "juicedpc.gamestats.example.net",
          "names: accounts and stats");
    check(O::base64NoPad({'a', 'b', 'c', 'd'}) == "YWJjZAAA", "base64: a short group, no '='");

    // --- logging in: the names, the availability check, the account ---
    {
        using L = O::Login;
        const auto take = [](net::Stream& s) {
            std::vector<uint8_t> b;
            s.receive(b);
            return std::string(b.begin(), b.end());
        };
        const O::Servers servers = O::Servers::forDomain(game, "example.org");
        // Plays the servers: the availability answer `status`, then the
        // accounts server's challenge, and its answer to the login `answer`
        // ("" the proof).
        std::string seenByAccounts;
        const auto run = [&](FakeNetwork& n, L& login, int status, const std::string& error) {
            seenByAccounts.clear();
            test::Network::Endpoint& available = n.serverAt({0x0b000001, 27900});
            for (int i = 0; i < 10 && login.result() == L::Result::Working; ++i) {
                login.update(0.016f);
                Address from;
                std::vector<uint8_t> q;
                if (available.receive(from, q)) {
                    const uint8_t a[] = {0xfe, 0xfd, 0x09, 0, 0, 0, uint8_t(status)};
                    available.send(from, a, sizeof a);
                }
                if (!n.connections.empty()) {
                    net::Stream& gp = *n.connections[0].second;
                    const std::string got = take(gp);
                    seenByAccounts += got;
                    if (n.connections.size() == 1 && got.empty() && i < 9) {
                        gp.send(std::string("\\lc\\1\\challenge\\SC\\id\\1\\final\\"));
                    }
                    if (got.rfind("\\login\\", 0) == 0) {
                        const auto f = O::parseFields(got.substr(0, got.find("\\final\\")));
                        if (error.empty()) {
                            gp.send("\\lc\\2\\sesskey\\1\\userid\\5\\profileid\\7\\proof\\" +
                                    O::AccountConnection::loginHash("pass", "fthdgn@me@example.com", "SC",
                                                                    O::field(f, "challenge")) +
                                    "\\id\\1\\final\\");
                        } else {
                            gp.send("\\error\\\\err\\" + error + "\\fatal\\\\errmsg\\no\\final\\");
                        }
                    }
                }
            }
        };
        {
            FakeNetwork n;
            n.names = {{servers.available, 0x0b000001}, {servers.accounts, 0x0b000002}};
            L login(n, game, servers, {"fthdgn", "me@example.com", "pass"}, false, [] { return 0u; });
            run(n, login, 0, "");
            check(login.result() == L::Result::LoggedIn && n.connections.size() == 1 &&
                      n.connections[0].first == Address{0x0b000002, 29900},
                  "login: availability asked, then the account logged in at gpcm:29900");
            auto account = login.takeAccount();
            check(account && account->state() == O::AccountConnection::State::LoggedIn &&
                      seenByAccounts.find("\\status\\1\\") != std::string::npos,
                  "login: the status Online sent");
        }
        {
            FakeNetwork n;
            n.names = {{servers.available, 0x0b000001}, {servers.accounts, 0x0b000002}};
            L login(n, game, servers, {"fthdgn", "me@example.com", "pass"}, false, [] { return 0u; });
            run(n, login, 0, "260");
            check(login.result() == L::Result::Failed && login.failedLine() == L::kBadPassword,
                  "login: a wrong password (0x104) shows line 1637");
        }
        {
            FakeNetwork n;
            n.names = {{servers.available, 0x0b000001}, {servers.accounts, 0x0b000002}};
            L login(n, game, servers, {"fthdgn", "me@example.com", "pass"}, true, [] { return 0u; });
            run(n, login, 1, "");
            check(login.result() == L::Result::Failed && login.failedLine() == L::kFailedToConnect &&
                      n.connections.empty(),
                  "login: a service down is Failed to connect, no account contacted");
        }
        {
            FakeNetwork n;
            L login(n, game, servers, {"fthdgn", "me@example.com", "pass"}, false, [] { return 0u; });
            login.update(0.016f);
            check(login.result() == L::Result::Failed && login.failedLine() == L::kFailedToConnect,
                  "login: an unknown server name is Failed to connect");
        }
        check(L::lineFor(0x102) == 765 && L::lineFor(0x103) == 766 && L::lineFor(0x105) == 768 &&
                  L::lineFor(0x106) == 769 && L::lineFor(0x108) == 771 && L::lineFor(0x107) == 770 &&
                  L::lineFor(4) == 1637,
              "login: the errors' lines as the original's");
    }

    // --- friends: what the account server sends, what we send ---
    {
        auto [ours, server] = net::streamPair();
        O::AccountConnection account(std::move(ours), O::Game{}, {"fthdgn", "me@example.com", "pass"}, false, {});
        const auto take = [&server = *server] {
            std::vector<uint8_t> b;
            server.receive(b);
            return std::string(b.begin(), b.end());
        };
        server->send(std::string("\\lc\\1\\challenge\\SC\\id\\1\\final\\"));
        account.update(0.1f);
        const std::string login = take();
        const auto lf = O::parseFields(login.substr(0, login.find("\\final\\")));
        server->send("\\lc\\2\\sesskey\\9\\userid\\5\\profileid\\7\\proof\\" +
                     O::AccountConnection::loginHash("pass", "fthdgn@me@example.com", "SC", O::field(lf, "challenge")) +
                     "\\id\\1\\final\\");
        account.update(0.1f);
        check(account.state() == O::AccountConnection::State::LoggedIn &&
                  take().find("\\inviteto\\\\sesskey\\9\\products\\10362\\") != std::string::npos,
              "friends: logged in, invitable to Juiced's game");
        O::FriendList list(account);
        const std::string sig(32, 'x');
        server->send(
            "\\bm\\100\\f\\11\\date\\0\\msg\\|s|2|ss|Playing|ls|juicedpc://10.0.0.5:8667/?session=4|ip|0|p|0"
            "\\final\\"
            "\\bm\\2\\f\\12\\date\\0\\msg\\hi|signed|" +
            sig +
            "\\final\\"
            "\\bm\\2\\f\\13\\date\\0\\msg\\hi|signed|short\\final\\"
            "\\bm\\101\\f\\14\\date\\0\\msg\\|p|999|l|x\\final\\"
            "\\bm\\1\\f\\15\\date\\0\\msg\\hello\\final\\");
        account.update(0.1f);
        list.update();
        const O::Friend* playing = list.find(11);
        const O::Friend* asking = list.find(12);
        check(list.friends().size() == 2 && playing && !playing->stranger && playing->online && playing->playing &&
                  playing->joinable && playing->ip == 0x0a000005 && playing->port == 8667 && playing->session == 4,
              "friends: a status makes a friend, playing in a game they can be joined in");
        check(asking && asking->stranger && asking->requestPending && asking->requestSig == sig,
              "friends: a request kept with its signature; a bad signature, another game's invite, a text dropped");
        const std::string asked = take();
        check(asked.find("\\getprofile\\\\sesskey\\9\\profileid\\11\\id\\2\\") != std::string::npos &&
                  asked.find("\\profileid\\12\\id\\3\\") != std::string::npos,
              "friends: each new one's nickname asked");
        server->send(std::string("\\pi\\\\profileid\\11\\nick\\racer\\id\\2\\final\\"));
        account.update(0.1f);
        list.update();
        check(list.find(11)->nick == "racer", "friends: the nickname from the answer");
        list.answerRequest(12, true);
        check(take() == "\\authadd\\\\sesskey\\9\\fromprofileid\\12\\sig\\" + sig + "\\final\\" && !list.find(12),
              "friends: a yes sends the signature back; the stranger's record goes");
        list.remove(11);
        check(take() == "\\delbuddy\\\\sesskey\\9\\delprofileid\\11\\final\\" && list.friends().empty(),
              "friends: removing one");
        list.invite(16, O::FriendList::gameLocation("juicedpc", 0x0a000006, 8667, 2));
        const std::string invited = take();
        check(invited.rfind("\\pinvite\\\\sesskey\\9\\profileid\\16\\productid\\10362\\location\\"
                            "juicedpc://10.0.0.6:8667/?session=2\\final\\") != std::string::npos &&
                  list.find(16) && list.find(16)->inviteSent,
              "friends: an invite carries our game's location");
        for (int i = 0; i < 9; ++i) list.tick();
        const bool stillSent = list.find(16) && list.find(16)->inviteSent;
        list.tick();
        check(stillSent && list.find(16) && !list.find(16)->inviteSent,
              "friends: an unanswered invite forgotten at the tenth refill");
        server->send(
            std::string("\\bm\\101\\f\\17\\date\\0\\msg\\|p|10362|l|juicedpc://10.0.0.7:8667/?session=3\\final\\"));
        account.update(0.1f);
        list.update();
        check(list.find(17) && list.find(17)->invitePending && list.find(17)->session == 3, "friends: an invite to us");
        list.clearInvite(17);
        check(!list.find(17), "friends: an invite cleared, the stranger gone");
        uint32_t ip = 0;
        uint16_t port = 0;
        int session = 0;
        check(!O::FriendList::parseLocation("", ip, port, session) &&
                  O::FriendList::gameLocation("juicedpc", 0, 0, 5) == "juicedpc://0.0.0.0:0/?session=5",
              "friends: locations");
    }

    // --- the stats server's connection ---
    {
        using S = O::StatsConnection;
        check(S::xorText(S::xorText("\\challenge\\ABC")) == "\\challenge\\ABC" && S::xorText("G")[0] == 0,
              "stats: XOR with GameSpy3D");
        // h = c - h * 0x63306ce7, over signed characters.
        check(S::challengeHash("A") == 65u && S::challengeHash("AB") == uint32_t(66u - 65u * 0x63306ce7u),
              "stats: the challenge's hash");
        auto [ours, server] = net::streamPair();
        S stats(std::move(ours), O::Game{}, 1000);
        const auto take = [&server = *server] {
            std::vector<uint8_t> b;
            server.receive(b);
            return std::string(b.begin(), b.end());
        };
        const std::string hello = "\\basic\\\\secure\\\\challenge\\XYZXYZXYZXYZXYZXYZXYZ\\";
        server->send(S::xorText(hello));
        stats.update(0.1f);
        const std::string auth = take();
        check(auth.size() > 7 && auth.substr(auth.size() - 7) == "\\final\\" &&
                  S::xorText(auth.substr(0, auth.size() - 7)) == S::authMessage("XYZXYZXYZXYZXYZXYZXYZ", O::Game{}) &&
                  S::authMessage("XYZ", O::Game{}).rfind("\\auth\\\\gamename\\juicedpc\\response\\", 0) == 0,
              "stats: the challenge (38 bytes) answered, XORed, a plain \\final\\ after");
        server->send(S::xorText("\\lc\\2\\sesskey\\77") + "\\final\\");
        stats.update(0.1f);
        check(stats.state() == S::State::Connected && stats.connectionId() == 77, "stats: the session key taken");
        const uint32_t game = stats.newGame();
        const std::string ng = take();
        check(game == 1000 && S::xorText(ng.substr(0, ng.size() - 7)) == "\\newgame\\\\connid\\77\\sesskey\\1000",
              "stats: a new game");
        stats.sendResults(game, "\\1_7\\racer");
        const std::string up = take();
        check(S::xorText(up.substr(0, up.size() - 7)) ==
                  "\\updgame\\\\sesskey\\1000\\done\\1\\gamedata\\\x01"
                  "1_7\x01racer",
              "stats: the results, their \\ made 0x01");
        auto [quiet, quietServer] = net::streamPair();
        S silent(std::move(quiet), O::Game{}, 0);
        for (int i = 0; i < 95; ++i) silent.update(0.1f);
        const bool waiting = silent.state() == S::State::Authenticating;
        for (int i = 0; i < 10; ++i) silent.update(0.1f);
        check(waiting && silent.state() == S::State::Failed && quietServer, "stats: given up after 10 s");
    }

    // --- the leaderboards' requests ---
    {
        check(
            O::leaderboardPath("juicedpc", 25, 7, 10) == "/juicedpc/leaderboard.asp?leaderboard=25&pid=7&rows=10&v=3" &&
                O::recordsPath("juicedpc", 12) == "/juicedpc/records.asp?v=2&leaderboard=12" &&
                O::leaderboardPagePath("juicedpc", 4) == "/juicedpc/leaderboard_4.html" &&
                O::userStatsPath("juicedpc", 1, {7, 8}) == "/juicedpc/userstats.asp?v=2&ps=1&lb=1&pid0=7&pid1=8" &&
                O::userStatsPath("juicedpc", 4, {7}) == "/juicedpc/userstats.asp?lb=4&pid0=7",
            "leaderboards: the addresses as the original's");
        FakeNetwork n;
        n.names = {{"gamestats.example.net", 0x0b000009}};
        O::HttpGet get(n, "gamestats.example.net", "/juicedpc/records.asp?v=2&leaderboard=1");
        for (int i = 0; i < 3; ++i) get.update(0.1f);
        check(n.connections.size() == 1 && n.connections[0].first == Address{0x0b000009, 80}, "http: port 80");
        net::Stream& server = *n.connections[0].second;
        std::vector<uint8_t> b;
        server.receive(b);
        const std::string request(b.begin(), b.end());
        check(request.rfind("GET /juicedpc/records.asp?v=2&leaderboard=1 HTTP/1.0\r\nHost: gamestats.example.net\r\n",
                            0) == 0,
              "http: the request");
        server.send(std::string("HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\n\r\nrow1\nrow2\n"));
        server.close();
        get.update(0.1f);
        check(get.state() == O::HttpGet::State::Done && get.status() == 200 && get.body() == "row1\nrow2\n",
              "http: the answer's status and body");
    }

    // --- the stats: results, the rating, what is read back ---
    {
        using O::RatedRacer;
        // The decode's worked example: two racers at 10000.
        const std::vector<RatedRacer> two = {{10000, false, true}, {10000, false, true}};
        check(O::ratingAfterRace(10000, 1, 0, two) == 10010 && O::ratingAfterRace(10000, 2, 1, two) == 9990,
              "rating: a win +10, a loss -10 between equals");
        check(O::adjustRating(1, 10000, 14000) == 10000 && O::adjustRating(-1, 10000, 14000) == 10010 &&
                  O::adjustRating(1, 10, 10) == 5 && O::adjustRating(1, 3, 10) == 0,
              "rating: the steps by the gap, never below 0");
        const std::string ch = O::StatsGame::gameChallenge(77);
        check(ch.size() == 8 && ch[0] == char('3' + 0x11), "stats: the game's challenge");
        O::StatsGame g(ch);
        g.begin(7, "pw", O::board::lapTimes(5));
        g.set(O::key::kName, std::string("racer"));
        g.set(O::key::kBestLap, 61234);
        g.begin(7, "pw", O::board::kWorldRanking);
        check(g.dump() == "\\ctime_0\\0\\player_0\\racer\\pid_0\\7\\auth_0\\" + O::StatsGame::auth("pw", ch) +
                              "\\3_0\\1\\9_0\\61234",
              "stats: a player's buckets, a key set twice keeps the last");
        O::PlayerStats a, b;
        b.rating = 5;
        std::vector<O::PlayerStats*> ps = {&a, &b};
        O::readUserStats("10020\n3\n1\n0\n1\n12\n0\n0\n0\n\n\n\n\n\n\n\n\n\n", ps);
        check(a.known && a.rating == 10020 && a.wins == 3 && a.serverRacing == 1 && a.rank == 12 && !b.known &&
                  b.rating == 5,
              "stats: a player's nine lines; empty ones change nothing");
        const O::StatsTable t =
            O::readStatsTable("2\n9\n1\nAlice\n61234\n12\n285\n158200\n2\nBob\n62000\n3\n200\n150000\n\n", 6, 1);
        check(t.total == 9 && t.rows.size() == 2 && t.rows[0][1] == "Alice" && t.rows[1][2] == "62000",
              "stats: a lap-times table");
    }

    // --- the stats while logged in ---
    {
        using S = O::StatsConnection;
        FakeNetwork n;
        const O::Game game;
        const O::Servers servers = O::Servers::forDomain(game, "example.net");
        n.names = {{servers.stats, 0x0b000005}, {servers.leaderboards, 0x0b000006}};
        O::OnlineStats stats(n, game, servers, {7, "racer", "pw"}, 500);
        stats.lapTime(5, 12, 285, 61.234f, 158.2f);  // before the server is up: kept
        for (int i = 0; i < 3; ++i) stats.update(0.1f);
        const auto server = [&](uint16_t port) -> net::Stream* {
            for (auto& [to, s] : n.connections) {
                if (to.port == port) return s.get();
            }
            return nullptr;
        };
        net::Stream* gs = server(29920);
        check(gs != nullptr, "online stats: connected to the stats server");
        const auto take = [](net::Stream& s) {
            std::vector<uint8_t> b;
            s.receive(b);
            return std::string(b.begin(), b.end());
        };
        if (gs) {
            gs->send(S::xorText("\\basic\\\\secure\\\\challenge\\XYZXYZXYZXYZXYZXYZXYZ\\"));
            stats.update(0.1f);
            take(*gs);
            gs->send(S::xorText("\\lc\\2\\sesskey\\77") + "\\final\\");
            stats.update(0.1f);
            std::string sent;
            for (const std::string& m : {take(*gs)}) sent = m;
            const std::string plain = S::xorText(sent);
            check(plain.find("ewgame") != std::string::npos && sent.find("\\final\\") != std::string::npos &&
                      S::xorText(sent.substr(sent.find("\\final\\") + 7)).find("\\updgame\\\\sesskey\\500\\") == 0,
                  "online stats: the kept lap sent once the server is up");
        }
        for (int i = 0; i < 60; ++i) stats.update(0.1f);
        net::Stream* web = server(80);
        check(web != nullptr, "online stats: the player's stats asked");
        if (web) {
            const std::string request = take(*web);
            check(request.find("/juicedpc/userstats.asp?v=2&ps=1&lb=1&pid0=7 ") != std::string::npos,
                  "online stats: userstats for the player");
            web->send(std::string("HTTP/1.0 200 OK\r\n\r\n10020\n3\n1\n0\n1\n12\n0\n0\n0\n"));
            web->close();
            stats.update(0.1f);
            stats.update(0.1f);
            check(stats.own().known && stats.own().rating == 10000 && stats.own().disconnects == 1 &&
                      stats.own().losses == 2,
                  "online stats: a race still going on the server is a disconnect (-20)");
        }
    }

    // --- the ciphers, against values taken from the original's own code ---
    check(O::challengeAnswer("g3J8df2", "ABCDEFGHIJ") == "2ovkpCiRVYiQPgAA" &&
              O::challengeAnswer("g3J8df2", "0123456789ABCDEF") == "t/ghW3DbsKhwkqqx8HnuywAA" &&
              O::challengeAnswer("g3J8df2", "Xy7") == "teHR",
          "challenge answer: the original's values");
    check(O::AccountConnection::encodePassword("secret123") == "ZZeXgE6v3Z5K" &&
              O::AccountConnection::encodePassword("a") == "dw__" &&
              O::AccountConnection::encodePassword("ab") == "d5A_" &&
              O::AccountConnection::encodePassword("abcd") == "d5CXlg__" &&
              O::AccountConnection::encodePassword("abcde") == "d5CXlk4_" &&
              O::AccountConnection::encodePassword("pass") == "ZpOHgQ__",
          "new account's password: the original's values");
    {
        uint8_t c[8] = {0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48};
        std::vector<uint8_t> salt;
        for (uint8_t b2 = 0x10; b2 <= 0x1d; ++b2) salt.push_back(b2);
        O::GoaCipher::mix("g3J8df2", c, salt);
        check(std::vector<uint8_t>(c, c + 8) == std::vector<uint8_t>({0x43, 0x1d, 0x1c, 0x17, 0x1a, 0x46, 0x14, 0x48}),
              "GOA: the challenge mixed with key and salt");
        O::GoaCipher goa(c);
        check(std::vector<uint8_t>(goa.table(), goa.table() + 16) ==
                      std::vector<uint8_t>({0x61, 0x37, 0xdf, 0x76, 0xe9, 0x56, 0x38, 0x84, 0x67, 0x71, 0xbe, 0x6f,
                                            0x62, 0x35, 0x5c, 0x88}) &&
                  goa.indices() == std::vector<uint8_t>({0x37, 0x76, 0x56, 0x84, 0xe4}),
              "GOA: the key schedule");
        std::vector<uint8_t> d(32);
        for (int i = 0; i < 32; ++i) d[size_t(i)] = uint8_t(i);
        goa.decrypt(d.data(), d.size());
        check(d == std::vector<uint8_t>({0xec, 0xae, 0xeb, 0x96, 0xb7, 0x72, 0x81, 0x49, 0x6f, 0x1d, 0xbf,
                                         0x9d, 0x7f, 0x1d, 0xfb, 0x0d, 0x4d, 0x97, 0x1d, 0x8b, 0x48, 0x57,
                                         0x43, 0xb2, 0xec, 0x3f, 0x33, 0x7c, 0x21, 0xfd, 0xae, 0x13}),
              "GOA: decrypting, the original's values");
        uint8_t c2[8] = {0x41, 0x42, 0x43, 0x44, 0x45, 0x46, 0x47, 0x48};
        O::GoaCipher server("g3J8df2", c2, salt), client("g3J8df2", c2, salt);
        std::vector<uint8_t> text = {'h', 'e', 'l', 'l', 'o', 0, 1, 2, 3};
        auto wire = text;
        server.encrypt(wire.data(), wire.size());
        client.decrypt(wire.data(), wire.size());
        check(wire == text, "GOA: what the server enciphers, the client reads");
    }

    // --- availability ---
    {
        test::Network network;
        test::Network::Endpoint us, server;
        us.network = server.network = &network;
        us.self = {0x0a000002, 40000};
        server.self = {0x0a000001, 27900};
        network.endpoints[{us.self.ip, us.self.port}] = &us;
        network.endpoints[{server.self.ip, server.self.port}] = &server;

        O::Availability check1(game, us, server.self);
        Address from;
        std::vector<uint8_t> q;
        check(server.receive(from, q) && q == check1.question() && q.size() == 14 && q[0] == 9,
              "availability: the question (09 00 00 00 00 juicedpc)");
        const uint8_t up[] = {0xfe, 0xfd, 0x09, 0, 0, 0, 0};
        server.send(us.self, up, sizeof up);
        check1.update(0.016f);
        check(check1.result() == O::Availability::Result::Available, "availability: an answer of 0 is up");

        O::Availability check2(game, us, server.self);
        const uint8_t down[] = {0xfe, 0xfd, 0x09, 0, 0, 0, 1};
        server.send(us.self, down, sizeof down);
        check2.update(0.016f);
        check(check2.result() == O::Availability::Result::Unavailable, "availability: bit 0 is down");

        server.inbox.clear();
        O::Availability silent(game, us, server.self);
        for (int i = 0; i < 60 * 17; ++i) silent.update(1.0f / 60);
        check(silent.result() == O::Availability::Result::Waiting, "availability: still asking after 17 s");
        for (int i = 0; i < 60 * 2; ++i) silent.update(1.0f / 60);
        check(silent.result() == O::Availability::Result::Available && server.inbox.size() == 9,
              "availability: nine questions, then up after about 18 s");
    }

    // --- hosting reports ---
    std::vector<Sent> sent;
    uint32_t gotIp = 0, gotCookie = 0;
    uint16_t gotPort = 0;
    O::HostingReports::Hooks hooks;
    hooks.send = [&](const Address& to, const std::vector<uint8_t>& d) {
        sent.push_back({to, d});
        return true;
    };
    hooks.localAddresses = {0xc0a8010f};
    hooks.localPort = 8667;
    hooks.random = [] { return 0x01020304u; };
    hooks.publicAddress = [&](uint32_t ip, uint16_t port) {
        gotIp = ip;
        gotPort = port;
    };
    hooks.natCookie = [&](uint32_t c) { gotCookie = c; };
    const Address master{0x0a0000fe, 27900};
    O::HostingReports reports(game, master, hooks);

    O::HostedGame hosted;
    hosted.name = "fthdgn";
    hosted.players = 1;
    hosted.openSlots = 5;
    hosted.sessionId = 0x12345678;
    hosted.attributes = {{0, true, 0, "fthdgn"}, {1, false, 0, {}}, {2, false, 0, {}}, {4, false, 3, {}}};
    reports.start(hosted);
    reports.update(0.016f);
    check(sent.size() == 1 && sent[0].to == master && sent[0].data[0] == 3, "hosting: the first heartbeat at once");
    {
        const auto f = fields(sent[0].data);
        check(f.size() >= 2 && f[0] == "localip0" && f[1] == "192.168.1.15", "hosting: localip0 first");
        check(field(f, "localport") == "8667" && field(f, "natneg") == "1" && field(f, "statechanged") == "3" &&
                  field(f, "gamename") == "juicedpc",
              "hosting: localport, natneg, statechanged 3, gamename");
        check(field(f, "hostname") == "fthdgn" && field(f, "numplayers") == "1" && field(f, "maxplayers") == "6" &&
                  field(f, "gametype") == "Arcade" && field(f, "gamemode") == "openwaiting",
              "hosting: the standard keys");
        check(field(f, "key50") == "1" && field(f, "key51") == "5" && field(f, "key52") == "0" &&
                  field(f, "key53") == "305419896" && field(f, "key54") == "fthdgn" && field(f, "key58") == "3",
              "hosting: the game's keys");
        const auto& d = sent[0].data;
        check(d.size() > 7 && std::vector<uint8_t>(d.end() - 7, d.end()) == std::vector<uint8_t>({0, 0, 0, 0, 0, 0, 0}),
              "hosting: the server keys' end, no players, no teams");
    }
    for (int i = 0; i < 60 * 35; ++i) reports.update(1.0f / 60);
    int waitBeats = 0;
    for (const Sent& s : sent) waitBeats += s.data[0] == 3 && field(fields(s.data), "statechanged") == "3";
    check(waitBeats == 3, "hosting: three heartbeats waiting for the challenge, then none");

    // The challenge, with our public address (1.2.3.4:5000) at its end.
    sent.clear();
    O::HostingReports answered(game, master, hooks);
    answered.start(hosted);
    answered.update(0.016f);
    std::vector<uint8_t> challenge = {0xfe, 0xfd, 1};
    for (int i = 0; i < 4; ++i) challenge.push_back(uint8_t(answered.instanceKey() >> (8 * i)));
    const std::string withAddress = "XYZ010203041388";
    challenge.insert(challenge.end(), withAddress.begin(), withAddress.end());
    challenge.push_back(0);
    sent.clear();
    check(answered.receive(master, challenge.data(), challenge.size()), "challenge: taken");
    check(sent.size() == 1 && sent[0].data[0] == 1 &&
              std::string(sent[0].data.begin() + 5, sent[0].data.end() - 1) ==
                  O::challengeAnswer(game.secretKey, withAddress) &&
              sent[0].data.back() == 0,
          "challenge: answered with the enciphered text");
    check(gotIp == 0x04030201u && gotPort == 5000, "challenge: our public address read (its bytes backwards)");
    answered.update(0.016f);
    sent.clear();
    for (int i = 0; i < 60 * 5; ++i) answered.update(1.0f / 60);
    check(sent.empty(), "challenge: no more waiting heartbeats");
    for (int i = 0; i < 60 * 21; ++i) answered.update(1.0f / 60);
    check(sent.size() == 1 && sent[0].data.size() == 5 && sent[0].data[0] == 8, "hosting: a keep-alive after 20 s");

    // A change within 10 s waits; then one heartbeat says so.
    sent.clear();
    hosted.players = 2;
    hosted.openSlots = 4;
    answered.change(hosted);
    answered.update(0.016f);
    bool changeSent = false;
    for (int i = 0; i < 60 * 70 && !changeSent; ++i) {
        answered.update(1.0f / 60);
        for (const Sent& s : sent) changeSent |= s.data[0] == 3 && field(fields(s.data), "statechanged") == "1";
    }
    check(changeSent && field(fields(sent.back().data), "numplayers") == "2", "hosting: a change reported");

    // Echo and client message (a NAT cookie), and its repeat.
    sent.clear();
    std::vector<uint8_t> echo = {0xfe, 0xfd, 2, 9, 9, 9, 9, 'h', 'i'};
    answered.receive(master, echo.data(), echo.size());
    check(sent.size() == 1 && sent[0].data == std::vector<uint8_t>({5, 9, 9, 9, 9, 'h', 'i'}), "echo: answered 05");
    std::vector<uint8_t> message = {0xfe, 0xfd, 6};
    for (int i = 0; i < 4; ++i) message.push_back(uint8_t(answered.instanceKey() >> (8 * i)));
    message.insert(message.end(), {0xaa, 0xbb, 0xcc, 0xdd, 0xfd, 0xfc, 0x1e, 0x66, 0x6a, 0xb2, 0x11, 0x22, 0x33, 0x44});
    sent.clear();
    answered.receive(master, message.data(), message.size());
    check(gotCookie == 0x11223344u, "client message: the NAT cookie (big-endian)");
    check(sent.size() == 1 && sent[0].data.size() == 9 && sent[0].data[0] == 7 && sent[0].data[5] == 0xaa,
          "client message: acknowledged 07 with its key");
    gotCookie = 0;
    answered.receive(master, message.data(), message.size());
    check(gotCookie == 0 && sent.size() == 2, "client message: a repeat is acknowledged, not handled again");

    // Direct queries, against the original's replies (the decode's examples).
    {
        O::HostedGame g = hosted;
        g.players = 1;
        g.openSlots = 5;
        g.attributes.clear();
        for (int id = 0; id < 12; ++id) {
            O::HostedGame::Attribute at;
            at.id = id;
            if (id == 0) {
                at.isText = true;
                at.text = "fthdgn";
            }
            at.number = id == 4 ? 3 : id == 3 ? 2 : id == 11 ? 1 : 0;
            g.attributes.push_back(at);
        }
        O::HostingReports q(game, master, hooks);
        q.start(g);
        sent.clear();
        const uint8_t basic[] = {0xfe, 0xfd, 0,    0x11, 0x22, 0x33, 0x44, 0x0a, 0x32, 0x33,
                                 0x34, 0x35, 0x36, 0x37, 0x38, 0x3a, 0x39, 0x41, 0,    0};
        q.receive({0x05050505, 1234}, basic, sizeof basic);
        const std::vector<uint8_t> wantBasic = {0x00, 0x11, 0x22, 0x33, 0x44, '1', 0,   '5', 0,   '0', 0,   '3', '0',
                                                '5',  '4',  '1',  '9',  '8',  '9', '6', 0,   'f', 't', 'h', 'd', 'g',
                                                'n',  0,    '0',  0,    '0',  0,   '3', 0,   '2', 0,   '1', 0};
        check(sent.size() == 1 && sent[0].data == wantBasic && sent[0].to == Address{0x05050505, 1234},
              "query: a basic query's reply, as the original's");
        sent.clear();
        const uint8_t full[] = {0xfe, 0xfd, 0, 0x11, 0x22, 0x33, 0x44, 0xff, 0xff, 0xff};
        q.receive({0x05050505, 1234}, full, sizeof full);
        const auto& r = sent[0].data;
        check(sent.size() == 1 && r.size() == 248 &&
                  std::vector<uint8_t>(r.end() - 7, r.end()) == std::vector<uint8_t>({0, 0, 0, 0, 0, 0, 0}),
              "query: a full query's reply, 248 bytes as the original's");
    }

    // The shutdown: statechanged 2 and a single 00 for the keys.
    sent.clear();
    answered.stop();
    check(sent.size() == 1 && field(fields(sent[0].data), "statechanged") == "2" &&
              field(fields(sent[0].data), "hostname") == "?" && sent[0].data.back() == 0,
          "hosting: the shutdown");

    // --- accounts ---
    check(O::AccountConnection::md5Hex("") == "d41d8cd98f00b204e9800998ecf8427e", "md5: the empty text");
    {
        using A = O::AccountConnection;
        const auto take = [](net::Stream& s) {
            std::vector<uint8_t> b;
            s.receive(b);
            return std::string(b.begin(), b.end());
        };
        auto [ours, server] = net::streamPair();
        A::Hooks h;
        h.random = [] { return 0u; };  // the client challenge: 32 'A's
        A account(std::move(ours), game, {"fthdgn", "Me@Example.com", "pass"}, false, h);
        account.update(0.016f);
        server->send(std::string("\\lc\\1\\challenge\\SERVERCHAL\\id\\1\\final\\"));
        account.update(0.016f);
        const std::string login = take(*server);
        const auto f = O::parseFields(login.substr(0, login.find("\\final\\")));
        const std::string cc(32, 'A');
        check(!f.empty() && f[0].first == "login" && O::field(f, "challenge") == cc &&
                  O::field(f, "user") == "fthdgn@me@example.com",
              "accounts: the login (the email lower-cased)");
        check(O::field(f, "response") == A::loginHash("pass", "fthdgn@me@example.com", cc, "SERVERCHAL") &&
                  O::field(f, "firewall") == "1" && O::field(f, "port") == "0" && O::field(f, "productid") == "0" &&
                  O::field(f, "gamename") == "juicedpc" && O::field(f, "namespaceid") == "0" &&
                  O::field(f, "id") == "1",
              "accounts: the login's fields");
        check(account.state() == A::State::LoggingIn, "accounts: logging in");
        server->send("\\lc\\2\\sesskey\\4242\\userid\\5\\profileid\\7\\proof\\" +
                     A::loginHash("pass", "fthdgn@me@example.com", "SERVERCHAL", cc) + "\\id\\1\\final\\");
        account.update(0.016f);
        check(account.state() == A::State::LoggedIn && account.profileId() == 7, "accounts: logged in with the proof");
        check(take(*server) == "\\inviteto\\\\sesskey\\4242\\products\\10362\\final\\",
              "accounts: the invitable games sent");
        account.setStatus(1, "Online", "");
        check(take(*server) == "\\status\\1\\sesskey\\4242\\statstring\\Online\\locstring\\\\final\\",
              "accounts: the status");
        account.setStatus(1, "Online", "");
        check(take(*server).empty(), "accounts: an unchanged status is not sent");
        server->send(std::string("\\bm\\102\\f\\99\\msg\\x\\final\\"));
        account.update(0.016f);
        check(take(*server) == "\\bm\\103\\sesskey\\4242\\t\\99\\msg\\1\\final\\", "accounts: a ping answered");
        server->send(std::string("\\error\\\\err\\6\\fatal\\\\errmsg\\Someone else\\final\\"));
        account.update(0.016f);
        check(account.state() == A::State::Failed && account.errorCode() == 6, "accounts: an error ends it");
    }
    {
        using A = O::AccountConnection;
        auto [ours, server] = net::streamPair();
        A account(std::move(ours), game, {"fthdgn", "me@example.com", "pass"}, false, {});
        server->send(std::string("\\lc\\1\\challenge\\X\\id\\1\\final\\"));
        account.update(0.016f);
        server->send(std::string("\\lc\\2\\sesskey\\1\\proof\\0000\\id\\1\\final\\"));
        account.update(0.016f);
        check(account.state() == A::State::Failed && account.errorCode() == A::kBadProof, "accounts: a wrong proof");

        auto [ours2, server2] = net::streamPair();
        A created(std::move(ours2), game, {"fthdgn", "me@example.com", "pass"}, true, {});
        server2->send(std::string("\\lc\\1\\challenge\\X\\id\\1\\final\\"));
        created.update(0.016f);
        std::vector<uint8_t> b;
        server2->receive(b);
        const std::string nu(b.begin(), b.end());
        check(nu.rfind("\\newuser\\\\email\\me@example.com\\nick\\fthdgn\\passwordenc\\", 0) == 0 &&
                  nu.find("\\uniquenick\\\\id\\1\\final\\") != std::string::npos,
              "accounts: the new account's message");
        server2->send(std::string("\\nur\\\\userid\\5\\profileid\\7\\id\\1\\final\\"));
        created.update(0.016f);
        b.clear();
        server2->receive(b);
        check(std::string(b.begin(), b.end()).rfind("\\login\\", 0) == 0 && created.state() == A::State::LoggingIn,
              "accounts: made, then the login");

        auto [ours3, server3] = net::streamPair();
        A silent(std::move(ours3), game, {"a", "b@c", "d"}, false, {});
        for (int i = 0; i < 60 * 31; ++i) silent.update(1.0f / 60);
        check(silent.state() == A::State::Failed && silent.errorCode() == A::kTimedOut, "accounts: a silent server");
    }

    // --- NAT negotiation: two machines, a stand-in for natneg1 and natneg2 ---
    {
        test::Network network;
        struct Machine {
            test::Network::Endpoint game, own;
        };
        test::Network::Endpoint natneg1, natneg2;
        Machine m[2];
        const auto attach = [&](test::Network::Endpoint& e, Address at) {
            e.network = &network;
            e.self = at;
            network.endpoints[{at.ip, at.port}] = &e;
        };
        attach(natneg1, {0x0b000001, 27901});
        attach(natneg2, {0x0b000002, 27901});
        attach(m[0].game, {0x01010101, 8667});
        attach(m[0].own, {0x01010101, 50000});
        attach(m[1].game, {0x02020202, 8667});
        attach(m[1].own, {0x02020202, 50001});
        const Address servers[2] = {natneg1.self, natneg2.self};
        std::vector<O::NatNegotiation> n;
        for (int i = 0; i < 2; ++i) {
            O::NatNegotiation::Hooks h;
            h.sendFromGame = [&, i](const Address& to, const std::vector<uint8_t>& d) {
                return m[i].game.send(to, d.data(), d.size());
            };
            h.own = &m[i].own;
            h.localAddress = 0xc0a80000u + uint32_t(i);
            h.gamePort = 8667;
            n.emplace_back(game, servers, 0xcafe0001u, uint8_t(i), h);
        }
        // The stand-in: acks every INIT; once both machines' game-socket INIT
        // (port type 0) came, sends each a CONNECT with the other's address.
        Address seen[2] = {};
        int inits = 0;
        bool connected = false;
        const auto serve = [&](test::Network::Endpoint& server) {
            Address from;
            std::vector<uint8_t> d;
            while (server.receive(from, d)) {
                if (d.size() < 0x15 || d[7] != 0) continue;
                ++inits;
                std::vector<uint8_t> ack(d.begin(), d.begin() + 12);
                ack[7] = 1;
                ack.resize(0x15, 0);
                ack[0x0c] = d[0x0c];
                server.send(from, ack.data(), ack.size());
                if (d[0x0c] == 0) seen[d[0x0d]] = from;
            }
            if (!connected && seen[0].ip && seen[1].ip) {
                connected = true;
                for (int i = 0; i < 2; ++i) {
                    const Address other = seen[1 - i];
                    std::vector<uint8_t> c = {0xfd, 0xfc, 0x1e, 0x66, 0x6a, 0xb2, 2, 5, 0xca, 0xfe, 0x00, 0x01};
                    for (int s2 = 24; s2 >= 0; s2 -= 8) c.push_back(uint8_t(other.ip >> s2));
                    c.push_back(uint8_t(other.port >> 8));
                    c.push_back(uint8_t(other.port));
                    c.push_back(0);
                    c.push_back(0);
                    server.send(seen[i], c.data(), c.size());
                }
            }
        };
        for (int frame = 0; frame < 600; ++frame) {
            serve(natneg1);
            serve(natneg2);
            for (int i = 0; i < 2; ++i) {
                Address from;
                std::vector<uint8_t> d;
                while (m[i].game.receive(from, d)) n[i].receive(from, d.data(), d.size());
                n[i].update(1.0f / 60);
            }
        }
        check(inits >= 6, "natneg: three INITs from each machine");
        check(n[0].result() == O::NatNegotiation::Result::Done && n[1].result() == O::NatNegotiation::Result::Done,
              "natneg: both done");
        check(n[0].reached() == m[1].game.self && n[1].reached() == m[0].game.self,
              "natneg: each reached the other's game socket");

        test::Network quiet;
        test::Network::Endpoint lonelyGame, lonelyOwn;
        lonelyGame.network = lonelyOwn.network = &quiet;
        O::NatNegotiation::Hooks h;
        h.own = &lonelyOwn;
        O::NatNegotiation alone(game, servers, 1, 0, h);
        for (int i = 0; i < 60 * 17; ++i) alone.update(1.0f / 60);
        check(alone.result() == O::NatNegotiation::Result::Failed && alone.failure() == 2,
              "natneg: no servers: fails after the INIT tries (about 16 s)");
    }

    // --- the server list, against the decode's examples ---
    {
        using SL = O::ServerList;
        std::unique_ptr<net::Stream> serverEnd;
        SL list(
            game,
            [&] {
                auto [ours, theirs] = net::streamPair();
                serverEnd = std::move(theirs);
                return std::move(ours);
            },
            [] { return 17u; });
        const auto take = [](net::Stream& st) {
            std::vector<uint8_t> b;
            st.receive(b);
            return b;
        };
        // The stand-in's reply: the cipher's header (n 2, 14 salt bytes),
        // then `plain` enciphered for the request's challenge, in two pieces.
        const auto reply = [&](const std::vector<uint8_t>& request, const std::vector<uint8_t>& plain) {
            const uint8_t* challenge = &request[9 + 2 * (game.name.size() + 1)];
            std::vector<uint8_t> salt;
            for (uint8_t k = 0x10; k <= 0x1d; ++k) salt.push_back(k);
            O::GoaCipher cipher(game.secretKey, challenge, salt);
            std::vector<uint8_t> body = plain;
            cipher.encrypt(body.data(), body.size());
            std::vector<uint8_t> first = {0xec, uint8_t(salt.size() ^ 0xea)};
            first.insert(first.end(), salt.begin(), salt.end());
            first.insert(first.end(), body.begin(), body.begin() + 20);
            serverEnd->send(first.data(), first.size());
            list.update(0.016f);
            serverEnd->send(body.data() + 20, body.size() - 20);
        };
        list.search("key52 = 0 and key56 = 0 and key50 >= 1", {"key50", "key54"});
        list.update(0.016f);
        const std::vector<uint8_t> request = take(*serverEnd);
        uint8_t c[8];
        std::copy(request.begin() + 27, request.begin() + 35, c);
        check(request == SL::request(game, c, "key52 = 0 and key56 = 0 and key50 >= 1", "\\key50\\key54", 0) &&
                  request[0] == 0 && request[1] == request.size() && request[2] == 0 && request[3] == 1 &&
                  request[4] == 3,
              "server list: the request (00 01 03, names, challenge, filter, fields, options)");
        bool printable = true;
        for (uint8_t k : c) printable = printable && k >= 33 && k < 126;
        check(printable, "server list: a printable challenge");
        const std::vector<uint8_t> example1 = {0x05, 0x06, 0x07, 0x08, 0x21, 0xDB, 0x02, 0x01, 0x6B, 0x65, 0x79, 0x35,
                                               0x30, 0x00, 0x00, 0x6B, 0x65, 0x79, 0x35, 0x34, 0x00, 0x00, 0x43, 0x01,
                                               0x02, 0x03, 0x04, 0x0A, 0x00, 0x00, 0x02, 0x03, 0xFF, 0x66, 0x74, 0x68,
                                               0x64, 0x67, 0x6E, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF};
        reply(request, example1);
        list.update(0.016f);
        const auto& sv = list.servers();
        check(list.done() && !list.failed() && list.ourPublicIp() == 0x05060708u && sv.size() == 1 &&
                  sv[0].publicAddress == Address{0x01020304, 8667} && sv[0].privateIp == 0x0a000002u &&
                  sv[0].privatePort == 8667 && sv[0].flags == 0x43 && sv[0].number("key50") == 3 &&
                  sv[0].values.at("key54") == "fthdgn",
              "server list: the decode's example 1 read (deciphered in two pieces)");
        check(serverEnd->state() == net::Stream::State::Closed, "server list: closed after the list");

        list.search("", {"key50", "key54"});
        list.update(0.016f);
        const std::vector<uint8_t> example2 = {0x05, 0x06, 0x07, 0x08, 0x21, 0xDB, 0x02, 0x01, 0x6B, 0x65, 0x79, 0x35,
                                               0x30, 0x00, 0x00, 0x6B, 0x65, 0x79, 0x35, 0x34, 0x00, 0x01, 0x66, 0x74,
                                               0x68, 0x64, 0x67, 0x6E, 0x00, 0x43, 0x01, 0x02, 0x03, 0x04, 0x0A, 0x00,
                                               0x00, 0x02, 0x03, 0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF};
        reply(take(*serverEnd), example2);
        list.update(0.016f);
        check(list.done() && list.servers().size() == 1 && list.servers()[0].values.at("key54") == "fthdgn",
              "server list: example 2, a popular value by its index");

        // One game's keys again: a connection with no list, then pushes.
        list.askAgain({0x01020304, 8667});
        list.update(0.016f);
        const std::vector<uint8_t> asked = take(*serverEnd);
        const size_t requestSize = size_t(asked[0] << 8 | asked[1]);
        check(asked.size() == requestSize + 9 && asked[requestSize - 1] == 2 &&
                  std::vector<uint8_t>(asked.begin() + std::ptrdiff_t(requestSize), asked.end()) ==
                      std::vector<uint8_t>({0, 9, 1, 1, 2, 3, 4, 0x21, 0xdb}),
              "server list: asking again (options 2, then 00 09 01 ip port)");
        std::vector<uint8_t> pushes = {0x05, 0x06, 0x07, 0x08, 0x21, 0xDB};
        const std::vector<uint8_t> keyList = {0x00, 0x12, 0x01, 0x02, 0x01, 'k', 'e', 'y', '5',
                                              '0',  0x00, 0x00, 'k',  'e',  'y', '5', '4', 0x00};
        pushes.insert(pushes.end(), keyList.begin(), keyList.end());
        const std::vector<uint8_t> example3 = {0x00, 0x14, 0x02, 0x43, 0x01, 0x02, 0x03, 0x04, 0x0A, 0x00,
                                               0x00, 0x02, 0x05, 0x66, 0x74, 0x68, 0x64, 0x67, 0x6E, 0x00};
        pushes.insert(pushes.end(), example3.begin(), example3.end());
        reply(asked, pushes);
        list.update(0.016f);
        check(list.servers().size() == 1 && list.servers()[0].number("key50") == 5,
              "server list: a pushed game (example 3) updates it");
        list.sendTo({0x01020304, 8667}, {0xfd, 0xfc, 0x1e, 0x66, 0x6a, 0xb2, 0, 0, 0, 7});
        list.update(0.016f);
        const std::vector<uint8_t> toServer = take(*serverEnd);
        check(toServer == std::vector<uint8_t>({0x00, 0x13, 0x02, 1, 2, 3, 4, 0x21, 0xdb, 0xfd, 0xfc, 0x1e, 0x66, 0x6a,
                                                0xb2, 0, 0, 0, 7}),
              "server list: a NAT cookie to a game (00 13 02 ip port FD FC ...)");
    }

    // --- searching: the filter, the entries ---
    {
        O::CareerCriteria career;
        career.lower = 5;
        career.upper = 2;
        career.criteriaType = 2;
        career.criteria = 4;
        career.team = 2;
        check(O::GameSearch::careerFilter(career, false) ==
                  "key52 = 0 and key56 = 1 and key50 >= 1 and key62 <= 5 and key61 >= 2 and key63 = 2 and key64 = 4 "
                  "and key59 = 0 and key60 = 2",
              "search: a career game's filter (classes overlapping, the pink slip always)");
        O::ArcadeCriteria c;
        c.minPlayers = 2;
        c.group = 3;
        check(O::GameSearch::arcadeFilter(c, true) ==
                  "key52 = 0 and key56 = 0 and key50 >= 2 and key51 > 0 and key58 = 3",
              "search: the arcade filter (any criteria left out)");
        std::unique_ptr<net::Stream> serverEnd;
        O::ServerList list(
            game,
            [&] {
                auto [ours, theirs] = net::streamPair();
                serverEnd = std::move(theirs);
                return std::move(ours);
            },
            [] { return 3u; });
        O::GameSearch search(list);
        search.searchArcade(O::ArcadeCriteria{}, false);
        list.update(0.016f);
        std::vector<uint8_t> request;
        serverEnd->receive(request);
        // The list: keys 50, 51, 55 (bytes) and 54 (text); three games: one
        // racing, one waiting, one full (open slots 0: not valid).
        std::vector<uint8_t> plain = {9, 9, 9, 9, 0x21, 0xdb, 4};
        for (const char* k : {"key50", "key51", "key55"}) {
            plain.push_back(1);
            plain.insert(plain.end(), k, k + 5);
            plain.push_back(0);
        }
        plain.push_back(0);
        for (const char* k : {"key54"}) plain.insert(plain.end(), k, k + 6);
        plain.push_back(0);  // no popular texts
        const auto game_ = [&](uint8_t last, uint8_t players, uint8_t open, uint8_t racing, const char* name) {
            plain.insert(plain.end(), {0x41, 1, 1, 1, last, players, open, racing, 0xff});
            plain.insert(plain.end(), name, name + std::strlen(name) + 1);
        };
        game_(1, 2, 4, 1, "racer");
        game_(2, 1, 5, 0, "waiter");
        game_(3, 6, 0, 0, "full");
        plain.insert(plain.end(), {0, 0xff, 0xff, 0xff, 0xff});
        const uint8_t* challenge = &request[9 + 2 * (game.name.size() + 1)];
        std::vector<uint8_t> salt = {1, 2, 3};
        O::GoaCipher cipher(game.secretKey, challenge, salt);
        cipher.encrypt(plain.data(), plain.size());
        std::vector<uint8_t> wire = {0xec, uint8_t(3 ^ 0xea), 1, 2, 3};
        wire.insert(wire.end(), plain.begin(), plain.end());
        serverEnd->send(wire.data(), wire.size());
        search.update(0.016f);
        const auto& f = search.found();
        check(search.done() && f.size() == 3 && f[0].valid && f[1].valid && !f[2].valid && f[1].name == "waiter" &&
                  f[0].marks() == 5,
              "search: the games kept, valid by players and open slots, 5 marks from the list");
        check(search.preferred() == 1, "search: quick match takes the first valid game not racing");
        // One game asked for again (a friend's): its full rules pushed.
        search.searchAt({0x01010109, 8667});
        list.update(0.016f);
        std::vector<uint8_t> asked;
        serverEnd->receive(asked);
        // A connection of its own with no list (options 2): the header, our
        // address, then the push.
        const size_t requestSize = size_t(asked[0]) << 8 | asked[1];
        const uint8_t* challenge2 = &asked[9 + 2 * (game.name.size() + 1)];
        O::GoaCipher cipher2(game.secretKey, challenge2, salt);
        std::vector<uint8_t> head = {9, 9, 9, 9, 0x21, 0xdb};
        std::vector<uint8_t> rec = {0x80 | 0x10 | 0x01, 1, 1, 1, 9, 0x21, 0xdb};
        for (const char* t : {"key54", "pal", "key53", "7", "key50", "1", "key51", "5", ""}) {
            rec.insert(rec.end(), t, t + std::strlen(t) + 1);
        }
        std::vector<uint8_t> push = {0, uint8_t(rec.size() + 3), 2};
        push.insert(push.end(), rec.begin(), rec.end());
        head.insert(head.end(), push.begin(), push.end());
        cipher2.encrypt(head.data(), head.size());
        std::vector<uint8_t> wire2 = {0xec, uint8_t(3 ^ 0xea), 1, 2, 3};
        wire2.insert(wire2.end(), head.begin(), head.end());
        serverEnd->send(wire2.data(), wire2.size());
        search.update(0.016f);
        const uint8_t* again = asked.data() + requestSize;
        check(asked.size() == requestSize + 9 && again[2] == 1 && search.done() && search.found().size() == 1 &&
                  search.found()[0].name == "pal" && search.found()[0].sessionId == 7 && search.found()[0].valid,
              "search: one game asked for by its address, found from its rules");
    }

    // --- online play: the names, then hosting through the master ---
    {
        FakeNetwork n;
        const O::Servers servers = O::Servers::forDomain(game, "example.org");
        n.names = {{servers.master, 0x0b000001},
                   {servers.natneg1, 0x0b000002},
                   {servers.natneg2, 0x0b000003},
                   {servers.list, 0x0b000004}};
        test::Network::Endpoint& masterEnd = n.serverAt({0x0b000001, 27900});
        test::Network::Endpoint& search = n.serverAt({0x0a000002, 8666});
        test::Network::Endpoint& gamePort = n.serverAt({0x0a000002, 8667});
        net::lan::LanTransport::Hooks lh;
        lh.random = [] { return 5u; };
        net::lan::LanTransport lan(search, gamePort, lh);
        O::OnlinePlay::Hooks ph;
        ph.random = [] { return 0x11223344u; };
        ph.localAddressToward = [](uint32_t) { return 0x0a000002u; };
        O::OnlinePlay play(n, game, servers, lan, ph);
        play.update(0.016f);
        check(play.ready() && !play.failed(), "online play: the servers' names looked up");
        lan.host(u"fthdgn", 1, 6);
        play.host(hosted);
        play.update(0.016f);
        Address from;
        std::vector<uint8_t> beat;
        check(masterEnd.receive(from, beat) && beat[0] == 3 && from == Address{0x0a000002, 8667} &&
                  field(fields(beat), "localip0") == "10.0.0.2",
              "online play: the heartbeat to the master, from the game port");
        check(!play.listed(), "online play: not listed before the challenge");
        std::vector<uint8_t> ch = {0xfe, 0xfd, 1, beat[1], beat[2], beat[3], beat[4]};
        const std::string text = "XYZ010203041388";
        ch.insert(ch.end(), text.begin(), text.end());
        ch.push_back(0);
        masterEnd.send({0x0a000002, 8667}, ch.data(), ch.size());
        lan.update(0.016f);
        play.update(0.016f);
        check(play.listed() && play.matchmaking()->ourPublicIp() == 0x04030201u,
              "online play: listed once the master's challenge came");
        FakeNetwork none;
        O::OnlinePlay nowhere(none, game, servers, lan, ph);
        nowhere.update(0.016f);
        check(nowhere.failed(), "online play: unknown names fail");
    }

    // --- matchmaking: a host and two joiners behind one router ---
    {
        using net::lan::LanEvent;
        using net::lan::LanTransport;
        test::Network network;
        struct Machine {
            test::Network::Endpoint search, gamePort;
            std::unique_ptr<LanTransport> lan;
            std::unique_ptr<O::Matchmaking> match;
            std::vector<LanEvent> events;
        };
        Machine m[3];
        const uint32_t ips[3] = {0x01010101, 0x0a000002, 0x0a000003};  // the host; two clients on one LAN
        uint32_t seed = 7;
        for (int i = 0; i < 3; ++i) {
            for (auto* e : {&m[i].search, &m[i].gamePort}) e->network = &network;
            m[i].search.self = {ips[i], 8666};
            m[i].gamePort.self = {ips[i], 8667};
            network.endpoints[{ips[i], 8666}] = &m[i].search;
            network.endpoints[{ips[i], 8667}] = &m[i].gamePort;
            LanTransport::Hooks h;
            h.random = [&seed] { return seed = seed * 1103515245u + 12345u; };
            m[i].lan = std::make_unique<LanTransport>(m[i].search, m[i].gamePort, h);
            O::Matchmaking::Hooks mh;
            mh.random = h.random;
            mh.privateIp = ips[i];
            m[i].match = std::make_unique<O::Matchmaking>(*m[i].lan, mh);
        }
        const auto run = [&](int frames) {
            for (int f = 0; f < frames; ++f) {
                for (auto& x : m) {
                    x.lan->update(1.0f / 60);
                    x.match->update(1.0f / 60);
                    for (auto& e : x.lan->takeEvents()) x.events.push_back(e);
                }
            }
        };
        const auto has = [](const Machine& x, LanEvent::Kind k) {
            for (const auto& e : x.events) {
                if (e.kind == k) return true;
            }
            return false;
        };
        m[0].lan->host(u"fthdgn", 1, 3);
        O::ListedGame listed;
        listed.publicAddress = {ips[0], 8667};
        listed.flags = 1;  // reached directly
        m[1].match->join(listed, 1, 0x02020202);
        run(10);
        check(has(m[1], LanEvent::Kind::Joined) && m[0].lan->machines().size() == 1, "matchmaking: a direct join");
        m[2].match->join(listed, 1, 0x02020202);
        run(10);
        check(has(m[2], LanEvent::Kind::Joined) && m[0].lan->machines().size() == 2, "matchmaking: a second join");
        check(m[1].lan->machines().size() == 2 && m[2].lan->machines().size() == 2,
              "matchmaking: the two clients, behind one router, know each other");

        // A third joiner: no room (most 3).
        test::Network::Endpoint s4, g4;
        s4.network = g4.network = &network;
        s4.self = {0x03030303, 8666};
        g4.self = {0x03030303, 8667};
        network.endpoints[{s4.self.ip, 8666}] = &s4;
        network.endpoints[{g4.self.ip, 8667}] = &g4;
        LanTransport t4(s4, g4, {});
        O::Matchmaking mm4(t4, {});
        std::vector<LanEvent> e4;
        mm4.join(listed, 1, 0x03030303);
        for (int f = 0; f < 10; ++f) {
            run(1);
            t4.update(1.0f / 60);
            mm4.update(1.0f / 60);
            for (auto& e : t4.takeEvents()) e4.push_back(e);
        }
        bool refused = false;
        for (const auto& e : e4) refused |= e.kind == LanEvent::Kind::Refused;
        check(refused, "matchmaking: a full game refuses");
    }
    {
        const auto j = O::Matchmaking::joinMessage(true, {0x02020202, 8667}, {0x0a000002, 8667}, 1);
        check(j.size() == 0x2c && j[0] == 0xd2 && j[1] == 0xc8 && j[2] == 0x2a && j[3] == 0 && j[4] == 1 && j[8] == 2 &&
                  j[0xa] == 0x21 && j[0xb] == 0xdb && j[0xc] == 2 && j[0x28] == 1,
              "matchmaking: the JOIN's bytes");
        const auto n = O::Matchmaking::negotiateMessage(0x11223344, 5, 2, 1);
        check(n.size() == 0x14 && n[3] == 2 && n[4] == 0x44 && n[8] == 5 && n[0xc] == 2 && n[0x10] == 1,
              "matchmaking: the NEGOTIATE's bytes");
    }

    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
