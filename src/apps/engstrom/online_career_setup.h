#pragma once

// The online career's set-up after the race type and route
// (docs/formats/front-end.md, "Online career"): SELECT DRIVERS
// (`cmsonlinecrewracesetup`, a team race), SELECT CARS
// (`cmsonlineracesetup`: the career's garage, one car per driver, each sent
// as it is picked) and the GRID (`cmsonlinegridwalk`: every player's car,
// ready for all of this machine's drivers).

#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "net/lan/lan_session.h"
#include "play/front_end_window.h"
#include "play/turntable_view.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class OnlineCareerSetUp {
public:
    static constexpr const char* kDrivers = "cmsonlinecrewracesetup";
    static constexpr const char* kCars = "cmsonlineracesetup";
    static constexpr const char* kLoad = "online_careerload";
    static constexpr const char* kGrid = "cmsonlinegridwalk";

    OnlineCareerSetUp(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                      bool widescreen);
    ~OnlineCareerSetUp();
    void releaseViews();
    void setWidescreen(bool on);

    // The career and the session the windows read (null: none).
    void setSources(game::career::Career* career, net::lan::LanSession* session) {
        career_ = career;
        session_ = session;
    }
    // Whether a window is one of the set-up's.
    static bool isSetUpWindow(const std::string& name);
    // The window a machine enters the set-up by (stage 8): the GRID once
    // reached (until the lobby opens), else the drivers (a team race not
    // a Show Off) or the cars.
    std::string entryWindow() const;
    void lobbyOpened() { gridReached_ = false; }

    // --- SELECT DRIVERS
    void openDrivers(play::FrontEndWindow& w);
    // True: CONTINUE with every driver chosen (on to the cars).
    bool stepDrivers(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    // --- SELECT CARS
    enum class CarsAsk { None, Repair, NoCash, Go };
    void openCars(play::FrontEndWindow& w);
    CarsAsk stepCars(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // The repair the box asks about: its cost; done on YES (the car then
    // chosen).
    int repairCost() const;
    void repair(play::FrontEndWindow& w);

    // --- GRID
    void openGrid(play::FrontEndWindow& w);
    void stepGrid(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    void stepViews(play::FrontEndWindow& w, float seconds);

    // The crew member (the player's crew slot, 0 the player) who drives this
    // machine's entry `index`.
    int driverOf(uint32_t index) const;

private:
    std::string line(int n) const;
    bool teamRace() const;
    int team() const;
    std::vector<int> eligibleCars() const;
    std::string carCaption(int garageIndex) const;
    void showDrivers(play::FrontEndWindow& w);
    void showCars(play::FrontEndWindow& w);
    void choose(int garageIndex);
    void showGrid(play::FrontEndWindow& w);
    bool ready() const;

    gfx::Device& device_;
    std::string gameDir_;
    const std::vector<std::string>& strings_;
    bool widescreen_;
    game::career::Career* career_ = nullptr;
    net::lan::LanSession* session_ = nullptr;
    bool gridReached_ = false;

    std::vector<int> drivers_ = {0};  // crew slots, in the order chosen; the player first
    std::unique_ptr<frontend::ButtonFocus> driverFocus_;

    std::array<int, 3> cars_ = {-1, -1, -1};  // garage indices per driver slot
    int chosenCount_ = 0;
    int repairing_ = -1;
    std::unique_ptr<play::TurntableView> turntable_;
    std::string shownCar_;

    struct View {
        std::unique_ptr<play::TurntableView> turntable;
        std::string shown;
    };
    std::array<View, 6> views_;
};

} // namespace engstrom
