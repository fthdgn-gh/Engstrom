#include "career_event_screens.h"

#include "assets/frontend/high_scores.h"
#include "assets/frontend/languages.h"
#include "career_flyer.h"
#include "career_text.h"
#include "core/log.h"
#include "core/text.h"
#include "game/career/career_cars.h"
#include "game/hud/race_hud.h"

#include <algorithm>
#include <numeric>

namespace engstrom {

namespace {

using game::career::EventType;

constexpr int kEnterChallenge = 1923, kEnterShowOff = 1922, kEnterSprint = 1924, kEnterRace = 1925;
constexpr int kWatchSprint = 1927, kWatchRace = 1928;
constexpr int kOkItem = 29;  // the car list's OK row
constexpr int kOkValue = 999;

} // namespace

CareerEventScreens::CareerEventScreens(gfx::Device& device, std::string gameDir,
                                       const std::vector<std::string>& strings, bool widescreen)
    : device_(device), gameDir_(std::move(gameDir)), strings_(strings), widescreen_(widescreen) {}

CareerEventScreens::~CareerEventScreens() = default;

std::string CareerEventScreens::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

void CareerEventScreens::begin(game::career::Career& career, int event) {
    career_ = &career;
    meeting_ = std::make_unique<game::career::Meeting>(career, event);
    eventSlot_ = event;
    championship_.reset();
    stakeNote_.clear();
    chosen_.clear();
    race_.reset();
}

bool CareerEventScreens::beginIntro(game::career::Career& career) {
    // docs/formats/career.md, "Side bets": the intro is Urban Maulerz'
    // challenge (base 2000) on the intro event, the player driving the
    // garage's first car.
    const game::career::CareerState& s = career.state();
    if (!s.player.introPending || s.garage.empty()) return false;
    int slot = -1;
    for (size_t i = 0; i < s.events.size(); ++i) {
        const game::career::Event& e = s.events[i];
        if (e.open() && e.host == 1 && e.date == s.clock.today) slot = int(i);
    }
    if (slot < 0) return false;
    begin(career, slot);
    meeting_->enter();
    meeting_->setDrivers({0});
    if (!meeting_->chooseCars({0})) return false;
    meeting_->buildGrid();
    meeting_->sideBet().begin(career, 1, game::career::SideBet::By::Rival);
    return true;
}

// --- The meeting -------------------------------------------------------------------

bool CareerEventScreens::askTutorial() {
    if (!meeting_ || tutorialAsked_ || meeting_->event().type != int(EventType::ShowOff)) return false;
    tutorialAsked_ = true;
    return true;
}

void CareerEventScreens::openMeeting(play::FrontEndWindow& w) {
    tutorialAsked_ = false;  // asked again in this meeting's car choice
    if (!meeting_) return;
    // Each opening: the advice followed to this event is remembered (only
    // the first time the advice still names it).
    game::career::advice::meetingOpened(*career_, eventSlot_);
    const game::career::Event& e = meeting_->event();
    fillCareerFlyer(w, *career_, strings_, e);
    w.screen().setText("CASH", careerMoney(career_->state().player.money));
    meetingPanel(w);
    w.screen().setText("DATE", careerDate(career_->state().clock.today, strings_));
    // ENTER and WATCH (docs/formats/career.md, "At the event").
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    const auto add = [&](int textLine, const char* action) {
        frontend::MenuItem item;
        item.caption = line(textLine);
        item.action = action;
        captions.push_back(item.caption);
        items.push_back(item);
    };
    if (meeting_->canEnter()) {
        const int type = e.type;
        add(type == int(EventType::CrewChallenge) ? kEnterChallenge
            : type == int(EventType::ShowOff)     ? kEnterShowOff
            : type == int(EventType::Sprint)      ? kEnterSprint
                                                  : kEnterRace,
            "enter");
    }
    if (meeting_->canWatch()) add(e.type == int(EventType::Sprint) ? kWatchSprint : kWatchRace, "watch");
    w.screen().setMenuItems("RACEMENU", captions);
    if (frontend::Menu* menu = w.menus().find("RACEMENU")) {
        menu->setItems(items);
        menu->select(0);
    }
}

void CareerEventScreens::meetingPanel(play::FrontEndWindow& w) {
    // docs/formats/career.md, "At the event": the host crew, where, the
    // prize and the route.
    scene::UiScreen& s = w.screen();
    const game::career::Event& e = meeting_->event();
    const game::career::CareerData& d = career_->data();
    const int host = e.host;
    s.setTexture("CREWLOGO", career_->crewLogo(host));
    s.setTexture("CD_LEADER", careerLeaderTexture(host));
    s.setText("CREW", host == 0 && !career_->playerCrew().name.empty() ? career_->playerCrew().name : line(117 + host));
    // The location crew's district (its first circuit's).
    const auto& place = d.crews[size_t(std::min<int>(e.location, game::career::kCrews - 1))].file;
    s.setText("LOCATION", line(575 + (place.circuits.empty() ? 0 : d.districtOf(place.circuits[0].track))));
    const int prize = game::career::prizeOf(*career_, e, 0);
    s.setText("PRIZE", " " + (prize != 0 ? careerMoney(prize) : line(432)));
    // The route: its number (a reversed one " 1 Reversed" .. " 4 Reversed",
    // 1.0's format; 1.1's is Open), or the type. ROUTE is the layout's "ROUTE:".
    const int type = e.race.type, index = e.race.routeIndex;
    std::string route = " ";
    if (type == int(EventType::Circuit) || type == int(EventType::CrewChallenge)) {
        route += index <= 3 ? std::to_string(index + 1) : std::to_string(index - 3) + " " + line(127);
    } else if (type == int(EventType::ShowOff)) {
        route += line(599);
    } else if (type == int(EventType::PointToPoint)) {
        route += line(601);
        if (index >= 1) route += " " + line(127);
    } else if (type == int(EventType::Sprint)) {
        route += line(600);
    }
    s.setText("ROUTETXT", route);
    // The route's map: the city, this route dropping in, the camera orbiting
    // it (Open: a Show Off's view centred on its district).
    const auto routes = assets::readNumberedList("record-routes.toml");
    const int id = e.race.routeId;
    const std::string location = id > 0 && size_t(id) < routes.size() ? routes[size_t(id)] : std::string();
    if (!map_) map_ = std::make_unique<play::RoutePreview>(device_, gameDir_, widescreen_);
    map_->select(location);
    s.setView("MAP3D", [this](gfx::Device& dev, const scene::UiScreen::ViewRect& r) {
        if (map_) map_->draw(dev, r);  // (releaseViews() may have let it go)
    });
}

void CareerEventScreens::stepMap(float seconds) {
    if (map_) map_->step(seconds);
}

std::string CareerEventScreens::feeText() const {
    return meeting_ ? careerMoney(career_->feeOf(meeting_->event())) : std::string();  // no space: "Fee:$5,000"
}

bool CareerEventScreens::enter() {
    return meeting_ && meeting_->enter();
}

bool CareerEventScreens::leaveCostsRespect() const {
    if (!meeting_) return false;
    const game::career::Event& e = meeting_->event();
    return e.hostChallenge || e.pinkSlip || e.crewChallenge;
}

void CareerEventScreens::leave() {
    if (meeting_) meeting_->leave();
}

// --- The drivers ---------------------------------------------------------------------

void CareerEventScreens::openDrivers(play::FrontEndWindow& w) {
    // docs/formats/career.md, "At the event": the player and the crew mates,
    // a portrait and short name each; the team race's kind; how many to go.
    if (!meeting_) return;
    scene::UiScreen& s = w.screen();
    const game::career::CareerState& st = career_->state();
    drivers_.clear();
    s.setText("CASH", careerMoney(st.player.money));
    s.setText("DATE", careerDate(st.clock.today, strings_));
    s.setText("BACK_TEXT", line(1724));
    driverFocus_ = std::make_unique<frontend::ButtonFocus>(s.window());
    for (int m = 1; m <= 4; ++m) {
        const std::string n = std::to_string(m);
        const bool on = m <= st.player.mateCount;
        for (const std::string& id :
             {"DRIVER" + n + "VALUE", "SELECTION" + n, "BORDER" + n, "CREWPIC" + n, "DRIVER" + n})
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
    s.setText("TYPE", line(491 + meeting_->driversPerCrew()));
    driverFocus_->focus("DRIVER1VALUE");
    showDrivers(w);
}

void CareerEventScreens::showDrivers(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const int wanted = meeting_->driversPerCrew();
    const bool complete = int(drivers_.size()) == wanted;
    s.setText("CHOOSE", line(1790) + std::to_string(wanted - int(drivers_.size())));
    s.setVisible("FINISHED", complete);
    driverFocus_->setHidden("FINISHED", !complete);
    for (int m = 1; m <= 4; ++m) {
        const bool chosen = std::find(drivers_.begin(), drivers_.end(), m - 1) != drivers_.end();
        s.setVisible("SELECTION" + std::to_string(m), chosen);
    }
    // The focus marker: the white frame round the focused portrait, the bar
    // behind CONTINUE.
    const std::string& f = driverFocus_->focused();
    const char c = f.size() > 6 ? f[6] : '0';
    for (const char* id : {"0", "1", "2", "3", "4"}) s.setVisible(id, false);
    s.setVisible(c >= '1' && c <= '4' ? std::string(1, c) : std::string("0"), true);
    for (const std::string& id : driverFocus_->buttons()) s.setHighlighted(id, driverFocus_->focused(id));
}

CareerEventScreens::DriversChoice CareerEventScreens::stepDrivers(play::FrontEndWindow& w, frontend::UiCode code,
                                                                  frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!meeting_ || !driverFocus_) return DriversChoice::None;
    if (code == C::Back) return DriversChoice::Back;
    if (driverFocus_->step(code)) {
        sounds.play("SELECT");
        showDrivers(w);
        return DriversChoice::None;
    }
    if (code != C::Select) return DriversChoice::None;
    const std::string f = core::toUpper(driverFocus_->focused());
    const int wanted = meeting_->driversPerCrew();
    if (f == "FINISHED") {
        if (int(drivers_.size()) != wanted) {
            sounds.play("NO");
            return DriversChoice::None;
        }
        sounds.play("CLICK");
        meeting_->setDrivers(drivers_);
        return DriversChoice::Done;
    }
    if (f.size() < 7) return DriversChoice::None;
    const int member = f[6] - '1';
    const auto it = std::find(drivers_.begin(), drivers_.end(), member);
    if (it != drivers_.end()) {
        sounds.play("CLICK");
        drivers_.erase(it);
    } else if (int(drivers_.size()) >= wanted) {
        sounds.play("NO");
    } else {
        sounds.play("CLICK");
        drivers_.push_back(member);
        // All chosen: CONTINUE appears and takes the focus.
        if (int(drivers_.size()) == wanted) {
            driverFocus_->setHidden("FINISHED", false);
            driverFocus_->focus("FINISHED");
        }
    }
    showDrivers(w);
    return DriversChoice::None;
}

// --- The cars ------------------------------------------------------------------------

void CareerEventScreens::openCars(play::FrontEndWindow& w) {
    if (!meeting_) return;
    chosen_.clear();
    if (!turntable_) turntable_ = std::make_unique<play::TurntableView>(device_, gameDir_, widescreen_);
    w.screen().setView("CAR3D", [this](gfx::Device& d, const scene::UiScreen::ViewRect& r) {
        if (turntable_) turntable_->draw(d, r);  // (releaseViews() may have let it go)
    });
    turntable_->restart();
    shownCar_.clear();
    // The drivers' pictures and names.
    const game::career::CareerState& s = career_->state();
    for (int k = 1; k <= 3; ++k) {
        const std::string n = std::to_string(k);
        const bool on = k <= meeting_->driversPerCrew();
        for (const char* id : {"CREWMATE", "BORDER", "CREWBG", "DRIVER", "CAR", "SELECTION"})
            w.screen().setVisible(id + n, on);
        if (!on) continue;
        const std::vector<int>& drivers = meeting_->drivers();
        const int slot = size_t(k - 1) < drivers.size() ? drivers[size_t(k - 1)] : 0;
        const int mate = s.player.mates[size_t(std::clamp(slot, 0, 3))];
        char texture[32];
        std::snprintf(texture, sizeof texture, "ui_crewmember_%02d", mate);
        w.screen().setTexture("CREWMATE" + n, texture);
        w.screen().setText("DRIVER" + n, career_->data().mates[size_t(mate)].shortName);
        w.screen().setText("CAR" + n, "");
    }
    w.screen().setText("BACK_TEXT", line(s.player.mateCount == 1 ? 1724 : 1953));
    // The list is this meeting's: it starts on its first car (a port choice;
    // the row left on before could be the greyed OK).
    if (frontend::Menu* menu = w.menus().find("CARMENU")) menu->select(0);
    showCars(w);
}

void CareerEventScreens::showCars(play::FrontEndWindow& w) {
    // One row per car that may race ("(D)" needing a repair, "(P)" a
    // prototype), then OK, enabled once every driver has a car.
    const game::career::CareerState& s = career_->state();
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    for (int g : meeting_->eligibleCars()) {
        const game::career::CarRecord& car = s.garage[size_t(g)];
        const game::career::CareerCar& info =
            career_->data().cars[size_t(game::career::recordCar(car, career_->data()))];
        std::string caption = info.def ? info.def->displayName : info.id;
        if (meeting_->needsRepair(g)) caption += " (D)";
        if (game::career::prototypeParts(car.parts, career_->data()) > 3) caption += " (P)";
        if (std::find(chosen_.begin(), chosen_.end(), g) != chosen_.end()) caption = "* " + caption;
        frontend::MenuItem item;
        item.caption = caption;
        item.value = float(g);
        item.action = "car";
        captions.push_back(caption);
        items.push_back(item);
    }
    frontend::MenuItem ok;
    ok.caption = line(kOkItem);
    ok.value = float(kOkValue);
    ok.action = "ok";
    ok.enabled = int(chosen_.size()) == meeting_->driversPerCrew();
    captions.push_back(ok.caption);
    items.push_back(ok);
    w.screen().setMenuItems("CARMENU", captions);
    if (frontend::Menu* menu = w.menus().find("CARMENU")) {
        const int at = menu->selected();
        menu->setItems(items);
        menu->select(int(chosen_.size()) == meeting_->driversPerCrew() ? int(items.size()) - 1 : at);
    }
    for (size_t k = 0; k < 3; ++k) {
        const std::string n = std::to_string(k + 1);
        std::string name;
        if (k < chosen_.size()) {
            const auto& car = s.garage[size_t(chosen_[k])];
            const auto& info = career_->data().cars[size_t(game::career::recordCar(car, career_->data()))];
            name = info.def ? info.def->displayName : info.id;
        }
        w.screen().setText("CAR" + n, name);
    }
}

CareerEventScreens::Choice CareerEventScreens::stepCars(play::FrontEndWindow& w, frontend::UiCode code,
                                                        frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!meeting_) return Choice::None;
    const game::career::CareerState& s = career_->state();
    const frontend::Menu* menu = w.menus().find("CARMENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    // The highlighted car on the turntable, its power and drive.
    if (item && item->action == "car") {
        const int g = int(item->value);
        const game::career::CarRecord& car = s.garage[size_t(g)];
        const int index = game::career::recordCar(car, career_->data());
        const std::string id = career_->data().cars[size_t(index)].id;
        const std::string key = id + "/" + std::to_string(g);
        if (turntable_ && key != shownCar_) {
            shownCar_ = key;
            turntable_->show(id, game::career::recordLook(car, career_->data()));
        }
        w.screen().setText("BHP", std::to_string(int(car.bhp)));
        w.screen().setText("DRIVE", line(1830 + career_->data().cars[size_t(index)].drive));
    }
    if (code == C::Back) return Choice::Back;
    // CAR SPEC: the highlighted car, once the turntable shows it (CLICK
    // alone on the GO row).
    if (code == C::Select2 && item && turntable_ && !turntable_->loading()) {
        sounds.play("CLICK");
        if (item->action != "car") return Choice::None;
        specCar_ = int(item->value);
        return Choice::Spec;
    }
    if (code != C::Select || !item) return Choice::None;
    if (item->action == "ok") {
        if (!item->enabled) return Choice::NoGo;
        return meeting_->chooseCars(chosen_) ? Choice::Go : Choice::NoGo;
    }
    const int g = int(item->value);
    sounds.play("CLICK");
    const auto it = std::find(chosen_.begin(), chosen_.end(), g);
    if (it != chosen_.end()) {
        chosen_.erase(it);
    } else if (meeting_->needsRepair(g)) {
        // A damaged car must be repaired before it races.
        repairing_ = g;
        return meeting_->repairCostOf(g) > float(s.player.money) ? Choice::NoCash : Choice::Repair;
    } else if (int(chosen_.size()) < meeting_->driversPerCrew()) {
        chosen_.push_back(g);
    }
    showCars(w);
    return Choice::None;
}

int CareerEventScreens::repairCost() const {
    return meeting_ && repairing_ >= 0 ? int(meeting_->repairCostOf(repairing_)) : 0;
}

void CareerEventScreens::repair(play::FrontEndWindow& w) {
    if (meeting_ && repairing_ >= 0) meeting_->repair(repairing_);
    repairing_ = -1;
    showCars(w);
}

void CareerEventScreens::stepViews(play::FrontEndWindow& w, float seconds) {
    if (!turntable_) return;
    turntable_->step(seconds);
    w.screen().setAlpha("FADEBOX", 1.0f - turntable_->visibility());
}

// --- The race ------------------------------------------------------------------------

void CareerEventScreens::buildRace() {
    if (!meeting_) return;
    settings_ = meeting_->startRace();  // (between a championship's races too: the bets on the next)
    if (!championship_) {
        routes_ = assets::readNumberedList("record-routes.toml");
        championshipPoints_.clear();
        championshipPlaces_.clear();
        contacts_.fill(0);
        if (game::career::isChampionship(*career_, meeting_->event()) && meeting_->grid().size() > 1) {
            championship_ = std::make_unique<game::Championship>(
                game::career::careerChampionship(*career_, meeting_->event(), routes_));
            if (championship_->over()) championship_.reset();  // (no route known)
        }
    }
    race_ =
        std::make_unique<game::career::CareerRace>(game::career::careerRace(*career_, *meeting_, settings_, routes_));
    gridIndex_ = race_->gridIndex;
    if (championship_) championship_->set(race_->spec);
    core::logInfo("career race: " + std::string(race_->spec.elimination ? "elimination, " : "") + race_->spec.type +
                  " " + race_->spec.location + ", " + std::to_string(race_->entries.size()) + " cars" +
                  (championship_ ? ", a championship's race " + std::to_string(championship_->race() + 1) + " of " +
                                       std::to_string(championship_->races())
                                 : std::string()));
    // (A championship is judged by its points at the end: no race of it alone
    // shows respect.)
    respect_.reset();
    if (!championship_ && game::career::RaceRespect::runs(*meeting_))
        respect_ =
            std::make_shared<game::career::RaceRespect>(*career_, *meeting_, strings_, career_->playerCrew().name);
}

bool CareerEventScreens::championshipEnded(game::career::RaceOutcome& outcome) {
    // A championship's race left: false when the next one is to come; else
    // `outcome` is the event's, by the points.
    const std::vector<int> places = std::exchange(championshipPlaces_, {});
    if (!places.empty()) championship_->add(places);
    for (size_t c = 0; c < contacts_.size(); ++c) outcome.contactDamage[c] = contacts_[c] += outcome.contactDamage[c];
    const auto& grid = meeting_->grid();
    // The crews as they came in this race.
    std::vector<size_t> came(std::min(places.size(), race_ ? race_->gridIndex.size() : size_t(0)));
    std::iota(came.begin(), came.end(), size_t(0));
    std::stable_sort(came.begin(), came.end(), [&](size_t a, size_t b) { return places[a] < places[b]; });
    for (const size_t i : came) outcome.raceOrder.push_back(grid[size_t(race_->gridIndex[i])].crew);
    outcome.abandoned = places.empty();
    if (!places.empty() && !championship_->over()) {
        // The player's car goes on as the race left it: its knocks, its wear
        // and what is left of its nitrous.
        auto& garage = career_->state().garage;
        for (size_t j = 0; j < outcome.drivers.size(); ++j) {
            if (grid[j].crew != 0 || grid[j].car < 0 || size_t(grid[j].car) >= garage.size()) continue;
            game::career::CarRecord& car = garage[size_t(grid[j].car)];
            const game::career::DriverFinish& f = outcome.drivers[j];
            game::career::addRaceDamage(car, f.damage);
            game::career::keepRaceWear(car, f.tyreWear, f.brakeWear, f.nitroTank);
        }
        career_->garageChanged();
        // The bets on it, by this race alone.
        const auto& stakes = meeting_->stakes();
        const bool staked = std::any_of(stakes.begin(), stakes.end(), [](int v) { return v > 0; });
        const int paid = game::career::settleRaceBets(*career_, *meeting_, outcome.raceOrder);
        if (staked) stakeNote_ = line(paid > 0 ? 425 : 426) + (paid > 0 ? ": " + careerMoney(paid) : std::string());
        meeting_->clearBets();
        return false;
    }
    // The order over the line is the standings'; abandoned, the player's crew
    // comes last (before any race is over the race stands as it was left).
    outcome.gap = 0;
    const std::vector<int> order = championship_->standings();
    for (size_t i = 0; i < order.size() && size_t(order[i]) < gridIndex_.size(); ++i) {
        const size_t j = size_t(gridIndex_[size_t(order[i])]);
        outcome.drivers[j].finished = !places.empty() || grid[j].crew != 0 || !meeting_->playerDrives();
        outcome.drivers[j].time = float(i + 1);
        outcome.drivers[j].out = false;
        championshipPoints_[grid[j].crew] = championship_->points(size_t(order[i]));
    }
    championship_.reset();
    return true;
}

int CareerEventScreens::spectated() const {
    if (!meeting_ || !race_) return 0;
    const auto& grid = meeting_->grid();
    for (size_t i = 0; i < race_->gridIndex.size(); ++i) {
        const int slot = race_->gridIndex[i];
        if (slot >= 0 && size_t(slot) < grid.size() && meeting_->stakes()[size_t(grid[size_t(slot)].crew)] > 0)
            return int(i);
    }
    for (size_t i = 0; i < race_->gridIndex.size(); ++i) {
        if (race_->gridIndex[i] == 0) return int(i);
    }
    return 0;
}

std::string CareerEventScreens::nextRaceText() const {
    return betweenRaces() ? std::to_string(championship_->race() + 1) + "/" + std::to_string(championship_->races())
                          : std::string();
}

bool CareerEventScreens::giveUpChampionship() {
    if (!betweenRaces() || !meeting_ || meeting_->watching()) return false;
    game::career::RaceOutcome outcome;
    outcome.drivers.resize(meeting_->grid().size());
    championshipPlaces_.clear();
    championshipEnded(outcome);
    result_ = std::make_unique<game::career::RaceResult>(*career_, *meeting_, outcome);
    return true;
}

void CareerEventScreens::raceEnded(const std::vector<game::career::DriverFinish>& finishes,
                                   const std::array<int, 9>& contacts, float showOffScore, bool challengePassed,
                                   const std::vector<game::RaceSession::Standing>& beforeFinish,
                                   float beforeFinishTime) {
    if (!meeting_ || !race_) return;
    game::career::RaceOutcome outcome;
    // The race's cars are the grid's, in its order.
    outcome.drivers.resize(meeting_->grid().size());
    for (size_t i = 0; i < finishes.size() && i < race_->gridIndex.size(); ++i)
        outcome.drivers[size_t(race_->gridIndex[i])] = finishes[i];
    for (size_t c = 0; c < contacts.size(); ++c) outcome.contactDamage[c] = float(contacts[c]);
    outcome.showOffScore = showOffScore;
    outcome.challengePassed = challengePassed;
    outcome.gap = game::career::RaceRespect::gapBeforeFinish(*career_, *meeting_, beforeFinish, beforeFinishTime);
    if (championship_ && !championshipEnded(outcome)) {
        race_.reset();  // (the grid's START RACE makes the next)
        return;
    }
    // Open: the route's record time the drivers who did not finish are timed
    // from; the port uses none (180 s).
    result_ = std::make_unique<game::career::RaceResult>(*career_, *meeting_, outcome);
    core::logInfo("career race: place " + std::to_string(result_->playerPlace() + 1) + ", respect gap " +
                  std::to_string(outcome.gap) + " m");
    for (size_t i = 0; i < outcome.drivers.size(); ++i) {
        if (meeting_->grid()[i].crew != 0) continue;
        const game::career::DriverFinish& f = outcome.drivers[i];
        core::logInfo("  crew car " + std::to_string(meeting_->grid()[i].car) + " left with wear: tyres " +
                      std::to_string(f.tyreWear) + ", brakes " + std::to_string(f.brakeWear) + ", nitro " +
                      std::to_string(f.nitroTank));
    }
    race_.reset();
    respect_.reset();
}

void CareerEventScreens::openResults(play::FrontEndWindow& w) {
    // docs/formats/career.md, "After the race": the first three places.
    if (!result_) return;
    scene::UiScreen& s = w.screen();
    const game::career::CareerState& st = career_->state();
    cashShown_ = float(st.player.money);
    const int won = meeting_->event().crewChallenge ? result_->payChallenge() : result_->payOut();
    winnings_ = float(won);
    countStep_ = 0.05f * winnings_;
    countDelay_ = 3.0f;
    const auto& places = result_->places();
    {
        std::string note = "career results:";
        for (const auto& p : places)
            note += " crew " + std::to_string(p.crew) + " " + game::formatRaceTime(p.time) + ";";
        core::logInfo(note + " " + std::to_string(meeting_->event().race.crewCount) + " crews");
    }
    const int rows = std::min<int>(int(places.size()), std::min<int>(3, meeting_->event().race.crewCount));
    for (int i = 0; i < 3; ++i) {
        const std::string n = std::to_string(i + 1);
        const bool on = i < rows;
        for (const char* id : {"CREW", "TIMETITLE", "DRIVERS", "WINNINGS", "POS", "TIME", "BET"})
            s.setVisible(id + n, on);
        s.setVisible("BOX0" + n, on);
        for (int m = 1; m <= 3; ++m) s.setText("DRIVER" + n + std::to_string(m), "");
        if (!on) continue;
        const auto& place = places[size_t(i)];
        s.setText("POS" + n, std::to_string(i + 1) + line(i == 0 ? 37 : i == 1 ? 38 : 39));
        s.setTexture("CREW" + n, career_->crewLogo(place.crew));
        const auto points = championshipPoints_.find(place.crew);
        if (points != championshipPoints_.end()) s.setVisible("TIMETITLE" + n, false);  // (points, no time)
        s.setText("TIME" + n, points != championshipPoints_.end()
                                  ? std::to_string(points->second) + " " + assets::portText("championship.points")
                              : i == 0    ? game::formatRaceTime(place.time)
                              : place.out ? assets::portText("elimination.out")
                                          : "+" + game::formatRaceTime(place.time - places.front().time));
        int m = 1;
        for (const auto& g : meeting_->grid()) {
            if (g.crew != place.crew || m > 3) continue;
            s.setText("DRIVER" + n + std::to_string(m++), g.name);
        }
        const int prize = game::career::prizeOf(*career_, meeting_->event(), i);
        s.setText("BET" + n, careerMoney(prize));  // the place's prize, whoever came there
    }
    s.setText("DATE", careerDate(st.clock.today, strings_));
    s.setText("CASH", careerMoney(int(cashShown_)));
    s.setText("TOTALWINNINGS", line(171) + " " + careerMoney(int(winnings_)));
    // VIEW WINNING CAR, when the race has a winner. With the "Win all
    // races" cheat the game no longer points it at the winner: it shows the
    // car last shown that way, if any (not kept here: hidden).
    game::career::CarRecord winner;
    const bool hasWinner = winningCar(winner);
    s.setVisible("SEL2_BUT", hasWinner);
    s.setVisible("SEL2_TEXT", hasWinner);
}

bool CareerEventScreens::winningCar(game::career::CarRecord& out) const {
    if (!result_ || !meeting_ || winAll_) return false;
    const int j = result_->winnerDriver();
    if (j < 0 || size_t(j) >= meeting_->grid().size()) return false;
    const auto& g = meeting_->grid()[size_t(j)];
    out = career_->crewCarDressed(g.crew, g.car);
    return true;
}

void CareerEventScreens::stepResults(play::FrontEndWindow& w, float seconds, frontend::UiSounds& sounds) {
    // The winnings counted into the cash after 3 s, 5 % a step.
    if (winnings_ <= 0) return;
    if (countDelay_ > 0) {
        countDelay_ -= seconds;
        return;
    }
    const float step = std::min(countStep_, winnings_);
    winnings_ -= step;
    cashShown_ += step;
    sounds.play("SWOOSH");
    w.screen().setText("CASH", careerMoney(int(cashShown_)));
    w.screen().setText("TOTALWINNINGS", line(171) + " " + careerMoney(int(winnings_)));
}

bool CareerEventScreens::closeResults() {
    if (!result_) return false;
    result_->close();
    result_.reset();
    return !career_->respectNotes().empty();
}

void CareerEventScreens::releaseViews() {
    turntable_.reset();
    map_.reset();
}

} // namespace engstrom
