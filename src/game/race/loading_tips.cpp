#include "game/race/loading_tips.h"

#include "core/text.h"

#include <utility>

namespace game {

namespace {

// english.txt lines: by type; the general tips (13), the career's (16), the
// team race's reminder.
constexpr size_t kSprint = 73, kPerfectLap = 74, kSpeed = 75, kTimedLap = 76;
constexpr size_t kShowOff[3] = {77, 1878, 1879};
constexpr size_t kGeneral = 1849, kCareer = 1862, kTeamRace = 1822;
constexpr int kGeneralCount = 13, kCareerCount = 16;

} // namespace

LoadingTips::LoadingTips(std::function<int()> random) : random_(std::move(random)) {}

size_t LoadingTips::pick(const Race& race) {
    // Both counters move on every loading screen, the career's first.
    career_ = career_ < 0 ? (random_() & (kCareerCount - 1)) : (career_ + 1) % kCareerCount;
    general_ = general_ < 0 ? random_() % kGeneralCount : (general_ + 1) % kGeneralCount;
    const std::string type = core::toLower(race.type);
    if (type == "sprint") return kSprint;
    if (type == "perfectlap") return kPerfectLap;
    if (type == "speed") return kSpeed;
    if (type == "timedlap") return kTimedLap;
    if (type == "showoff") return kShowOff[random_() % 3];
    if (race.career && race.teamRace && (random_() & 1)) return kTeamRace;
    if (race.career && (random_() & 1)) return kCareer + size_t(career_);
    return kGeneral + size_t(general_);
}

} // namespace game
