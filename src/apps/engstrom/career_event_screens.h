#pragma once

// The career's screens of an event (docs/formats/career.md, "At the event"):
// the meeting (`cmsAtMeeting`), the drivers (`CMSCrewRaceSetup`) and the
// cars (`CMSRaceSetup`); then the race the app runs from the event's grid.

#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career_meeting.h"
#include "game/career/career_race.h"
#include "game/career/career_results.h"
#include "play/front_end_window.h"
#include "play/turntable_view.h"

#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class CareerEventScreens {
public:
    CareerEventScreens(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                       bool widescreen);
    ~CareerEventScreens();

    // The event in slot `event` (the clock on its date).
    void begin(game::career::Career& career, int event);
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

    // --- The cars
    enum class Choice { None, Back, Repair, NoCash, Go, NoGo };
    void openCars(play::FrontEndWindow& w);
    Choice stepCars(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // The repair the box asks about: its cost; done on YES.
    int repairCost() const;
    void repair(play::FrontEndWindow& w);
    void stepViews(play::FrontEndWindow& w, float seconds);

    // --- The race
    // Builds the race from the grid (the cars chosen); null before.
    const game::career::CareerRace* race() const { return race_.get(); }
    void buildRace();
    // After the race: the finishes and knocks it reports.
    void raceEnded(const std::vector<game::career::DriverFinish>& finishes, const std::array<int, 9>& contacts,
                   float showOffScore, bool challengePassed);

private:
    std::string line(int n) const;
    void showCars(play::FrontEndWindow& w);

    gfx::Device& device_;
    std::string gameDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_;
    game::career::Career* career_ = nullptr;
    std::unique_ptr<game::career::Meeting> meeting_;
    std::vector<int> chosen_;  // garage indices, in the order chosen
    int repairing_ = -1;
    std::unique_ptr<play::TurntableView> turntable_;
    std::string shownCar_;
    std::unique_ptr<game::career::CareerRace> race_;
};

} // namespace engstrom
