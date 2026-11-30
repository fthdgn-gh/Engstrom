#pragma once

// A car's CREW CAR SCHEME (`schememenu`; docs/formats/career.md, "The crew's
// scheme"): SAVE AS CREW'S SCHEME keeps this car's look as the crew's (the
// profile's, free); APPLY SCHEME TO CAR shows the crew's look on the car
// while highlighted and puts it on for what differs.

#include "career_garage_preview.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "play/front_end_window.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace engstrom {

class CareerSchemeScreen {
public:
    // The look as the profile keeps it: 17 values (docs/formats/saves.md,
    // settings.dat 0x245).
    using Scheme = std::array<uint32_t, 17>;

    explicit CareerSchemeScreen(const std::vector<std::string>& strings) : strings_(strings) {}
    // The car, its preview, the crew's scheme as the profile has it.
    void use(game::career::Career& career, int car, GaragePreview* preview, const Scheme& crew);

    void open(play::FrontEndWindow& w);
    enum class Choice { None, Back, Ask, Box, Refused };
    Choice step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // The box's text (Ask, Box, Refused).
    std::string text() const { return text_; }
    // YES: SAVE gives the scheme to keep (true); APPLY pays. Either way
    // the window closes.
    bool answer(bool yes);
    const Scheme& crew() const { return crew_; }
    // The scheme from / into the profile's bytes (little-endian).
    static Scheme fromBytes(const std::vector<uint8_t>& bytes);
    static std::vector<uint8_t> toBytes(const Scheme& scheme);

private:
    std::string line(int n) const;
    game::career::CarRecord& car();
    Scheme lookOf(const game::career::CarRecord& r) const;
    void put(const Scheme& s, bool asCrew);
    int cost() const;

    const std::vector<std::string>& strings_;
    game::career::Career* career_ = nullptr;
    int car_ = -1;
    GaragePreview* preview_ = nullptr;
    Scheme crew_{}, own_{};
    bool previewing_ = false;
    bool saving_ = false;
    int cost_ = 0;
    std::string text_;
};

} // namespace engstrom
