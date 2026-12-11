#include "net/online/online_stats.h"

// docs/formats/online.md, "Stats" and "Leaderboards".

#include "core/log.h"

#include <cmath>

namespace net::online {

namespace {
// Engstrom's wait before connecting again (the original tries at once).
constexpr float kRetryAfter = 10.0f;
} // namespace

OnlineStats::OnlineStats(Network& network, const Game& game, const Servers& servers, Player player, uint32_t clockMs)
    : network_(network), game_(game), servers_(servers), player_(std::move(player)), nextGame_(clockMs) {
    records_[player_.profile];
}

void OnlineStats::begin(int board) {
    Step s;
    s.kind = Step::Kind::Begin;
    s.number = board;
    steps_.push_back(s);
}

void OnlineStats::set(int key, long long number) {
    Step s;
    s.kind = Step::Kind::Number;
    s.key = key;
    s.number = number;
    steps_.push_back(s);
}

void OnlineStats::setName() {
    Step s;
    s.kind = Step::Kind::Text;
    s.key = key::kName;
    s.text = player_.nick;
    steps_.push_back(s);
}

void OnlineStats::send() {
    if (steps_.empty()) return;
    waiting_.push_back(std::move(steps_));
    steps_.clear();
    flush();
}

void OnlineStats::flush() {
    if (!connection_ || connection_->state() != StatsConnection::State::Connected) return;
    for (const std::vector<Step>& steps : waiting_) {
        const uint32_t number = connection_->newGame();
        StatsGame g(StatsGame::gameChallenge(connection_->connectionId()));
        for (const Step& s : steps) {
            if (s.kind == Step::Kind::Begin) g.begin(player_.profile, player_.password, int(s.number));
            if (s.kind == Step::Kind::Number) g.set(s.key, s.number);
            if (s.kind == Step::Kind::Text) g.set(s.key, s.text);
        }
        connection_->sendResults(number, g.dump());
    }
    waiting_.clear();
}

void OnlineStats::update(float seconds) {
    // The connection: made, and made again once it drops.
    if (connection_ && connection_->state() == StatsConnection::State::Failed) {
        connection_.reset();
        retryIn_ = kRetryAfter;
    }
    if (!connection_) {
        retryIn_ -= seconds;
        if (retryIn_ <= 0) {
            if (!lookup_) lookup_ = network_.lookUp(servers_.stats);
            if (!lookup_) {
                retryIn_ = kRetryAfter;
            } else if (lookup_->done()) {
                const uint32_t ip = lookup_->ip();
                lookup_.reset();
                std::unique_ptr<Stream> stream = ip ? network_.connect({ip, Servers::kStatsPort}) : nullptr;
                if (stream) {
                    connection_ = std::make_unique<StatsConnection>(std::move(stream), game_, nextGame_);
                } else {
                    retryIn_ = kRetryAfter;
                }
            }
        }
    }
    if (connection_) {
        const bool before = connection_->state() == StatsConnection::State::Connected;
        connection_->update(seconds);
        if (!before && connection_->state() == StatsConnection::State::Connected) flush();
    }

    // The players' stats, every 5 s: those not asked yet, 6 at most.
    if (asking_) {
        asking_->update(seconds);
        if (asking_->state() != HttpGet::State::Working) readAnswer();
        return;
    }
    askIn_ -= seconds;
    if (askIn_ > 0) return;
    askIn_ = kAskEvery;
    askedNow_.clear();
    for (auto& [profile, r] : records_) {
        if (r.asked || askedNow_.size() >= kMostAsked) continue;
        r.asked = true;
        askedNow_.push_back(profile);
    }
    if (askedNow_.empty()) return;
    asking_ = std::make_unique<HttpGet>(network_, servers_.leaderboards,
                                        userStatsPath(game_.name, board::kWorldRanking, askedNow_));
}

void OnlineStats::readAnswer() {
    const bool ok = asking_->state() == HttpGet::State::Done && asking_->status() == 200;
    const std::string body = ok ? asking_->body() : std::string();
    asking_.reset();
    if (!ok) return;
    std::vector<PlayerStats*> to;
    for (const uint32_t p : askedNow_) to.push_back(&records_[p].stats);
    readUserStats(body, to);
    // A race of ours the server still has going never reported its end: a
    // disconnect, a loss and 20 points (the original's own penalty).
    Record& own = records_[player_.profile];
    if (own.stats.serverRacing == 1) {
        own.stats.serverRacing = 0;
        if (own.racing != 0) {
            own.racing = 0;
            own.stats.disconnects += 1;
            own.stats.losses += 1;
            own.stats.rating = own.stats.rating > 20 ? own.stats.rating - 20 : 0;
            core::logInfo("online: an unfinished race counted as a disconnect");
            steps_.clear();
            begin(board::kWorldRanking);
            set(key::kRacing, 0);
            set(key::kDisconnects, own.stats.disconnects);
            set(key::kLosses, own.stats.losses);
            set(key::kRating, own.stats.rating);
            send();
        }
    }
}

void OnlineStats::ask(uint32_t profile) {
    records_[profile].asked = false;
}

const PlayerStats* OnlineStats::find(uint32_t profile) const {
    const auto it = records_.find(profile);
    return it == records_.end() ? nullptr : &it->second.stats;
}

void OnlineStats::lapTime(int route, int car, int bhp, float bestLap, float topSpeed) {
    if (route <= 0 || bestLap <= 0) return;
    begin(board::lapTimes(route));
    setName();
    set(key::kCar, car);
    set(key::kBhp, bhp);
    set(key::kBestLap, std::lround(bestLap * 1000.0f));
    set(key::kTopSpeed, std::lround(topSpeed * 1000.0f));
    set(key::kRoute, route);
    send();
}

void OnlineStats::showOffScore(int district, int score, int car) {
    if (score <= 0 || score > 20000000) return;
    begin(board::showOff(district));
    setName();
    set(key::kScore, score);
    set(key::kScoreCar, car);
    set(key::kDistrict, district);
    send();
}

void OnlineStats::raceStarted() {
    records_[player_.profile].racing = 1;
    begin(board::kWorldRanking);
    set(key::kRacing, 1);
    send();
}

void OnlineStats::raceCleared() {
    records_[player_.profile].racing = 0;
    begin(board::kWorldRanking);
    set(key::kRacing, 0);
    send();
}

void OnlineStats::raceFinished(int place, int self, const std::vector<RatedRacer>& racers) {
    Record& own = records_[player_.profile];
    own.racing = 0;
    begin(board::kWorldRanking);
    setName();
    set(key::kRacing, 0);
    const bool won = place == 1 && self >= 0 && size_t(self) < racers.size() && racers[size_t(self)].finished;
    if (won) {
        set(key::kWins, ++own.stats.wins);
    } else {
        set(key::kLosses, ++own.stats.losses);
    }
    const int rating = ratingAfterRace(own.stats.rating, place, self, racers);
    if (rating != own.stats.rating) {
        own.stats.rating = rating;
        set(key::kRating, rating);
    }
    send();
}

} // namespace net::online
