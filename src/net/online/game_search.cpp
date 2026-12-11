#include "net/online/game_search.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace net::online {

int FoundGame::marks() const {
    if (quality <= 0) return 0;
    return std::clamp(1 + int(5.0f * quality), 1, 5);
}

std::string GameSearch::arcadeFilter(const ArcadeCriteria& c, bool quick) {
    // Public arcade games (key52 private, key56 career) with players enough.
    std::string f = "key52 = 0 and key56 = 0 and key50 >= " + std::to_string(c.minPlayers);
    if (quick) f += " and key51 > 0";
    if (c.status != kAny) f += " and key55 = " + std::to_string(c.status);
    if (c.group != kAny) f += " and key58 = " + std::to_string(c.group);
    if (c.mods != kAny) f += " and key57 = " + std::to_string(c.mods);
    if (c.collision != kAny) f += " and key65 = " + std::to_string(c.collision);
    return f;
}

std::vector<std::string> GameSearch::arcadeKeys() {
    // 50..53, then 54 + the attributes' ids 0, 1, 2, 4, 3, 11, in that order.
    return {"key50", "key51", "key52", "key53", "key54", "key55", "key56", "key58", "key57", "key65"};
}

std::string GameSearch::careerFilter(const CareerCriteria& c, bool quick) {
    // Public career games; the class ranges overlap; the rest when not
    // "Any" (the pink slip always).
    const auto n = [](int v) { return std::to_string(v); };
    std::string f = "key52 = 0 and key56 = 1 and key50 >= " + n(c.minPlayers);
    if (quick) f += " and key51 > 0";
    if (c.status != kAny) f += " and key55 = " + n(c.status);
    f += " and key62 <= " + n(c.lower) + " and key61 >= " + n(c.upper);
    if (c.criteriaType != kAny) f += " and key63 = " + n(c.criteriaType);
    if (c.criteria != kAny) f += " and key64 = " + n(c.criteria);
    f += " and key59 = " + n(c.pinkSlip);
    if (c.team != kAny) f += " and key60 = " + n(c.team);
    if (c.collision != kAny) f += " and key65 = " + n(c.collision);
    return f;
}

std::vector<std::string> GameSearch::careerKeys() {
    // 50..53, then 54 + the attributes' ids 0, 1, 2, 6, 7, 8, 9, 10, 5, 11.
    return {"key50", "key51", "key52", "key53", "key54", "key55", "key56",
            "key60", "key61", "key62", "key63", "key64", "key59", "key65"};
}

void GameSearch::searchCareer(const CareerCriteria& criteria, bool quick) {
    single_ = false;
    found_.clear();
    most_ = quick ? 5 : 25;
    done_ = false;
    searching_ = sinceAsked_ = 0;
    list_.changed = [this](size_t i) {
        if (i < list_.servers().size()) take(list_.servers()[i]);
    };
    list_.search(careerFilter(criteria, quick), careerKeys());
}

void GameSearch::searchAt(const Address& server) {
    list_.cancel();
    found_.clear();
    most_ = 1;
    done_ = false;
    single_ = true;
    searching_ = sinceAsked_ = 0;
    list_.changed = [this, server](size_t i) {
        if (i < list_.servers().size() && list_.servers()[i].publicAddress == server) take(list_.servers()[i]);
    };
    list_.askAgain(server);
}

void GameSearch::searchArcade(const ArcadeCriteria& criteria, bool quick) {
    single_ = false;
    found_.clear();
    most_ = quick ? 5 : 25;
    done_ = false;
    searching_ = sinceAsked_ = 0;
    list_.changed = [this](size_t i) {
        if (i < list_.servers().size()) take(list_.servers()[i]);
    };
    list_.search(arcadeFilter(criteria, quick), arcadeKeys());
}

void GameSearch::cancel() {
    list_.cancel();
    list_.changed = nullptr;
    done_ = true;
}

void GameSearch::take(const ListedServer& s) {
    FoundGame g;
    g.server = s;
    // A game known from the list only: no ping, the best quality.
    g.quality = 1.0f;
    if (s.hasKeys()) {
        g.players = s.number("key50");
        g.openSlots = s.number("key51");
        g.isPrivate = s.number("key52") != 0;
        g.sessionId = uint32_t(std::strtoul(s.values.count("key53") ? s.values.at("key53").c_str() : "0", nullptr, 10));
        if (s.values.count("key54")) g.name = s.values.at("key54");
        g.playing = s.number("key55") != 0;
        g.group = s.number("key58");
        g.mods = s.number("key57");
        g.collision = s.number("key65");
        g.career = s.number("key56") != 0;
        g.pinkSlip = s.number("key59");
        g.team = s.number("key60", 1);
        g.lower = s.number("key61", 7);
        g.upper = s.number("key62");
        g.criteriaType = s.number("key63");
        g.criteria = s.number("key64");
        g.valid = g.players > 0 && g.players < 6 && g.openSlots > 0 && g.openSlots < 6;
    }
    // The same address: replaced; else added while there is room; full: it
    // takes the place of a valid game of lower quality, or is dropped.
    for (FoundGame& f : found_) {
        if (f.server.publicAddress == s.publicAddress) {
            f = g;
            return;
        }
    }
    if (found_.size() < most_) {
        found_.push_back(g);
    } else if (g.valid) {
        for (FoundGame& f : found_) {
            if (f.valid && f.quality < g.quality) {
                f = g;
                break;
            }
        }
    }
    std::stable_sort(found_.begin(), found_.end(),
                     [](const FoundGame& a, const FoundGame& b) { return a.quality > b.quality; });
}

void GameSearch::update(float seconds) {
    list_.update(seconds);
    if (done_) return;
    if (single_) {
        // The one game: its keys, or the search's time.
        searching_ += seconds;
        if ((!found_.empty() && found_.front().server.hasKeys()) || searching_ > kSearchLasts) {
            list_.cancel();
            done_ = true;
        }
        return;
    }
    if (list_.done()) {
        done_ = true;
        return;
    }
    searching_ += seconds;
    if (searching_ > kSearchLasts) {
        list_.cancel();
        done_ = true;
        return;
    }
    sinceAsked_ += seconds;
    if (sinceAsked_ >= kAskAgainEvery) {
        sinceAsked_ = 0;
        for (const FoundGame& f : found_) {
            if (!f.valid) list_.askAgain(f.server.publicAddress);
        }
    }
}

int GameSearch::preferred() const {
    int first = -1;
    for (size_t i = 0; i < found_.size(); ++i) {
        if (!found_[i].valid) continue;
        if (!found_[i].playing) return int(i);
        if (first < 0) first = int(i);
    }
    return first;
}

} // namespace net::online
