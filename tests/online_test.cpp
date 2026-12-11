// The online services against stand-ins (docs/formats/online.md): the
// servers' names, the availability check, the hosting reports with a fake
// master (heartbeats, timings, the challenge, echoes, client messages).

#include "net/online/availability.h"
#include "net/online/gamespy.h"
#include "net/online/hosting_reports.h"
#include "test_network.h"

#include <cstdio>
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
    check(gotIp == 0x01020304u && gotPort == 5000, "challenge: our public address read");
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

    // The shutdown: statechanged 2 and a single 00 for the keys.
    sent.clear();
    answered.stop();
    check(sent.size() == 1 && field(fields(sent[0].data), "statechanged") == "2" &&
              field(fields(sent[0].data), "hostname") == "?" && sent[0].data.back() == 0,
          "hosting: the shutdown");

    std::printf(failures ? "%d failed\n" : "all passed\n", failures);
    return failures ? 1 : 0;
}
