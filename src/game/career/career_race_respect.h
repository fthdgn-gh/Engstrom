#pragma once

// A career race's respect while it runs (docs/formats/career.md, "Respect
// in the race"): the estimate the HUD's RESPECT readout shows, worked out
// afresh every update from how the race stands; the messages it feeds the
// HUD (places gained and lost, the lead and the gap, the side bet, damage
// caused); the best car's and the car collection's respect for the finish
// screens. It changes nothing in the career: the results judge the race.

#include "game/career/career.h"
#include "game/career/career_meeting.h"
#include "game/career/career_respect.h"
#include "game/hud/respect_feed.h"

#include <array>
#include <string>
#include <vector>

namespace game::career {

class RaceRespect : public RespectFeed {
public:
    // `strings`: the game's text (english.txt lines); `crewName`: the
    // player's crew as the race names it.
    RaceRespect(const Career& career, const Meeting& meeting, std::vector<std::string> strings, std::string crewName);

    // A race the counter runs in: one the player entered or drives (not one
    // only watched).
    static bool runs(const Meeting& meeting);
    // The gap the results take its bonus from (RaceOutcome::gap): the
    // race-respect gap on the standings just before the first car
    // finished, once the counter had started; 0 otherwise (a watched race,
    // the intro's, one with no finish).
    static int gapBeforeFinish(const Career& career, const Meeting& meeting,
                               const std::vector<RaceSession::Standing>& standings, float raceTime);

    void start() override;
    void update(const RaceSession& session, const std::vector<int>* seriesPoints, float seconds) override;
    bool numberShown() const override { return shown_; }
    int estimate() const override { return estimate_; }
    std::vector<Message> takeMessages() override;
    bool shownAtFinish() const override;
    int bestCar() const override;
    int collection() const override;

private:
    // The player's crew's place (0 first): a sprint's by its points, else
    // its last car's; -1 until every car has crossed the start.
    int playerPlace(const std::vector<RaceSession::Standing>& cars, const std::vector<int>* seriesPoints) const;
    // A term as this career gives it (CareerOptions).
    float earned(respect::Cat category, float change) const;
    int sum(const RaceSession& session, const std::vector<RaceSession::Standing>& cars, int place);
    void feed(const RaceSession& session, const std::vector<RaceSession::Standing>& cars, int place, float seconds);
    void say(size_t line, bool good, bool clear = false);
    std::string text(size_t line) const;

    const Career& career_;
    const Meeting& meeting_;
    std::vector<std::string> strings_;
    std::string crewName_;
    bool sprint_ = false;
    bool shown_ = false;
    int estimate_ = 0;
    // The gap bonuses, kept from the last update before a car finished.
    int circuitBonus_ = 0, sprintBonus_ = 0;
    // The messages' memory: the place and gap last seen, the side bet's
    // standing, each crew's knocks, the cooldowns.
    int lastPlace_ = -1, lastGap_ = 0;
    bool winningBet_ = false;
    std::array<int, kCrews> knocks_{};
    float gapCooldown_ = 0, damageCooldown_ = 0;
    std::vector<Message> messages_;
};

} // namespace game::career
