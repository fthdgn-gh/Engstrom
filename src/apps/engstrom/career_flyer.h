#pragma once

// An event's flyer (docs/formats/career.md, "The flyer"): the FLYER*,
// EVENTFEE and EVENTPLAYERFEE elements the calendar and the meeting share.

#include "game/career/career.h"
#include "play/front_end_window.h"

#include <string>
#include <vector>

namespace engstrom {

void fillCareerFlyer(play::FrontEndWindow& w, game::career::Career& career, const std::vector<std::string>& strings,
                     const game::career::Event& e);

} // namespace engstrom
