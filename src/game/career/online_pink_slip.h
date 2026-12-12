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

// What decides it. Back in the lobby with both players: the higher lobby
// points win, equal ones draw; with the opponent gone, the host wins when it
// had not finished first, a client loses. The race left before the lobby:
// won when this player had finished first, the host had left, or (hosting)
// the opponent had quit (not lost its connection).
struct StakeFacts {
    bool inLobby = false;
    int players = 0;                     // in the lobby
    int ownPoints = 0, otherPoints = 0;  // the lobby points, both players there
    bool hosting = false;
    bool finishedFirst = false;           // this machine's player first home
    bool opponentLeftUnfinished = false;  // the opponent left, not first home
    bool opponentQuit = false;            // ... by quitting
    bool hostLeft = false;
};
StakeResult stakeResult(const StakeFacts& f);

} // namespace game::career
