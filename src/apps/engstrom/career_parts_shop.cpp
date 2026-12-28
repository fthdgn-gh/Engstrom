#include "career_parts_shop.h"

#include "career_text.h"
#include "core/text.h"
#include "game/career/career_cars.h"
#include "game/career/career_styling.h"
#include "game/career/career_tuning.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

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
    // The sponsor stickers (and any part's look) again on the car.
    if (preview_) preview_->changed();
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
    // The .ui's items, RIDE only with a suspension fitted (the highlight
    // kept on its item).
    std::vector<frontend::MenuItem> items;
    std::vector<std::string> blanks, off, on;
    if (const assets::UiElement* e = w.screen().window().find("MENU")) {
        for (const assets::UiProperty& p : e->properties) {
            // off, on, caption, value, action, help
            if (core::toLower(p.key) != "addtextureditem" || p.values.size() < 5) continue;
            frontend::MenuItem item;
            item.action = core::toLower(p.values[4]);
            item.help = std::atoi(p.values.size() > 5 ? p.values[5].c_str() : "-1");
            if (item.action == "ride" && r.parts[size_t(PC::Suspension)] == -1) continue;
            items.push_back(item);
            blanks.push_back("");
            off.push_back(p.values[0]);
            on.push_back(p.values[1]);
        }
    }
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        const frontend::MenuItem* was = menu->selectedItem();
        const std::string keep = was ? was->action : std::string();
        menu->setItems(items);
        int at = 0;
        for (size_t i = 0; i < items.size(); ++i) {
            if (items[i].action == keep) at = int(i);
        }
        menu->select(at);
    }
    w.screen().setMenuItems("MENU", blanks);
    w.screen().setMenuItemTextures("MENU", off, on);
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
    if (a == "gears" && !variants().empty()) {
        category_ = int(PC::Gearbox);  // the gearboxes' list first
        return Choice::Next;
    }
    if (a == "ride" || a == "gears" || a == "chip") {
        go_ = a;
        return Choice::Go;
    }
    if (a == "exhaust") {
        category_ = int(PC::Exhaust);
        return Choice::Next;
    }
    if (k < 0) return Choice::None;
    category_ = k;
    return Choice::Next;
}

// --- The levels --------------------------------------------------------------------------

void CareerPartsShop::openLevels(play::FrontEndWindow& w) {
    if (!career_) return;
    if (gearboxList()) {
        openGearboxes(w);
        return;
    }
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
    if (gearboxList()) return stepGearboxes(item, locked, code, sounds);
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Back;
    }
    if (code != C::Select || !item || locked) return Choice::None;
    sounds.play("CLICK");
    if (item->action == "stock") return Choice::Ask;
    level_ = std::atoi(item->action.c_str());
    // The exhaust: its makers first.
    if (category_ == int(PC::Exhaust)) {
        go_ = "suppliers";
        return Choice::Go;
    }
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
        price_ = p ? p->cost : 0;
        buying_ = Buying::Part;
        carMenu.screen().setText("PRICE", careerMoney(career_->price(price_)));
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
    return career_ && career_->state().player.money >= career_->price(price_);
}

bool CareerPartsShop::classChanges() const {
    const game::career::CareerData& d = career_->data();
    return newBhp_ > 0.0f && d.classOf(newBhp_) != d.classOf(car().bhp);
}

std::string CareerPartsShop::buyText() const {
    const game::career::CareerData& d = career_->data();
    std::string text = "\n" + line(1829) + " " + careerMoney(career_->price(price_)) + "\n";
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
    game::career::CarRecord& r = car();
    game::career::payStyling(*career_, r, career_->price(price_));
    // A part fitted; the ride height is already on; the chip set.
    if (buying_ == Buying::Part) game::career::fitPart(r, category_, part_, d);
    if (buying_ == Buying::Chip) {
        r.chip = newChip_;
        game::career::computePower(r, d);
    }
    career_->garageChanged();
}

// --- The drives ------------------------------------------------------------------------------

void CareerPartsShop::openDrive(const std::string& kind, play::FrontEndWindow& w, play::FrontEndWindow& carMenu) {
    if (!career_) return;
    const game::career::CareerData& d = career_->data();
    game::career::CarRecord& r = car();
    scene::UiScreen& s = w.screen();
    shown_ = -1;
    bool priced = true;
    if (kind == "careerexhaust") {
        // Every exhaust of the maker at the level, by its picture; the first
        // on the car at once.
        buying_ = Buying::Part;
        category_ = int(PC::Exhaust);
        fitted_ = r.parts[size_t(PC::Exhaust)];
        parts_ = game::career::supplierParts(d, category_, supplier_, level_);
        std::vector<frontend::MenuItem> items;
        std::vector<std::string> blanks, pictures;
        for (int i : parts_) {
            frontend::MenuItem item;
            item.value = float(i);
            items.push_back(item);
            blanks.push_back("");
            pictures.push_back(d.parts->catalogue.of(PC::Exhaust)[size_t(i)].uiTexture);
        }
        if (frontend::Menu* menu = w.menus().find("MENU")) {
            menu->setItems(items);
            menu->select(0);
        }
        s.setMenuItems("MENU", blanks);
        s.setMenuItemTextures("MENU", pictures, pictures);
        s.setTexture("SUPPLOGO", "UI_" + core::toUpper(supplier_) + "_ON");
    }
    if (kind == "careerride") {
        // Free: the height as it was kept to go back to.
        buying_ = Buying::RideHeight;
        price_ = 0;
        priced = false;
        entry_ = slider_ = r.rideHeight;
    }
    if (kind == "careerchip") {
        // $250; the power with a neutral chip, and now.
        buying_ = Buying::Chip;
        price_ = 250;
        entry_ = r.chip;
        slider_ = (r.chip - 1.0f) * 10.0f + 0.5f;
        chipBhp_ = d.power(game::career::recordCar(r, d), r.parts, 1.0f);
        bhpNow_ = int(d.power(game::career::recordCar(r, d), r.parts, r.chip));
    }
    if (kind == "careergears") {
        price_ = 500;
        entry_ = slider_ = r.gearSlider;
    }
    for (const char* id : {"HEIGHTSLIDER", "CHIPSLIDER", "GEARSLIDER"}) s.setValue(id, slider_);
    for (const char* id : {"PRICE", "PRICEBOX"}) carMenu.screen().setVisible(id, priced);
    carMenu.screen().setText("PRICE", careerMoney(career_->price(price_)));
}

CareerPartsShop::Choice CareerPartsShop::stepDrive(const std::string& kind, play::FrontEndWindow& w,
                                                   play::FrontEndWindow& carMenu, frontend::UiCode code,
                                                   frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!career_) return Choice::Back;
    const game::career::CareerData& d = career_->data();
    game::career::CarRecord& r = car();
    scene::UiScreen& s = w.screen();
    const bool slider = kind != "careerexhaust";
    if (slider && held_.left != held_.right)
        slider_ = std::clamp(slider_ + (held_.right ? 0.5f : -0.5f) * seconds_, 0.0f, 1.0f);
    for (const char* id : {"HEIGHTSLIDER", "CHIPSLIDER", "GEARSLIDER"}) s.setValue(id, slider_);

    if (kind == "careerexhaust") {
        const frontend::Menu* menu = w.menus().find("MENU");
        const int sel = menu && !menu->items().empty() ? menu->selected() : -1;
        if (sel >= 0) {
            part_ = parts_[size_t(sel)];
            const assets::PerformancePart& p = d.parts->catalogue.of(PC::Exhaust)[size_t(part_)];
            s.setText("NAME", p.text);
            price_ = p.cost;
            carMenu.screen().setText("PRICE", careerMoney(career_->price(price_)));
            if (sel != shown_) {
                // The highlighted exhaust on the car (and in its record).
                shown_ = sel;
                r.parts[size_t(PC::Exhaust)] = int8_t(part_);
                if (preview_) preview_->changed();
            }
        }
        if (code == C::Back) {
            sounds.play("CLICK");
            r.parts[size_t(PC::Exhaust)] = int8_t(fitted_);
            if (preview_) preview_->changed();
            go_ = "back";
            return Choice::Go;
        }
        if (code != C::Select || sel < 0) return Choice::None;
        if (part_ == fitted_) {
            boxLine_ = 103;
            return Choice::Refused;
        }
        // The power with it, for the box.
        game::career::CarRecord with = r;
        with.parts[size_t(PC::Exhaust)] = int8_t(part_);
        game::career::computePower(with, d);
        newBhp_ = with.bhp;
        sounds.play("CLICK");
        if (!canBuy()) {
            sounds.play("NO");
            boxLine_ = 1884;
            return Choice::Refused;
        }
        return Choice::Ask;
    }
    if (kind == "careerride") {
        // The body lowered as the slider moves.
        if (r.rideHeight != slider_) {
            r.rideHeight = slider_;
            if (preview_) preview_->changed();
        }
        if (code == C::Back) {
            sounds.play("CLICK");
            r.rideHeight = entry_;
            if (preview_) preview_->changed();
            go_ = "back";
            return Choice::Go;
        }
        if (code != C::Select) return Choice::None;
        sounds.play("CLICK");
        newBhp_ = 0;
        return Choice::Ask;  // $0
    }
    if (kind == "careerchip") {
        // NEW BHP: round((1 + x) x the neutral power), x = (slider - 0.5) x 0.1.
        const float x = (slider_ - 0.5f) * 0.1f;
        const int n = int(std::nearbyint((x + 1.0f) * chipBhp_));
        s.setText("NEWBHP", std::to_string(n));
        if (code == C::Back) {
            sounds.play("CLICK");
            r.chip = entry_;
            go_ = "back";
            return Choice::Go;
        }
        if (code != C::Select) return Choice::None;
        sounds.play("CLICK");
        // Unchanged (against the power now, truncated): back, free.
        if (n == bhpNow_) {
            go_ = "back";
            return Choice::Go;
        }
        newChip_ = x + 1.0f;
        newBhp_ = float(n);
        if (!canBuy()) {
            sounds.play("NO");
            boxLine_ = 1884;
            return Choice::Refused;
        }
        return Choice::Ask;
    }
    // careergears: the ratios as the slider moves (the meters say which way).
    // Back to the gearboxes' list for a car with variants.
    r.gearSlider = slider_;
    const char* back = variants().empty() ? "back" : "list";
    if (code == C::Back) {
        r.gearSlider = entry_;
        sounds.play("CLICK");
        go_ = back;
        return Choice::Go;
    }
    if (code != C::Select) return Choice::None;
    if (r.gearSlider == entry_) {
        sounds.play("CLICK");
        go_ = back;
        return Choice::Go;
    }
    if (career_->state().player.money < career_->price(500)) {
        sounds.play("NO");
        boxLine_ = 1884;
        return Choice::Refused;
    }
    sounds.play("CLICK");
    return Choice::AskGears;
}

void CareerPartsShop::showGearMeters(play::FrontEndWindow& meters) {
    // Below the middle: TOP SPEED; above: ACCELERATION.
    const float g = career_ ? car().gearSlider : 0.5f;
    scene::UiScreen& s = meters.screen();
    s.setValue("SPEED", g < 0.5f ? (0.5f - g) * 2.0f : 0.0f);
    s.setValue("ACCEL", g < 0.5f ? 0.0f : (g - 0.5f) * 2.0f);
    s.setValue("BRAKING", 0.0f);
    s.setValue("HANDLING", 0.0f);
}

std::string CareerPartsShop::gearsText() const {
    return line(1829) + " " + careerMoney(career_->price(500)) + "\n" + line(86);
}

void CareerPartsShop::buyGears() {
    // Paid whatever the money now (it stops at 0); the gearbox slot fitted.
    game::career::CarRecord& r = car();
    game::career::payStyling(*career_, r, career_->price(500));
    r.parts[size_t(PC::Gearbox)] = 1;
    career_->garageChanged();
}

// --- J1CustomCars' gearbox variants ------------------------------------------------------

std::vector<assets::GearboxVariant> CareerPartsShop::variants() const {
    if (!career_ || car_ < 0) return {};
    const game::career::CareerData& d = career_->data();
    return d.gearboxes ? d.gearboxes(game::career::recordCar(car(), d)) : std::vector<assets::GearboxVariant>{};
}

void CareerPartsShop::openGearboxes(play::FrontEndWindow& w) {
    // STOCK, then the variants: one not bought with its price, one not yet
    // open locked, the fitted one ticked.
    scene::UiScreen& s = w.screen();
    const game::career::CarRecord& r = car();
    const int model = game::career::recordCar(r, career_->data());
    const std::vector<assets::GearboxVariant> list = variants();
    std::vector<frontend::MenuItem> items;
    std::vector<std::string> captions, textures;
    for (int n = 0; n <= int(list.size()); ++n) {
        frontend::MenuItem item;
        item.action = "gearbox" + std::to_string(n);
        if (n == 0) {
            item.caption = line(102);
        } else {
            const assets::GearboxVariant& v = list[size_t(n - 1)];
            const bool owned = r.gearboxOwned & (1u << (n - 1));
            item.caption =
                core::toUpper(v.name) + (owned ? std::string() : "  " + careerMoney(career_->price(v.price)));
            if (!game::career::gearboxUnlocked(career_->state().player, model, n)) item.value = -1.0f;
        }
        if (item.value == 0.0f) item.value = 1.0f;
        items.push_back(item);
        captions.push_back(item.caption);
        textures.push_back(r.gearboxFitted == n ? "ui_yes" : "");
    }
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        menu->setItems(items);
        menu->select(std::min<int>(r.gearboxFitted, int(list.size())));
    }
    s.setMenuItems("MENU", captions);
    s.setMenuItemTextures("MENU", textures);
    s.setVisible("LOCKED", false);
}

CareerPartsShop::Choice CareerPartsShop::stepGearboxes(const frontend::MenuItem* item, bool locked,
                                                       frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Back;
    }
    if (code != C::Select || !item || locked) return Choice::None;
    const int n = std::atoi(item->action.c_str() + 7);
    game::career::CarRecord& r = car();
    const std::vector<assets::GearboxVariant> list = variants();
    if (n < 0 || n > int(list.size())) return Choice::None;
    // STOCK or a bought one: fitted (free), then the gear ratios.
    if (n == 0 || (r.gearboxOwned & (1u << (n - 1)))) {
        sounds.play("CLICK");
        r.gearboxFitted = uint8_t(n);
        career_->garageChanged();
        go_ = "gears";
        return Choice::Go;
    }
    gearbox_ = n;
    if (career_->state().player.money < career_->price(list[size_t(n - 1)].price)) {
        sounds.play("NO");
        boxLine_ = 1884;
        return Choice::Refused;
    }
    sounds.play("CLICK");
    return Choice::AskGears;
}

std::string CareerPartsShop::gearboxText() const {
    const std::vector<assets::GearboxVariant> list = variants();
    if (gearbox_ < 1 || gearbox_ > int(list.size())) return std::string();
    const assets::GearboxVariant& v = list[size_t(gearbox_ - 1)];
    return core::toUpper(v.name) + " " + careerMoney(career_->price(v.price)) + "\n" + line(86);
}

void CareerPartsShop::buyGearbox() {
    const std::vector<assets::GearboxVariant> list = variants();
    if (!career_ || gearbox_ < 1 || gearbox_ > int(list.size())) return;
    game::career::CarRecord& r = car();
    game::career::payStyling(*career_, r, career_->price(list[size_t(gearbox_ - 1)].price));
    r.gearboxOwned = uint8_t(r.gearboxOwned | (1u << (gearbox_ - 1)));
    r.gearboxFitted = uint8_t(gearbox_);
    career_->garageChanged();
}

} // namespace engstrom
