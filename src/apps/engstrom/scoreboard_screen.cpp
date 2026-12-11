#include "scoreboard_screen.h"

// docs/formats/front-end.md, "Scoreboard"; the requests and their answers:
// docs/formats/online.md, "Leaderboards".

#include "assets/frontend/high_scores.h"
#include "career_text.h"
#include "core/text.h"
#include "game/custom/custom_race.h"
#include "game/hud/race_hud.h"

#include <algorithm>
#include <cstdlib>

namespace engstrom {

namespace {

// english.txt lines.
constexpr size_t kDistricts = 576, kRoute = 126, kReversed = 127, kRank = 1596, kNickname = 1559, kLapTime = 557,
                 kCar = 559, kScore = 568, kWins = 564, kRaces = 1612, kWinnings = 774, kSelect = 1560,
                 kTopStats = 1605, kYourPosition = 1606, kTotal = 1662;
constexpr int kNotFound = 1660, kFailed = 602;
constexpr int kRows = 20;
constexpr float kAskEvery = 1.0f;
constexpr size_t kDistrictCount = 9;
const char* const kColumns[] = {"M_RANK", "M_COL1", "M_COL2", "M_COL3", "M_COL4"};

// A numbered config list's place of a name (any case); 0 none.
int placeIn(const std::vector<std::string>& list, const std::string& name) {
    for (size_t i = 1; i < list.size(); ++i) {
        if (core::toLower(list[i]) == core::toLower(name)) return int(i);
    }
    return 0;
}

long long number(const std::string& s) {
    return std::atoll(s.c_str());
}

} // namespace

ScoreboardScreen::ScoreboardScreen(Data data) : data_(std::move(data)) {}

std::string ScoreboardScreen::line(size_t n) const {
    return data_.strings && n < data_.strings->size() ? (*data_.strings)[n] : std::string();
}

int ScoreboardScreen::chosen(play::FrontEndWindow& w, const char* menu) const {
    const frontend::Menu* m = w.menus().find(menu);
    return m ? m->selected() : -1;
}

void ScoreboardScreen::open(play::FrontEndWindow& w) {
    w.screen().setVisible("GAMESPY", true);
    category_ = kWorld;
    focus_ = 0;
    shownFocus_ = -1;
    nextOwn_ = true;
    wait_ = 0;
    asking_.reset();
    lastChoice_.clear();
    for (const char* id : {"M_RANK", "M_COL2", "M_COL3", "M_COL4"}) w.menus().follow(id, "M_COL1");
    if (frontend::Menu* m = w.menus().find("M_CATEGORY")) {
        const int at = m->find("worldranking");
        if (at >= 0) m->select(at);
    }
    clearRows(w);
    headers(w);
    showSelectors(w);
}

void ScoreboardScreen::showSelectors(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    if (focus_ != shownFocus_) {
        const auto refill = [&](const char* id, const std::vector<std::string>& captions,
                                const std::vector<float>& values) {
            std::vector<frontend::MenuItem> items;
            for (const float v : values) {
                frontend::MenuItem item;
                item.action = "choice";
                item.value = v;
                items.push_back(item);
            }
            s.setMenuItems(id, captions);
            if (frontend::Menu* m = w.menus().find(id)) {
                m->setItems(items);
                m->select(0);
            }
        };
        if (focus_ == 1 && shownFocus_ == 0) {
            // The nine districts.
            std::vector<std::string> captions;
            std::vector<float> values;
            for (size_t d = 0; d < kDistrictCount; ++d) {
                captions.push_back(line(kDistricts + d));
                values.push_back(float(d));
            }
            refill("M_OPTION1", captions, values);
        }
        if (focus_ == 2) {
            // The district's routes with lap boards: its circuits (and their
            // reverses) and its sprint, captioned as the custom race's.
            static const std::vector<std::string> table = assets::readNumberedList("record-routes.toml");
            std::vector<std::string> captions;
            std::vector<float> values;
            routes_.clear();
            const std::vector<std::string> worlds = data_.routes ? data_.routes(district_) : std::vector<std::string>();
            int reversed = 0;
            for (size_t i = 0; i < worlds.size(); ++i) {
                const std::string& r = worlds[i];
                const bool rev = game::routeReversed(r);
                if (rev) ++reversed;
                const game::RouteKind kind = game::routeKind(r);
                const int number = placeIn(table, r);
                if (number <= 0 || (kind != game::RouteKind::Circuit && kind != game::RouteKind::Sprint)) continue;
                captions.push_back(line(kRoute) + " " + std::to_string(rev ? reversed : int(i) + 1) +
                                   (rev ? " " + line(kReversed) : ""));
                values.push_back(float(routes_.size()));
                routes_.push_back(number);
            }
            refill("M_OPTION2", captions, values);
        }
        shownFocus_ = focus_;
        lastChoice_.clear();
    }
    s.setVisible("M_CATEGORY", focus_ == 0);
    s.setVisible("M_OPTION1", focus_ == 1);
    s.setVisible("M_OPTION2", focus_ == 2);
}

void ScoreboardScreen::headers(play::FrontEndWindow& w) const {
    scene::UiScreen& s = w.screen();
    s.setText("H_RANK", line(kRank));
    s.setText("H_COL1", line(kNickname));
    const auto set = [&](size_t a, size_t b, size_t c) {
        s.setText("H_COL2", a ? line(a) : "");
        s.setText("H_COL3", b ? line(b) : "");
        s.setText("H_COL4", c ? line(c) : "");
    };
    switch (category_) {
        case kLapTimes:
            set(kLapTime, kCar, 0);
            break;
        case kWorld:
            set(kScore, kWins, kRaces);
            break;
        case kShowOff:
            set(kScore, kCar, 0);
            break;
        case kPinkSlips:
            set(kWins, kRaces, kWinnings);
            break;
        default:
            set(0, 0, 0);
            break;
    }
}

void ScoreboardScreen::clearRows(play::FrontEndWindow& w) const {
    for (const char* id : kColumns) {
        w.screen().setMenuItems(id, {});
        if (frontend::Menu* m = w.menus().find(id)) m->setItems({});
    }
}

int ScoreboardScreen::board() const {
    switch (category_) {
        case kWorld:
            return net::online::board::kWorldRanking;
        case kPinkSlips:
            return net::online::board::kPinkSlips;
        case kShowOff:
            return net::online::board::showOff(district_ + 1);
        case kLapTimes:
            return routes_.empty() ? 0
                                   : net::online::board::lapTimes(
                                         routes_[size_t(std::clamp(chosenRoute_, 0, int(routes_.size()) - 1))]);
        default:
            return 0;
    }
}

bool ScoreboardScreen::request(net::online::Network& network, const net::online::Servers& servers,
                               const Player& player) {
    if (asking_ || wait_ > 0) return false;
    const int lb = board();
    if (lb <= 0) return false;
    wait_ = kAskEvery;
    const net::online::Game game;
    askedOwn_ = nextOwn_;
    const std::string path = askedOwn_ ? net::online::leaderboardPath(game.name, lb, player.profile, kRows)
                                       : net::online::leaderboardPagePath(game.name, lb);
    nextOwn_ = !nextOwn_;
    asking_ = std::make_unique<net::online::HttpGet>(network, servers.leaderboards, path);
    askedCategory_ = category_;
    return true;
}

void ScoreboardScreen::fill(play::FrontEndWindow& w, const net::online::StatsTable& table, const Player& player) {
    static const std::vector<std::string> cars = assets::readNumberedList("car-table.toml");
    const auto carName = [&](const std::string& id) {
        const long long n = number(id);
        if (n <= 0 || size_t(n) >= cars.size()) return std::string();
        return data_.carName ? data_.carName(cars[size_t(n)]) : cars[size_t(n)];
    };
    std::vector<std::string> columns[5];
    int select = -1;
    for (const std::vector<std::string>& r : table.rows) {
        std::string rank = r[0], name, c2, c3, c4;
        switch (askedCategory_) {
            case kWorld:
                if (r.size() < 6) continue;
                name = r[2];
                c2 = std::to_string(number(r[1]));
                c3 = std::to_string(number(r[3]));
                c4 = std::to_string(number(r[3]) + number(r[4]));
                break;
            case kLapTimes:
                if (r.size() < 6) continue;
                name = r[1];
                c2 = game::formatRaceTime(float(number(r[2])) * 0.001f);
                c3 = carName(r[3]);
                if (c3.empty()) continue;
                break;
            case kShowOff:
                if (r.size() < 4) continue;
                name = r[1];
                c2 = careerThousands(int(number(r[2])));
                c3 = carName(r[3]);
                if (c3.empty()) continue;
                break;
            case kPinkSlips:
                if (r.size() < 5) continue;
                name = r[1];
                c2 = std::to_string(number(r[2]));
                c3 = std::to_string(number(r[2]) + number(r[3]));
                c4 = "$" + std::to_string(number(r[4]));
                break;
            default:
                continue;
        }
        if (select < 0 && name == player.nick) select = int(columns[0].size());
        columns[0].push_back(std::to_string(number(rank)));
        columns[1].push_back(name.size() < 64 ? name : name.substr(0, 15));
        columns[2].push_back(c2);
        columns[3].push_back(c3);
        columns[4].push_back(c4);
    }
    if (table.total > 0) {
        columns[0].push_back(line(kTotal) + std::to_string(table.total));
        for (int c = 1; c < 5; ++c) columns[c].push_back("");
    }
    std::vector<frontend::MenuItem> items(columns[0].size());
    for (size_t i = 0; i < items.size(); ++i) {
        items[i].action = "row";
        items[i].value = float(i);
    }
    if (select < 0) select = std::min(5, int(items.size()) - 1);
    for (int c = 0; c < 5; ++c) {
        w.screen().setMenuItems(kColumns[c], columns[c]);
        if (frontend::Menu* m = w.menus().find(kColumns[c])) {
            m->setItems(items);
            if (select >= 0) m->select(select);
        }
    }
}

ScoreboardScreen::Ask ScoreboardScreen::step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds,
                                             float seconds, net::online::Network& network,
                                             const net::online::Servers& servers, const Player& player) {
    using C = frontend::UiCode;
    scene::UiScreen& s = w.screen();
    if (wait_ > 0) wait_ -= seconds;

    // The category, and the selectors' choices: a change asks YOUR POSITION
    // next; a new category clears the table.
    if (const frontend::Menu* m = w.menus().find("M_CATEGORY"); m && m->selectedItem()) {
        const std::string a = core::toLower(m->selectedItem()->action);
        const int c = a == "laptimes"         ? kLapTimes
                      : a == "worldranking"   ? kWorld
                      : a == "topcruisescore" ? kShowOff
                      : a == "pinkslips"      ? kPinkSlips
                                              : kNone;
        if (c != category_) {
            category_ = c;
            clearRows(w);
        }
    }
    const std::vector<int> choice = {chosen(w, "M_CATEGORY"), chosen(w, "M_OPTION1"), chosen(w, "M_OPTION2")};
    if (!asking_ && choice != lastChoice_) {
        if (!lastChoice_.empty()) nextOwn_ = true;
        lastChoice_ = choice;
    }
    if (const frontend::Menu* m = w.menus().find("M_OPTION1"); m && m->selectedItem() && focus_ >= 1)
        district_ = int(m->selectedItem()->value);
    if (const frontend::Menu* m = w.menus().find("M_OPTION2"); m && m->selectedItem() && focus_ >= 2)
        chosenRoute_ = int(m->selectedItem()->value);
    headers(w);

    // The answer.
    if (asking_) {
        asking_->update(seconds);
        if (asking_->state() != net::online::HttpGet::State::Working) {
            const bool ok = asking_->state() == net::online::HttpGet::State::Done && asking_->status() == 200;
            const std::string body = ok ? asking_->body() : std::string();
            asking_.reset();
            if (!ok) return {false, kFailed, true};
            const size_t columns = askedCategory_ == kShowOff ? 4 : askedCategory_ == kPinkSlips ? 5 : 6;
            const size_t nameColumn = askedCategory_ == kWorld ? 2 : 1;
            const net::online::StatsTable table = net::online::readStatsTable(body, columns, nameColumn);
            if (askedOwn_) {
                const size_t at = nameColumn;
                const bool found = std::any_of(table.rows.begin(), table.rows.end(),
                                               [&](const auto& r) { return r.size() > at && r[at] == player.nick; });
                if (!found) return {false, kNotFound, false};
            }
            if (askedCategory_ == category_) fill(w, table, player);
        }
    }
    const bool picking = (category_ == kShowOff && focus_ < 1) || (category_ == kLapTimes && focus_ < 2);
    s.setText("SEL_TEXT", line(picking ? kSelect : nextOwn_ ? kYourPosition : kTopStats));
    s.setVisible("BUSYICON", asking_ != nullptr);
    s.setVisible("BUSYTEXT", asking_ != nullptr);

    if (code == C::Back) {
        sounds.play("CLICK");
        if (focus_ > 0) {
            --focus_;
            showSelectors(w);
            return {};
        }
        asking_.reset();
        return {true, 0, false};
    }
    if (code == C::Select) {
        sounds.play("CLICK");
        if (picking) {
            ++focus_;
        } else {
            request(network, servers, player);
        }
    }
    showSelectors(w);
    return {};
}

} // namespace engstrom
