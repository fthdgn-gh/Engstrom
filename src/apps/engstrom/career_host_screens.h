#pragma once

// Hosting an event of the player's own (docs/formats/career.md, "Hosting"):
// the meet's settings (`CMSHostMeetingSetup`), its race
// (`CMSHostMeetingSetupRace`) and the summary that creates the event
// (`CMSHostMeetingSummary`), each with the route map, the cost and the
// crews coming.

#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career_hosting.h"
#include "play/front_end_window.h"
#include "play/route_preview.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class CareerHostScreens {
public:
    // Lets the 3D views go (a race is loading: the Vita's memory); each
    // opening makes them again.
    void releaseViews();
    CareerHostScreens(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                      bool widescreen);
    ~CareerHostScreens();

    // HOST on the calendar: hosting on `date`.
    void begin(game::career::Career& career, game::career::Date date);
    void setMiles(bool miles) { miles_ = miles; }

    enum class Choice { None, Next, Refused, Cancel, AskCreate };
    // The meet's settings (reset each time it opens, but the criterion's
    // kind).
    void openSetup(play::FrontEndWindow& w);
    Choice stepSetup(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // The race.
    void openRace(play::FrontEndWindow& w);
    Choice stepRace(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // The summary: FINISH asks "Create event".
    void openSummary(play::FrontEndWindow& w);
    Choice stepSummary(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void animate(float seconds);

    // Choice::Refused: the box's text (line 476 + the error, 1996 for no
    // cars; a pink slip's own).
    const std::string& refusal() const { return refusal_; }
    // "Create event. Cost: " + this.
    std::string cost() const;
    // YES: the event made and the clock walked to it; its slot (-1 none).
    int create();

private:
    std::string line(int n) const;
    void showSetup(play::FrontEndWindow& w);
    void showRace(play::FrontEndWindow& w);
    // A championship's later races on the same window: LOCATION, ROUTE and LAPS.
    void openStop(play::FrontEndWindow& w, size_t stop);  // 0: the meet's own race again
    void showStop(play::FrontEndWindow& w);
    std::string locationText(int location) const;
    std::string lapsText(int laps, float km) const;  // "3 (5.4km)", the race's whole length
    void showSummary(play::FrontEndWindow& w);
    void showMap(play::FrontEndWindow& w, bool route);
    void colour(play::FrontEndWindow& w, const char* id, uint32_t argb) const;
    std::string routeText(bool shortForm) const;
    std::string ruleText() const;  // RACE TYPE: "Standard", "Elimination", "Pink slip"
    Choice refuse(int error);

    gfx::Device& device_;
    std::string gameDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_;
    bool miles_ = false;
    game::career::Career* career_ = nullptr;
    std::unique_ptr<game::career::Hosting> hosting_;
    std::unique_ptr<frontend::ButtonFocus> setupFocus_, raceFocus_;  // kept between visits, as the windows
    std::unique_ptr<play::RoutePreview> map_;
    std::string refusal_;
    std::vector<std::string> routes_;  // config/record-routes.toml
    size_t stop_ = 0;                  // the race on the page (0 the meet's own)
};

} // namespace engstrom
