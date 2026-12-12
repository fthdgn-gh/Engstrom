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
        car.hasDamageGrid = true;  // a fresh one
        car.damage.fill(0);
        computePower(car, career.data());
        s.garage.push_back(car);
        unlockFittedParts(s.player, car, career.data());
    } else if (result == StakeResult::Lost && !s.garage.empty()) {
        s.garage.pop_back();
    }
    career.garageChanged();
    stake = {};
}

} // namespace game::career
