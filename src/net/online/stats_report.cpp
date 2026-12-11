#include "net/online/stats_report.h"

// docs/formats/online.md, "Stats" and "Leaderboards".

#include "net/online/accounts.h"

#include <cstdio>
#include <cstdlib>

namespace net::online {

void StatsGame::bucket(const std::string& name, const std::string& value) {
    const std::string full = name + "_" + std::to_string(current_);
    for (auto& [n, v] : buckets_) {
        if (n == full) {
            v = value;
            return;
        }
    }
    buckets_.emplace_back(full, value);
}

void StatsGame::begin(uint32_t profile, const std::string& password, int board) {
    current_ = -1;
    for (size_t i = 0; i < players_.size(); ++i) {
        if (players_[i] == profile) current_ = int(i);
    }
    if (current_ < 0) {
        current_ = int(players_.size());
        players_.push_back(profile);
        bucket("ctime", "0");
        bucket("player", "");
        bucket("pid", std::to_string(profile));
        bucket("auth", auth(password, challenge_));
    }
    set(key::kBoard, board);
}

void StatsGame::set(int k, long long value) {
    if (current_ < 0 || k == key::kName) return;
    bucket(std::to_string(k), std::to_string(value));
}

void StatsGame::set(int k, const std::string& text) {
    if (current_ < 0) return;
    bucket(k == key::kName ? std::string("player") : std::to_string(k), text);
}

std::string StatsGame::dump() const {
    std::string out;
    for (const auto& [n, v] : buckets_) out += "\\" + n + "\\" + v;
    return out;
}

std::string StatsGame::gameChallenge(uint32_t connectionId) {
    char text[16];
    std::snprintf(text, sizeof text, "%.8x", unsigned(connectionId ^ 0x38f371e6u));
    std::string out = text;
    for (size_t i = 0; i < out.size(); ++i) out[i] = char(out[i] + int(i) + 0x11);
    return out;
}

std::string StatsGame::auth(const std::string& password, const std::string& challenge) {
    return AccountConnection::md5Hex(password + challenge);
}

int adjustRating(int s, int own, int other) {
    static const int kLimits[10] = {-3200, -1600, -800, -400, -150, 150, 400, 800, 1600, 3200};
    int d = own - other;
    if (s < 0) d = -d;
    int step = 10;
    for (int i = 0; i < 10; ++i) {
        if (d < kLimits[i]) {
            step = i;
            break;
        }
    }
    if (s > 0) return uint32_t(own) > uint32_t(step) ? own - step : 0;
    return own + step;
}

int ratingAfterRace(int own, int place, int self, const std::vector<RatedRacer>& racers) {
    const int count = int(racers.size());
    const bool selfGone = self >= 0 && self < count && racers[size_t(self)].gone;
    int running = own;
    for (int i = 0; i < count; ++i) {
        const RatedRacer& r = racers[size_t(i)];
        if (r.rating == 0) continue;
        int s;
        if (selfGone) {
            if (r.gone && !r.finished) continue;
            s = count;
        } else if (r.gone && !r.finished) {
            s = -count;
        } else {
            s = (place - 1) - i;
        }
        if (s == 0 && place == 2) s = 1;
        running = adjustRating(s, running, r.rating);
        if (uint32_t(running) > 9999999u) running = 10000;
    }
    return running;
}

namespace {

std::vector<std::string> lines(const std::string& body) {
    std::vector<std::string> out;
    size_t at = 0;
    while (at < body.size()) {
        size_t end = body.find('\n', at);
        if (end == std::string::npos) end = body.size();
        out.push_back(body.substr(at, end - at));
        at = end + 1;
    }
    return out;
}

} // namespace

void readUserStats(const std::string& body, std::vector<PlayerStats*>& players) {
    const std::vector<std::string> f = lines(body);
    for (size_t p = 0; p < players.size(); ++p) {
        int* to[9] = {&players[p]->rating,       &players[p]->wins,          &players[p]->losses,
                      &players[p]->disconnects,  &players[p]->serverRacing,  &players[p]->rank,
                      &players[p]->pinkSlipsWon, &players[p]->pinkSlipsLost, &players[p]->valueWon};
        bool any = false;
        for (size_t c = 0; c < 9; ++c) {
            const size_t at = p * 9 + c;
            if (at >= f.size() || f[at].empty()) continue;
            *to[c] = int(std::atol(f[at].c_str()));
            any = true;
        }
        if (any) players[p]->known = true;
    }
}

StatsTable readStatsTable(const std::string& body, size_t columns, size_t nameColumn) {
    StatsTable t;
    const std::vector<std::string> f = lines(body);
    if (f.size() < 2 || columns == 0) return t;
    t.total = std::atoll(f[1].c_str());
    std::vector<std::string> row;
    for (size_t i = 2; i < f.size(); ++i) {
        const std::string& field = f[i];
        if (row.size() == nameColumn && (field.empty() || field.size() > 31)) continue;  // dropped
        row.push_back(field);
        if (row.size() == columns) {
            t.rows.push_back(std::move(row));
            row.clear();
        }
    }
    return t;
}

} // namespace net::online
