#include "play/soundtrack_screen.h"

#include <algorithm>

namespace play {

namespace {

constexpr size_t kDone = 552;       // english.txt: DONE
constexpr float kFadeRate = 3.15f;  // a second, each way

} // namespace

SoundtrackScreen::SoundtrackScreen(game::Options& options, MusicPlayer& music, FrontEndAudio& audio,
                                   const std::vector<std::string>& strings)
    : options_(options), music_(music), audio_(audio), strings_(strings) {}

bool SoundtrackScreen::included(size_t track) const {
    const auto& off = options_.soundtracksOff;
    return std::find(off.begin(), off.end(), music_.tracks()[track].name) == off.end();
}

void SoundtrackScreen::open(FrontEndWindow& w) {
    // A row per track, then DONE.
    std::vector<frontend::MenuItem> items;
    std::vector<std::string> captions;
    for (size_t i = 0; i < music_.tracks().size(); ++i) {
        frontend::MenuItem item;
        item.value = float(i);
        item.action = "song";
        items.push_back(item);
        captions.push_back(music_.tracks()[i].title);
    }
    frontend::MenuItem done;
    done.action = "done";
    items.push_back(done);
    captions.push_back(kDone < strings_.size() ? strings_[kDone] : "DONE");
    if (frontend::Menu* songs = w.menus().find("SONGMENU")) {
        songs->setItems(items);
        songs->select(0);
    }
    if (frontend::Menu* ticks = w.menus().find("TICKMENU")) {
        ticks->setItems(std::vector<frontend::MenuItem>(items.size()));
        ticks->select(0);
    }
    w.screen().setMenuItems("SONGMENU", captions);
    w.screen().setMenuItems("TICKMENU", std::vector<std::string>(items.size()));
    showTicks(w);
    auditioning_ = false;
    fade_ = 0.0f;
}

void SoundtrackScreen::showTicks(FrontEndWindow& w) {
    std::vector<std::string> textures;
    for (size_t i = 0; i < music_.tracks().size(); ++i) textures.push_back(included(i) ? "ui_yes" : "ui_no");
    textures.push_back("");  // DONE
    w.screen().setMenuItemTextures("TICKMENU", textures);
}

SoundtrackScreen::Result SoundtrackScreen::step(FrontEndWindow& w, frontend::UiCode code, bool moved,
                                                frontend::UiSounds& sounds, float seconds) {
    using frontend::UiCode;
    // The cross-fade between the menu music and the audition.
    if (moved) auditioning_ = false;  // a move ends it
    fade_ = std::clamp(fade_ + (auditioning_ ? kFadeRate : -kFadeRate) * seconds, 0.0f, 1.0f);
    audio_.setMusicShare(1.0f - fade_);
    music_.setVolume(options_.music * fade_);
    music_.update();
    if (!auditioning_ && fade_ == 0.0f && music_.current() >= 0) music_.stop();

    const frontend::Menu* songs = w.menus().find("SONGMENU");
    const frontend::MenuItem* item = songs ? songs->selectedItem() : nullptr;
    switch (code) {
        case UiCode::Select:
            sounds.play("CLICK");
            if (!item || item->action == "done") return Result::Done;
            {
                // Ticks it in or out of the soundtrack.
                const std::string& name = music_.tracks()[size_t(item->value)].name;
                auto& off = options_.soundtracksOff;
                const auto it = std::find(off.begin(), off.end(), name);
                if (it == off.end()) {
                    off.push_back(name);
                } else {
                    off.erase(it);
                }
                showTicks(w);
            }
            break;
        case UiCode::Select2:
            // AUDITION TRACK: this one from its start.
            if (item && item->action == "song") {
                music_.setVolume(options_.music * fade_);
                music_.play(int(item->value));
                auditioning_ = true;
            }
            break;
        case UiCode::Back:
            sounds.play("CLICK");
            return Result::Back;
        default:
            break;
    }
    return Result::None;
}

void SoundtrackScreen::close() {
    music_.stop();
    auditioning_ = false;
    fade_ = 0.0f;
    audio_.setMusicShare(1.0f);
    music_.setPlaylist(options_.soundtracksOff);
}

} // namespace play
