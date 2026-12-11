#pragma once

// A GameSpy account's connection (GP, the "connection manager";
// docs/formats/online.md, "Accounts"): logging in, or making the account
// and then logging in, the player's status, logging out. Polled from the
// frame over a Stream; it never waits (the original's login does, inside
// one frame and without end).

#include "net/online/gamespy.h"
#include "net/tcp_stream.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace net::online {

struct Credentials {
    std::string nick;
    std::string email;
    std::string password;
};

// A message of the protocol: `\key\value\key\value...` (the first key's value
// may be empty: `\login\\challenge\...`).
using Fields = std::vector<std::pair<std::string, std::string>>;
std::string field(const Fields& fields, const std::string& key);
Fields parseFields(const std::string& message);

class AccountConnection {
public:
    enum class State { Connecting, LoggingIn, LoggedIn, Failed };
    // The original's error codes that lead to its own messages (the server's
    // `\err\`, and these of the client's own).
    static constexpr int kSocketError = 5, kServerClosed = 7, kBadProof = 0x108, kTimedOut = -1;

    struct Hooks {
        std::function<uint32_t()> random;  // the client challenge's characters
    };

    // `stream` is connecting to the accounts server; `create` makes the
    // account first.
    AccountConnection(std::unique_ptr<Stream> stream, const Game& game, Credentials credentials, bool create,
                      Hooks hooks);

    void update(float seconds);
    State state() const { return state_; }
    // When Failed: the code (the server's, or one above) and the server's text.
    int errorCode() const { return errorCode_; }
    const std::string& errorText() const { return errorText_; }
    uint32_t profileId() const { return profileId_; }

    // The player's status (0 offline, 1 online, 2 playing) with its two
    // texts; sent only when something changed, as the original does.
    void setStatus(int status, const std::string& statusText, const std::string& location);
    // Logging out and closing the connection.
    void logout();

    // --- friends (docs/formats/online.md, "Friends") ---
    // A buddy message from the server (`\bm\`): its type and sender.
    struct BuddyMessage {
        int type = 0;
        uint32_t from = 0;
        std::string message;
    };
    // The buddy messages come since the last call (types 2, 100, 101; the
    // 102 pings are answered here).
    std::vector<BuddyMessage> takeBuddyMessages() { return std::move(buddyMessages_); }
    // A profile's nickname asked for (`\getprofile\`); the answers, by profile.
    void askProfile(uint32_t profile);
    std::vector<std::pair<uint32_t, std::string>> takeProfileNames() { return std::move(profileNames_); }
    void addBuddy(uint32_t profile);                                // a friend request, no reason
    void authorizeBuddy(uint32_t profile, const std::string& sig);  // accepting one
    void deleteBuddy(uint32_t profile);
    void invite(uint32_t profile, const std::string& location);  // to Juiced's game

    // The pieces of the login, for tests.
    static std::string md5Hex(const std::string& text);
    static std::string loginHash(const std::string& password, const std::string& user, const std::string& first,
                                 const std::string& second);
    static std::string encodePassword(const std::string& password);

private:
    // The original has no time-out; Engstrom gives up on a silent server.
    static constexpr float kGivesUp = 30.0f;

    void handle(const std::string& message);
    void sendLogin();
    void fail(int code, std::string text);
    std::string user() const { return credentials_.nick + "@" + credentials_.email; }

    std::unique_ptr<Stream> stream_;
    Game game_;
    Credentials credentials_;
    bool create_;
    Hooks hooks_;
    State state_ = State::Connecting;
    float waited_ = 0;
    bool everOpen_ = false;
    std::string received_;
    std::string serverChallenge_, clientChallenge_;
    uint32_t sessionKey_ = 0, userId_ = 0, profileId_ = 0;
    int errorCode_ = 0;
    std::string errorText_;
    bool statusSent_ = false;
    int lastStatus_ = 0;
    std::string lastStatusText_, lastLocation_;
    std::vector<BuddyMessage> buddyMessages_;
    std::vector<std::pair<uint32_t, std::string>> profileNames_;
    int nextOperation_ = 2;  // the login is 1
};

} // namespace net::online
