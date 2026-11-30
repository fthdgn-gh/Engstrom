#include "career_car_spec.h"

#include "career_text.h"
#include "core/text.h"
#include "game/career/career_cars.h"

#include <algorithm>
#include <cmath>

namespace engstrom {

namespace {

using PC = assets::PartCategory;

// docs/formats/career.md, "Car spec": the performance columns P1..P7 (the
// wheels' in the styling row, V6) and the styling columns, by record slot.
struct Column {
    int slot;
    const char* icon;  // "P<n>" or "V<n>"
};
constexpr Column kPerformance[] = {
    {int(PC::Induction), "P1"}, {int(PC::Suspension), "P2"}, {int(PC::Exhaust), "P3"}, {int(PC::Brake), "P4"},
    {int(PC::Tyre), "P5"},      {int(PC::Turbo), "P6"},      {int(PC::Nitro), "P7"},   {int(PC::Wheel), "V6"},
};
// Visual slots: FBUMP, BONNET, SKIRT, RBUMP, SPOILER, the neon.
constexpr Column kStyling[] = {{0, "1"}, {2, "2"}, {4, "3"}, {1, "4"}, {3, "5"}, {9, "8"}};

constexpr float kWhite[4] = {1, 1, 1, 1};
constexpr float kNoChoice[4] = {0x28 / 255.0f, 0x28 / 255.0f, 0x28 / 255.0f, 1};  // 0xff282828

float pulsePhase = 0;  // runs on across opens, as the game's

} // namespace

std::string CareerCarSpec::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

bool CareerCarSpec::open(play::FrontEndWindow& w) {
    if (!career_) return false;
    scene::UiScreen& s = w.screen();
    const game::career::CareerData& d = career_->data();
    const int c = game::career::recordCar(car_, d);
    const game::career::CareerCar& info = d.cars[size_t(c)];
    s.setText("BHPVAL", std::to_string(int(car_.bhp)));  // truncated
    s.setText("CARVAL", info.def ? info.def->displayName : info.id);
    s.setText("CLASSVAL", std::to_string(std::clamp(d.classOf(car_.bhp), 0, 7) + 1));
    s.setText("SPENT", car_.invested > 0.0f ? careerMoney(int(car_.invested)) : line(432));
    s.setText("WINNINGS", car_.won > 0.0f ? careerMoney(int(car_.won)) : line(432));
    const float repair = game::career::repairCost(car_, d, game::career::bodyDamage(car_));
    s.setText("VALUE", careerMoney(game::career::sellValue(car_, d, repair)));
    fillIcons(w);
    s.setVisible("LOGO_BUT", own_);
    s.setVisible("LOGO_TEXT", own_);
    logos_ = !own_;
    return logos_;
}

void CareerCarSpec::fillIcons(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const game::career::CareerData& d = career_->data();
    const game::career::PlayerState& p = career_->state().player;
    const int c = game::career::recordCar(car_, d);
    for (const std::string& id : pulsing_) s.setAlpha(id, 1.0f);
    pulsing_ = {"KEYICON3"};  // the key's MOD AVAILABLE icon
    const auto icon = [&](const std::string& id, bool got, bool locked, bool pulses) {
        s.setVisible(id, true);
        s.setAlpha(id, 1.0f);  // a pulse left from another view ends
        s.setTexture(id, got ? "ui_mod_got" : locked ? "ui_mod_locked" : "ui_mod_available");
        if (!got && !locked && pulses) pulsing_.push_back(id);
    };

    // Performance: the fitted part's level "got"; the levels up to the
    // unlocked one available (pulsing above the fitted); the rest locked.
    // Another car's view locks nothing.
    for (const Column& col : kPerformance) {
        const int unlocked = p.partUnlocks[size_t(c)][size_t(col.slot)];
        const int8_t slot = car_.parts[size_t(col.slot)];
        const assets::PerformancePart* part =
            slot == -1 ? nullptr : d.parts->catalogue.find(PC(col.slot), int(uint8_t(slot)));
        const int fitted = part ? part->level : -1;
        for (int j = 0; j < 4; ++j) {
            const std::string id = std::string(col.icon) + "-" + std::to_string(j + 1);
            if (!s.window().find(id)) continue;
            const bool available = j <= unlocked || !own_;
            icon(id, j == fitted, j != fitted && !available, j > fitted);
        }
    }

    // Styling: one icon a slot, "got" when a custom part is fitted; a slot
    // the car has no choices for is greyed and its icon hidden. Open: the
    // neon's choices (taken as there being some).
    const game::career::CareerCar& info = d.cars[size_t(c)];
    for (const Column& col : kStyling) {
        bool choices = true;
        if (col.slot < assets::kVisualSlots && info.def) {
            const assets::PartList list = assets::partList(*info.def, col.slot);
            choices = !(list.meshes.empty() || (list.meshes.size() == 1 && list.firstIsStandard));
        }
        const std::string box = std::string("VB") + col.icon, id = std::string("V") + col.icon + "-1";
        s.setColour(box, choices ? kWhite : kNoChoice);
        if (!choices) {
            s.setVisible(id, false);
            continue;
        }
        const int unlocked = p.visualUnlocks[size_t(c)][size_t(col.slot)];
        const bool available = 0 <= unlocked || !own_;
        icon(id, car_.visual[size_t(col.slot)] >= 1, !available, true);
    }

    // Paint: metallic (V7-1) and pearl (V7-2), "got" when that colour
    // differs from the base, locked past the car's paint unlock.
    const auto rgb = [](uint32_t argb) { return argb & 0xffffff; };
    const bool metallic = rgb(car_.base) != rgb(car_.metallic), pearl = rgb(car_.base) != rgb(car_.pearl);
    const int paint = p.paintUnlock[size_t(c)];
    for (int b = 0; b < 2; ++b) {
        const std::string id = "V7-" + std::to_string(b + 1);
        if (!s.window().find(id)) continue;
        const bool locked = b > paint && own_;
        icon(id, !locked && (b == 0 ? metallic : pearl), locked, true);
    }
}

void CareerCarSpec::openLogos(play::FrontEndWindow& w) const {
    if (!career_) return;
    scene::UiScreen& s = w.screen();
    const game::career::CareerData& d = career_->data();
    for (int n = 0; n < 7; ++n) {
        const Column& col = kPerformance[size_t(n)];
        const int8_t slot = car_.parts[size_t(col.slot)];
        const assets::PerformancePart* part =
            slot == -1 ? nullptr : d.parts->catalogue.find(PC(col.slot), int(uint8_t(slot)));
        const std::string logo = "LOGO" + std::to_string(n + 1), stock = "STOCK" + std::to_string(n + 1);
        if (part) s.setTexture(logo, "ui_" + core::toLower(part->supplier) + "_on");
        s.setVisible(logo, part != nullptr);
        s.setVisible(stock, part == nullptr);
    }
}

CareerCarSpec::Choice CareerCarSpec::step(frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (code == C::Select2 && own_) {
        sounds.play("CLICK");
        logos_ = !logos_;
        return logos_ ? Choice::ShowLogos : Choice::HideLogos;
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Close;
    }
    return Choice::None;
}

void CareerCarSpec::animate(play::FrontEndWindow& w, float seconds) {
    pulsePhase += seconds * 8.0f;
    if (pulsePhase > 6.282f) pulsePhase = 0.0f;
    if (!own_) return;
    const float a = (std::sin(pulsePhase) + 1.0f) * 0.5f;
    for (const std::string& id : pulsing_) w.screen().setAlpha(id, a);
}

} // namespace engstrom
