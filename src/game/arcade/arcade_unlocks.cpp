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
    // A series' [UnlockTracks] block: the one numbered series + 1.
    const auto block = [&](int s) -> const assets::ArcadeUnlock* {
        for (const assets::ArcadeUnlock& b : races.unlocks) {
            if (b.level == s + 1) return &b;
        }
        return nullptr;
    };
    for (int s = 0; s < progress.seriesCount(); ++s) {
        const bool normal = progress.kind(s) == ArcadeProgress::Kind::Normal;
        if (normal && progress.open(s)) {
            for (int i = 0; i < kFinal; ++i) {
                addRoute(progress.race(s, i));
                addCar(progress.race(s, i));
            }
            if (const assets::ArcadeUnlock* b = block(s)) {
                for (const std::string& t : b->tracks) routes_.insert(core::toLower(t));
            }
        }
        if (normal && !progress.locked(s, kFinal)) addRoute(progress.race(s, kFinal));
        if (const assets::ArcadeUnlock* b = block(s); normal && b && progress.completed(s, kFinal)) {
            for (const std::string& t : b->bonusTracks) routes_.insert(core::toLower(t));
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
