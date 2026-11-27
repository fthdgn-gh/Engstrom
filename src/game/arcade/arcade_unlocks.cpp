#include "game/arcade/arcade_unlocks.h"

#include "core/text.h"

namespace game {

ArcadeUnlocks::ArcadeUnlocks(const ArcadeProgress& progress, const assets::ArcadeRaces& races) {
    constexpr int kFinal = 4;  // race 5
    const auto addCar = [&](const assets::ArcadeRace* r) {
        if (const assets::ArcadeRaceCar* p = r ? r->player() : nullptr) cars_.insert(core::toLower(p->car));
    };
    const auto addRoute = [&](const assets::ArcadeRace* r) {
        if (r) routes_.insert(core::toLower(r->location));
    };
    for (int s = 0; s < progress.seriesCount(); ++s) {
        const bool normal = progress.kind(s) == ArcadeProgress::Kind::Normal;
        if (normal && progress.open(s)) {
            for (int i = 0; i < kFinal; ++i) {
                addRoute(progress.race(s, i));
                addCar(progress.race(s, i));
            }
            if (size_t(s) < races.unlocks.size()) {
                for (const std::string& t : races.unlocks[size_t(s)].tracks) routes_.insert(core::toLower(t));
            }
        }
        if (normal && !progress.locked(s, kFinal)) addRoute(progress.race(s, kFinal));
        if (normal && progress.completed(s, kFinal) && size_t(s) < races.unlocks.size()) {
            for (const std::string& t : races.unlocks[size_t(s)].bonusTracks) routes_.insert(core::toLower(t));
        }
        for (int i = 0; i <= kFinal; ++i) {
            if (progress.completed(s, i)) addCar(progress.race(s, i));
        }
    }
}

bool ArcadeUnlocks::carUnlocked(const std::string& car) const {
    return cars_.count(core::toLower(car)) > 0;
}

bool ArcadeUnlocks::routeUnlocked(const std::string& world) const {
    return routes_.count(core::toLower(world)) > 0;
}

} // namespace game
