#include "online_career_setup.h"

// docs/formats/front-end.md, "Online career".

#include "career_text.h"
#include "core/text.h"
#include "game/career/career_cars.h"
#include "game/career/career_race.h"
#include "play/lan_car.h"

#include <algorithm>
#include <cstdio>

namespace engstrom {

namespace {

constexpr uint32_t kMe = net::lan::LanTransport::kThisMachine;
// english.txt lines.
constexpr int kGo = 29, kBhp = 484, kTeams = 491, kChooseDrivers = 1790, kDriveTypes = 1830;
constexpr int kGoValue = 999;
constexpr int kSlots = 6;

std::string slot(const char* name, int k) {
    char id[32];
    std::snprintf(id, sizeof id, name, k);
    return id;
}

std::string blockKey(const net::lan::CarBlock& b) {
    std::string key = b.carId;
    char colours[80];
    std::snprintf(colours, sizeof colours, "/%08x/%08x/%08x/%08x/%08x/", b.paintBase, b.paintMetallic, b.paintPearl,
                  b.neon, b.rim);
    key += colours;
    key.append(reinterpret_cast<const char*>(b.visual.data()), b.visual.size());
    key.append(reinterpret_cast<const char*>(b.performance.data()), b.performance.size());
    return key;
}

// 1,234 (the power's figure).
std::string thousands(int value) {
    std::string digits = std::to_string(std::max(value, 0));
    for (int at = int(digits.size()) - 3; at > 0; at -= 3) digits.insert(size_t(at), ",");
    return digits;
}

} // namespace

OnlineCareerSetUp::OnlineCareerSetUp(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                                     bool widescreen)
    : device_(device), gameDir_(std::move(gameDir)), strings_(strings), widescreen_(widescreen) {}

OnlineCareerSetUp::~OnlineCareerSetUp() = default;

void OnlineCareerSetUp::releaseViews() {
    turntable_.reset();
    shownCar_.clear();
    for (View& v : views_) {
        v.turntable.reset();
        v.shown.clear();
    }
}

void OnlineCareerSetUp::setWidescreen(bool on) {
    widescreen_ = on;
    if (turntable_) turntable_->setWidescreen(on);
    for (View& v : views_) {
        if (v.turntable) v.turntable->setWidescreen(on);
    }
}

std::string OnlineCareerSetUp::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

bool OnlineCareerSetUp::isSetUpWindow(const std::string& name) {
    const std::string n = core::toLower(name);
    return n == kDrivers || n == kCars || n == kLoad || n == kGrid;
}

int OnlineCareerSetUp::team() const {
    return session_ ? std::clamp(session_->career().team, 1, 3) : 1;
}

bool OnlineCareerSetUp::teamRace() const {
    // (A team race is never a Show Off: its type window has none.)
    return team() > 1 && session_ &&
           net::lan::careerRaceType(session_->setUp().carGroup) != net::lan::CareerRaceType::ShowOff;
}

std::string OnlineCareerSetUp::entryWindow() const {
    if (gridReached_) return kGrid;
    return teamRace() ? kDrivers : kCars;
}

int OnlineCareerSetUp::driverOf(uint32_t index) const {
    return index < drivers_.size() ? drivers_[index] : int(index);
}

// --- SELECT DRIVERS -------------------------------------------------------------------

void OnlineCareerSetUp::openDrivers(play::FrontEndWindow& w) {
    // Each opening starts over: the player chosen, the others free.
    drivers_ = {0};
    scene::UiScreen& s = w.screen();
    driverFocus_ = std::make_unique<frontend::ButtonFocus>(s.window());
    if (!career_) return;
    const game::career::CareerState& st = career_->state();
    s.setText("CASH", careerMoney(st.player.money));
    s.setText("DATE", careerDate(st.clock.today, strings_));
    for (int m = 1; m <= 4; ++m) {
        const std::string n = std::to_string(m);
        const bool on = m <= st.player.mateCount;
        for (const std::string& id : {"DRIVER" + n + "VALUE", "SELECTION" + n, "BORDER" + n, "CREWPIC" + n})
            s.setVisible(id, false);
        driverFocus_->setHidden("DRIVER" + n + "VALUE", !on);
        if (!on) continue;
        const int mate = st.player.mates[size_t(m - 1)];
        s.setVisible("DRIVER" + n + "VALUE", true);
        s.setText("DRIVER" + n + "VALUE", st.crews[0].shortNames[size_t(m - 1)].data());
        s.setVisible("BORDER" + n, true);
        char texture[32];
        std::snprintf(texture, sizeof texture, "ui_crewmember_%02d", mate);
        s.setTexture("CREWPIC" + n, texture);
        s.setVisible("CREWPIC" + n, true);
    }
    s.setText("TYPE", line(kTeams + team()));
    driverFocus_->focus("DRIVER1VALUE");
    showDrivers(w);
}

void OnlineCareerSetUp::showDrivers(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    s.setText("CHOOSE", line(kChooseDrivers) + std::to_string(team() - int(drivers_.size())));
    for (int m = 1; m <= 4; ++m) {
        const bool chosen = std::find(drivers_.begin(), drivers_.end(), m - 1) != drivers_.end();
        s.setVisible("SELECTION" + std::to_string(m), chosen);
    }
    // The focus box: the focused portrait's, else CONTINUE's.
    const std::string& f = driverFocus_->focused();
    const char c = f.size() > 6 ? f[6] : '0';
    for (const char* id : {"0", "1", "2", "3", "4"}) s.setVisible(id, false);
    s.setVisible(c >= '1' && c <= '4' ? std::string(1, c) : std::string("0"), true);
    for (const std::string& id : driverFocus_->buttons()) s.setHighlighted(id, driverFocus_->focused(id));
}

bool OnlineCareerSetUp::stepDrivers(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!driverFocus_ || !career_) return false;
    if (driverFocus_->step(code)) {
        sounds.play("SELECT");
        showDrivers(w);
        return false;
    }
    if (code != C::Select) return false;
    const std::string f = core::toUpper(driverFocus_->focused());
    // CONTINUE: only with every driver chosen (no sound otherwise).
    if (f == "FINISHED") {
        if (int(drivers_.size()) != team()) return false;
        sounds.play("CLICK");
        return true;
    }
    if (f.size() < 7) return false;
    const int member = f[6] - '1';
    const auto it = std::find(drivers_.begin(), drivers_.end(), member);
    if (it != drivers_.end()) {
        // The player stays.
        if (member != 0) drivers_.erase(it);
        sounds.play("CLICK");
    } else if (int(drivers_.size()) >= team()) {
        sounds.play("CLICK");  // (the original's: a sound only)
    } else {
        sounds.play("CLICK");
        drivers_.push_back(member);
        if (int(drivers_.size()) == team()) driverFocus_->focus("FINISHED");
    }
    showDrivers(w);
    return false;
}

// --- SELECT CARS ----------------------------------------------------------------------

std::vector<int> OnlineCareerSetUp::eligibleCars() const {
    // The game's class range and criterion (as CREATE's checks read them).
    std::vector<int> out;
    if (!career_ || !session_) return out;
    const game::career::CareerData& d = career_->data();
    const net::lan::CareerRules& rules = session_->career();
    const auto& garage = career_->state().garage;
    for (int g = 0; g < int(garage.size()); ++g) {
        const game::career::CarRecord& car = garage[size_t(g)];
        const int carClass = d.classOf(car.bhp);
        if (carClass < rules.upper || carClass > rules.lower) continue;
        const int model = game::career::recordCar(car, d);
        const game::career::CareerCar* info = size_t(model) < d.cars.size() ? &d.cars[size_t(model)] : nullptr;
        if (rules.criteriaType == 1 && (!info || info->country != rules.criteria)) continue;
        if (rules.criteriaType == 2 && (!info || info->make != rules.criteria)) continue;
        if (rules.criteriaType == 3 && model != rules.criteria) continue;
        out.push_back(g);
    }
    return out;
}

std::string OnlineCareerSetUp::carCaption(int g) const {
    const game::career::CareerData& d = career_->data();
    const game::career::CarRecord& car = career_->state().garage[size_t(g)];
    const game::career::CareerCar& info = d.cars[size_t(game::career::recordCar(car, d))];
    std::string caption = info.def ? info.def->displayName : info.id;
    if (game::career::needsRepair(car)) caption += " (D)";
    if (game::career::prototypeParts(car.parts, d) > 3) caption += " (P)";
    return caption;
}

void OnlineCareerSetUp::openCars(play::FrontEndWindow& w) {
    // Without the drivers' window, the player alone.
    if (!teamRace()) drivers_ = {0};
    cars_ = {-1, -1, -1};
    chosenCount_ = 0;
    repairing_ = -1;
    if (!turntable_) turntable_ = std::make_unique<play::TurntableView>(device_, gameDir_, widescreen_);
    w.screen().setView("CAR3D", [this](gfx::Device& d, const scene::UiScreen::ViewRect& r) {
        if (turntable_) turntable_->draw(d, r);
    });
    turntable_->restart();
    shownCar_.clear();
    if (!career_) return;
    const game::career::CareerState& s = career_->state();
    for (int k = 1; k <= 3; ++k) {
        const std::string n = std::to_string(k);
        const bool on = k <= team();
        for (const char* id : {"CREWMATE", "BORDER", "DRIVER", "CAR", "SELECTION"}) w.screen().setVisible(id + n, on);
        w.screen().setText("CAR" + n, "");
        if (!on) continue;
        const int member = std::clamp(driverOf(uint32_t(k - 1)), 0, 3);
        const int mate = s.player.mates[size_t(member)];
        char texture[32];
        std::snprintf(texture, sizeof texture, "ui_crewmember_%02d", mate);
        w.screen().setTexture("CREWMATE" + n, texture);
        w.screen().setText("DRIVER" + n, s.crews[0].shortNames[size_t(member)].data());
    }
    if (frontend::Menu* menu = w.menus().find("CARMENU")) menu->select(0);
    showCars(w);
}

void OnlineCareerSetUp::showCars(play::FrontEndWindow& w) {
    // A row per car of the game's range and criterion, "* " before the
    // chosen (Engstrom's mark, as the career's own car list), then GO.
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    for (int g : eligibleCars()) {
        std::string caption = carCaption(g);
        if (std::find(cars_.begin(), cars_.end(), g) != cars_.end()) caption = "* " + caption;
        frontend::MenuItem item;
        item.caption = caption;
        item.value = float(g);
        item.action = "car";
        captions.push_back(caption);
        items.push_back(item);
    }
    frontend::MenuItem go;
    go.caption = line(kGo);
    go.value = float(kGoValue);
    go.action = "go";
    captions.push_back(go.caption);
    items.push_back(go);
    w.screen().setMenuItems("CARMENU", captions);
    if (frontend::Menu* menu = w.menus().find("CARMENU")) {
        const int at = std::min(menu->selected(), int(items.size()) - 1);
        menu->setItems(items);
        menu->select(std::max(at, 0));
    }
    for (int k = 0; k < 3; ++k) {
        const int g = cars_[size_t(k)];
        w.screen().setText("CAR" + std::to_string(k + 1), g >= 0 ? carCaption(g) : std::string());
        // The next driver to get a car: its marker.
        int next = 0;
        while (next < team() && cars_[size_t(next)] >= 0) ++next;
        w.screen().setVisible("SELECTION" + std::to_string(k + 1), k == next && k < team());
    }
}

void OnlineCareerSetUp::choose(int g) {
    // The first free slot, else the last one replaced; sent at once (0x02).
    int k = 0;
    while (k < team() && cars_[size_t(k)] >= 0) ++k;
    if (k >= team()) {
        k = team() - 1;
    } else {
        ++chosenCount_;
    }
    cars_[size_t(k)] = g;
    if (session_) session_->chooseCar(uint32_t(k), play::carBlockOf(career_->state().garage[size_t(g)]));
}

OnlineCareerSetUp::CarsAsk OnlineCareerSetUp::stepCars(play::FrontEndWindow& w, frontend::UiCode code,
                                                       frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!career_) return CarsAsk::None;
    const frontend::Menu* menu = w.menus().find("CARMENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const game::career::CareerData& d = career_->data();
    const auto& garage = career_->state().garage;
    // The highlighted car on the turntable, its power and drive.
    if (item && item->action == "car") {
        const int g = int(item->value);
        const game::career::CarRecord& car = garage[size_t(g)];
        const int index = game::career::recordCar(car, d);
        const std::string key = d.cars[size_t(index)].id + "/" + std::to_string(g);
        if (turntable_ && key != shownCar_) {
            shownCar_ = key;
            turntable_->show(d.cars[size_t(index)].id, game::career::recordLook(car, d));
        }
        w.screen().setText("BHP", thousands(int(car.bhp)));
        w.screen().setText("DRIVE", line(kDriveTypes + d.cars[size_t(index)].drive));
    }
    if (code != C::Select || !item) return CarsAsk::None;
    sounds.play("CLICK");
    if (item->action == "go") return chosenCount_ == team() ? CarsAsk::Go : CarsAsk::None;
    const int g = int(item->value);
    if (const auto it = std::find(cars_.begin(), cars_.end(), g); it != cars_.end()) {
        // Taken back (nothing sent).
        *it = -1;
        --chosenCount_;
    } else if (game::career::needsRepair(garage[size_t(g)])) {
        repairing_ = g;
        return float(repairCost()) <= float(career_->state().player.money) ? CarsAsk::Repair : CarsAsk::NoCash;
    } else {
        const bool last = chosenCount_ == team() - 1;
        choose(g);
        if (last) {
            showCars(w);
            if (frontend::Menu* m = w.menus().find("CARMENU")) m->select(int(m->items().size()) - 1);
            return CarsAsk::None;
        }
    }
    showCars(w);
    return CarsAsk::None;
}

int OnlineCareerSetUp::repairCost() const {
    if (!career_ || repairing_ < 0 || repairing_ >= int(career_->state().garage.size())) return 0;
    const game::career::CarRecord& car = career_->state().garage[size_t(repairing_)];
    return int(game::career::repairCost(car, career_->data(), game::career::bodyDamage(car)));
}

void OnlineCareerSetUp::repair(play::FrontEndWindow& w) {
    // YES: paid, repaired, chosen.
    if (career_ && repairing_ >= 0 && career_->repairCar(repairing_) == game::career::Career::Deal::Done)
        choose(repairing_);
    repairing_ = -1;
    showCars(w);
}

// --- GRID -----------------------------------------------------------------------------

bool OnlineCareerSetUp::ready() const {
    const net::lan::SessionPlayer* me = session_ ? session_->player(kMe, 0) : nullptr;
    return me && me->values.ready;
}

void OnlineCareerSetUp::openGrid(play::FrontEndWindow& w) {
    gridReached_ = true;
    scene::UiScreen& s = w.screen();
    // Not ready as it opens.
    if (session_) session_->setReady(0, false);
    for (int k = 1; k <= kSlots; ++k) {
        s.setVisible(slot("PS2_CAR%d", k), false);
        s.setVisible(slot("BPH%d", k), false);
        s.setVisible(slot("READY%d", k), false);
        // The slots' cars turning, as the LAN car choice's.
        View& view = views_[size_t(k - 1)];
        if (!view.turntable) {
            play::TurntableView::Style style;
            style.startYaw = -2.356f;
            style.spin = -0.4f;
            style.eye = {0, 180, -500};
            style.zoom = 1.0f;
            style.mirror = false;
            style.disc = false;
            view.turntable = std::make_unique<play::TurntableView>(device_, gameDir_, widescreen_, style);
        }
        view.turntable->restart();
        view.shown.clear();
        s.setView(slot("CAR3D%d", k), [this, k](gfx::Device& d, const scene::UiScreen::ViewRect& r) {
            const View& v = views_[size_t(k - 1)];
            if (v.turntable && !v.shown.empty()) v.turntable->draw(d, r);
        });
    }
    showGrid(w);
}

void OnlineCareerSetUp::showGrid(play::FrontEndWindow& w) {
    if (!session_) return;
    scene::UiScreen& s = w.screen();
    const std::vector<net::lan::SessionPlayer>& players = session_->players();
    for (int k = 1; k <= kSlots; ++k) {
        const net::lan::SessionPlayer* p = size_t(k - 1) < players.size() ? &players[size_t(k - 1)] : nullptr;
        s.setText(slot("%dINFO", k), p ? p->name : std::string());
        s.setVisible(slot("READY%d", k), p && p->values.ready);
        s.setVisible(slot("NOTREADY%d", k), p && !p->values.ready);
        View& view = views_[size_t(k - 1)];
        const std::string key = p && !p->car.carId.empty() ? blockKey(p->car) : std::string();
        if (key == view.shown) continue;
        view.shown = key;
        s.setVisible(slot("BPH%d", k), !key.empty());
        if (key.empty() || !career_) continue;
        // Its power ("%.0f " and "bhp") as the block's car makes it.
        game::career::CarRecord car = play::carRecordOf(p->car);
        game::career::computePower(car, career_->data());
        char bhp[32];
        std::snprintf(bhp, sizeof bhp, "%.0f ", double(car.bhp));
        s.setText(slot("BPH%d", k), bhp + line(kBhp));
        if (view.turntable) view.turntable->show(p->car.carId, game::career::recordLook(car, career_->data()));
    }
    // The launch count, as the LAN car choice's.
    std::string count;
    if (session_->countdownRunning()) {
        const float left = session_->countdownLeft();
        if (left < 1.0f)
            count = "1";
        else if (left < 15.0f)
            count = std::to_string(int(left) + 1);
    }
    s.setText("COUNTDOWN", count);
}

bool OnlineCareerSetUp::pinkSlip() const {
    return session_ && session_->career().on && session_->career().pinkSlip;
}

void OnlineCareerSetUp::toggleReady() {
    // Ready, or not, for every driver of this machine.
    if (!session_) return;
    const bool on = !ready();
    for (uint32_t k = 0; k < 3; ++k) {
        if (session_->player(kMe, k)) session_->setReady(k, on);
    }
}

OnlineCareerSetUp::GridAsk OnlineCareerSetUp::stepGrid(play::FrontEndWindow& w, frontend::UiCode code,
                                                       frontend::UiSounds& sounds) {
    if (!session_) return GridAsk::None;
    const bool pink = pinkSlip();
    const bool two = session_->players().size() == size_t(net::lan::LanSession::kPinkSlipPlayers);
    // A pink slip without its two players: not ready.
    if (pink && !two && ready()) toggleReady();
    GridAsk ask = GridAsk::None;
    if (code == frontend::UiCode::Select) {
        sounds.play("CLICK");
        if (pink && !ready()) {
            if (career_ && career_->state().garage.size() >= size_t(game::career::kGarageSize))
                ask = GridAsk::PinkSlipGarageFull;
            else
                ask = two ? GridAsk::PinkSlipWarning : GridAsk::PinkSlipTwoPlayers;
        } else {
            toggleReady();
        }
    }
    showGrid(w);
    return ask;
}

void OnlineCareerSetUp::stake(const std::function<void()>& save) {
    // This machine's car against the other player's, as their blocks race.
    stake_ = {};
    if (!career_ || !session_ || !pinkSlip() || cars_[0] < 0) return;
    for (const net::lan::SessionPlayer& p : session_->players()) {
        if (p.mine() || p.car.carId.empty()) continue;
        stake_ = game::career::stakeOnlineCar(*career_, cars_[0], play::carRecordOf(p.car), save);
        cars_[0] = int(career_->state().garage.size()) - 1;  // (it came back last)
        return;
    }
}

void OnlineCareerSetUp::settle(game::career::StakeResult result) {
    if (career_) game::career::settleOnlineStake(*career_, stake_, result);
    stake_ = {};
}

void OnlineCareerSetUp::stepViews(play::FrontEndWindow& w, float seconds) {
    if (turntable_) {
        turntable_->step(seconds);
        w.screen().setAlpha("FADEBOX", 1.0f - turntable_->visibility());
    }
    for (View& v : views_) {
        if (v.turntable && !v.shown.empty()) v.turntable->step(seconds);
    }
}

} // namespace engstrom
