#pragma once

// A career race's respect as the race's windows show it
// (docs/formats/race-hud.md, "Respect"): the estimate the HUD's RESPECT
// readout shows during the race, the messages it feeds MSG1, and what the
// finish screens add. The career fills it (game::career::RaceRespect); the
// HUD knows nothing of the career.

#include "game/race/race_session.h"

#include <string>
#include <vector>

namespace game {

class RespectFeed {
public:
    virtual ~RespectFeed() = default;

    // A race (or a sprint's heat) starts.
    virtual void start() = 0;
    // Every HUD update while the race's HUD is up. `seriesPoints`: a
    // sprint's points from its earlier heats, per car (null otherwise).
    virtual void update(const RaceSession& session, const std::vector<int>* seriesPoints, float seconds) = 0;
    // The readout this update: shown, and its value.
    virtual bool numberShown() const = 0;
    virtual int estimate() const = 0;

    // MSG1's lines since the last call, in order: `clear` empties the
    // message queue first (what is showing too).
    struct Message {
        std::string text;
        bool good = true;  // green, else red
        bool clear = false;
    };
    virtual std::vector<Message> takeMessages() = 0;

    // The finish screens show respect (a career race the player drove,
    // not the intro's) and, as hud_race_complete opens, the best car's and
    // the car collection's respect, each on its own line.
    virtual bool shownAtFinish() const = 0;
    virtual int bestCar() const = 0;
    virtual int collection() const = 0;
};

} // namespace game
