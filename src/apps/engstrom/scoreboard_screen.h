#pragma once

// SCOREBOARD (`online_stats`; docs/formats/front-end.md, "Scoreboard"): the
// leaderboards of the online stats. A category (WORLD RANKING, TOP LAP
// TIMES, TOP SHOW-OFF SCORE, PINK SLIPS), for lap times a district and a
// route, for Show Off a district; SELECT asks the table, by turns around
// the player (YOUR POSITION) and from the top (TOP STATS), at most once a
// second.

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "net/online/gamespy.h"
#include "net/online/http_get.h"
#include "net/online/online_network.h"
#include "net/online/stats_report.h"
#include "play/front_end_window.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class ScoreboardScreen {
public:
    // What it needs of the rest: the game's texts, district d's route
    // worlds (0..8, the texts' order), a car id's name.
    struct Data {
        const std::vector<std::string>* strings = nullptr;
        std::function<std::vector<std::string>(int district)> routes;
        std::function<std::string(const std::string& car)> carName;
    };
    explicit ScoreboardScreen(Data data);

    // The player asked about (logged in): the profile and the name the rows
    // are matched by.
    struct Player {
        uint32_t profile = 0;
        std::string nick;
    };
    void open(play::FrontEndWindow& w);
    // What a step asks: back to ONLINE, or a box with a line of the texts
    // (`toMain`: and ONLINE behind it).
    struct Ask {
        bool back = false;
        int message = 0;
        bool toMain = false;
    };
    Ask step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds,
             net::online::Network& network, const net::online::Servers& servers, const Player& player);

private:
    enum Category { kNone = 0, kLapTimes = 1, kWorld = 2, kShowOff = 3, kPinkSlips = 4 };
    std::string line(size_t n) const;
    void showSelectors(play::FrontEndWindow& w);
    void headers(play::FrontEndWindow& w) const;
    void clearRows(play::FrontEndWindow& w) const;
    void fill(play::FrontEndWindow& w, const net::online::StatsTable& table, const Player& player);
    bool request(net::online::Network& network, const net::online::Servers& servers, const Player& player);
    int board() const;
    int chosen(play::FrontEndWindow& w, const char* menu) const;

    Data data_;
    int category_ = kWorld;
    int focus_ = 0, shownFocus_ = -1;  // 0 the category, 1 the district, 2 the route
    int district_ = 0;                 // 0..8
    std::vector<int> routes_;          // the route menu's route numbers
    int chosenRoute_ = 0;              // its selection
    int askedCategory_ = kNone;        // the category of the request out
    bool nextOwn_ = true;              // the next SELECT asks YOUR POSITION
    bool askedOwn_ = false;
    float wait_ = 0;  // till a request may go again
    std::unique_ptr<net::online::HttpGet> asking_;
    std::vector<int> lastChoice_;  // the selectors' selections, to see them change
};

} // namespace engstrom
