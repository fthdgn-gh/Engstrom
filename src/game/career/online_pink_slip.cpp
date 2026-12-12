#include "game/career/online_pink_slip.h"

// docs/formats/front-end.md, "Online career", "Pink slips".

#include "game/career/career_cars.h"

namespace game::career {

OnlineStake stakeOnlineCar(Career& career, int raced, const CarRecord& opponent, const std::function<void()>& save) {
    OnlineStake stake;
    std::vector<CarRecord>& garage = career.state().garage;
    if (raced < 0 || raced >= int(garage.size())) return stake;
    const CarRecord car = garage[size_t(raced)];
    garage.erase(garage.begin() + raced);
    career.garageChanged();
    if (save) save();
    garage.push_back(car);
    career.garageChanged();
    stake.on = true;
    stake.opponent = opponent;
    return stake;
}

void settleOnlineStake(Career& career, OnlineStake& stake, StakeResult result) {
    if (!stake.on) return;
    CareerState& s = career.state();
    if (result == StakeResult::Won && int(s.garage.size()) < kGarageSize) {
        CarRecord car = stake.opponent;
        // Handed over fit to race (Engstrom's choice: what the original's
        // car holds beyond its network record is open): no damage or wear,
        // a full nitro tank.
        car.hasDamageGrid = true;
        repairCar(car);
        computePower(car, career.data());
        s.garage.push_back(car);
        unlockFittedParts(s.player, car, career.data());
    } else if (result == StakeResult::Lost && !s.garage.empty()) {
        s.garage.pop_back();
    }
    career.garageChanged();
    stake = {};
}

StakeResult stakeResult(const StakeFacts& f) {
    if (f.inLobby) {
        if (f.players < 2) return f.hosting && f.opponentLeftUnfinished ? StakeResult::Won : StakeResult::Lost;
        if (f.ownPoints == f.otherPoints) return StakeResult::Draw;
        return f.ownPoints > f.otherPoints ? StakeResult::Won : StakeResult::Lost;
    }
    return f.finishedFirst || f.hostLeft || (f.hosting && f.opponentQuit) ? StakeResult::Won : StakeResult::Lost;
}

} // namespace game::career
