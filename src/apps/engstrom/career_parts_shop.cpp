#include "career_parts_shop.h"

#include "career_text.h"
#include "core/text.h"
#include "game/career/career_cars.h"
#include "game/career/career_tuning.h"

#include <algorithm>
#include <cmath>

namespace engstrom {

namespace {

using PC = assets::PartCategory;

// The categories whose part changes the power (its new BHP is shown).
bool powerCategory(int k) {
    return k == int(PC::Exhaust) || k == int(PC::Turbo) || k == int(PC::Wheel) || k == int(PC::Ice) ||
           k == int(PC::Induction);
}

} // namespace

std::string CareerPartsShop::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

void CareerPartsShop::use(game::career::Career& career, int car) {
    career_ = &career;
    car_ = car;
    const game::career::CarRecord& r = this->car();
    wasPrototype_ = game::career::prototypeParts(r.parts, career.data()) >= 4;
}

// --- The categories ----------------------------------------------------------------------

int CareerPartsShop::openCategories(play::FrontEndWindow& w, play::FrontEndWindow& carMenu) {
    if (!career_) return 0;
    const game::career::CareerData& d = career_->data();
    game::career::CarRecord& r = car();
    game::career::computePower(r, d);
    career_->garageChanged();
    // The car's menu: class, power and meter again; a prototype gained or
    // lost says so (a lost one's decal slot back to none).
    scene::UiScreen& c = carMenu.screen();
    const bool prototype = game::career::prototypeParts(r.parts, d) >= 4;
    c.setText("FRAME_CLASS", line(604 + std::clamp(d.classOf(r.bhp), 0, 7)) + (prototype ? " (P)" : ""));
    c.setText("FRAME_BHP", std::to_string(int(std::lround(r.bhp))));
    float v = std::min(r.bhp, 999.0f);
    while (v > 100.0f) v -= 100.0f;
    c.setValue("FRAME_CLASSMETER", v * 0.01f);
    c.setText("FRAME_CASH", careerMoney(career_->state().player.money));
    int box = 0;
    if (prototype && !wasPrototype_) box = 1542;
    if (!prototype && wasPrototype_) {
        box = 1543;
        if (r.visual[8] == 0) r.visual[8] = -1;
    }
    wasPrototype_ = prototype;
    // RIDE only with a suspension fitted.
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        const int ride = menu->find("ride");
        if (ride >= 0) menu->setEnabled(ride, r.parts[size_t(PC::Suspension)] != -1);
    }
    return box;
}

CareerPartsShop::Choice CareerPartsShop::stepCategories(play::FrontEndWindow& w, frontend::UiCode code,
                                                        frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!career_) return Choice::Back;
    // Once, with less than $10,000: "Remember to save some cash to enter
    // races!" (1549).
    if (!hintShown_ && career_->state().player.money < 10000) {
        hintShown_ = true;
        boxLine_ = 1549;
        return Choice::Hint;
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Back;
    }
    if (code == C::Select2) {
        sounds.play("CLICK");
        return Choice::Spec;
    }
    if (code != C::Select) return Choice::None;
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item || !item->enabled) return Choice::None;
    sounds.play("CLICK");
    const std::string& a = item->action;
    const int k = a == "suspension"  ? int(PC::Suspension)
                  : a == "induction" ? int(PC::Induction)
                  : a == "nitro"     ? int(PC::Nitro)
                  : a == "turbo"     ? int(PC::Turbo)
                  : a == "brake"     ? int(PC::Brake)
                  : a == "tyre"      ? int(PC::Tyre)
                                     : -1;
    if (k < 0) return Choice::NotYet;  // exhaust's makers, ride, gears, chip: to come
    category_ = k;
    return Choice::Next;
}

// --- The levels --------------------------------------------------------------------------

void CareerPartsShop::openLevels(play::FrontEndWindow& w) {
    if (!career_) return;
    scene::UiScreen& s = w.screen();
    const game::career::CareerData& d = career_->data();
    const game::career::CarRecord& r = car();
    const int fitted = game::career::partLevel(d, category_, r.parts[size_t(category_)]);
    const int unlock = career_->state().player.partUnlocks[size_t(game::career::recordCar(r, d))][size_t(category_)];
    std::vector<frontend::MenuItem> items;
    std::vector<std::string> captions, textures;
    if (r.parts[size_t(category_)] != -1) {
        frontend::MenuItem stock;
        stock.caption = line(102);
        stock.action = "stock";
        stock.value = 1.0f;
        items.push_back(stock);
        captions.push_back(stock.caption);
        textures.push_back("");
    }
    for (int j = 0; j < 4; ++j) {
        frontend::MenuItem item;
        item.caption = line(547 + j);
        item.action = std::to_string(j);
        item.value = unlock < j ? -1.0f : 1.0f;  // locked above the car's unlock
        items.push_back(item);
        captions.push_back(item.caption);
        textures.push_back(unlock >= j && fitted == j ? "ui_yes" : "");
    }
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        menu->setItems(items);
        menu->select(0);
    }
    s.setMenuItems("MENU", captions);
    s.setMenuItemTextures("MENU", textures);
    s.setVisible("LOCKED", false);
}

CareerPartsShop::Choice CareerPartsShop::stepLevels(play::FrontEndWindow& w, frontend::UiCode code,
                                                    frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const bool locked = item && item->value < 0.0f;
    w.screen().setVisible("LOCKED", locked);
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Back;
    }
    if (code != C::Select || !item || locked) return Choice::None;
    sounds.play("CLICK");
    if (item->action == "stock") return Choice::Ask;
    level_ = std::atoi(item->action.c_str());
    if (category_ == int(PC::Exhaust)) return Choice::NotYet;  // its makers' screen: to come
    return Choice::Next;
}

std::string CareerPartsShop::removeText() const {
    // "REMOVE MOD", the power without it for a power category, "ARE YOU
    // SURE?".
    std::string text = line(724);
    if (powerCategory(category_)) {
        game::career::CarRecord r = car();
        r.parts[size_t(category_)] = -1;
        game::career::computePower(r, career_->data());
        text += "\n" + line(675) + " " + std::to_string(int(r.bhp));
    }
    return text + "\n" + line(86);
}

void CareerPartsShop::remove() {
    game::career::removePart(car(), category_, career_->data());
    career_->garageChanged();
}

// --- The makers --------------------------------------------------------------------------

void CareerPartsShop::openMakers(play::FrontEndWindow& w) {
    if (!career_) return;
    makers_ = game::career::partMakers(career_->data(), category_, level_);
    std::vector<frontend::MenuItem> items;
    std::vector<std::string> blanks, off, on;
    for (size_t i = 0; i < makers_.size(); ++i) {
        frontend::MenuItem item;
        item.value = float(i);
        item.action = makers_[i];
        items.push_back(item);
        blanks.push_back("");
        off.push_back("UI_" + core::toUpper(makers_[i]) + "_OFF");
        on.push_back("UI_" + core::toUpper(makers_[i]) + "_ON");
    }
    if (makers_.empty()) {
        frontend::MenuItem none;
        none.caption = line(96);  // "NONE AVAILABLE"
        items.push_back(none);
        blanks.push_back(none.caption);
    }
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        menu->setItems(items);
        menu->select(0);
    }
    w.screen().setMenuItems("MENU", blanks);
    w.screen().setMenuItemTextures("MENU", off, on);
    part_ = -1;
}

CareerPartsShop::Choice CareerPartsShop::stepMakers(play::FrontEndWindow& w, play::FrontEndWindow& carMenu,
                                                    frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!career_) return Choice::Back;
    const game::career::CareerData& d = career_->data();
    // The highlighted maker's part and its price, every frame.
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (item && !makers_.empty()) {
        part_ = game::career::makersPart(d, category_, level_, makers_[size_t(item->value)]);
        const assets::PerformancePart* p = d.parts->catalogue.find(PC(category_), part_);
        carMenu.screen().setText("PRICE", careerMoney(p ? p->cost : 0));
        for (const char* id : {"PRICE", "PRICEBOX"})
            carMenu.screen().setVisible(id, true);  // set each frame: it is shown
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Back;
    }
    if (code != C::Select || makers_.empty() || part_ < 0) return Choice::None;
    if (part_ == car().parts[size_t(category_)]) {
        boxLine_ = 103;  // "You already have this mod"
        return Choice::Refused;
    }
    // The power with it, for the box.
    newBhp_ = 0;
    if (powerCategory(category_)) {
        game::career::CarRecord r = car();
        r.parts[size_t(category_)] = int8_t(part_);
        game::career::computePower(r, d);
        newBhp_ = r.bhp;
    }
    sounds.play("CLICK");
    if (!canBuy()) {
        sounds.play("NO");
        boxLine_ = 1884;
        return Choice::Refused;
    }
    return Choice::Ask;
}

void CareerPartsShop::closeMakers(play::FrontEndWindow& carMenu) {
    for (const char* id : {"PRICE", "PRICEBOX"}) carMenu.screen().setVisible(id, false);
    carMenu.screen().setText("PRICE", "");
}

void CareerPartsShop::showMeters(play::FrontEndWindow& meters) {
    // The highlighted part's four PHYSICS values.
    if (!career_ || part_ < 0) return;
    const assets::PerformancePart* p = career_->data().parts->catalogue.find(PC(category_), part_);
    if (!p) return;
    const auto byte = [&](int k) { return std::nearbyint(p->rating[k] * 255.0f) / 255.0f; };
    scene::UiScreen& s = meters.screen();
    s.setValue("ACCEL", byte(0));
    s.setValue("SPEED", byte(1));
    s.setValue("BRAKING", byte(2));
    s.setValue("HANDLING", byte(3));
}

// --- The purchase ------------------------------------------------------------------------

bool CareerPartsShop::canBuy() const {
    const assets::PerformancePart* p = career_->data().parts->catalogue.find(PC(category_), part_);
    return p && career_->state().player.money >= p->cost;
}

bool CareerPartsShop::classChanges() const {
    const game::career::CareerData& d = career_->data();
    return newBhp_ > 0.0f && d.classOf(newBhp_) != d.classOf(car().bhp);
}

std::string CareerPartsShop::buyText() const {
    const game::career::CareerData& d = career_->data();
    const assets::PerformancePart* p = d.parts->catalogue.find(PC(category_), part_);
    std::string text = "\n" + line(1829) + " " + careerMoney(p ? p->cost : 0) + "\n";
    if (newBhp_ > 0.0f) {
        if (classChanges()) text += "\n" + line(676) + " " + line(604 + std::clamp(d.classOf(newBhp_), 0, 7)) + "\n";
        text += line(675) + " " + std::to_string(int(newBhp_)) + "\n" + line(86);
    } else {
        text += "\n\n" + line(86);
    }
    return text;
}

void CareerPartsShop::buy() {
    const game::career::CareerData& d = career_->data();
    const assets::PerformancePart* p = d.parts->catalogue.find(PC(category_), part_);
    if (!p) return;
    const float price = float(p->cost);
    career_->addMoney(-p->cost);
    game::career::CarRecord& r = car();
    r.invested += price;
    career_->state().player.carSpending = int(float(career_->state().player.carSpending) + price);
    game::career::fitPart(r, category_, part_, d);
    career_->garageChanged();
}

} // namespace engstrom
