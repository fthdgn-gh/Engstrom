#include "career_tuning_shop.h"

#include "career_text.h"
#include "core/text.h"
#include "game/career/career_cars.h"

#include <algorithm>
#include <cmath>

namespace engstrom {

namespace {

using PC = assets::PartCategory;

// The table's rows: each category's element suffix.
struct Row {
    int category;
    const char* name;
};
constexpr Row kRows[] = {{int(PC::Induction), "INDUCTION"},
                         {int(PC::Suspension), "SUSPENSION"},
                         {int(PC::Exhaust), "EXHAUST"},
                         {int(PC::Brake), "BRAKES"},
                         {int(PC::Tyre), "TYRES"},
                         {int(PC::Turbo), "TURBO"},
                         {int(PC::Nitro), "NOS"}};
constexpr const char* kValues[] = {"BHP", "PRICE", "CLASS", "CLASSMETER", "SPEED", "ACCEL", "BRAKING", "HANDLING"};

} // namespace

std::string CareerTuningShop::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

void CareerTuningShop::open(play::FrontEndWindow& w, game::career::Career& career, int car) {
    career_ = &career;
    car_ = car;
    scene::UiScreen& s = w.screen();
    const game::career::CarRecord& r = career.state().garage[size_t(car)];
    const game::career::CareerData& d = career.data();
    packs_ = game::career::tuningPacks(r, d, career.state().player, career.random());
    // The list: strongest at the top, the cursor on the weakest.
    std::vector<frontend::MenuItem> items, bars;
    std::vector<std::string> captions, barText, barTextures;
    for (int j = int(packs_.size()) - 1; j >= 0; --j) {
        frontend::MenuItem item;
        item.caption = line(1792) + " " + line(1791) + " " + std::to_string(packs_[size_t(j)].classNumber) + " ";
        item.value = float(j);
        items.push_back(item);
        captions.push_back(item.caption);
        bars.push_back(frontend::MenuItem{});
        barText.push_back("");
        barTextures.push_back("ui_pan5_green");
    }
    for (const char* id : {"MENU", "BACKMENU"}) {
        frontend::Menu* menu = w.menus().find(id);
        if (!menu) continue;
        menu->setItems(std::string(id) == "MENU" ? items : bars);
        menu->select(int(items.size()) - 1);
    }
    s.setMenuItems("MENU", captions);
    s.setMenuItems("BACKMENU", barText);
    // The bar is each item's selected texture only (the game's
    // AddTexturedItem "" ui_pan5_green): the highlight behind the cursor.
    s.setMenuItemTextures("BACKMENU", std::vector<std::string>(barTextures.size()), barTextures);
    const game::career::CareerCar& info = d.cars[size_t(game::career::recordCar(r, d))];
    s.setText("CARNAME", info.def ? info.def->displayName : info.id);
    for (const char* id : kValues) s.setVisible(id, false);
    for (const Row& row : kRows) {
        for (const char* part : {"ICON_", "LEVEL_", "LOGO_"}) s.setVisible(std::string(part) + row.name, false);
    }
    s.setMultiline("ANALYSIS", true);
    s.setVisible("ANALYSIS", true);
    for (const char* id : {"MENU", "BACKMENU"}) s.setVisible(id, false);
    analysis_ = 3.0f;
    beeps_ = 3;
    shown_ = -1;
}

void CareerTuningShop::showPack(play::FrontEndWindow& w, int j) {
    scene::UiScreen& s = w.screen();
    const game::career::CareerData& d = career_->data();
    const game::career::TuningPack& p = packs_[size_t(j)];
    s.setText("BHP", std::to_string(int(p.bhp)));
    s.setText("CLASS", std::to_string(p.classNumber));
    float v = std::min(p.bhp, 999.0f);
    while (v > 100.0f) v -= 100.0f;
    s.setValue("CLASSMETER", p.bhp > 900.0f ? 1.0f : v * 0.01f);
    s.setText("PRICE", careerMoney(int(p.price)));
    s.setValue("BRAKING", p.braking);
    s.setValue("HANDLING", p.handling);
    s.setValue("ACCEL", p.acceleration);
    s.setValue("SPEED", p.topSpeed);
    for (const char* id : kValues) s.setVisible(id, true);
    const float white[4] = {1, 1, 1, 1}, grey[4] = {0.5f, 0.5f, 0.5f, 0.5f};
    for (const Row& row : kRows) {
        const std::string icon = std::string("ICON_") + row.name, level = std::string("LEVEL_") + row.name,
                          logo = std::string("LOGO_") + row.name;
        const int slot = p.parts[size_t(row.category)];
        const assets::PerformancePart* part = slot < 0 ? nullptr : d.parts->catalogue.find(PC(row.category), slot);
        s.setVisible(icon, true);
        if (part) {
            s.setColour(icon, white);
            s.setText(level, part->level == 3 ? "P" : std::to_string(part->level + 1));
            s.setVisible(level, true);
            s.setTexture(logo, "ui_" + core::toLower(part->supplier) + "_on");
            s.setVisible(logo, true);
        } else {
            // Not in the pack: a grey icon, "-" (shown only where an earlier
            // pack showed the row), no logo.
            s.setColour(icon, grey);
            s.setText(level, "-");
            s.setVisible(logo, false);
        }
    }
}

CareerTuningShop::Choice CareerTuningShop::step(play::FrontEndWindow& w, frontend::UiCode code,
                                                frontend::UiSounds& sounds, float seconds) {
    using C = frontend::UiCode;
    if (!career_) return Choice::Close;
    scene::UiScreen& s = w.screen();
    // The 3 s analysis: three warning beeps, the text fading once a second;
    // BACK leaves at once.
    if (analysis_ > 0.0f) {
        if (code == C::Back) {
            sounds.play("CLICK");
            return Choice::Close;
        }
        if (int(analysis_) < beeps_) {
            --beeps_;
            sounds.play("WARNING");
        }
        float a = analysis_;
        while (a > 1.0f) a -= 1.0f;
        s.setAlpha("ANALYSIS", a);
        analysis_ -= seconds;
        if (analysis_ > 0.0f) return Choice::None;
        analysis_ = 0.0f;
        s.setVisible("ANALYSIS", false);
        for (const char* id : {"MENU", "BACKMENU"}) s.setVisible(id, true);
    }
    if (packs_.empty()) return Choice::NoPacks;
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const int j = item ? int(item->value) : -1;
    if (j >= 0 && j != shown_) {
        shown_ = j;
        showPack(w, j);
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Close;
    }
    if (code != C::Select || j < 0) return Choice::None;
    // Bought only with more money than the price.
    if (!(float(career_->state().player.money) > packs_[size_t(j)].price)) {
        sounds.play("NO");
        return Choice::NoCash;
    }
    sounds.play("CLICK");
    return Choice::AskBuy;
}

std::string CareerTuningShop::noPacksText() const {
    // "No upgrades available!" and why: maxed (every unlock at 3) or race on.
    if (!career_) return {};
    const game::career::CareerData& d = career_->data();
    const auto& r = career_->state().garage[size_t(car_)];
    const auto& u = career_->state().player.partUnlocks[size_t(game::career::recordCar(r, d))];
    const bool maxed = std::all_of(u.begin(), u.end(), [](int8_t v) { return v == 3; });
    return line(1799) + "\n" + line(maxed ? 1801 : 1800);
}

std::string CareerTuningShop::buyText() const {
    if (shown_ < 0) return {};
    const game::career::TuningPack& p = packs_[size_t(shown_)];
    const std::string caption = line(1792) + " " + line(1791) + " " + std::to_string(p.classNumber) + " ";
    return line(459) + " " + caption + "\n " + careerMoney(int(p.price)) + "\n " + line(86);
}

bool CareerTuningShop::buy() {
    if (!career_ || shown_ < 0) return false;
    game::career::CarRecord& r = career_->state().garage[size_t(car_)];
    const game::career::CareerData& d = career_->data();
    const bool wasPrototype = game::career::prototypeParts(r.parts, d) >= 4;
    const game::career::TuningPack& p = packs_[size_t(shown_)];
    career_->addMoney(-int(p.price));
    game::career::fitPack(r, career_->state().player, p, d);
    career_->garageChanged();
    return !wasPrototype && game::career::prototypeParts(r.parts, d) >= 4;
}

} // namespace engstrom
