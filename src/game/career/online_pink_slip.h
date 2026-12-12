#pragma once

// An online career game's pink slip (docs/formats/front-end.md, "Online
// career", "Pink slips"): the stake at the launch and its settling.

#include "game/career/career.h"

#include <functional>

namespace game::career {

struct OnlineStake {
    bool on = false;
    CarRecord opponent;  // the opponent's car as it races (from its car block)
};

// The launch: the raced car (garage index `raced`) leaves the garage and the
// career is saved without it (`save`), so a lost connection or a crash
// loses it; then it comes back as the garage's last car, which a loss takes
// away. The stake (with the opponent's car) is returned.
OnlineStake stakeOnlineCar(Career& career, int raced, const CarRecord& opponent, const std::function<void()>& save);

// The result: a win adds the opponent's car (undamaged; its fitted parts'
// levels unlocked for its model), a loss removes the garage's last car, a
// draw changes nothing. The stake is cleared.
enum class StakeResult { Won, Lost, Draw };
void settleOnlineStake(Career& career, OnlineStake& stake, StakeResult result);

} // namespace game::career
