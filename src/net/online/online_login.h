#pragma once

// Going online (docs/formats/online.md, "Logging in"): the servers' names
// looked up, the service's availability asked, then the account's
// connection logs in (or makes the account first). Polled; it never waits.
// A failure gives the line of english.txt the original shows for it.

#include "net/online/accounts.h"
#include "net/online/availability.h"
#include "net/online/gamespy.h"
#include "net/online/online_network.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace net::online {

class Login {
public:
    enum class Result { Working, LoggedIn, Failed };

    // The original's texts (english.txt lines).
    static constexpr int kFailedToConnect = 770, kBadNick = 765, kBadEmail = 766, kBadPassword = 1637;
    static constexpr int kUnknownProfile = 768, kDeletedProfile = 769, kNotAuthenticated = 771;

    Login(Network& network, const Game& game, const Servers& servers, Credentials credentials, bool create,
          std::function<uint32_t()> random);

    void update(float seconds);
    Result result() const { return result_; }
    // When Failed: the english.txt line to show.
    int failedLine() const { return failedLine_; }

    // Once LoggedIn: the account's connection, for as long as the player is
    // online.
    std::unique_ptr<AccountConnection> takeAccount() { return std::move(account_); }

    // The line the original shows for an account error code.
    static int lineFor(int errorCode);

private:
    void fail(int line);

    Network& network_;
    Game game_;
    Servers servers_;
    Credentials credentials_;
    bool create_;
    std::function<uint32_t()> random_;
    Result result_ = Result::Working;
    int failedLine_ = 0;

    std::unique_ptr<NameLookup> availableName_, accountsName_;
    std::unique_ptr<Datagrams> availableSocket_;
    std::unique_ptr<Availability> availability_;
    std::unique_ptr<AccountConnection> account_;
};

} // namespace net::online
