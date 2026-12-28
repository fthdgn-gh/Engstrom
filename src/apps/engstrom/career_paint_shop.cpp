#include "career_paint_shop.h"

#include "career_text.h"
#include "core/text.h"
#include "game/career/career_cars.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace engstrom {

namespace {

using PC = assets::PartCategory;

// A colour's R, G, B put in, its alpha kept.
void setRgb(uint32_t& to, uint32_t rgb) {
    to = (to & 0xff000000u) | (rgb & 0x00ffffffu);
}

} // namespace

std::string CareerPaintShop::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

void CareerPaintShop::use(game::career::Career& career, int car, GaragePreview* preview) {
    career_ = &career;
    car_ = car;
    preview_ = preview;
}

game::career::CarRecord& CareerPaintShop::car() {
    return career_->state().garage[size_t(car_)];
}

void CareerPaintShop::changed() {
    if (preview_) preview_->changed();
}

void CareerPaintShop::beginVisit() {
    if (!career_) return;
    const game::career::CarRecord& r = car();
    visitBase_ = r.base, visitMetallic_ = r.metallic, visitPearl_ = r.pearl;
    billed_[0] = billed_[1] = billed_[2] = false;
    noShinePicked_ = true;
    bill_ = 0;
    layer_ = 0;
}

void CareerPaintShop::showPrice(play::FrontEndWindow& carMenu) {
    for (const char* id : {"PRICE", "PRICEBOX"}) carMenu.screen().setVisible(id, priced_);
    carMenu.screen().setText("PRICE", priced_ && career_ ? careerMoney(career_->price(price_)) : std::string());
    if (career_) carMenu.screen().setText("FRAME_CASH", careerMoney(career_->state().player.money));
}

CareerPaintShop::Choice CareerPaintShop::open(const std::string& kind, play::FrontEndWindow& w,
                                              play::FrontEndWindow& carMenu) {
    if (!career_ || car_ < 0) return Choice::None;
    Choice c = Choice::None;
    if (kind == "careerpaint") c = openLayers(w);
    if (kind == "careerpaintchart") openChart(w);
    if (kind == "careerpaintshine") openShine(w);
    if (kind == "careerrimcolour") openRimColours(w);
    showPrice(carMenu);
    return c;
}

CareerPaintShop::Choice CareerPaintShop::step(const std::string& kind, play::FrontEndWindow& w,
                                              play::FrontEndWindow& carMenu, frontend::UiCode code,
                                              frontend::UiSounds& sounds) {
    if (!career_ || car_ < 0) return Choice::Back;
    Choice c = Choice::None;
    if (kind == "careerpaint") c = stepLayers(w, code, sounds);
    if (kind == "careerpaintchart") c = stepChart(w, code, sounds);
    if (kind == "careerpaintshine") c = stepShine(w, code, sounds);
    if (kind == "careerrimcolour") c = stepRimColours(w, code, sounds);
    showPrice(carMenu);
    return c;
}

void CareerPaintShop::close(play::FrontEndWindow& carMenu) {
    priced_ = false;
    showPrice(carMenu);
}

// --- colourmenu ------------------------------------------------------------------------------

CareerPaintShop::Choice CareerPaintShop::openLayers(play::FrontEndWindow& w) {
    game::career::CarRecord& r = car();
    // The layers; RIM COLOR only on a custom rim.
    std::vector<frontend::MenuItem> items;
    std::vector<std::string> captions;
    if (const assets::UiElement* e = w.screen().window().find("MENU")) {
        for (const assets::UiProperty& p : e->properties) {
            if (core::toLower(p.key) != "additem" || p.values.size() < 3) continue;
            frontend::MenuItem item;
            item.action = core::toLower(p.values[2]);
            if (item.action == "wheel" && r.parts[size_t(PC::Wheel)] == -1) continue;
            item.caption = w.screen().caption(std::atoi(p.values[0].c_str()));
            items.push_back(item);
            captions.push_back(item.caption);
        }
    }
    const frontend::Menu* old = w.menus().find("MENU");
    const int keep = old ? old->selected() : 0;
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        menu->setItems(items);
        menu->select(keep >= 0 && size_t(keep) < items.size() ? keep : 0);
    }
    w.screen().setMenuItems("MENU", captions);
    openMetallic_ = r.metallic, openPearl_ = r.pearl;
    openMetallicShine_ = r.metallicShine, openPearlShine_ = r.pearlShine;
    for (const assets::UiElement& e : w.screen().window().elements) {
        if (core::toUpper(e.id).rfind("BUY_", 0) == 0) w.screen().setVisible(e.id, false);
    }
    w.screen().setVisible("LOCKED", false);
    buyShown_ = false;
    highlighted_ = -1;
    priced_ = true;
    price_ = bill_;
    return Choice::None;
}

CareerPaintShop::Choice CareerPaintShop::stepLayers(play::FrontEndWindow& w, frontend::UiCode code,
                                                    frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    const game::career::CareerData& d = career_->data();
    const game::career::CarRecord& r = car();
    const int unlock = career_->state().player.paintUnlock[size_t(game::career::recordCar(r, d))];
    // A bill: the BUY PAINT button.
    if (bill_ > 0 && !buyShown_) {
        buyShown_ = true;
        for (const assets::UiElement& e : w.screen().window().elements) {
            if (core::toUpper(e.id).rfind("BUY_", 0) == 0) w.screen().setVisible(e.id, true);
        }
        w.screen().setText("BUY_TEST", line(1930));
    }
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const std::string action = item ? item->action : std::string();
    // The highlighted layer's price: the bill with the layer's fee if not in
    // it yet (base $1,000, metallic $3,000, pearlescent $5,000); the rim
    // colour $1,000 alone.
    if (menu && menu->selected() != highlighted_) {
        highlighted_ = menu->selected();
        bool locked = false;
        if (action == "base") price_ = bill_ + (billed_[0] ? 0 : 1000);
        if (action == "metal") price_ = bill_ + (billed_[1] ? 0 : 3000), locked = unlock < 0;
        if (action == "pearl") price_ = bill_ + (billed_[2] ? 0 : 5000), locked = unlock < 1;
        if (action == "wheel") price_ = 1000;
        w.screen().setVisible("LOCKED", locked);
    }
    if (code == C::Select2 && bill_ != 0) {
        sounds.play("CLICK");
        question_ = Question::BuyPaint;
        return Choice::Ask;
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        if (bill_ != 0) {
            question_ = Question::LoseChanges;
            return Choice::Ask;
        }
        go_ = "custmenu";
        return Choice::Go;
    }
    if (code != C::Select || !item) return Choice::None;
    if (career_->state().player.money < career_->price(price_)) {
        sounds.play("NO");
        boxLine_ = 1884;
        return Choice::Refused;
    }
    if ((action == "metal" && unlock < 0) || (action == "pearl" && unlock < 1)) {
        sounds.play("NO");
        return Choice::None;
    }
    sounds.play("CLICK");
    if (action == "wheel") {
        go_ = "wheel";
        return Choice::Go;
    }
    layer_ = action == "metal" ? 1 : action == "pearl" ? 2 : 0;
    go_ = "chart";
    return Choice::Go;
}

// --- colourchoose ----------------------------------------------------------------------------

void CareerPaintShop::openChart(play::FrontEndWindow& w) {
    const game::career::CarRecord& r = car();
    // The cursor on the layer's colour (the sponsor decals: on the
    // pearlescent colour).
    const uint32_t find = layer_ == 0 ? r.base : layer_ == 1 ? r.metallic : r.pearl;
    restore_ = layer_ == 0 ? r.base : layer_ == 1 ? r.metallic : layer_ == 2 ? r.pearl : r.stickerColour;
    chart_.find(find);
    placed_ = false;
    w.screen().setVisible("HELP", true);
}

CareerPaintShop::Choice CareerPaintShop::stepChart(play::FrontEndWindow& w, frontend::UiCode code,
                                                   frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    game::career::CarRecord& r = car();
    chart_.step(held_, seconds_);
    if (float across = 0, down = 0; w.takeChartPoint("SELCOLOUR", across, down)) chart_.pointAt(across, down);
    w.screen().setChartCursor("SELCOLOUR", chart_.column(), chart_.row(), frontend::ColourChart::kColumns,
                              chart_.pulse());
    w.screen().setText("GRIDX", "X" + std::to_string(chart_.column()));
    w.screen().setText("GRIDY", "Y" + std::to_string(chart_.row()));
    // The colour under the cursor, into the layer (once the chart has been
    // drawn: the first frame).
    if (placed_) {
        const uint32_t x = chart_.colour();
        const uint32_t before[4] = {r.base, r.metallic, r.pearl, r.stickerColour};
        if (layer_ == 0) {
            setRgb(r.base, x);
            if (noShinePicked_) setRgb(r.metallic, 0);
            setRgb(r.pearl, x);
        } else if (layer_ == 1) {
            setRgb(r.metallic, x);
            noShinePicked_ = false;
        } else if (layer_ == 2) {
            setRgb(r.pearl, x);
            noShinePicked_ = false;
        } else {
            r.stickerColour = x;
        }
        if (before[0] != r.base || before[1] != r.metallic || before[2] != r.pearl || before[3] != r.stickerColour)
            changed();
    }
    placed_ = true;
    if (code == C::Back) {
        // The layer as it was (and the shine of both shiny layers).
        switch (layer_) {
            case 0:
                r.base = restore_, r.metallic = openMetallic_, r.pearl = openPearl_;
                break;
            case 1:
                r.metallic = openMetallic_;
                break;
            case 2:
                r.pearl = openPearl_;
                break;
            default:
                r.stickerColour = restore_;
                break;
        }
        if (layer_ != 3) r.metallicShine = openMetallicShine_, r.pearlShine = openPearlShine_;
        changed();
        sounds.play("CLICK");
        go_ = layer_ == 3 ? "sponsor" : "back";
        return Choice::Go;
    }
    if (code != C::Select) return Choice::None;
    sounds.play("CLICK");
    if (layer_ == 3) {
        // The sponsor decals' colour: kept, free.
        career_->garageChanged();
        go_ = "styling";
        return Choice::Go;
    }
    // The base (or a shiny layer chosen with no more money than its price:
    // billed as a base change); else the shine next.
    if (layer_ == 0 || career_->state().player.money <= career_->price(price_)) {
        if (!billed_[0]) bill_ += 1000;
        billed_[0] = true;
        go_ = "back";
        return Choice::Go;
    }
    go_ = "shine";
    return Choice::Go;
}

// --- colourfocus -----------------------------------------------------------------------------

void CareerPaintShop::openShine(play::FrontEndWindow& w) {
    const game::career::CarRecord& r = car();
    slider_ = layer_ == 1 ? r.metallicShine : r.pearlShine * 5.0f;
    w.screen().setValue("FOCUSSLIDER", slider_);
}

CareerPaintShop::Choice CareerPaintShop::stepShine(play::FrontEndWindow& w, frontend::UiCode code,
                                                   frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    game::career::CarRecord& r = car();
    if (held_.left != held_.right) slider_ = std::clamp(slider_ + (held_.right ? 0.5f : -0.5f) * seconds_, 0.0f, 1.0f);
    w.screen().setValue("FOCUSSLIDER", slider_);
    w.screen().setText("GRIDX", "Z" + std::to_string(int(slider_ * 100.0f)));
    // The shine: metallic 0..1, pearlescent 0..0.2.
    const float shine = layer_ == 1 ? slider_ : slider_ * 0.2f;
    float& field = layer_ == 1 ? r.metallicShine : r.pearlShine;
    if (field != shine) {
        field = shine;
        changed();
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        go_ = "back";
        return Choice::Go;
    }
    if (code != C::Select) return Choice::None;
    const int k = layer_ == 1 ? 1 : 2;
    if (!billed_[k]) bill_ += k == 1 ? 3000 : 5000;
    billed_[k] = true;
    sounds.play("CLICK");
    go_ = "layers";
    return Choice::Go;
}

// --- wheelcolourmenu -------------------------------------------------------------------------

void CareerPaintShop::openRimColours(play::FrontEndWindow& w) {
    const game::career::CarRecord& r = car();
    const std::vector<uint32_t>& colours = career_->data().wheelColours;
    price_ = 500;
    priced_ = true;
    // The rim's colour highlighted (else the first); its number, 2 when it
    // has none, is what BACK puts back.
    rimFitted_ = 2;
    std::vector<frontend::MenuItem> items;
    std::vector<std::string> captions, off, on;
    int at = 0;
    for (size_t i = 0; i < colours.size(); ++i) {
        frontend::MenuItem item;
        item.value = float(i);
        items.push_back(item);
        captions.push_back("");
        off.push_back("ui_wheel_off");
        on.push_back("ui_wheel_on");
        if (r.rimColoured && (r.rimColour & 0xffffff) == (colours[i] & 0xffffff)) rimFitted_ = at = int(i);
    }
    if (frontend::Menu* menu = w.menus().find("COLOURMENU")) {
        menu->setItems(items);
        menu->select(at);
    }
    w.screen().setMenuItems("COLOURMENU", captions);
    w.screen().setMenuItemTextures("COLOURMENU", off, on);
    w.screen().setMenuItemColours("COLOURMENU", colours);
}

CareerPaintShop::Choice CareerPaintShop::stepRimColours(play::FrontEndWindow& w, frontend::UiCode code,
                                                        frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    game::career::CarRecord& r = car();
    const std::vector<uint32_t>& colours = career_->data().wheelColours;
    const frontend::Menu* menu = w.menus().find("COLOURMENU");
    const int s = menu && !menu->items().empty() ? menu->selected() : -1;
    // The highlighted colour on the rims.
    if (s >= 0 && size_t(s) < colours.size() && (r.rimColour != colours[size_t(s)] || !r.rimColoured)) {
        r.rimColour = colours[size_t(s)];
        r.rimColoured = 1;
        changed();
    }
    if (code == C::Back) {
        // The colour numbered at the open on, coloured (a rim that had none
        // gets the third colour, free).
        sounds.play("CLICK");
        if (size_t(rimFitted_) < colours.size()) r.rimColour = colours[size_t(rimFitted_)];
        r.rimColoured = 1;
        changed();
        go_ = "back";
        priced_ = false;
        return Choice::Go;
    }
    if (code != C::Select || s < 0) return Choice::None;
    sounds.play("CLICK");
    if (s == rimFitted_) {
        boxLine_ = 103;
        return Choice::Box;
    }
    question_ = Question::RimColour;
    return Choice::Ask;
}

// --- the boxes -------------------------------------------------------------------------------

bool CareerPaintShop::canBuyRimColour() const {
    return career_ && career_->state().player.money >= career_->price(500);
}

std::string CareerPaintShop::askText() const {
    switch (question_) {
        case Question::BuyPaint:
            return line(1786) + "\n " + careerMoney(career_->price(bill_)) + " \n" + line(86);
        case Question::LoseChanges:
            return line(1931) + "\n" + line(86);
        default:
            return "\n" + line(1829) + " " + careerMoney(career_->price(500)) + "\n\n\n" + line(86);
    }
}

CareerPaintShop::Choice CareerPaintShop::answer(bool yes) {
    if (!career_ || !yes) return Choice::None;
    game::career::CarRecord& r = car();
    switch (question_) {
        case Question::BuyPaint: {
            // Paid whatever the money (it stops at 0).
            const int bill = career_->price(bill_);
            career_->addMoney(-bill);
            r.invested += float(bill);
            career_->state().player.carSpending = int(float(career_->state().player.carSpending) + float(bill));
            if (layer_ == 1) r.unknown50 = 1;
            if (layer_ == 2) r.unknown54 = 1;
            bill_ = 0;
            career_->garageChanged();
            go_ = "custmenu";
            return Choice::Go;
        }
        case Question::LoseChanges:
            // The colours at PAINT back (not the shine).
            r.base = visitBase_, r.metallic = visitMetallic_, r.pearl = visitPearl_;
            bill_ = 0;
            changed();
            go_ = "custmenu";
            return Choice::Go;
        default: {
            const int bill = career_->price(500);
            career_->addMoney(-bill);
            r.invested += float(bill);
            career_->state().player.carSpending += bill;
            career_->garageChanged();
            priced_ = false;
            go_ = "back";
            return Choice::Go;
        }
    }
}

} // namespace engstrom
