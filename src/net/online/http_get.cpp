#include "net/online/http_get.h"

// docs/formats/online.md, "Leaderboards".

#include "core/log.h"

#include <cstdlib>
#include <vector>

namespace net::online {

HttpGet::HttpGet(Network& network, const std::string& host, const std::string& target, uint16_t port)
    : network_(network), host_(host), target_(target), port_(port), lookup_(network.lookUp(host)) {
    if (!lookup_) state_ = State::Failed;
}

void HttpGet::finish() {
    // `HTTP/1.x <status> ...`, headers, a blank line, the body.
    const size_t lineEnd = received_.find("\r\n");
    const size_t space = received_.find(' ');
    const size_t headersEnd = received_.find("\r\n\r\n");
    if (received_.rfind("HTTP/", 0) != 0 || lineEnd == std::string::npos || space == std::string::npos ||
        headersEnd == std::string::npos) {
        state_ = State::Failed;
        return;
    }
    status_ = std::atoi(received_.c_str() + space + 1);
    body_ = received_.substr(headersEnd + 4);
    state_ = State::Done;
}

void HttpGet::update(float seconds) {
    if (state_ != State::Working) return;
    waited_ += seconds;
    if (waited_ > kGivesUp) {
        core::logWarning("online: " + host_ + " did not answer");
        if (stream_) stream_->close();
        state_ = State::Failed;
        return;
    }
    if (!stream_) {
        if (!lookup_->done()) return;
        if (lookup_->ip() == 0) {
            core::logWarning("online: " + host_ + " is not known");
            state_ = State::Failed;
            return;
        }
        stream_ = network_.connect({lookup_->ip(), port_});
        if (!stream_) {
            state_ = State::Failed;
            return;
        }
    }
    const Stream::State link = stream_->state();
    if (link == Stream::State::Open) {
        everOpen_ = true;
        if (!sent_) {
            stream_->send("GET " + target_ + " HTTP/1.0\r\nHost: " + host_ + "\r\nConnection: close\r\n\r\n");
            sent_ = true;
        }
    }
    std::vector<uint8_t> bytes;
    stream_->receive(bytes);
    received_.append(bytes.begin(), bytes.end());
    if (received_.size() > kMostBytes) {
        stream_->close();
        state_ = State::Failed;
        return;
    }
    // Closed once all it sent is read.
    if (stream_->state() == Stream::State::Closed) {
        if (everOpen_ && sent_)
            finish();
        else
            state_ = State::Failed;
    }
}

std::string leaderboardPath(const std::string& game, int board, uint32_t profile, int rows) {
    return "/" + game + "/leaderboard.asp?leaderboard=" + std::to_string(board) + "&pid=" + std::to_string(profile) +
           "&rows=" + std::to_string(rows) + "&v=3";
}

std::string recordsPath(const std::string& game, int board) {
    return "/" + game + "/records.asp?v=2&leaderboard=" + std::to_string(board);
}

std::string leaderboardPagePath(const std::string& game, int board) {
    return "/" + game + "/leaderboard_" + std::to_string(board) + ".html";
}

std::string userStatsPath(const std::string& game, int board, const std::vector<uint32_t>& profiles) {
    std::string path =
        "/" + game + "/userstats.asp?" + (board == 1 ? std::string("v=2&ps=1&lb=1") : "lb=" + std::to_string(board));
    for (size_t i = 0; i < profiles.size(); ++i) {
        path += "&pid" + std::to_string(i) + "=" + std::to_string(profiles[i]);
    }
    return path;
}

} // namespace net::online
