#include "career_car_menu.h"

#include "career_text.h"
#include "game/career/career_cars.h"
#include "game/career/career_race.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace engstrom {

namespace {

// What a window on top hides (the menu, its bars, the metal line, the help bar).
constexpr const char* kMenuParts[] = {"MENU", "BACKMENU", "FRAME_METALLINE2", "INFOBOX"};

// The items the menu shuts while the car needs repair (docs/formats/career.md,
// "The workshop").
bool shutWhileDamaged(const std::string& action) {
    for (const char* a : {"cust", "race", "testtrack", "shop", "rolling", "scheme"}) {
        if (action == a) return true;
    }
    return false;
}

} // namespace

CareerCarMenu::CareerCarMenu(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                             bool widescreen)
    : device_(device), gameDir_(std::move(gameDir)), strings_(strings), widescreen_(widescreen) {}

CareerCarMenu::~CareerCarMenu() = default;

std::string CareerCarMenu::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

const game::career::CarRecord& CareerCarMenu::record() const {
    return career_->state().garage[size_t(car_)];
}

void CareerCarMenu::open(play::FrontEndWindow& w, game::career::Career& career, int garageIndex, bool afterRace) {
    career_ = &career;
    car_ = garageIndex;
    scene::UiScreen& s = w.screen();
    for (const char* id : kMenuParts) s.setVisible(id, true);
    menuHidden_ = false;
    if (car_ < 0 || car_ >= int(career.state().garage.size())) return;
    const game::career::CareerData& d = career.data();
    const game::career::CarRecord& r = record();
    // "CAREER MENU" after a race (its leave goes to the hub), else "BACK".
    s.setText("BACK_TEXT", line(afterRace ? 1970 : 1953));
    s.setText("FRAME_CASH", careerMoney(career.state().player.money));
    s.setText("PRICE", "");
    for (const char* id : {"PRICE", "PRICEBOX"}) s.setVisible(id, false);
    priceShown_ = false;
    // The class ("1".."8", " (P)" for a prototype), the power (no unit), and
    // the meter: the power within its hundred (999 at most).
    const bool prototype = game::career::prototypeParts(r.parts, d) >= 4;
    s.setText("FRAME_CLASS", line(604 + std::clamp(d.classOf(r.bhp), 0, 7)) + (prototype ? " (P)" : ""));
    s.setText("FRAME_BHP", std::to_string(int(r.bhp)));  // truncated, as the game (rounding toward zero)
    float v = std::min(r.bhp, 999.0f);
    while (v > 100.0f) v -= 100.0f;
    s.setValue("FRAME_CLASSMETER", v * 0.01f);

    // The menu: REPAIR / MAINTAIN first while the car needs it, the ways to
    // drive or change it shut; else no REPAIR row. The cursor on the first.
    needsRepair_ = game::career::needsRepair(r);
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        if (allItems_.empty()) allItems_ = menu->items();
        std::vector<frontend::MenuItem> items;
        std::vector<std::string> captions;
        for (frontend::MenuItem item : allItems_) {
            if (item.action == "repair" && !needsRepair_) continue;
            item.enabled = !(needsRepair_ && shutWhileDamaged(item.action));
            captions.push_back(s.caption(std::atoi(item.caption.c_str())));
            items.push_back(item);
        }
        menu->setItems(items);
        s.setMenuItems("MENU", captions);
        menu->select(0);
    }

    // The car in the garage, as it is: its saved dents replayed on it at
    // half (docs/formats/damage.md, "Between races").
    const game::career::CareerCar& info = d.cars[size_t(game::career::recordCar(r, d))];
    view_ = std::make_unique<play::ShowroomView>(device_, gameDir_, widescreen_, play::ShowroomView::Kind::Garage,
                                                 info.id, game::career::recordLook(r, d));
    if (r.hasDamageGrid) {
        std::array<float, 256> cells{};
        bool any = false;
        for (size_t k = 0; k < cells.size(); ++k) {
            cells[k] = float(r.damage[k]) * (1.0f / 255.0f) * 20.0f;
            any = any || r.damage[k] != 0;
        }
        if (any) view_->showDamage(cells);
    }
    s.setView("FRAME_CAR3D", [this](gfx::Device& dev, const scene::UiScreen::ViewRect& rect) {
        if (view_) view_->draw(dev, rect);  // (releaseView() may have let it go)
    });
}

CareerCarMenu::Choice CareerCarMenu::step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!career_ || car_ < 0) return Choice::None;
    scene::UiScreen& s = w.screen();
    if (menuHidden_) {
        for (const char* id : kMenuParts) s.setVisible(id, true);
        menuHidden_ = false;
    }
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    // The repair's price, shown while REPAIR / MAINTAIN is highlighted.
    const bool onRepair = item && item->action == "repair" && needsRepair_;
    if (onRepair && !priceShown_) {
        s.setText("PRICE", repairPrice());
        for (const char* id : {"PRICE", "PRICEBOX"}) s.setVisible(id, true);
    } else if (!onRepair && priceShown_) {
        for (const char* id : {"PRICE", "PRICEBOX"}) s.setVisible(id, false);
    }
    priceShown_ = onRepair;
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Leave;
    }
    if (code != C::Select || !item) return Choice::None;
    sounds.play("CLICK");
    const std::string& a = item->action;
    if (a == "leave") return Choice::Leave;
    if (a == "details") return Choice::Spec;
    if (a == "sell") return Choice::AskSell;
    if (a == "shop") return Choice::Shop;
    if (a == "cust") return Choice::Customise;
    if (a == "scheme") return Choice::Scheme;
    if (a == "testtrack") return Choice::TestDrive;
    if (a == "rolling") return Choice::Dyno;
    if (a == "repair") {
        if (!needsRepair_) return Choice::None;
        const game::career::CarRecord& r = record();
        const float cost = game::career::repairCost(r, career_->data(), game::career::bodyDamage(r));
        if (cost > float(career_->state().player.money)) {
            sounds.play("NO");
            return Choice::NoCash;
        }
        sounds.play("CLICK");
        return Choice::AskRepair;
    }
    return Choice::NotYet;  // a row of a mod's ui.dat this menu does not know
}

void CareerCarMenu::hideMenu(play::FrontEndWindow& w) {
    for (const char* id : kMenuParts) w.screen().setVisible(id, false);
    menuHidden_ = true;
}

void CareerCarMenu::animate(float seconds) {
    if (view_) view_->step(seconds);
}

std::string CareerCarMenu::repairPrice() const {
    if (!career_ || car_ < 0) return {};
    const game::career::CarRecord& r = record();
    return careerMoney(int(game::career::repairCost(r, career_->data(), game::career::bodyDamage(r))));
}

std::string CareerCarMenu::sellPrice() const {
    if (!career_ || car_ < 0) return {};
    const game::career::CarRecord& r = record();
    const game::career::CareerData& d = career_->data();
    return careerMoney(game::career::sellValue(r, d, game::career::repairCost(r, d, game::career::bodyDamage(r))));
}

void CareerCarMenu::repair(play::FrontEndWindow& w) {
    if (!career_ || car_ < 0) return;
    career_->repairCar(car_);
    // The menu again on the clean car.
    open(w, *career_, car_);
}

void CareerCarMenu::refresh(play::FrontEndWindow& w) {
    if (!career_ || car_ < 0) return;
    const frontend::Menu* menu = w.menus().find("MENU");
    const int at = menu ? menu->selected() : 0;
    open(w, *career_, car_);
    if (frontend::Menu* m = w.menus().find("MENU")) m->select(at);
    hideMenu(w);  // the shop is still on top
}

void CareerCarMenu::sell() {
    if (!career_ || car_ < 0) return;
    // The view stays until the next open replaces it: the window may still
    // be drawn while it goes.
    career_->sellCar(car_);
    car_ = -1;
}

} // namespace engstrom
