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

ArcadeUnlocks::ArcadeUnlocks(const ArcadeProgress& progress, const assets::ArcadeRaces& races,
                             const assets::ArcadeSave& save, const std::vector<std::string>& carTable,
                             const std::vector<std::string>& routeTable)
    : ArcadeUnlocks(progress, races) {
    for (size_t i = 1; i < save.carLocked.size() && i < carTable.size(); ++i) {
        if (!save.carLocked[i] && !carTable[i].empty()) cars_.insert(core::toLower(carTable[i]));
    }
    for (size_t i = 1; i < save.locationLocked.size() && i < routeTable.size(); ++i) {
        if (!save.locationLocked[i] && !routeTable[i].empty()) routes_.insert(core::toLower(routeTable[i]));
    }
}

void ArcadeUnlocks::store(assets::ArcadeSave& save, const std::vector<std::string>& carTable,
                          const std::vector<std::string>& routeTable) const {
    save.carLocked.resize(53, true);
    save.locationLocked.resize(109, true);
    for (size_t i = 1; i < save.carLocked.size() && i < carTable.size(); ++i) {
        if (!carTable[i].empty() && carUnlocked(carTable[i])) save.carLocked[i] = false;
    }
    for (size_t i = 1; i < save.locationLocked.size() && i < routeTable.size(); ++i) {
        if (!routeTable[i].empty() && routeUnlocked(routeTable[i])) save.locationLocked[i] = false;
    }
}

ArcadeUnlocks ArcadeUnlocks::everything() {
    ArcadeUnlocks all;
    all.all_ = true;
    return all;
}

bool ArcadeUnlocks::carUnlocked(const std::string& car) const {
    return all_ || cars_.count(core::toLower(car)) > 0;
}

bool ArcadeUnlocks::routeUnlocked(const std::string& world) const {
    return all_ || routes_.count(core::toLower(world)) > 0;
}

} // namespace game
