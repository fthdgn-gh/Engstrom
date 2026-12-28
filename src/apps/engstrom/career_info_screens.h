#pragma once

// The career's information screens (docs/formats/career.md, "The crew and
// stats screens"): the crew (`CMSCrew`), the respect overview and its help
// (`CMSRespectOverview`, `CMSRespectHelp`), the stats menu (`CMSStatsMenu`),
// the respect graph (`CMSStats`) and the car collection's stats
// (`CMSStatsCarCollection`).

#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "play/city_map_view.h"
#include "play/front_end_window.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class CareerInfoScreens {
public:
    // Lets the 3D views go (a race is loading: the Vita's memory); each
    // opening makes them again.
    void releaseViews();
    CareerInfoScreens(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                      bool widescreen)
        : device_(device), gameDir_(std::move(gameDir)), strings_(strings), widescreen_(widescreen) {}
    ~CareerInfoScreens();
    void use(game::career::Career* career) { career_ = career; }

    // --- The crew: the four slots, the focused one's stats.
    void openCrew(play::FrontEndWindow& w);
    bool stepCrew(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);  // true: BACK

    // --- The respect overview (true from step: BACK; `help`: SELECT2).
    void openOverview(play::FrontEndWindow& w);
    bool stepOverview(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds, float seconds,
                      bool& help);
    void openHelp(play::FrontEndWindow& w);

    // --- The stats menu: the chosen row's value (0 graph, 1 cars, 2 city
    // map), -1 none, -2 BACK.
    void openStatsMenu(play::FrontEndWindow& w);
    int stepStatsMenu(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    // --- The respect graph.
    void openGraph(play::FrontEndWindow& w);
    bool stepGraph(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);  // true: BACK

    // --- The car collection's stats. MOD CAR: the garage index to open
    // in the workshop.
    void openCars(play::FrontEndWindow& w);
    enum class CarsChoice { None, Back, ModCar };
    CarsChoice stepCars(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    int modCar() const { return modCar_; }

    // --- The city map: true from step: BACK (the panel closed).
    void openMap(play::FrontEndWindow& w);
    bool stepMap(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void animateMap(float seconds);
    // The narration's line name, once, 4 s after a view change ("" none).
    std::string takeNarration();

private:
    std::string line(int n) const;
    void showMate(play::FrontEndWindow& w);
    void refreshTicks(play::FrontEndWindow& w);
    void drawGraph(play::FrontEndWindow& w);
    void markLines(scene::UiScreen& s);  // (game::Accessibility::markLines)
    void addMark(scene::UiScreen& s, const std::string& button);
    int cashScale() const;
    void sortCars();
    void fillCars(play::FrontEndWindow& w);
    int mainRespectSource(int crew) const;
    void fillPanel(play::FrontEndWindow& w);
    void showPanel(play::FrontEndWindow& w, bool on);

    gfx::Device& device_;
    std::string gameDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_;
    game::career::Career* career_ = nullptr;
    std::unique_ptr<play::CityMapView> map_;
    int mapView_ = -1;
    float narrationClock_ = 0;
    std::string narration_;
    bool panel_ = false;
    std::unique_ptr<frontend::ButtonFocus> crewFocus_, graphFocus_;
    std::string lastFocus_;
    // The overview: each crew's three challenges "can be raced now".
    std::array<std::array<bool, 3>, game::career::kCrews> available_{};
    float blink_ = 0;
    // The graph's series shown (0 cash, 1..8 the crews), kept for the
    // session; Urban Maulerz at first.
    std::array<bool, game::career::kCrews> series_{false, true};
    // The car collection: the filter, the order, the car kept highlighted.
    int filter_ = 0;
    std::vector<int> order_;
    int keep_ = -1;
    int modCar_ = -1;
};

} // namespace engstrom
