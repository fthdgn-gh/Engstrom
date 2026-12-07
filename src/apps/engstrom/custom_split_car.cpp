// Split screen's car screen, `split_selcar` (docs/formats/split-screen.md,
// "Setup"): player 1 on the left, player 2 on the right, each choosing a
// car of the group both share, its colour and mods, then READY; the race
// loads once both are ready. Player 2's half stays covered (PRESS START)
// until a device is claimed for them (the front end's).

#include "custom_screens.h"

#include "core/log.h"
#include "core/text.h"

#include <cstdio>

namespace engstrom {

namespace {

constexpr size_t kBhp = 484;          // english.txt "BHP"
constexpr size_t kDriveTypes = 1830;  // FWD, RWD, 4WD

// Player p's element: the left half's ids, the right half's with a 2 (the
// .ui's names: CAR3D / CAR3D2, CARNAME / CARNAME2, BHP1 / BHP2...).
std::string id(const char* left, const char* right, int player) {
    return player == 0 ? left : right;
}

} // namespace

void CustomScreens::openSplitCar(play::FrontEndWindow& w) {
    if (!unlocks_) unlocks_ = makeUnlocks();
    const std::vector<std::string>& cars = groupCars();
    scene::UiScreen& s = w.screen();
    for (const assets::UiElement& e : s.window().elements) {
        if (core::toUpper(e.id).find("MODDING") != std::string::npos) s.setVisible(e.id, false);
    }
    // Each player from the group's first unlocked car, not ready.
    play::TurntableView::Style style;
    style.startYaw = -2.356f;  // the game's LoadCar angle (negated, as the style's)
    for (int p = 0; p < 2; ++p) {
        SplitPlayer& player = split_[size_t(p)];
        player.slot = 0;
        while (player.slot < cars.size() && carLocked(cars[player.slot])) ++player.slot;
        if (player.slot >= cars.size()) player.slot = 0;
        player.colourIndex = 0;
        player.ready = false;
        player.shown.clear();
        if (!player.turntable) {
            player.turntable = std::make_unique<play::TurntableView>(device_, installDir_, widescreen_, style);
        }
        player.turntable->restart();
        s.setView(id("CAR3D", "CAR3D2", p), [this, p](gfx::Device& d, const scene::UiScreen::ViewRect& r) {
            if (const auto& t = split_[size_t(p)].turntable) t->draw(d, r);
        });
        showSplitCar(w, p);
    }
    setSecondJoined(w, joined_);
}

void CustomScreens::setSecondJoined(play::FrontEndWindow& w, bool joined) {
    joined_ = joined;
    if (!joined) split_[1].ready = false;
    w.screen().setVisible("PLAYER2COVER", !joined);
    w.screen().setVisible("PLAYER2LOGO", !joined);
    showSplitCar(w, 1);
}

void CustomScreens::showSplitCar(play::FrontEndWindow& w, int p) {
    const std::vector<std::string>& cars = groupCars();
    if (cars.empty()) return;
    SplitPlayer& player = split_[size_t(p)];
    game::CustomChoices::Car& pick = player.pick;
    pick.car = cars[player.slot % cars.size()];
    pick.modLevel = player.mods[pick.car];
    const auto chosen = player.paint.find(pick.car);
    pick.paint = chosen != player.paint.end() ? chosen->second : -1;
    const auto dial = player.dials.find(pick.car);
    pick.dialColour = dial != player.dials.end() ? dial->second : -1;
    const auto own = collection_.find(core::toLower(pick.car));
    pick.hasColour = own != collection_.end();
    if (pick.hasColour) pick.colour = own->second;

    scene::UiScreen& s = w.screen();
    const assets::CarDef* def = cars_.find(pick.car);
    s.setText(id("CARNAME", "CARNAME2", p), def ? def->displayName : pick.car);
    const std::string maker = def ? core::toLower(def->manufacturer) : std::string();
    const bool known = hasLogo(maker);
    s.setVisible(id("CARLOGO", "CARLOGO2", p), known);
    if (known) s.setTexture(id("CARLOGO", "CARLOGO2", p), "ui_" + maker);
    s.setText(id("DRIVE1", "DRIVE2", p), line(kDriveTypes + size_t(driveClass(pick.car))));
    char bhp[48];
    std::snprintf(bhp, sizeof bhp, "%d ", carBhp(pick.car, pick.modLevel, -1));
    s.setText(id("BHP1", "BHP2", p), bhp + line(kBhp));
    s.setVisible(id("LOCKED1", "LOCKED2", p), carLocked(pick.car));
    s.setVisible(id("READY1", "READY2", p), player.ready);
    const std::string shown = pick.car + "/" + std::to_string(pick.paint) + "/" + std::to_string(pick.modLevel) + "/" +
                              std::to_string(player.seed);
    if (player.turntable && shown != player.shown) {
        player.shown = shown;
        player.turntable->show(pick.car, lookOf(pick, player.seed));
    }
}

CustomScreens::Choice CustomScreens::stepSplitCar(play::FrontEndWindow& w, int p, frontend::UiCode code,
                                                  frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (p == 1 && !joined_) return Choice::None;
    SplitPlayer& player = split_[size_t(p)];
    const std::vector<std::string>& cars = groupCars();
    const int paints = std::max(int(cars_.paints.size()), 1);
    // Every choice is refused while the player is ready (BACK un-readies).
    const bool open = !player.ready;
    switch (code) {
        case C::Up:
        case C::Down:
            if (!open) break;
            player.colourIndex = (player.colourIndex + (code == C::Up ? 1 : paints - 1)) % paints;
            player.paint[player.pick.car] = player.colourIndex;
            if (!cars_.dialColours.empty()) {
                player.dials[player.pick.car] = int(random_() % cars_.dialColours.size());
            }
            sounds.play("CLICK");
            break;
        case C::Left:
        case C::Right:
            if (!open || cars.empty()) break;
            player.slot = (player.slot + (code == C::Right ? 1 : cars.size() - 1)) % cars.size();
            sounds.play("SELECT");
            break;
        case C::Select2:  // AUTO-MOD
        case C::Select3:  // CLEAR MODS
            if (!open || carLocked(player.pick.car)) break;
            player.mods[player.pick.car] = code == C::Select2 ? 2 : 0;
            player.seed = uint32_t(random_());
            sounds.play("CLICK");
            break;
        case C::Select:  // SELECT or START
            if (!open) break;
            if (carLocked(player.pick.car)) return Choice::Locked;
            player.ready = true;
            sounds.play("CLICK");
            break;
        case C::Back:
            sounds.play("CLICK");
            if (player.ready) {
                player.ready = false;
                break;
            }
            // Not ready: player 2's device goes (either player's BACK), and
            // player 1 goes back to the setup.
            if (p == 0) return Choice::Back;
            return Choice::SecondLeft;
        default:
            break;
    }
    showSplitCar(w, p);
    if (split_[0].ready && split_[1].ready && joined_) {
        // Both ready: the two cars, the race.
        const game::CustomChoices::Car& first = split_[0].pick;
        choices_.car = first.car;
        choices_.paint = first.paint;
        choices_.hasColour = first.hasColour;
        choices_.colour = first.colour;
        choices_.dialColour = first.dialColour;
        choices_.modLevel = first.modLevel;
        choices_.second = split_[1].pick;
        choices_.type = game::CustomType::Race;
        seed_ = split_[0].seed;
        build();
        return Choice::Go;
    }
    return Choice::None;
}

void CustomScreens::stepSplitViews(play::FrontEndWindow& w, float seconds) {
    bool busy = false;
    for (int p = 0; p < 2; ++p) {
        SplitPlayer& player = split_[size_t(p)];
        if (!player.turntable) continue;
        player.turntable->step(seconds);
        w.screen().setAlpha(id("CARFADE1", "CARFADE2", p), 1.0f - player.turntable->visibility());
        busy = busy || player.turntable->loading();
    }
    // The power readouts only while neither car is coming in.
    w.screen().setVisible("BHP1", !busy);
    w.screen().setVisible("BHP2", !busy);
}

} // namespace engstrom
