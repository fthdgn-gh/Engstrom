#include "play/replay_screen.h"

#include "assets/frontend/languages.h"
#include "game/hud/accessibility.h"

#include <algorithm>

namespace play {

namespace {

// english.txt lines: the playback state (PLAYING, FAST FORWARD, SLOW-MOTION,
// PAUSED) and the icons' tooltips (HIDE ... EXIT), by the menu's order.
constexpr size_t kTextState = 504, kTextTooltip = 1649;
constexpr float kSlowMotion = 0.25f;
constexpr float kFastForward = 0.25f;  // race seconds a game frame (1/60 s): one keyframe, 15x

// The panel: the elements the HIDE icon hides ("RP_").
const char* const kPanel[] = {"RP_INFO",         "RP_METER",     "RP_MENU",     "RP_TOOLTIP",
                              "RP_BOTTOMPANEL2", "RP_ANILINE3",  "RP_NEXT_BUT", "RP_SEL_BUT",
                              "RP_BACK_BUT",     "RP_NEXT_TEXT", "RP_SEL_TEXT", "RP_BACK_TEXT"};

} // namespace

ReplayScreen::ReplayScreen(gfx::Device& device, const ScreenSettings& o, std::vector<std::string> strings, int carCount)
    : strings_(std::move(strings)), carCount_(carCount) {
    window_ = std::make_unique<scene::UiScreen>(device, o.gameDir, "hud_replay");
    if (o.uiAnchored) window_->setLayout(scene::UiScreen::Layout::Anchored);
    if (o.uiScaledText) window_->setTextSize(scene::UiScreen::TextSize::Scaled);
    window_->setTextGrowth(game::accessibility().menuText);
    // When it opens: not the attract demo's, no Cruise moves; NEXT CAR
    // only with another car to follow.
    for (const char* id : {"ATTRACT", "ATTRACT_LOGO", "CRUISEMOVE"}) window_->setVisible(id, false);
    // (The loop's black is the PLEASE WAIT screen, the session's.)
    window_->setVisible("BACKGROUND", false);
    window_->setSelected("RP_MENU", 4);  // PLAY (GUESS: the default item is not decoded)
    transitions_ = std::make_unique<frontend::WindowTransitions>(window_->window());
}

void ReplayScreen::setDemo(bool touch) {
    demo_ = true;
    showPanel(false);
    for (const char* id : {"ATTRACT", "ATTRACT_LOGO"}) window_->setVisible(id, true);
    if (touch) {
        const std::string text = assets::portText("touch.demo");
        if (!text.empty()) window_->setText("ATTRACT", text);
    }
}

void ReplayScreen::opened() {
    transitions_->restart();
}

void ReplayScreen::holdKeys(const input::Actions& ui) {
    leftHeld_ = ui.active("LEFT");
    rightHeld_ = ui.active("RIGHT");
    selectHeld_ = ui.active("SELECT");
    nextHeld_ = ui.active("SELECT2");
    backHeld_ = ui.active("BACK");
}

void ReplayScreen::play() {
    paused_ = fastForward_ = false;
    speed_ = 1.0f;
}

float ReplayScreen::raceSeconds(float seconds) const {
    if (paused_) return 0.0f;
    if (fastForward_) return kFastForward * seconds * 60.0f;  // the game's 15x at any display rate
    return seconds * speed_;
}

void ReplayScreen::showPanel(bool on) {
    for (const char* id : kPanel) window_->setVisible(id, on);
}

ReplayScreen::Command ReplayScreen::update(const input::Actions& ui) {
    // A press, not a hold (the keys held when it opens wait to be let go).
    const auto pressed = [&](const char* action, bool& held) {
        const bool now = ui.active(action);
        const bool press = now && !held;
        held = now;
        return press;
    };
    const bool left = pressed("LEFT", leftHeld_), right = pressed("RIGHT", rightHeld_);
    const bool select = pressed("SELECT", selectHeld_), next = pressed("SELECT2", nextHeld_);
    const bool back = pressed("BACK", backHeld_);
    if (demo_) return left || right || select || next || back ? Command::Exit : Command::None;
    // Input while the transitions run completes them (docs/formats/front-end.md, "Input").
    if ((left || right || select || next || back) && transitions_->running()) transitions_->finish();

    // HIDE holds the panel away until the next SELECT or BACK.
    if (hidden_) {
        if (select || back) {
            hidden_ = false;
            showPanel(true);
        }
        return Command::None;
    }
    const std::vector<std::string> actions = window_->menuActions("RP_MENU");
    int item = std::clamp(window_->selected("RP_MENU"), 0, std::max(0, int(actions.size()) - 1));
    if (left || right) {
        item = std::clamp(item + (right ? 1 : -1), 0, std::max(0, int(actions.size()) - 1));
        window_->setSelected("RP_MENU", item);
        if (fastForward_) play();  // moving the cursor ends fast forward
    }
    if (back) return Command::Exit;
    if (next && carCount_ >= 2 && !paused_) return Command::NextCar;
    if (!select || actions.empty()) return Command::None;

    // The icons.
    const std::string& action = actions[size_t(item)];
    if (action == "hide" && !paused_) {
        hidden_ = true;
        showPanel(false);
    } else if (action == "next_car") {
        if (!paused_) return Command::ChangeView;
    } else if (action == "rew") {
        play();
        return Command::Restart;
    } else if (action == "slow") {
        play();
        speed_ = kSlowMotion;
    } else if (action == "play") {
        play();
    } else if (action == "stop") {
        if (paused_) {
            play();
        } else {
            play();
            paused_ = true;
        }
    } else if (action == "ff") {
        const bool on = !fastForward_;
        play();
        fastForward_ = on;
    } else if (action == "eject") {
        return Command::Exit;
    }
    return Command::None;
}

void ReplayScreen::draw(gfx::Device& device, float width, float height, float opened, float frameSeconds,
                        float progress) {
    const auto line = [&](size_t i) { return i < strings_.size() ? strings_[i] : std::string(); };
    // Update: the state, the progress, the highlighted icon's
    // name; the footer's hints only while playing.
    const size_t state = paused_ ? 3 : speed_ < 1.0f ? 2 : fastForward_ ? 1 : 0;
    window_->setText("RP_INFO", line(kTextState + state));
    window_->setValue("RP_METER", std::clamp(progress, 0.0f, 1.0f));
    window_->setText("RP_TOOLTIP", line(kTextTooltip + size_t(std::max(0, window_->selected("RP_MENU")))));
    if (!hidden_ && !demo_) {
        for (const char* id : {"RP_NEXT_BUT", "RP_NEXT_TEXT"}) window_->setVisible(id, !paused_ && carCount_ >= 2);
        for (const char* id : {"RP_SEL_BUT", "RP_SEL_TEXT"}) window_->setVisible(id, !paused_);
    }
    // Each element's transition as it looks now (the icons fade in, the
    // footer slides in from the right).
    std::vector<scene::UiScreen::ElementLook> looks(window_->window().elements.size());
    for (size_t i = 0; i < looks.size(); ++i) {
        const frontend::Transition::Look l = transitions_->look(i);
        looks[i] = {l.dx, l.dy, l.alpha, l.size, l.flash, l.hidden};
    }
    window_->setLooks(std::move(looks));
    window_->draw(device, width, height, opened);
    transitions_->advance(frameSeconds);
}

} // namespace play
