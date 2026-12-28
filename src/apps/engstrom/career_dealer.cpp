#include "career_dealer.h"

#include "career_text.h"
#include "core/text.h"
#include "game/career/career_race.h"

#include <algorithm>
#include <array>

namespace engstrom {

namespace {

// docs/formats/career.md, "The car dealer": the race list's turntable,
// turning 1 rad a second at zoom 0.7 (the game's angles, negated).
play::TurntableView::Style dealerStyle() {
    play::TurntableView::Style s;
    s.startYaw = -2.64f;
    s.spin = -1.0f;
    s.eye = {0, 180, -760};
    s.zoom = 0.7f;
    s.disc = true;
    return s;
}

} // namespace

CareerDealer::CareerDealer(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                           bool widescreen)
    : device_(device), gameDir_(std::move(gameDir)), strings_(strings), widescreen_(widescreen) {}

CareerDealer::~CareerDealer() = default;

std::string CareerDealer::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

game::career::CarRecord CareerDealer::stockRecord(const game::career::StockCar& s) const {
    // A stock car as shown: stock, in its paint, undamaged.
    game::career::CarRecord r = game::career::newCarRecord(career_->data(), s.car);
    r.base = r.metallic = r.pearl = s.base;
    game::career::computePower(r, career_->data());
    return r;
}

// --- The list ---------------------------------------------------------------------------

void CareerDealer::openList(play::FrontEndWindow& w, game::career::Career& career, Mode mode) {
    career_ = &career;
    mode_ = mode;
    // The first visit ends the intro (the lent car goes back): always the
    // dealership, as the workshop opens only after the intro.
    career.openGarage();
    scene::UiScreen& s = w.screen();
    s.setText("CASH", careerMoney(career.state().player.money));
    s.setText("REPAIR_TEXT", line(1593));
    for (const char* id : {"REPAIR_BUT", "REPAIR_TEXT"}) s.setVisible(id, false);
    repairOffered_ = false;
    fillMenu(w);
    if (frontend::Menu* menu = w.menus().find("CARMENU")) {
        const int r = remembered_[int(mode_)];
        menu->select(r < int(menu->items().size()) ? r : 0);
    }
    // OK and CAR SPEC: hidden with nothing to list.
    const bool any = mode_ == Mode::Dealer ? !career.state().dealer.stock.empty() : !career.state().garage.empty();
    for (const char* id : {"SEL_BUT", "SEL_TEXT", "SPEC_BUT", "SPEC_TEXT"}) s.setVisible(id, any);
    if (!turntable_) turntable_ = std::make_unique<play::TurntableView>(device_, gameDir_, widescreen_, dealerStyle());
    turntable_->restart();
    s.setView("CAR3D", [this](gfx::Device& dev, const scene::UiScreen::ViewRect& r) {
        if (turntable_) turntable_->draw(dev, r);  // (releaseViews() may have let it go)
    });
    shown_ = lastItem_ = -1;
}

void CareerDealer::fillMenu(play::FrontEndWindow& w) {
    // One row per car: its name, " (D)" for a Poor stock car or a damaged
    // own one, then " (P)" for an own prototype.
    scene::UiScreen& s = w.screen();
    for (const char* id : {"STATE", "CONDITION", "BHP", "VALUE", "CLASS", "DRIVE"}) s.setText(id, "");
    const game::career::CareerData& d = career_->data();
    const auto name = [&](int car) {
        const game::career::CareerCar& c = d.cars[size_t(car)];
        return c.def ? c.def->displayName : c.id;
    };
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    const auto add = [&](std::string caption, int k) {
        frontend::MenuItem item;
        item.caption = std::move(caption);
        item.value = float(k);
        captions.push_back(item.caption);
        items.push_back(item);
    };
    if (mode_ == Mode::Dealer) {
        const auto& stock = career_->state().dealer.stock;
        for (size_t k = 0; k < stock.size(); ++k)
            add(name(stock[k].car) + (stock[k].condition == 2 ? " (D)" : ""), int(k));
    } else {
        rows_ = game::career::garageRows(career_->state().garage, d);
        for (size_t k = 0; k < rows_.size(); ++k)
            add(name(rows_[k].car) + (rows_[k].damaged ? " (D)" : "") + (rows_[k].prototype ? " (P)" : ""), int(k));
    }
    s.setMenuItems("CARMENU", captions);
    if (frontend::Menu* menu = w.menus().find("CARMENU")) menu->setItems(items);
}

void CareerDealer::showValues(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const game::career::CareerData& d = career_->data();
    int used = 1, condition = 1, bhp = 0, drive = 0, value = 0;
    if (mode_ == Mode::Dealer) {
        const auto& stock = career_->state().dealer.stock;
        if (shown_ < 0 || shown_ >= int(stock.size())) return;
        const game::career::StockCar& c = stock[size_t(shown_)];
        used = c.used, condition = c.condition, bhp = c.bhp, drive = c.drive, value = career_->price(c.price);
    } else {
        // An own car: Used; Good, or Poor when damaged; its sell value.
        if (shown_ < 0 || shown_ >= int(rows_.size())) return;
        const game::career::GarageRow& r = rows_[size_t(shown_)];
        condition = r.damaged ? 2 : 1, bhp = r.bhp, drive = r.drive, value = r.sellValue;
    }
    s.setText("STATE", line(445 + used));
    s.setText("CONDITION", line(447 + condition));
    s.setText("BHP", core::withThousands(bhp));
    s.setText("DRIVE", line(1830 + drive));
    s.setText("CLASS", line(604 + std::clamp(d.classOf(float(bhp)), 0, 7)));
    s.setText("VALUE", careerMoney(value));
}

void CareerDealer::load(play::FrontEndWindow& w, int k) {
    shown_ = k;
    const game::career::CareerData& d = career_->data();
    game::career::CarRecord r;
    if (mode_ == Mode::Dealer) {
        r = stockRecord(career_->state().dealer.stock[size_t(k)]);
    } else {
        // The car as it is (Open: its dents are not drawn yet). REPAIR CAR
        // follows the car loaded, not the cursor.
        const game::career::GarageRow& row = rows_[size_t(k)];
        r = career_->state().garage[size_t(row.index)];
        repairOffered_ = row.damaged;
        for (const char* id : {"REPAIR_BUT", "REPAIR_TEXT"}) w.screen().setVisible(id, repairOffered_);
    }
    const game::career::CareerCar& info = d.cars[size_t(game::career::recordCar(r, d))];
    if (turntable_) turntable_->show(info.id, game::career::recordLook(r, d));
    // The make's logo.
    w.screen().setTexture("LOGO", info.def ? "ui_" + core::toLower(info.def->manufacturer) : std::string());
    w.screen().setVisible("LOGO", true);
}

CareerDealer::Choice CareerDealer::stepList(play::FrontEndWindow& w, frontend::UiCode code,
                                            frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    scene::UiScreen& s = w.screen();
    const frontend::Menu* menu = w.menus().find("CARMENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const int k = item ? int(item->value) : -1;
    // A new row loads on its second frame.
    if (k >= 0 && k != shown_ && k == lastItem_ && turntable_) load(w, k);
    lastItem_ = k;
    // An empty list: no logo (the turntable has no car).
    if (k < 0) s.setVisible("LOGO", false);
    // The values, hidden while a car loads.
    const bool idle = turntable_ && !turntable_->loading();
    for (const char* id : {"STATE", "CONDITION", "BHP", "VALUE", "CLASS", "DRIVE"}) s.setVisible(id, idle && k >= 0);
    if (idle && k >= 0) showValues(w);
    const auto remember = [&] {
        if (menu) remembered_[int(mode_)] = menu->selected();
    };
    if (code == C::Back) {
        sounds.play("CLICK");
        remember();
        return Choice::Back;
    }
    const bool workshop = mode_ == Mode::Workshop;
    if (code == C::Select) {
        if (k < 0) {
            sounds.play("NO");
            return Choice::None;
        }
        sounds.play("CLICK");
        remember();
        chosen_ = workshop ? rows_[size_t(k)].index : k;
        return workshop ? Choice::Open : Choice::Buy;
    }
    // CAR SPEC: the highlighted own car, once it is shown.
    if (code == C::Select2 && workshop) {
        if (k < 0 || !idle) {
            sounds.play("NO");
            return Choice::None;
        }
        sounds.play("CLICK");
        chosen_ = rows_[size_t(k)].index;
        return Choice::Spec;
    }
    // REPAIR CAR, for the damaged car shown.
    if (code == C::Select3 && workshop && repairOffered_ && shown_ >= 0) {
        sounds.play("CLICK");
        const game::career::CarRecord& car = career_->state().garage[size_t(rows_[size_t(shown_)].index)];
        const float cost = game::career::repairCost(car, career_->data(), game::career::bodyDamage(car));
        return cost <= float(career_->state().player.money) ? Choice::AskRepair : Choice::NoCash;
    }
    return Choice::None;
}

std::string CareerDealer::repairText() const {
    if (mode_ != Mode::Workshop || shown_ < 0 || shown_ >= int(rows_.size())) return {};
    const game::career::CarRecord& car = career_->state().garage[size_t(rows_[size_t(shown_)].index)];
    return careerMoney(int(game::career::repairCost(car, career_->data(), game::career::bodyDamage(car))));
}

void CareerDealer::repair(play::FrontEndWindow& w) {
    if (mode_ != Mode::Workshop || shown_ < 0 || shown_ >= int(rows_.size())) return;
    career_->repairCar(rows_[size_t(shown_)].index);
    // The list again, the cursor on its first row, the car loaded again.
    repairOffered_ = false;
    for (const char* id : {"REPAIR_BUT", "REPAIR_TEXT"}) w.screen().setVisible(id, false);
    fillMenu(w);
    if (frontend::Menu* menu = w.menus().find("CARMENU")) menu->select(0);
    shown_ = -1;
    w.screen().setText("CASH", careerMoney(career_->state().player.money));
}

void CareerDealer::animateList(play::FrontEndWindow& w, float seconds) {
    if (!turntable_) return;
    turntable_->step(seconds);
    w.screen().setAlpha("FADEBOX", 1.0f - turntable_->visibility());
}

// --- The purchase ----------------------------------------------------------------------

void CareerDealer::openBuy(play::FrontEndWindow& w) {
    const auto& stock = career_->state().dealer.stock;
    if (chosen_ < 0 || chosen_ >= int(stock.size())) return;
    const game::career::StockCar& c = stock[size_t(chosen_)];
    const game::career::CarRecord r = stockRecord(c);
    // A Poor car's damage, drawn as the screen opens.
    career_->viewStock(chosen_);
    const play::ShowroomView::Kind kind = !c.used            ? play::ShowroomView::Kind::New
                                          : c.condition == 2 ? play::ShowroomView::Kind::Poor
                                                             : play::ShowroomView::Kind::Used;
    showroom_ = std::make_unique<play::ShowroomView>(device_, gameDir_, widescreen_, kind,
                                                     career_->data().cars[size_t(c.car)].id,
                                                     game::career::recordLook(r, career_->data()));
    // ... its dents: the car is set up after the damage is drawn, which
    // replays it at half as for a garage car (docs/formats/damage.md,
    // "Between races").
    const std::array<float, 256>& cells = career_->viewedDamage().cells;
    if (std::any_of(cells.begin(), cells.end(), [](float v) { return v != 0.0f; })) showroom_->showDamage(cells);
    scene::UiScreen& s = w.screen();
    s.setView("FRAME_CAR3D", [this](gfx::Device& dev, const scene::UiScreen::ViewRect& rect) {
        if (showroom_) showroom_->draw(dev, rect);  // (releaseViews() may have let it go)
    });
    s.setVisible("MESSAGE", false);
    s.setText("CASHVAL", careerMoney(career_->state().player.money));
    s.setText("DATE", careerDate(career_->state().clock.today, strings_));
    s.setText("PRICEVAL", careerMoney(career_->price(c.price)));
    s.setText("SEL_TEXT", line(459));
    bought_ = false;
}

std::string CareerDealer::price() const {
    const auto& stock = career_->state().dealer.stock;
    return chosen_ >= 0 && chosen_ < int(stock.size()) ? careerMoney(career_->price(stock[size_t(chosen_)].price))
                                                       : std::string();
}

CareerDealer::BuyChoice CareerDealer::stepBuy(play::FrontEndWindow& w, frontend::UiCode code,
                                              frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    (void)w;
    if (code == C::Back && !bought_) {
        sounds.play("CLICK");
        return BuyChoice::Back;
    }
    if (code != C::Select) return BuyChoice::None;
    if (bought_) return BuyChoice::Leave;
    const auto& st = career_->state();
    const auto& stock = st.dealer.stock;
    if (chosen_ < 0 || chosen_ >= int(stock.size())) return BuyChoice::None;
    if (st.player.money < career_->price(stock[size_t(chosen_)].price)) {
        sounds.play("NO");
        return BuyChoice::NoCash;
    }
    sounds.play("CLICK");
    if (int(st.garage.size()) >= game::career::kGarageSize) return BuyChoice::GarageFull;
    return BuyChoice::AskBuy;
}

bool CareerDealer::buy(play::FrontEndWindow& w) {
    if (career_->buyCar(chosen_) != game::career::Career::Deal::Done) return false;
    bought_ = true;
    remembered_[int(Mode::Dealer)] = 0;
    w.screen().setText("CASHVAL", careerMoney(career_->state().player.money));
    return true;
}

void CareerDealer::animateBuy(float seconds) {
    if (showroom_) showroom_->step(seconds);
}

void CareerDealer::closeBuy() {
    // The view stays until the next purchase replaces it: the window may
    // still be drawn while it goes.
}

void CareerDealer::releaseViews() {
    turntable_.reset();
    showroom_.reset();
}

} // namespace engstrom
