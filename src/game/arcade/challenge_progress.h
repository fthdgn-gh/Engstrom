#pragma once

// The Challenge Series' progress as a driver's profile keeps it: the
// ChallengeSeries section of engstrom.dat (docs/formats/saves.md,
// "engstrom.dat"). Only what is won, by the challenges' ids; what that
// unlocks follows from it, so the list can grow or change its order.

#include "assets/frontend/challenge_series.h"
#include "game/arcade/arcade_progress.h"

#include <cstdint>
#include <string>
#include <vector>

namespace game {

// The ids won, to and from the section. Reading throws core::ParseError on
// a section that is cut short or of a later version.
std::vector<uint8_t> writeChallengeSection(const std::vector<std::string>& won);
std::vector<std::string> readChallengeSection(const std::vector<uint8_t>& section);

// Fresh progress with these won. Ids the list has not (a mod's, switched
// off) are passed over.
ArcadeProgress challengeProgress(const assets::ChallengeList& list, const std::vector<std::string>& won);

// The ids won in `progress`, then those of `before` the list has not.
std::vector<std::string> challengesWon(const assets::ChallengeList& list, const ArcadeProgress& progress,
                                       const std::vector<std::string>& before);

} // namespace game
