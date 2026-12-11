#include "net/online/online_login.h"

#include "core/log.h"

namespace net::online {

Login::Login(Network& network, const Game& game, const Servers& servers, Credentials credentials, bool create,
             std::function<uint32_t()> random)
    : network_(network),
      game_(game),
      servers_(servers),
      credentials_(std::move(credentials)),
      create_(create),
      random_(std::move(random)) {
    availableName_ = network_.lookUp(servers_.available);
    accountsName_ = network_.lookUp(servers_.accounts);
}

int Login::lineFor(int code) {
    // The original's error code -> its login state -> its text.
    switch (code) {
        case 4:
        case 0x104:
        case 0x202:
            return kBadPassword;
        case 0x102:
        case 0x201:
            return kBadNick;
        case 0x103:
            return kBadEmail;
        case 0x105:
            return kUnknownProfile;
        case 0x106:
            return kDeletedProfile;
        case 0x108:
            return kNotAuthenticated;
        default:
            // 0x107 and the rest; the states the original then waits in for
            // ever (6, 7) Engstrom ends here too.
            return kFailedToConnect;
    }
}

void Login::fail(int line) {
    result_ = Result::Failed;
    failedLine_ = line;
    account_.reset();
    availability_.reset();
    availableSocket_.reset();
}

void Login::update(float seconds) {
    if (result_ != Result::Working) return;

    // The availability check first.
    if (!availability_) {
        if (!availableName_->done()) return;
        const uint32_t ip = availableName_->ip();
        if (!ip) {
            core::logWarning("online: " + servers_.available + " is not known");
            return fail(kFailedToConnect);
        }
        availableSocket_ = network_.openDatagrams();
        if (!availableSocket_) return fail(kFailedToConnect);
        availability_ = std::make_unique<Availability>(game_, *availableSocket_, Address{ip, Servers::kAvailablePort});
    }
    if (!account_) {
        availability_->update(seconds);
        switch (availability_->result()) {
            case Availability::Result::Waiting:
                return;
            case Availability::Result::Available:
                break;
            default:
                // (The original waits for ever here.)
                core::logWarning("online: the service says it is not available");
                return fail(kFailedToConnect);
        }
        if (!accountsName_->done()) return;
        const uint32_t ip = accountsName_->ip();
        if (!ip) {
            core::logWarning("online: " + servers_.accounts + " is not known");
            return fail(kFailedToConnect);
        }
        auto stream = network_.connect({ip, Servers::kAccountsPort});
        if (!stream) return fail(kFailedToConnect);
        account_ = std::make_unique<AccountConnection>(std::move(stream), game_, credentials_, create_,
                                                       AccountConnection::Hooks{random_});
    }
    account_->update(seconds);
    if (account_->state() == AccountConnection::State::LoggedIn) {
        result_ = Result::LoggedIn;
        account_->setStatus(1, "Online", "");
    } else if (account_->state() == AccountConnection::State::Failed) {
        fail(lineFor(account_->errorCode()));
    }
}

} // namespace net::online
