#pragma once

// The test drive's cut scene (`cmscutscene`; docs/formats/career.md, "Test
// drive"): SUPER SPEEDWAY GARAGE, three camera shots while the career's
// cars roll out (game::career::TestDriveScene), then the drive. CONTINUE
// skips a shot (in the last, starts the drive); BACK returns to the garage.

#include "front_end_engine.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "game/career/test_drive_scene.h"
#include "play/front_end_window.h"
#include "play/test_drive_view.h"

#include <memory>
#include <string>

namespace engstrom {

class CareerTestDriveScene {
public:
    CareerTestDriveScene(gfx::Device& device, std::string gameDir, bool widescreen)
        : device_(device), gameDir_(std::move(gameDir)), widescreen_(widescreen) {}
    ~CareerTestDriveScene() { engine_.stop(); }

    // Opened for a test drive of garage car `car`: the cars the last event
    // travelled to allowed (the session's), else that car alone. `sfx`: the
    // AUDIO page's SFX.
    void open(play::FrontEndWindow& w, game::career::Career& career, int car, float sfx);
    enum class Result { None, Drive, Back };
    Result step(frontend::UiCode code, frontend::UiSounds& sounds, float seconds);
    // The black over the screen this frame, 0..1 (the front end's fade).
    float fade() const { return scene_ ? scene_->fade() : 0.0f; }
    void close();

private:
    gfx::Device& device_;
    std::string gameDir_;
    bool widescreen_;
    std::unique_ptr<game::career::TestDriveScene> scene_;
    std::unique_ptr<play::TestDriveView> view_;
    FrontEndEngine engine_;  // the first car's
    float sfx_ = 1;
};

} // namespace engstrom
