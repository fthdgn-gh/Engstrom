#include "career_bet_scene.h"

#include "career_text.h"
#include "core/text.h"
#include "game/career/career_meeting.h"
#include "game/career/career_race.h"

#include <algorithm>

namespace engstrom {

namespace {

using Talk = game::career::BetTalk;

// The two cars stand still at yaw 3.74, zoom 0.82, eye (0, 110, -560), on
// the disc with their neon but no reflection (the game's angle, negated:
// play::TurntableView::Style).
play::TurntableView::Style sceneStyle() {
    play::TurntableView::Style s;
    s.startYaw = -3.74f;
    s.spin = 0.0f;
    s.eye = {0, 110, -560};
    s.zoom = 0.82f;
    s.mirror = false;
    s.disc = true;
    return s;
}

} // namespace

CareerBetScene::CareerBetScene(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                               bool widescreen)
    : device_(device), gameDir_(std::move(gameDir)), strings_(strings), widescreen_(widescreen) {}

CareerBetScene::~CareerBetScene() = default;

std::string CareerBetScene::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

void CareerBetScene::open(play::FrontEndWindow& w, game::career::Career& career, game::career::Meeting& meeting) {
    career_ = &career;
    meeting_ = &meeting;
    talk_ = std::make_unique<Talk>(career, meeting);
    clip_.clear();
    clipFrames_ = 0;
    menuOnScreen_ = carsOnScreen_ = false;
    ask_ = Talk::Ask::None;
    fade_ = 1.0f;

    scene::UiScreen& s = w.screen();
    const game::career::CareerData& d = career.data();
    const game::career::CareerState& st = career.state();
    const game::career::SideBet& bet = meeting.sideBet();
    const auto& members = d.crews[size_t(bet.rival)].file.members;
    const bool pink = bet.pinkSlip;
    for (const char* id : {"PREF", "PREFVAL"}) s.setVisible(id, !pink);
    s.setText("PREFVAL", careerMoney(int(bet.base)));
    s.setText("CHARCREW", line(108 + bet.rival));
    s.setText("CHARNAME", members.empty() ? std::string() : members[0].name);
    s.setValue("SKILLMETER", members.empty() ? 0.0f : members[0].skill * 0.01f);
    s.setValue("AGGMETER", members.empty() ? 0.0f : members[0].aggression * 0.01f);
    s.setVisible("MENU", false);
    for (const auto& e : s.window().elements) {
        const std::string id = core::toUpper(e.id);
        if (id.find("ARROW") != std::string::npos || id.find("BET") != std::string::npos) s.setVisible(e.id, false);
    }
    s.setText("CASH", careerMoney(st.player.money));
    s.setText("DATE", careerDate(st.clock.today, strings_));

    showCarViews(w, meeting);
    showCars(w);
}

void CareerBetScene::showCarViews(play::FrontEndWindow& w, const game::career::Meeting& meeting) {
    // The two cars: the leader's and the player's.
    scene::UiScreen& s = w.screen();
    const game::career::Career& career = *career_;
    const game::career::CareerData& d = career.data();
    const game::career::CareerState& st = career.state();
    const game::career::SideBet& bet = meeting.sideBet();
    const auto& members = d.crews[size_t(bet.rival)].file.members;
    const game::career::Meeting::GridEntry *mine = nullptr, *theirs = nullptr;
    for (const auto& g : meeting.grid()) {
        if (g.member != 0) continue;
        if (g.crew == 0 && !mine) mine = &g;
        if (g.crew == bet.rival && !theirs) theirs = &g;
    }
    const auto carName = [&](const game::career::Meeting::GridEntry* g) {
        if (!g) return std::string();
        const game::career::CareerCar& c = d.cars[size_t(g->carTable)];
        return c.def ? c.def->displayName : c.id;
    };
    s.setText("BOSSNAME", members.empty() ? std::string() : members[0].shortName);
    s.setText("BOSSCAR", carName(theirs));
    s.setText("YOURNAME", st.crews[0].shortNames[0].data());
    s.setText("YOURCAR", carName(mine));
    const auto view = [&](std::unique_ptr<play::TurntableView>& v, const char* id,
                          const game::career::Meeting::GridEntry* g) {
        if (!g) return;
        v = std::make_unique<play::TurntableView>(device_, gameDir_, widescreen_, sceneStyle());
        const game::career::CarRecord car = g->crew == 0 && g->car < int(st.garage.size())
                                                ? st.garage[size_t(g->car)]
                                                : career.crewCarDressed(g->crew, g->car);
        v->show(d.cars[size_t(g->carTable)].id, game::career::recordLook(car, d));
        // Looked up as it draws: releaseViews() may have let it go.
        s.setView(id, [&v](gfx::Device& dev, const scene::UiScreen::ViewRect& r) {
            if (v) v->draw(dev, r);
        });
    };
    view(leaderCar_, "CAR_CHARACTER", theirs);
    view(playerCar_, "CAR_PLAYER", mine);
}

void CareerBetScene::close() {
    // The cars' views stay until the next scene replaces them: the window
    // may still be drawn while it goes.
    talk_.reset();
}

void CareerBetScene::releaseViews() {
    leaderCar_.reset();
    playerCar_.reset();
}

void CareerBetScene::showCars(play::FrontEndWindow& w) {
    // From the car comment on (at once for a pink slip).
    const bool on = talk_ && talk_->carsShown();
    carsOnScreen_ = on;
    for (const char* id : {"CAR_CHARACTER", "CAR_PLAYER", "CARBOX", "YOURNAME", "BOSSNAME", "YOURCAR", "BOSSCAR"})
        w.screen().setVisible(id, on);
}

void CareerBetScene::showMenu(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const bool on = talk_->menuShown() && talk_->inMenu();
    menuOnScreen_ = on;
    s.setVisible("MENU", on);
    if (!on) return;
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    int k = 0;
    for (const Talk::Item& item : talk_->menu()) {
        frontend::MenuItem m;
        if (item.kind == Talk::Item::Kind::Offer) {
            m.caption = careerMoney(item.amount);
        } else if (item.kind == Talk::Item::Kind::CheckCar) {
            m.caption = line(item.line) + " (" + careerMoney(item.amount) + ")";
        } else {
            m.caption = line(item.line);
        }
        m.value = float(k++);
        captions.push_back(m.caption);
        items.push_back(m);
    }
    s.setMenuItems("MENU", captions);
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        menu->setItems(items);
        menu->select(0);
    }
}

std::vector<int> CareerBetScene::askLines() const {
    // "Place Bet?" / "ARE YOU SURE?"; the pink slip's warnings; quitting
    // the intro (Open: the box's first line, not in the game's text file).
    switch (ask_) {
        case Talk::Ask::PlaceBet:
            return {1998, 86};
        case Talk::Ask::Sure:
            return {86};
        case Talk::Ask::PinkSlipWarning:
            return {669, 1942};
        case Talk::Ask::QuitCareer:
            return {1823, 86};
        case Talk::Ask::None:
            break;
    }
    return {};
}

void CareerBetScene::answer(play::FrontEndWindow& w, bool yes) {
    ask_ = Talk::Ask::None;
    talk_->answer(yes);
    showMenu(w);
}

CareerBetScene::Choice CareerBetScene::step(play::FrontEndWindow& w, play::MoviePlayer& movies, frontend::UiCode code,
                                            frontend::UiSounds& sounds, float seconds) {
    using C = frontend::UiCode;
    (void)seconds;
    if (!talk_) return Choice::None;
    // The leader's notes first: respect, a new contact.
    auto& popups = talk_->popups();
    if (!popups.empty()) {
        const Talk::Popup p = popups.front();
        popups.erase(popups.begin());
        popupCrew_ = p.crew;
        popupAmount_ = p.amount;
        const auto& members = career_->data().crews[size_t(p.crew)].file.members;
        note_ = (members.empty() ? std::string() : members[0].name) + line(p.line) + " " + line(172) + " " +
                (p.amount > 0 ? "+" : "") + std::to_string(p.amount);
        return Choice::Popup;
    }
    std::string contact;
    if (talk_->takeNewContact(contact)) {
        note_ = contact + " (" + line(108 + meeting_->sideBet().rival) + ") " + line(471);
        return Choice::Contact;
    }
    if (talk_->takeSave()) return Choice::Save;

    if (talk_->takeCarStats()) return Choice::CarStats;
    if (talk_->end() != Talk::End::None) return Choice::End;

    // The clip: ended (a missing take plays take 1 or 2 in its place,
    // MoviePlayer; one with none at all goes on at once), the next step.
    ++clipFrames_;
    const bool playing = !clip_.empty() && core::toLower(movies.name()) == core::toLower(clip_);
    const bool ended = clip_.empty() || (clipFrames_ > 2 && (!playing || movies.finished()));
    if (ended && ask_ == Talk::Ask::None) {
        const std::string next = talk_->advance();
        clip_ = next.empty() ? std::string() : talk_->folder() + next;
        clipFrames_ = 0;
        w.setMovie("MOVIE", clip_, false);
        if (clip_.empty()) movies.stop();
        if (talk_->carsShown() != carsOnScreen_) showCars(w);
        showMenu(w);
        w.screen().setText("CASH", careerMoney(career_->state().player.money));
    }
    const int stake = talk_->shownStake();
    w.screen().setVisible("BET_CASH", stake > 0);
    w.screen().setText("BET_CASH", stake > 0 ? careerMoney(stake) : std::string());

    if (code == C::Back) {
        ask_ = talk_->back();
        if (ask_ != Talk::Ask::None) {
            sounds.play("CLICK");
            return Choice::Ask;
        }
        return Choice::None;
    }
    if (code != C::Select) return Choice::None;
    if (menuOnScreen_ && talk_->inMenu()) {
        const frontend::Menu* menu = w.menus().find("MENU");
        const int k = menu ? menu->selected() : -1;
        if (k < 0 || k >= int(talk_->menu().size())) return Choice::None;
        sounds.play("CLICK");
        ask_ = talk_->choose(talk_->menu()[size_t(k)]);
        showMenu(w);
        if (ask_ != Talk::Ask::None) return Choice::Ask;
        clip_.clear();  // the chosen step's clip at once
        w.setMovie("MOVIE", "", false);
        return Choice::None;
    }
    if (talk_->skippable() && !clip_.empty()) {
        // SELECT skips the clip; a fade from black.
        sounds.play("CLICK");
        clip_.clear();
        w.setMovie("MOVIE", "", false);  // (not played again before the next)
        movies.stop();
        fade_ = 1.0f;
    }
    return Choice::None;
}

void CareerBetScene::animate(play::FrontEndWindow& w, float seconds) {
    fade_ = std::max(0.0f, fade_ - seconds);
    w.screen().setAlpha("SKIPFADE", fade_);
    if (leaderCar_) leaderCar_->step(seconds);
    if (playerCar_) playerCar_->step(seconds);
}

// --- After the race ------------------------------------------------------------------

void CareerBetScene::openAftermath(play::FrontEndWindow& w, game::career::Career& career,
                                   game::career::Meeting& meeting) {
    career_ = &career;
    meeting_ = &meeting;
    after_ = std::make_unique<game::career::BetAftermath>(career, meeting);
    clip_.clear();
    clipFrames_ = 0;
    fade_ = 1.0f;
    scene::UiScreen& s = w.screen();
    showCarViews(w, meeting);
    s.setText("OUTCOME", line(after_->outcomeLine()));
    pot_ = float(after_->pot());
    cashShown_ = float(after_->moneyBefore());
    potDelay_ = 3.0f;
    s.setText("POTVAL", careerMoney(after_->pot()));
    s.setText("CASH", careerMoney(after_->moneyBefore()));
}

bool CareerBetScene::stepAftermath(play::FrontEndWindow& w, play::MoviePlayer& movies, frontend::UiCode code,
                                   frontend::UiSounds& sounds) {
    if (!after_) return true;
    // The clip: the reaction, then idle ones (a missing one with no other
    // take: the next).
    ++clipFrames_;
    const bool playing = !clip_.empty() && core::toLower(movies.name()) == core::toLower(clip_);
    if (clip_.empty() || (clipFrames_ > 2 && (!playing || movies.finished()))) {
        clip_ = after_->folder() + after_->advance();
        clipFrames_ = 0;
        w.setMovie("MOVIE", clip_, false);
    }
    // The pot after 3 s: 5 % of it a step (the front end's 1/60 s), into the
    // cash shown when won.
    if (potDelay_ > 0) {
        potDelay_ -= 1.0f / 60.0f;
    } else if (pot_ > 0) {
        const float step = std::min(pot_, 0.05f * float(after_->pot()));
        pot_ -= step;
        if (after_->won() && !meeting_->sideBet().pinkSlip) cashShown_ += step;
        w.screen().setText("POTVAL", careerMoney(int(pot_)));
        w.screen().setText("CASH", careerMoney(int(cashShown_)));
    }
    if (code != frontend::UiCode::Select) return false;
    // The intro: the lent car's repair bill first (the scene stays).
    if (const int bill = after_->introRepairBill(); bill > 0) {
        repairBill_ = bill;
        cashShown_ -= float(bill);
        w.screen().setText("CASH", careerMoney(career_->state().player.money));
        return false;
    }
    sounds.play("CLICK");
    after_->close();
    after_.reset();
    // (not played again by the window while it goes: the clip and its talk
    // would carry on under the next screen)
    w.setMovie("MOVIE", "", false);
    movies.stop();
    return true;
}

game::career::CarRecord CareerBetScene::rivalCar() const {
    // The rival leader's car on the grid.
    const int rival = meeting_->sideBet().rival;
    for (const game::career::Meeting::GridEntry& g : meeting_->grid()) {
        if (g.crew == rival && g.member == 0) return career_->crewCarDressed(g.crew, g.car);
    }
    return {};
}

} // namespace engstrom
