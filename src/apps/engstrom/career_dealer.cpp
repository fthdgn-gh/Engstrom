#include "career_dealer.h"

#include "career_text.h"
#include "core/text.h"
#include "game/career/career_cars.h"
#include "game/career/career_race.h"

#include <algorithm>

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

// --- The dealership --------------------------------------------------------------------

void CareerDealer::openList(play::FrontEndWindow& w, game::career::Career& career) {
    career_ = &career;
    // The first visit ends the intro (the lent car goes back).
    career.openGarage();
    moneyAtOpen_ = career.state().player.money;
    scene::UiScreen& s = w.screen();
    s.setText("CASH", careerMoney(career.state().player.money));
    for (const char* id : {"REPAIR_BUT", "REPAIR_TEXT"}) s.setVisible(id, false);
    for (const char* id : {"STATE", "CONDITION", "BHP", "VALUE", "CLASS", "DRIVE"}) s.setText(id, "");
    // One row per stock car: its name, " (D)" for a Poor one.
    const game::career::CareerData& d = career.data();
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    const auto& stock = career.state().dealer.stock;
    for (size_t k = 0; k < stock.size(); ++k) {
        const game::career::CareerCar& c = d.cars[size_t(stock[k].car)];
        frontend::MenuItem item;
        item.caption = (c.def ? c.def->displayName : c.id) + (stock[k].condition == 2 ? " (D)" : "");
        item.value = float(k);
        captions.push_back(item.caption);
        items.push_back(item);
    }
    w.screen().setMenuItems("CARMENU", captions);
    if (frontend::Menu* menu = w.menus().find("CARMENU")) {
        menu->setItems(items);
        menu->select(remembered_ < int(items.size()) ? remembered_ : 0);
    }
    const bool any = !items.empty();
    for (const char* id : {"SEL_BUT", "SEL_TEXT"}) s.setVisible(id, any);
    if (!turntable_) turntable_ = std::make_unique<play::TurntableView>(device_, gameDir_, widescreen_, dealerStyle());
    turntable_->restart();
    play::TurntableView* t = turntable_.get();
    s.setView("CAR3D", [t](gfx::Device& dev, const scene::UiScreen::ViewRect& r) { t->draw(dev, r); });
    shown_ = lastItem_ = -1;
}

void CareerDealer::showValues(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const auto& stock = career_->state().dealer.stock;
    if (shown_ < 0 || shown_ >= int(stock.size())) return;
    const game::career::StockCar& c = stock[size_t(shown_)];
    s.setText("STATE", line(445 + c.used));
    s.setText("CONDITION", line(447 + c.condition));
    s.setText("BHP", core::withThousands(c.bhp));
    s.setText("DRIVE", line(1830 + c.drive));
    s.setText("CLASS", line(604 + std::clamp(career_->data().classOf(float(c.bhp)), 0, 7)));
    s.setText("VALUE", careerMoney(c.price));
}

CareerDealer::Choice CareerDealer::stepList(play::FrontEndWindow& w, frontend::UiCode code,
                                            frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    scene::UiScreen& s = w.screen();
    const frontend::Menu* menu = w.menus().find("CARMENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const int k = item ? int(item->value) : -1;
    // A new row loads on its second frame.
    if (k >= 0 && k != shown_ && k == lastItem_ && turntable_) {
        shown_ = k;
        const game::career::StockCar& c = career_->state().dealer.stock[size_t(k)];
        const game::career::CarRecord r = stockRecord(c);
        const game::career::CareerCar& info = career_->data().cars[size_t(c.car)];
        turntable_->show(info.id, game::career::recordLook(r, career_->data()));
        // The make's logo.
        s.setTexture("LOGO", info.def ? "ui_" + core::toLower(info.def->manufacturer) : std::string());
    }
    lastItem_ = k;
    // The values, hidden while a car loads.
    const bool idle = turntable_ && !turntable_->loading() && k >= 0;
    for (const char* id : {"STATE", "CONDITION", "BHP", "VALUE", "CLASS", "DRIVE"}) s.setVisible(id, idle);
    if (idle) showValues(w);
    if (code == C::Back) {
        sounds.play("CLICK");
        if (menu) remembered_ = menu->selected();
        return Choice::Back;
    }
    if (code != C::Select) return Choice::None;
    if (k < 0) {
        sounds.play("NO");
        return Choice::None;
    }
    sounds.play("CLICK");
    if (menu) remembered_ = menu->selected();
    chosen_ = k;
    return Choice::Buy;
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
    const play::ShowroomView::Kind kind = !c.used            ? play::ShowroomView::Kind::New
                                          : c.condition == 2 ? play::ShowroomView::Kind::Poor
                                                             : play::ShowroomView::Kind::Used;
    // Open: a Poor car's dents (its damage pattern) are not shown yet.
    showroom_ = std::make_unique<play::ShowroomView>(device_, gameDir_, widescreen_, kind,
                                                     career_->data().cars[size_t(c.car)].id,
                                                     game::career::recordLook(r, career_->data()));
    play::ShowroomView* v = showroom_.get();
    scene::UiScreen& s = w.screen();
    s.setView("FRAME_CAR3D", [v](gfx::Device& dev, const scene::UiScreen::ViewRect& rect) { v->draw(dev, rect); });
    s.setVisible("MESSAGE", false);
    s.setText("CASHVAL", careerMoney(career_->state().player.money));
    s.setText("DATE", careerDate(career_->state().clock.today, strings_));
    s.setText("PRICEVAL", careerMoney(c.price));
    s.setText("SEL_TEXT", line(459));
    bought_ = false;
}

std::string CareerDealer::price() const {
    const auto& stock = career_->state().dealer.stock;
    return chosen_ >= 0 && chosen_ < int(stock.size()) ? careerMoney(stock[size_t(chosen_)].price) : std::string();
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
    if (st.player.money < stock[size_t(chosen_)].price) {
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
    remembered_ = 0;
    w.screen().setText("CASHVAL", careerMoney(career_->state().player.money));
    return true;
}

void CareerDealer::animateBuy(float seconds) {
    if (showroom_) showroom_->step(seconds);
}

void CareerDealer::closeBuy() {
    showroom_.reset();
}

} // namespace engstrom
