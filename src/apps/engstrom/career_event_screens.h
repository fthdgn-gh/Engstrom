#pragma once

// The career's screens of an event (docs/formats/career.md, "At the event"):
// the meeting (`cmsAtMeeting`), the drivers (`CMSCrewRaceSetup`) and the
// cars (`CMSRaceSetup`); then the race the app runs from the event's grid.

#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career_meeting.h"
#include "game/career/career_race.h"
#include "game/career/career_race_respect.h"
#include "game/career/career_results.h"
#include "play/front_end_window.h"
#include "play/route_preview.h"
#include "play/turntable_view.h"

#include <array>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace engstrom {

class CareerEventScreens {
public:
    // Lets the 3D views go (a race is loading: the Vita's memory); each
    // opening makes them again.
    void releaseViews();
    CareerEventScreens(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                       bool widescreen);
    ~CareerEventScreens();

    // The event in slot `event` (the clock on its date).
    void begin(game::career::Career& career, int event);
    // A new career: the intro event, the player's crew entered in the
    // lent car, T.K.'s challenge ready (its scene next). False when the
    // career has no intro event.
    bool beginIntro(game::career::Career& career);
    game::career::Meeting* meeting() { return meeting_.get(); }

    // --- The meeting
    void openMeeting(play::FrontEndWindow& w);
    // ENTER's fee, as the "Enter race event? Fee:" box shows it.
    std::string feeText() const;
    // ENTER (after the fee box): the drivers are to be chosen next (true) or
    // the cars.
    bool enter();
    // BACK's question: the special one ("Leave event and lose respect?").
    bool leaveCostsRespect() const;
    void leave();

    // --- The drivers (`CMSCrewRaceSetup`): the crew's members, as many as
    // drive per crew; CONTINUE once all are chosen.
    void openDrivers(play::FrontEndWindow& w);
    enum class DriversChoice { None, Back, Done };
    DriversChoice stepDrivers(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    // --- The cars
    enum class Choice { None, Back, Repair, NoCash, Go, NoGo, Spec };
    void openCars(play::FrontEndWindow& w);
    // The car choice of a Show Off event asks "VIEW SHOWOFF TUTORIAL?" once
    // per meeting (docs/formats/movies.md, "The Show Off tutorials"): true
    // the first time it opens for one.
    bool askTutorial();
    // The "Win all races" cheat (WIN.): the results no longer offer VIEW
    // WINNING CAR.
    void setWinAll() { winAll_ = true; }
    Choice stepCars(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // Choice::Spec: the garage car CAR SPEC shows.
    int specCar() const { return specCar_; }
    // The repair the box asks about: its cost; done on YES.
    int repairCost() const;
    void repair(play::FrontEndWindow& w);
    void stepViews(play::FrontEndWindow& w, float seconds);
    // The meeting's route map, each frame drawn.
    void stepMap(float seconds);

    // --- The race
    // Builds the race from the grid (the cars chosen); null before.
    const game::career::CareerRace* race() const { return race_.get(); }
    void buildRace();
    // A watched race: the entry followed first (the first of a staked crew,
    // else the grid's first).
    int spectated() const;
    // The race's respect as its HUD and finish screens show it (null: a
    // watched race).
    std::shared_ptr<game::RespectFeed> respect() const { return respect_; }
    // After the race: the finishes and knocks it reports, and its
    // standings just before the first finish (the respect's gap) with the
    // race time then; the race judged.
    void raceEnded(const std::vector<game::career::DriverFinish>& finishes, const std::array<int, 9>& contacts,
                   float showOffScore, bool challengePassed,
                   const std::vector<game::RaceSession::Standing>& beforeFinish, float beforeFinishTime);
    bool judged() const { return result_ != nullptr; }
    // A championship's race (docs/port/championship.md; null: none). Before
    // raceEnded, each car's place in it (none: abandoned, and the
    // championship with it).
    const game::Championship* championship() const { return championship_.get(); }
    void championshipPlaces(std::vector<int> places) { championshipPlaces_ = std::move(places); }
    // Back from one of its races with more to come: the leader of a side bet
    // first (sideBetDecided), then the grid again, whose START RACE is the next.
    bool betweenRaces() const { return championship_ && championship_->race() > 0; }
    bool sideBetDecided() const { return betweenRaces() && meeting_ && meeting_->sideBet().agreed; }
    std::string nextRaceText() const;  // "2/3"; empty before the first is over
    // What a spectator's stake on the last race came to, once (empty: none).
    std::string takeStakeNote() { return std::exchange(stakeNote_, {}); }
    // Given up on the grid between races: judged as one abandoned in a race.
    // False when there is none to give up.
    bool giveUpChampionship();

    // --- The results (`CMSRaceResults`): the places, times, drivers and
    // winnings; the money counted up after 3 s.
    void openResults(play::FrontEndWindow& w);
    // VIEW WINNING CAR: the winner's car (false: no winner).
    bool winningCar(game::career::CarRecord& out) const;
    void stepResults(play::FrontEndWindow& w, float seconds, frontend::UiSounds& sounds);
    // CONTINUE: the event closed, the respect applied. True when there are
    // respect notes to show.
    bool closeResults();

private:
    std::string line(int n) const;
    void showCars(play::FrontEndWindow& w);
    void meetingPanel(play::FrontEndWindow& w);

    gfx::Device& device_;
    std::string gameDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_;
    game::career::Career* career_ = nullptr;
    int eventSlot_ = -1;
    std::unique_ptr<game::career::Meeting> meeting_;
    std::vector<int> chosen_;     // garage indices, in the order chosen
    bool tutorialAsked_ = false;  // this meeting's
    bool winAll_ = false;
    std::vector<int> drivers_;  // crew-mate slots chosen, in order
    std::unique_ptr<frontend::ButtonFocus> driverFocus_;
    void showDrivers(play::FrontEndWindow& w);
    int repairing_ = -1;
    std::unique_ptr<play::TurntableView> turntable_;
    std::unique_ptr<play::RoutePreview> map_;
    std::string shownCar_;
    std::unique_ptr<game::career::CareerRace> race_;
    std::shared_ptr<game::career::RaceRespect> respect_;
    std::unique_ptr<game::career::RaceResult> result_;
    bool championshipEnded(game::career::RaceOutcome& outcome);
    std::unique_ptr<game::Championship> championship_;
    game::career::Meeting::RaceSettings settings_;
    std::vector<std::string> routes_;
    std::vector<int> championshipPlaces_;
    std::vector<int> gridIndex_;             // the race's cars on the grid (CareerRace::gridIndex)
    std::array<float, 9> contacts_{};        // over a championship's races
    std::map<int, int> championshipPoints_;  // by crew, for the results; empty: none
    std::string stakeNote_;
    float winnings_ = 0, cashShown_ = 0, countStep_ = 0, countDelay_ = 0;
    int specCar_ = -1;
};

} // namespace engstrom
