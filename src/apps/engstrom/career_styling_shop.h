#pragma once

// The workshop's STYLING (docs/formats/career.md, "Styling"): the list of
// what can be changed (`stylingmenu`) and a window for each: body kits
// (`modmenu`), rims (`suppliers`, `wheelsmenu`), vinyls (`decalmenu`), neon
// (`neonmenu`), dials (`hudcolourmenu`), in-car entertainment (`icemenu`),
// horns (`hornmenu`). Each previews the highlighted choice on the car (or
// its dial mock-up, or its horn), BACK puts back what was fitted, SELECT on
// another asks the price (buymod) and a YES keeps it.

#include "career_garage_preview.h"
#include "frontend/colour_chart.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "play/front_end_window.h"
#include "play/showroom_view.h"

#include <functional>
#include <string>
#include <vector>

namespace engstrom {

class CareerStylingShop {
public:
    explicit CareerStylingShop(const std::vector<std::string>& strings) : strings_(strings) {}
    // The car being styled, its garage view and preview; `miles`: the dials
    // say MPH.
    void use(game::career::Career& career, int car, play::ShowroomView* view, GaragePreview* preview, bool miles);
    // The garage view went (CareerCarMenu::releaseView).
    void forgetView() { view_ = nullptr; }
    // This frame's held directions and time (the sliders, the colour chart).
    void setInput(const frontend::UiKeys& held, float seconds) {
        held_ = held;
        seconds_ = seconds;
    }
    // Plays a horn by its sound name ("" stops it).
    void setHorn(std::function<void(const std::string&)> horn) { horn_ = std::move(horn); }

    enum class Choice {
        None,
        Back,    // to the parent (route "back")
        Go,      // to go() (route by that name)
        Done,    // bought: to the parent (route "done")
        NotYet,  // not in Engstrom yet
        Ask,     // the price (buymod; canBuy() first)
        Box,     // a notice (boxLine())
    };
    // `kind`: the window's (lower case). The carsel window holds the price.
    Choice open(const std::string& kind, play::FrontEndWindow& w, play::FrontEndWindow& carMenu);
    Choice step(const std::string& kind, play::FrontEndWindow& w, play::FrontEndWindow& carMenu, frontend::UiCode code,
                frontend::UiSounds& sounds);
    void close(const std::string& kind, play::FrontEndWindow& carMenu);
    const std::string& go() const { return go_; }
    // `suppliers` lists the makers of `category` at `level` (the rims', or
    // the exhausts' from the tuning list); the maker chosen.
    void makersOf(int category, int level) {
        supCategory_ = category;
        supLevel_ = level;
    }
    const std::string& supplier() const { return supplier_; }
    int boxLine() const { return boxLine_; }

    // buymod: money at least the price; its text; the answer (YES pays and
    // keeps the choice). After a NO, Back when the window leaves too.
    bool canBuy() const;
    std::string buyText() const;
    Choice answer(bool yes);

private:
    std::string line(int n) const;
    game::career::CarRecord& car();
    void relook();
    void showPrice(play::FrontEndWindow& carMenu);
    int unlock(int slot) const;
    bool isPrototype() const;

    Choice openStyling(play::FrontEndWindow& w);
    Choice stepStyling(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openBodyKit(play::FrontEndWindow& w);
    Choice stepBodyKit(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openSuppliers(play::FrontEndWindow& w);
    Choice stepSuppliers(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    Choice openWheels(play::FrontEndWindow& w);
    Choice stepWheels(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openDecals(play::FrontEndWindow& w);
    Choice stepDecals(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openNeon(play::FrontEndWindow& w);
    Choice stepNeon(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openDials(play::FrontEndWindow& w);
    Choice stepDials(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openIce(play::FrontEndWindow& w);
    Choice stepIce(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openHorns(play::FrontEndWindow& w);
    Choice stepHorns(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openTints(play::FrontEndWindow& w);
    Choice stepTints(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openSponsor(play::FrontEndWindow& w);
    Choice stepSponsor(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void decalColours(play::FrontEndWindow& w, bool on);

    const std::vector<std::string>& strings_;
    game::career::Career* career_ = nullptr;
    int car_ = -1;
    play::ShowroomView* view_ = nullptr;
    GaragePreview* preview_ = nullptr;
    frontend::UiKeys held_;
    float seconds_ = 0;
    frontend::ColourChart chart_;  // decalmenu's
    bool decalChart_ = false;      // decalmenu: choosing the vinyl's colour
    float slider_ = 0;             // tintsmenu's value
    float fittedTint_ = 0;
    bool miles_ = true;
    std::function<void(const std::string&)> horn_;

    std::string kind_;  // the window asking the price
    std::string go_;    // the route Go names
    int boxLine_ = 0;
    int price_ = 0;
    bool priced_ = false;        // the price box shows
    bool stylingHint_ = false;   // "Remember to save some cash" shown (stylingmenu's)
    int slot_ = 0;               // the body-kit / decal slot
    int fitted_ = 0;             // the value at the window's open
    uint32_t fittedColour_ = 0;  // a colour at the open
    uint32_t fittedText_ = 0;
    int shown_ = -1;           // the item last previewed
    std::vector<int> values_;  // each item's value
    std::vector<uint32_t> colours_;
    std::string supplier_;
    int supCategory_ = 4, supLevel_ = 0;  // the rims' maker ("" STOCK)
    bool neonColours_ = false;            // neonmenu: the colours, not REMOVE / CHANGE
    bool neonRemove_ = false;
    int decalSelection_ = -1;  // decalmenu's item when it last closed
};

} // namespace engstrom
