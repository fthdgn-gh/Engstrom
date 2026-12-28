#include "career_styling_shop.h"

#include "career_text.h"
#include "core/text.h"
#include "game/career/career_cars.h"
#include "game/career/career_race.h"
#include "game/career/career_styling.h"
#include "game/career/career_tuning.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace engstrom {

namespace {

using PC = assets::PartCategory;

// stylingmenu's items: the visual slot each body-kit item edits, and the
// orbit angles (pitch, yaw) the car is seen at while it is highlighted.
struct StylingItem {
    const char* action;
    int slot;  // -1 none
    float pitch, yaw;
};
constexpr StylingItem kStylingItems[] = {
    {"fbump", 0, 0.0f, 3.14f},    {"rbump", 1, 0.0f, 0.0f},      {"bonnet", 2, -0.2f, 3.28f},
    {"spoil", 3, -0.35f, 4.5f},   {"skirt", 4, 0.0f, 4.1f},      {"headlight", 5, 0.0f, 3.14f},
    {"wmirrors", 7, 0.0f, 2.14f}, {"decal", 8, 0.0f, 5.0f},      {"neon", -1, -0.2f, -2.0f},
    {"wheels", -1, 0.0f, 3.75f},  {"hud", -1, 0.0f, -2.0f},      {"ice", -1, 0.0f, -1.57f},
    {"horn", -1, 0.0f, -1.57f},   {"tints", -1, -0.25f, -1.57f}, {"sponsor", -1, 0.0f, -1.57f},
};

const StylingItem* stylingItem(const std::string& action) {
    for (const StylingItem& i : kStylingItems) {
        if (action == i.action) return &i;
    }
    return nullptr;
}

uint32_t argb(const float rgb[3]) {
    uint32_t c = 0xff000000u;
    for (int k = 0; k < 3; ++k) c |= uint32_t(std::clamp(int(std::lround(rgb[k] * 255.0f)), 0, 255)) << (16 - 8 * k);
    return c;
}

void rgba(uint32_t c, float out[4]) {
    for (int k = 0; k < 3; ++k) out[k] = float((c >> (16 - 8 * k)) & 0xff) / 255.0f;
    out[3] = 1.0f;
}

// A menu filled: each item's value and caption, its textures (off, on) and
// colours (none: white).
void fillMenu(play::FrontEndWindow& w, const std::vector<int>& values, const std::vector<std::string>& captions,
              const std::vector<std::string>& off, const std::vector<std::string>& on, const std::string& id = "MENU") {
    std::vector<frontend::MenuItem> items;
    for (size_t i = 0; i < values.size(); ++i) {
        frontend::MenuItem item;
        item.value = float(values[i]);
        item.caption = i < captions.size() ? captions[i] : std::string();
        items.push_back(item);
    }
    if (frontend::Menu* menu = w.menus().find(id)) menu->setItems(items);
    w.screen().setMenuItems(id, captions);
    w.screen().setMenuItemTextures(id, off, on);
    w.screen().setMenuItemColours(id, {});
}

int selected(play::FrontEndWindow& w, const std::string& id = "MENU") {
    const frontend::Menu* menu = w.menus().find(id);
    return menu && !menu->items().empty() ? menu->selected() : -1;
}

void select(play::FrontEndWindow& w, int index, const std::string& id = "MENU") {
    frontend::Menu* menu = w.menus().find(id);
    if (!menu || menu->items().empty()) return;
    menu->select(index >= 0 && size_t(index) < menu->items().size() ? index : 0);
}

} // namespace

std::string CareerStylingShop::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

void CareerStylingShop::use(game::career::Career& career, int car, play::ShowroomView* view, GaragePreview* preview,
                            bool miles) {
    career_ = &career;
    car_ = car;
    view_ = view;
    preview_ = preview;
    miles_ = miles;
}

game::career::CarRecord& CareerStylingShop::car() {
    return career_->state().garage[size_t(car_)];
}

void CareerStylingShop::relook() {
    if (preview_) preview_->changed();
}

int CareerStylingShop::unlock(int slot) const {
    const game::career::CareerData& d = career_->data();
    const game::career::CarRecord& r = career_->state().garage[size_t(car_)];
    return career_->state().player.visualUnlocks[size_t(game::career::recordCar(r, d))][size_t(slot)];
}

bool CareerStylingShop::isPrototype() const {
    const game::career::CarRecord& r = career_->state().garage[size_t(car_)];
    return game::career::prototypeParts(r.parts, career_->data()) >= 4;
}

void CareerStylingShop::showPrice(play::FrontEndWindow& carMenu) {
    for (const char* id : {"PRICE", "PRICEBOX"}) carMenu.screen().setVisible(id, priced_);
    carMenu.screen().setText("PRICE", priced_ ? careerMoney(career_->price(price_)) : std::string());
}

CareerStylingShop::Choice CareerStylingShop::open(const std::string& kind, play::FrontEndWindow& w,
                                                  play::FrontEndWindow& carMenu) {
    if (!career_ || car_ < 0) return Choice::None;
    kind_ = kind;
    shown_ = -1;
    priced_ = kind != "careerstyling" && kind != "careersuppliers";
    price_ = 0;
    Choice c = Choice::None;
    if (kind == "careerstyling") c = openStyling(w);
    if (kind == "careerbodykit") openBodyKit(w);
    if (kind == "careersuppliers") openSuppliers(w);
    if (kind == "careerwheels") c = openWheels(w);
    if (kind == "careerdecals") openDecals(w);
    if (kind == "careerneon") openNeon(w);
    if (kind == "careerdials") openDials(w);
    if (kind == "careerice") openIce(w);
    if (kind == "careerhorns") openHorns(w);
    if (kind == "careertints") openTints(w);
    if (kind == "careersponsor") openSponsor(w);
    showPrice(carMenu);
    return c;
}

CareerStylingShop::Choice CareerStylingShop::step(const std::string& kind, play::FrontEndWindow& w,
                                                  play::FrontEndWindow& carMenu, frontend::UiCode code,
                                                  frontend::UiSounds& sounds) {
    if (!career_ || car_ < 0) return Choice::Back;
    kind_ = kind;
    Choice c = Choice::None;
    if (kind == "careerstyling") c = stepStyling(w, code, sounds);
    if (kind == "careerbodykit") c = stepBodyKit(w, code, sounds);
    if (kind == "careersuppliers") c = stepSuppliers(w, code, sounds);
    if (kind == "careerwheels") c = stepWheels(w, code, sounds);
    if (kind == "careerdecals") c = stepDecals(w, code, sounds);
    if (kind == "careerneon") c = stepNeon(w, code, sounds);
    if (kind == "careerdials") c = stepDials(w, code, sounds);
    if (kind == "careerice") c = stepIce(w, code, sounds);
    if (kind == "careerhorns") c = stepHorns(w, code, sounds);
    if (kind == "careertints") c = stepTints(w, code, sounds);
    if (kind == "careersponsor") c = stepSponsor(w, code, sounds);
    showPrice(carMenu);
    return c;
}

void CareerStylingShop::close(const std::string& kind, play::FrontEndWindow& carMenu) {
    if (kind == "careerhorns" && horn_) horn_("");
    priced_ = false;
    showPrice(carMenu);
    if (career_) carMenu.screen().setText("FRAME_CASH", careerMoney(career_->state().player.money));
}

// --- buymod ----------------------------------------------------------------------------------

bool CareerStylingShop::canBuy() const {
    return career_ && career_->state().player.money >= career_->price(price_);
}

std::string CareerStylingShop::buyText() const {
    return "\n" + line(1829) + " " + careerMoney(career_->price(price_)) + "\n\n\n" + line(86);
}

CareerStylingShop::Choice CareerStylingShop::answer(bool yes) {
    if (!career_) return Choice::None;
    game::career::CarRecord& r = car();
    if (!yes) {
        // The rims' STOCK asks at once: a NO goes back to the makers, the
        // rim put back.
        if (kind_ == "careerwheels" && supplier_.empty()) {
            r.parts[size_t(PC::Wheel)] = int8_t(fitted_);
            relook();
            return Choice::Back;
        }
        return Choice::None;
    }
    game::career::payStyling(*career_, r, career_->price(price_));
    if (kind_ == "careerwheels") r.rimColoured = 0;  // a new rim shows its own colour
    if (kind_ == "careerneon" && neonRemove_) {
        r.visual[9] = -1;
        relook();
    }
    if (kind_ == "careerdials" && size_t(shown_) < colours_.size()) {
        const auto& dials = career_->data().parts->carDefs.dialColours;
        r.dialPanel = colours_[size_t(shown_)];
        r.dialText = argb(dials[size_t(shown_)].text);
    }
    career_->garageChanged();
    priced_ = false;
    return Choice::Done;
}

// --- stylingmenu ------------------------------------------------------------------------------

CareerStylingShop::Choice CareerStylingShop::openStyling(play::FrontEndWindow& w) {
    const game::career::CareerData& d = career_->data();
    const game::career::CarRecord& r = car();
    const assets::CarDef* def = d.cars[size_t(game::career::recordCar(r, d))].def;
    // The .ui's items, less a slot the car has no choices for and the
    // sponsor decals without a performance part.
    std::vector<frontend::MenuItem> items;
    std::vector<std::string> off, on, captions;
    if (const assets::UiElement* e = w.screen().window().find("MENU")) {
        for (const assets::UiProperty& p : e->properties) {
            // off, on, caption, value, action, help
            if (core::toLower(p.key) != "addtextureditem" || p.values.size() < 5) continue;
            frontend::MenuItem item;
            item.action = core::toLower(p.values[4]);
            const StylingItem* si = stylingItem(item.action);
            if (si && si->slot >= 0 && def && !game::career::slotOffered(*def, si->slot)) continue;
            if (item.action == "sponsor" && !game::career::anyPerformancePart(r)) continue;
            items.push_back(item);
            off.push_back(p.values[0]);
            on.push_back(p.values[1]);
            captions.push_back("");
        }
    }
    const int keep = selected(w);
    if (frontend::Menu* menu = w.menus().find("MENU")) menu->setItems(items);
    w.screen().setMenuItems("MENU", captions);
    w.screen().setMenuItemTextures("MENU", off, on);
    select(w, keep);
    // Once, with less than $10,000: "Remember to save some cash to enter
    // races!".
    if (!stylingHint_ && career_->state().player.money < 10000) {
        stylingHint_ = true;
        boxLine_ = 1549;
        return Choice::Box;
    }
    return Choice::None;
}

CareerStylingShop::Choice CareerStylingShop::stepStyling(play::FrontEndWindow& w, frontend::UiCode code,
                                                         frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const StylingItem* si = item ? stylingItem(item->action) : nullptr;
    // The car seen from the highlighted part, the orbit's own turning off.
    if (si && view_) view_->holdOrbit(si->pitch, si->yaw);
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Back;
    }
    if (code != C::Select || !si) return Choice::None;
    sounds.play("CLICK");
    if (si->slot >= 0) slot_ = si->slot;
    if (item->action == "wheels") makersOf(int(PC::Wheel), 0);
    go_ = item->action;
    return Choice::Go;
}

// --- modmenu ---------------------------------------------------------------------------------

void CareerStylingShop::openBodyKit(play::FrontEndWindow& w) {
    const game::career::CareerData& d = career_->data();
    game::career::CarRecord& r = car();
    const assets::CarDef* def = d.cars[size_t(game::career::recordCar(r, d))].def;
    fitted_ = game::career::fittedEntry(r.visual[size_t(slot_)]);
    values_.clear();
    std::vector<std::string> captions, off, on;
    if (def) {
        const assets::PartList list = assets::partList(*def, slot_);
        const std::vector<std::string> brands = game::career::slotBrands(d, *def, slot_);
        if (list.allowNone) {
            values_.push_back(game::career::kNoPart);
            captions.push_back(line(164));
            off.push_back("");
            on.push_back("");
        }
        for (size_t j = 0; j < list.meshes.size(); ++j) {
            const std::string brand = j < brands.size() ? brands[j] : std::string();
            values_.push_back(int(j));
            if (j == 0 || brand.empty()) {
                captions.push_back(line(102));
                off.push_back("");
                on.push_back("");
            } else {
                captions.push_back("");
                off.push_back("UI_" + core::toUpper(brand) + "_OFF");
                on.push_back("UI_" + core::toUpper(brand) + "_ON");
            }
        }
        // The fitted entry highlighted (None's item first).
        fillMenu(w, values_, captions, off, on);
        select(w, fitted_ + (list.allowNone ? 1 : 0));
    }
    w.screen().setVisible("LOCKED", false);
    const int s = selected(w);
    price_ = s >= 0 ? game::career::bodyKitPrice(values_[size_t(s)], fitted_) : 0;
    shown_ = s;
}

CareerStylingShop::Choice CareerStylingShop::stepBodyKit(play::FrontEndWindow& w, frontend::UiCode code,
                                                         frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    game::career::CarRecord& r = car();
    const int s = selected(w);
    const int v = s >= 0 ? values_[size_t(s)] : -1;
    // The highlighted entry fitted to look at, its price, whether it is
    // unlocked.
    if (s >= 0 && s != shown_) {
        shown_ = s;
        r.visual[size_t(slot_)] = int8_t(v);
        relook();
        price_ = game::career::bodyKitPrice(v, fitted_);
    }
    const bool locked = s >= 0 && v != game::career::kNoPart && !game::career::bodyKitUnlocked(v, unlock(slot_));
    w.screen().setVisible("LOCKED", locked);
    if (code == C::Back) {
        r.visual[size_t(slot_)] = int8_t(fitted_);
        relook();
        sounds.play("CLICK");
        priced_ = false;
        return Choice::Back;
    }
    if (code != C::Select || s < 0) return Choice::None;
    if (locked) {
        sounds.play("NO");
        return Choice::None;
    }
    sounds.play("CLICK");
    if (v == fitted_) {
        boxLine_ = 103;
        return Choice::Box;
    }
    return Choice::Ask;
}

// --- suppliers, wheelsmenu -------------------------------------------------------------------

void CareerStylingShop::openSuppliers(play::FrontEndWindow& w) {
    const game::career::CareerData& d = career_->data();
    std::vector<std::string> captions, off, on;
    values_.clear();
    colours_.clear();
    // The rims' makers (street level) or, from the tuning list, the
    // exhausts' at the level chosen; STOCK first for a fitted rim.
    if (supCategory_ == int(PC::Wheel) && car().parts[size_t(PC::Wheel)] != -1) {
        values_.push_back(-1);
        captions.push_back(line(102));
        off.push_back("");
        on.push_back("");
    }
    const std::vector<std::string> makers = game::career::partMakers(d, supCategory_, supLevel_);
    for (size_t i = 0; i < makers.size(); ++i) {
        values_.push_back(int(i));
        captions.push_back("");
        off.push_back("UI_" + core::toUpper(makers[i]) + "_OFF");
        on.push_back("UI_" + core::toUpper(makers[i]) + "_ON");
    }
    fillMenu(w, values_, captions, off, on);
    select(w, 0);
}

CareerStylingShop::Choice CareerStylingShop::stepSuppliers(play::FrontEndWindow& w, frontend::UiCode code,
                                                           frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    const bool rims = supCategory_ == int(PC::Wheel);
    if (code == C::Back) {
        sounds.play("CLICK");
        go_ = rims ? "back" : "performtype";
        return Choice::Go;
    }
    const int s = selected(w);
    if (code != C::Select || s < 0) return Choice::None;
    sounds.play("CLICK");
    const int v = values_[size_t(s)];
    const std::vector<std::string> makers = game::career::partMakers(career_->data(), supCategory_, supLevel_);
    supplier_ = v < 0 || size_t(v) >= makers.size() ? std::string() : makers[size_t(v)];
    go_ = rims ? "wheels" : "exhaust";
    return Choice::Go;
}

CareerStylingShop::Choice CareerStylingShop::openWheels(play::FrontEndWindow& w) {
    const game::career::CareerData& d = career_->data();
    game::career::CarRecord& r = car();
    fitted_ = r.parts[size_t(PC::Wheel)];
    scene::UiScreen& s = w.screen();
    const bool stock = supplier_.empty();
    for (const assets::UiElement& e : s.window().elements) {
        if (e.id.find("DATA_") != std::string::npos) s.setVisible(e.id, !stock);
    }
    if (stock) {
        // STOCK: the car's own rims on, the price ($0) asked at once.
        r.parts[size_t(PC::Wheel)] = -1;
        relook();
        price_ = 0;
        fillMenu(w, {}, {}, {}, {});
        return Choice::Ask;
    }
    // The maker's rims but the fitted one, by their pictures.
    values_.clear();
    std::vector<std::string> captions, off;
    for (int i : game::career::supplierParts(d, int(PC::Wheel), supplier_, 0)) {
        if (i == fitted_) continue;
        values_.push_back(i);
        captions.push_back("");
        off.push_back(d.parts->catalogue.of(PC::Wheel)[size_t(i)].uiTexture);
    }
    fillMenu(w, values_, captions, off, {});
    select(w, 0);
    s.setTexture("DATA_SUPPLOGO", "UI_" + core::toUpper(supplier_) + "_ON");
    return Choice::None;
}

CareerStylingShop::Choice CareerStylingShop::stepWheels(play::FrontEndWindow& w, frontend::UiCode code,
                                                        frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (supplier_.empty()) return Choice::None;  // STOCK: the box answers
    const game::career::CareerData& d = career_->data();
    game::career::CarRecord& r = car();
    const int s = selected(w);
    if (s >= 0) {
        const assets::PerformancePart& p = d.parts->catalogue.of(PC::Wheel)[size_t(values_[size_t(s)])];
        w.screen().setText("DATA_NAME", p.text);
        price_ = p.cost;
        if (s != shown_) {
            shown_ = s;
            r.parts[size_t(PC::Wheel)] = int8_t(values_[size_t(s)]);
            relook();
        }
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        r.parts[size_t(PC::Wheel)] = int8_t(fitted_);
        relook();
        priced_ = false;
        return Choice::Back;
    }
    if (code != C::Select || s < 0) return Choice::None;
    sounds.play("CLICK");
    return Choice::Ask;
}

// --- decalmenu -------------------------------------------------------------------------------

void CareerStylingShop::openDecals(play::FrontEndWindow& w) {
    const game::career::CareerData& d = career_->data();
    game::career::CarRecord& r = car();
    const assets::CarDef* def = d.cars[size_t(game::career::recordCar(r, d))].def;
    fitted_ = r.visual[8];
    fittedColour_ = r.decalColour;
    values_.clear();
    std::vector<std::string> captions, off;
    const bool prototype = isPrototype();
    bool none = false;
    if (def) {
        const assets::PartList list = assets::partList(*def, 8);
        for (size_t j = 0; j < list.meshes.size(); ++j) {
            const std::string& mesh = list.meshes[j];
            const size_t at = core::toUpper(mesh).find("DECAL");
            values_.push_back(int(j));
            off.push_back("UI_" + (at == std::string::npos ? mesh : mesh.substr(at)));
            captions.push_back(j == 0 && !prototype ? line(775) : std::string());
        }
        none = list.allowNone;
    }
    if (none) {
        values_.push_back(game::career::kNoPart);
        captions.push_back(line(164));
        off.push_back("");
    }
    fillMenu(w, values_, captions, off, off);
    // The fitted decal; on later visits the item chosen when it last closed.
    int at = 0;
    for (size_t i = 0; i < values_.size(); ++i) {
        if (values_[i] == fitted_) at = int(i);
    }
    select(w, decalSelection_ >= 0 ? decalSelection_ : at);
    decalColours(w, false);
}

void CareerStylingShop::decalColours(play::FrontEndWindow& w, bool on) {
    // The vinyl's colour chart and its labels instead of the vinyls.
    decalChart_ = on;
    for (const assets::UiElement& e : w.screen().window().elements) {
        if (e.id.find("DECAL_COLOUR") != std::string::npos) w.screen().setVisible(e.id, on);
    }
    w.screen().setVisible("MENU", !on);
    if (on) chart_.find(car().decalColour);
}

CareerStylingShop::Choice CareerStylingShop::stepDecals(play::FrontEndWindow& w, frontend::UiCode code,
                                                        frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    game::career::CarRecord& r = car();
    const int s = selected(w);
    const int v = s >= 0 ? values_[size_t(s)] : -1;
    price_ = game::career::decalPrice(v);
    if (s >= 0 && s != shown_) {
        shown_ = s;
        r.visual[8] = int8_t(v);
        relook();
    }
    if (decalChart_) {
        // The colour under the chart's cursor, on the vinyl.
        chart_.step(held_, seconds_);
        if (float across = 0, down = 0; w.takeChartPoint("DECAL_COLOUR_CHART", across, down))
            chart_.pointAt(across, down);
        w.screen().setChartCursor("DECAL_COLOUR_CHART", chart_.column(), chart_.row(), frontend::ColourChart::kColumns,
                                  chart_.pulse());
        w.screen().setText("DECAL_COLOUR_GRIDX", "X" + std::to_string(chart_.column()));
        w.screen().setText("DECAL_COLOUR_GRIDY", "Y" + std::to_string(chart_.row()));
        if (chart_.colour() != r.decalColour) {
            r.decalColour = chart_.colour();
            relook();
        }
        if (code == C::Back) {
            // Back to the vinyls, the colour as it was.
            decalColours(w, false);
            r.decalColour = fittedColour_;
            relook();
            sounds.play("CLICK");
            return Choice::None;
        }
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        decalSelection_ = s;
        r.visual[8] = int8_t(fitted_);
        r.decalColour = fittedColour_;
        relook();
        priced_ = false;
        return Choice::Back;
    }
    if (code != C::Select || s < 0) return Choice::None;
    if (v == 0 && !isPrototype()) {
        boxLine_ = 778;  // "Logo for prototype cars only"
        return Choice::Box;
    }
    const bool colourable = v >= 1 && v <= 14;
    if (v == fitted_) {
        sounds.play("CLICK");
        // The fitted vinyl: its colour chart, then a new colour is bought.
        if (colourable && !decalChart_) {
            decalColours(w, true);
            return Choice::None;
        }
        if (colourable && r.decalColour != fittedColour_) {
            decalSelection_ = s;
            price_ = game::career::decalPrice(v);
            return Choice::Ask;
        }
        boxLine_ = 103;
        return Choice::Box;
    }
    // Another vinyl: 1..14 through the colour chart first.
    if (colourable && !decalChart_) {
        decalColours(w, true);
        return Choice::None;
    }
    sounds.play("CLICK");
    decalSelection_ = s;
    return Choice::Ask;
}

// --- neonmenu --------------------------------------------------------------------------------

void CareerStylingShop::openNeon(play::FrontEndWindow& w) {
    const game::career::CareerData& d = career_->data();
    game::career::CarRecord& r = car();
    fitted_ = r.visual[9];
    fittedColour_ = r.neonColour;
    neonRemove_ = false;
    // No neon: its colours at once ($1,000); one fitted: REMOVE or CHANGE.
    neonColours_ = fitted_ == -1;
    w.screen().setVisible("MENU", !neonColours_);
    w.screen().setVisible("COLOURMENU", neonColours_);
    w.screen().setVisible("LOCKED", false);
    price_ = neonColours_ ? 1000 : 0;
    const bool locked = unlock(9) < 0;
    values_.clear();
    colours_ = d.neonColours;
    std::vector<std::string> captions, off, on;
    int at = 0;
    for (size_t i = 0; i < colours_.size(); ++i) {
        values_.push_back(locked ? -1 : 0);
        captions.push_back("");
        off.push_back("ui_neon_off");
        on.push_back("ui_neon_choose");
        if (colours_[i] == r.neonColour) at = int(i);
    }
    fillMenu(w, values_, captions, off, on, "COLOURMENU");
    w.screen().setMenuItemColours("COLOURMENU", colours_);
    select(w, at, "COLOURMENU");
    select(w, 0);
}

CareerStylingShop::Choice CareerStylingShop::stepNeon(play::FrontEndWindow& w, frontend::UiCode code,
                                                      frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    game::career::CarRecord& r = car();
    const int s = neonColours_ ? selected(w, "COLOURMENU") : -1;
    const bool locked = s >= 0 && values_[size_t(s)] < 0;
    if (s >= 0 && s != shown_) {
        // The highlighted colour glowing under the car.
        shown_ = s;
        r.neonColour = colours_[size_t(s)];
        r.visual[9] = 1;
        relook();
    }
    w.screen().setVisible("LOCKED", locked);
    if (code == C::Back) {
        sounds.play("CLICK");
        if (fitted_ == -1) r.visual[9] = -1;
        r.neonColour = fittedColour_;
        relook();
        priced_ = false;
        return Choice::Back;
    }
    if (code != C::Select) return Choice::None;
    sounds.play("CLICK");
    if (!neonColours_) {
        const frontend::Menu* menu = w.menus().find("MENU");
        const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
        if (!item) return Choice::None;
        if (item->action == "remove") {
            neonRemove_ = true;
            price_ = 0;
            return Choice::Ask;
        }
        neonColours_ = true;
        w.screen().setVisible("MENU", false);
        w.screen().setVisible("COLOURMENU", true);
        for (size_t i = 0; i < colours_.size(); ++i) {
            if (colours_[i] == fittedColour_) select(w, int(i), "COLOURMENU");
        }
        price_ = 1000;
        return Choice::None;
    }
    if (fitted_ != -1 && r.neonColour == fittedColour_) {
        boxLine_ = 103;
        return Choice::Box;
    }
    if (locked) {
        sounds.play("NO");
        return Choice::None;
    }
    neonRemove_ = false;
    price_ = 1000;
    return Choice::Ask;
}

// --- hudcolourmenu ---------------------------------------------------------------------------

void CareerStylingShop::openDials(play::FrontEndWindow& w) {
    const auto& dials = career_->data().parts->carDefs.dialColours;
    const game::career::CarRecord& r = car();
    price_ = 100;
    fittedColour_ = r.dialPanel;
    fittedText_ = r.dialText;
    values_.clear();
    colours_.clear();
    std::vector<std::string> captions, off, on;
    int at = 0;
    for (size_t i = 0; i < dials.size(); ++i) {
        values_.push_back(0);
        colours_.push_back(argb(dials[i].panel));
        captions.push_back("");
        off.push_back("ui_dials_off");
        on.push_back("ui_dial_choose");
        if ((colours_[i] & 0xffffff) == (r.dialPanel & 0xffffff)) at = int(i);
    }
    fillMenu(w, values_, captions, off, on, "COLOURMENU");
    w.screen().setMenuItemColours("COLOURMENU", colours_);
    select(w, at, "COLOURMENU");
    w.screen().setText("MPH", line(miles_ ? 1494 : 1495));
}

CareerStylingShop::Choice CareerStylingShop::stepDials(play::FrontEndWindow& w, frontend::UiCode code,
                                                       frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    const auto& dials = career_->data().parts->carDefs.dialColours;
    const int s = selected(w, "COLOURMENU");
    if (s >= 0) {
        // On the mock-up only: the panels in the first colour, the readouts
        // in the second.
        shown_ = s;
        float panel[4], text[4];
        rgba(colours_[size_t(s)], panel);
        rgba(argb(dials[size_t(s)].text), text);
        for (const char* id : {"REVSBG", "TIME_BG"}) w.screen().setColour(id, panel);
        for (const char* id : {"TIME", "SPEED", "GEAR"}) w.screen().setTextColour(id, text);
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        priced_ = false;
        return Choice::Back;
    }
    if (code != C::Select || s < 0) return Choice::None;
    sounds.play("CLICK");
    if ((colours_[size_t(s)] & 0xffffff) == (fittedColour_ & 0xffffff)) {
        boxLine_ = 103;
        return Choice::Box;
    }
    return Choice::Ask;
}

// --- icemenu ---------------------------------------------------------------------------------

void CareerStylingShop::openIce(play::FrontEndWindow& w) {
    const game::career::CareerData& d = career_->data();
    const game::career::CarRecord& r = car();
    fitted_ = r.parts[size_t(PC::Ice)];
    // KENWOOD's units, then ALPINE's (the game's supplier order).
    values_.clear();
    std::vector<std::string> captions, off;
    int at = 0;
    for (const char* maker : {"KENWOOD", "ALPINE"}) {
        for (int i : game::career::supplierParts(d, int(PC::Ice), maker, 0)) {
            if (i == fitted_) at = int(values_.size());
            values_.push_back(i);
            captions.push_back("");
            off.push_back(d.parts->catalogue.of(PC::Ice)[size_t(i)].uiTexture);
        }
    }
    fillMenu(w, values_, captions, off, {});
    select(w, at);
    price_ = 199;
}

CareerStylingShop::Choice CareerStylingShop::stepIce(play::FrontEndWindow& w, frontend::UiCode code,
                                                     frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    const game::career::CareerData& d = career_->data();
    game::career::CarRecord& r = car();
    const int s = selected(w);
    if (s >= 0 && s != shown_) {
        // The unit chosen (the record only: nothing shows on the car).
        shown_ = s;
        const assets::PerformancePart& p = d.parts->catalogue.of(PC::Ice)[size_t(values_[size_t(s)])];
        w.screen().setTexture("HEAD_LOGO", "ui_" + core::toLower(p.supplier) + "_on");
        w.screen().setText("HEAD_NAME", p.text);
        r.parts[size_t(PC::Ice)] = int8_t(values_[size_t(s)]);
        price_ = p.cost;
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        r.parts[size_t(PC::Ice)] = int8_t(fitted_);
        priced_ = false;
        return Choice::Back;
    }
    if (code != C::Select || s < 0) return Choice::None;
    if (values_[size_t(s)] == fitted_) {
        boxLine_ = 103;
        return Choice::Box;
    }
    sounds.play("CLICK");
    return Choice::Ask;
}

// --- hornmenu --------------------------------------------------------------------------------

void CareerStylingShop::openHorns(play::FrontEndWindow& w) {
    price_ = 399;
    fitted_ = int(car().horn);
    select(w, fitted_ - 1);
}

CareerStylingShop::Choice CareerStylingShop::stepHorns(play::FrontEndWindow& w, frontend::UiCode code,
                                                       frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    game::career::CarRecord& r = car();
    const int s = selected(w);
    if (s >= 0 && s != shown_) {
        // The highlighted horn sounds (the last one stopped).
        shown_ = s;
        if (horn_) {
            horn_("");
            horn_("carhorn" + std::to_string(s + 1));
        }
        r.horn = uint32_t(s + 1);
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        r.horn = uint32_t(fitted_);
        priced_ = false;
        return Choice::Back;
    }
    if (code != C::Select || s < 0) return Choice::None;
    if (int(r.horn) == fitted_) {
        boxLine_ = 103;
        return Choice::Box;
    }
    sounds.play("CLICK");
    return Choice::Ask;
}

// --- tintsmenu --------------------------------------------------------------------------------

void CareerStylingShop::openTints(play::FrontEndWindow& w) {
    price_ = 299;
    fittedTint_ = float(car().tintPercent) / 100.0f;
    slider_ = fittedTint_;
    w.screen().setValue("TINTSLIDER", slider_);
}

CareerStylingShop::Choice CareerStylingShop::stepTints(play::FrontEndWindow& w, frontend::UiCode code,
                                                       frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    game::career::CarRecord& r = car();
    // The slider: half its length a second while LEFT or RIGHT is held; the
    // glass darkens with it.
    if (held_.left != held_.right) slider_ = std::clamp(slider_ + (held_.right ? 0.5f : -0.5f) * seconds_, 0.0f, 1.0f);
    w.screen().setValue("TINTSLIDER", slider_);
    const int16_t tint = int16_t(std::lround(slider_ * 100.0f));
    if (tint != r.tintPercent) {
        r.tintPercent = tint;
        relook();
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        r.tintPercent = int16_t(std::lround(fittedTint_ * 100.0f));
        relook();
        priced_ = false;
        return Choice::Back;
    }
    if (code != C::Select) return Choice::None;
    sounds.play("CLICK");
    // Unmoved: back, nothing to pay.
    if (slider_ == fittedTint_) {
        priced_ = false;
        return Choice::Back;
    }
    return Choice::Ask;
}

// --- sponsordecalmenu ------------------------------------------------------------------------

void CareerStylingShop::openSponsor(play::FrontEndWindow& w) {
    // Shown: REMOVE and COLOR; not shown: SHOW. Free.
    const bool on = car().stickers != 0;
    std::vector<frontend::MenuItem> items;
    std::vector<std::string> captions;
    if (const assets::UiElement* e = w.screen().window().find("MENU")) {
        for (const assets::UiProperty& p : e->properties) {
            if (core::toLower(p.key) != "additem" || p.values.size() < 3) continue;
            const std::string action = core::toLower(p.values[2]);
            if (on == (action == "show")) continue;
            frontend::MenuItem item;
            item.action = action;
            item.caption = w.screen().caption(std::atoi(p.values[0].c_str()));
            items.push_back(item);
            captions.push_back(item.caption);
        }
    }
    if (frontend::Menu* menu = w.menus().find("MENU")) menu->setItems(items);
    w.screen().setMenuItems("MENU", captions);
    priced_ = false;
}

CareerStylingShop::Choice CareerStylingShop::stepSponsor(play::FrontEndWindow& w, frontend::UiCode code,
                                                         frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Back;
    }
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (code != C::Select || !item) return Choice::None;
    sounds.play("CLICK");
    game::career::CarRecord& r = car();
    if (item->action == "remove") {
        r.stickers = 0;
        career_->garageChanged();
        relook();  // the car in the garage without them
        return Choice::Back;
    }
    // SHOW turns them on; both go to the colour chart for their colour.
    if (item->action == "show") r.stickers = 1;
    career_->garageChanged();
    relook();
    go_ = "colour";
    return Choice::Go;
}

} // namespace engstrom
