#pragma once

// The ghost of a race driven alone: the player's best run so far, drawn as a
// see-through car, and the run being driven, kept when it is better.
// docs/port/ghosts.md.

#include "game/race/ghost_run.h"
#include "game/race/race_session.h"
#include "gfx/device.h"
#include "scene/car/car_model.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace play {

class GhostCar {
public:
    // Where the best run is kept (the driver's profile): its file's bytes,
    // none when there is none yet.
    struct Store {
        std::function<std::optional<std::vector<uint8_t>>()> read;
        std::function<bool(const std::vector<uint8_t>&)> write;
    };
    // `look`: the player's car's dress (null: stock).
    GhostCar(gfx::Device& device, const std::string& gameDir, const std::string& car, const assets::CarLook* look,
             const game::GhostSettings& settings, Store store);
    ~GhostCar();
    GhostCar(const GhostCar&) = delete;
    GhostCar& operator=(const GhostCar&) = delete;

    // The race from its start again: a new run, against the best one.
    void restart();
    // After the race's steps: takes the run's sample, keeps the run at its
    // finish if it is the best, and moves the ghost.
    void update(const game::RaceSession& session, float seconds);
    // After the cars. `eye`: the camera, for its detail level.
    void draw(gfx::Device& device, const core::Vec3& eye, float detail);

private:
    void finish(const game::RaceSession& session);

    gfx::Device& device_;
    std::string gameDir_, car_;
    std::optional<assets::CarLook> look_;
    game::GhostSettings settings_;
    Store store_;
    game::GhostRun run_;                      // being driven
    std::optional<game::GhostRun> best_;      // raced against
    std::optional<game::GhostRun> next_;      // a better one, raced against from the next start
    std::unique_ptr<scene::CarModel> model_;  // made with the first ghost
    void makeModel();
    gfx::TextureId tint_ = 0;
    bool finished_ = false;
    float opacity_ = 0;  // this frame's: none on top of the player's car
    float roll_ = 0;     // the wheels'
    std::optional<core::Vec3> last_;
};

} // namespace play
