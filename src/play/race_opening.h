#pragma once

// An arcade race's opening (not a replay's): the track intro with its
// "Welcome to" caption, then the sweep across the grid; the race waits until
// the chase camera takes over with 4 s to the go, as the game's start timer
// stands then (docs/formats/cameras.md, "Track intro (mode 9)" and "Pre-start
// sweep"). CHANGE_CAMERA skips to the chase camera.

#include "game/camera/track_intro.h"
#include "game/race/replay.h"
#include "input/actions.h"
#include "physics/collision_mesh.h"
#include "play/race_driver.h"
#include "scene/track/track_model.h"
#include "scene/ui/ui_screen.h"

#include <memory>
#include <string>

namespace play {

class RaceOpening {
public:
    // Without the track's intro camera the race starts on the chase camera
    // with 4 s to go. `recording` gets the start hold the race had.
    RaceOpening(const std::string& installDir, const std::string& track, const scene::TrackModel& trackModel,
                const physics::CollisionMesh* collision, RaceDriver& driver, game::Replay& recording);

    bool active() const { return stage_ != Stage::None; }
    bool inIntro() const { return stage_ == Stage::Intro; }

    // Moves the opening on; true on the frame it ends (the race clock then
    // runs and the chase camera takes over). CHANGE_CAMERA (the race's
    // controls) or SELECT (the menus': Enter) skips it.
    bool update(float seconds, const input::Actions& actions, const input::Actions& menuActions);

    // The opening's camera, if it is on: its view, position and the lens
    // scale for game::CameraLens.
    bool camera(core::Mat4& view, core::Vec3& eye, float& lensScale) const;
    // The intro's cut transition (game::TrackIntro::cutTransition); -1: none.
    float cutTransition() const { return stage_ == Stage::Intro && intro_ ? intro_->cutTransition() : -1.0f; }

    // The intro's caption, drawn by the HUD: white, fading in over
    // 2-3 s and out over 9-10 s, 60 px from the left and 90 px from the
    // bottom, the district a line (20 px) below.
    void drawCaption(gfx::Device& device, scene::UiScreen& screen, float width, float height) const;

private:
    void end();

    enum class Stage { None, Intro, Sweep };
    Stage stage_ = Stage::None;
    const scene::TrackModel& track_;
    const physics::CollisionMesh* collision_;
    RaceDriver& driver_;
    game::Replay& recording_;
    std::unique_ptr<game::TrackIntro> intro_;
    std::unique_ptr<game::PreStartCamera> sweep_;
    float introTime_ = 0;   // seconds into the intro (the caption's clock)
    float sweepTimer_ = 0;  // the game's start timer during the sweep
    std::string welcome_, district_;
};

} // namespace play
