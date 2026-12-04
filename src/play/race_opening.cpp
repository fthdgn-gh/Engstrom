#include "play/race_opening.h"

#include "assets/frontend/game_text.h"
#include "assets/frontend/languages.h"
#include "assets/track/intro_camera.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/race/race_session.h"

#include <algorithm>

namespace play {

RaceOpening::RaceOpening(const std::string& installDir, const std::string& track, const scene::TrackModel& trackModel,
                         const physics::CollisionMesh* collision, RaceDriver& driver, game::Replay& recording)
    : track_(trackModel), collision_(collision), driver_(driver), recording_(recording) {
    core::GameFiles files(installDir);
    files.mount("scripts.dat");
    const std::string camName = trackModel.world() + "_intro.cam";
    if (auto cam = files.read(camName)) {
        try {
            intro_ = std::make_unique<game::TrackIntro>(assets::parseIntroCamera(*cam, camName));
            stage_ = Stage::Intro;
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    } else {
        core::logWarning("no intro camera " + camName);
    }
    // The caption: english.txt line 1798 and the track's district
    // (config/districts.toml next to the executable).
    if (const std::vector<std::string> lines = assets::readGameText(files); !lines.empty()) {
        if (lines.size() > 1798) welcome_ = lines[1798];
    }
    const auto districts = assets::readByTrack("districts.toml");
    const auto it = districts.find(core::toLower(track));
    if (it != districts.end()) district_ = it->second;
    // No intro file: straight to the chase camera with 4 s to go.
    if (stage_ == Stage::None) end();
}

void RaceOpening::end() {
    stage_ = Stage::None;
    driver_.startCountdown(game::RaceSession::kSkippedIntro);
    recording_.startHold = game::RaceSession::kSkippedIntro;
}

bool RaceOpening::update(float seconds, const input::Actions& actions, const input::Actions& menuActions) {
    if (stage_ == Stage::None) return false;
    bool ended = false;
    if (stage_ == Stage::Intro) {
        introTime_ += seconds;
        if (!intro_->update(seconds)) {
            // The intro is over: the start timer is set to 6 s and the sweep
            // shows the grid.
            sweep_ = std::make_unique<game::PreStartCamera>(track_.route().grid, collision_);
            sweepTimer_ = game::RaceSession::kCountdown;
            stage_ = Stage::Sweep;
        }
    }
    if (stage_ == Stage::Sweep) {
        sweep_->update(seconds, driver_.position() + core::Vec3{0, 50, 0});
        sweepTimer_ -= seconds;
        if (sweepTimer_ < game::RaceSession::kSkippedIntro || sweep_->done()) ended = true;
    }
    // Skipped (docs/formats/cameras.md, "Track intro (mode 9)"): the change
    // camera button, or the menus' select (Enter).
    if (actions.active("CHANGE_CAMERA") || menuActions.active("SELECT")) ended = true;
    if (ended) end();
    return ended;
}

bool RaceOpening::camera(core::Mat4& view, core::Vec3& eye, float& lensScale) const {
    if (stage_ == Stage::Intro) {
        view = intro_->viewMatrix();
        eye = intro_->position();
        lensScale = std::clamp(intro_->fovScale(), 0.05f, 1.5f);  // the intro camera's zoom
        return true;
    }
    if (stage_ == Stage::Sweep) {
        view = sweep_->viewMatrix();
        eye = sweep_->position();
        lensScale = game::PreStartCamera::kFovScale;
        return true;
    }
    return false;
}

void RaceOpening::drawCaption(gfx::Device& device, scene::UiScreen& screen, float width, float height) const {
    if (stage_ != Stage::Intro || welcome_.empty() || introTime_ >= 10.0f) return;
    const float alpha = std::clamp(std::min(introTime_ - 2.0f, 10.0f - introTime_), 0.0f, 1.0f);
    const float white[4] = {1, 1, 1, alpha};
    // The game's pixels, scaled as the text is past its largest font files;
    // the second line's 20 px in proportion to the text (they overlapped
    // with the game's larger font files).
    const float s = scene::UiScreen::textScale(width, height);
    const float first = height - 90.0f * s;
    const float step = screen.textStep(width, height, "concielian12", 20.0f);
    screen.drawText(device, width, height, "concielian12", 60.0f * s, first, welcome_, white);
    if (!district_.empty()) {
        screen.drawText(device, width, height, "concielian12", 60.0f * s, first + step, "'" + district_ + "'",
                        white);
    }
}

} // namespace play
