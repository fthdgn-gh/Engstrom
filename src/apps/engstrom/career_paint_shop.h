#pragma once

// The workshop's PAINT (docs/formats/career.md, "Paint"): the layers
// (`colourmenu`: base, metallic, pearlescent, rim colour), the colour chart
// (`colourchoose`), the shine (`colourfocus`), the rim colours
// (`wheelcolourmenu`). A visit's changes add up to one bill, paid with BUY
// PAINT; the sponsor decals' colour uses the same chart, free.

#include "career_garage_preview.h"
#include "frontend/colour_chart.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "play/front_end_window.h"

#include <string>
#include <vector>

namespace engstrom {

class CareerPaintShop {
public:
    explicit CareerPaintShop(const std::vector<std::string>& strings) : strings_(strings) {}
    void use(game::career::Career& career, int car, GaragePreview* preview);
    // CUSTOMIZE's PAINT: a new visit (the colours kept to go back to, no
    // bill yet).
    void beginVisit();
    // The sponsor decals' colour on the chart next (layer 3).
    void stickerColour() { layer_ = 3; }
    void setInput(const frontend::UiKeys& held, float seconds) {
        held_ = held;
        seconds_ = seconds;
    }

    enum class Choice {
        None,
        Back,     // to the parent (route "back")
        Go,       // to go() (route by that name)
        Ask,      // a box with a YES / NO (ask(), askText())
        Box,      // a notice (boxLine())
        Refused,  // INSUFFICIENT CASH (boxLine())
    };
    Choice open(const std::string& kind, play::FrontEndWindow& w, play::FrontEndWindow& carMenu);
    Choice step(const std::string& kind, play::FrontEndWindow& w, play::FrontEndWindow& carMenu, frontend::UiCode code,
                frontend::UiSounds& sounds);
    void close(play::FrontEndWindow& carMenu);
    const std::string& go() const { return go_; }
    int boxLine() const { return boxLine_; }

    // The question asked: buy the paint, lose the changes, buy a rim colour.
    enum class Question { BuyPaint, LoseChanges, RimColour };
    Question question() const { return question_; }
    std::string askText() const;
    bool canBuyRimColour() const;
    // The answer; Go / Back when the window leaves.
    Choice answer(bool yes);

private:
    std::string line(int n) const;
    game::career::CarRecord& car();
    void changed();
    void showPrice(play::FrontEndWindow& carMenu);

    Choice openLayers(play::FrontEndWindow& w);
    Choice stepLayers(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openChart(play::FrontEndWindow& w);
    Choice stepChart(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openShine(play::FrontEndWindow& w);
    Choice stepShine(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    void openRimColours(play::FrontEndWindow& w);
    Choice stepRimColours(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);

    const std::vector<std::string>& strings_;
    game::career::Career* career_ = nullptr;
    int car_ = -1;
    GaragePreview* preview_ = nullptr;
    frontend::UiKeys held_;
    float seconds_ = 0;
    std::string go_;
    int boxLine_ = 0;
    Question question_ = Question::BuyPaint;

    // The visit.
    int bill_ = 0;                                                 // the paint bill so far
    bool billed_[3] = {};                                          // base, metallic, pearl counted in it
    bool noShinePicked_ = true;                                    // no metallic or pearl colour chosen yet
    uint32_t visitBase_ = 0, visitMetallic_ = 0, visitPearl_ = 0;  // at PAINT
    // colourmenu's open.
    uint32_t openMetallic_ = 0, openPearl_ = 0;
    float openMetallicShine_ = 0, openPearlShine_ = 0;
    int layer_ = 0;  // 0 base, 1 metallic, 2 pearl, 3 the sponsor decals
    int price_ = 0;
    bool priced_ = false;
    bool buyShown_ = false;
    int highlighted_ = -1;

    // colourchoose.
    frontend::ColourChart chart_;
    uint32_t restore_ = 0;
    bool placed_ = false;
    // colourfocus.
    float slider_ = 0;
    // wheelcolourmenu.
    int rimFitted_ = 2;
};

} // namespace engstrom
