#include "lan_screens.h"

#include "core/log.h"
#include "core/text.h"
#include "play/lan_car.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

namespace engstrom {

namespace {

// english.txt lines.
constexpr size_t kNewGame = 1647, kPleaseWait = 1551, kPointToPoint = 150, kReversed = 127;

constexpr int kMostPlayers = 6;
constexpr size_t kMostNameChars = 16, kMostGameChars = 31;
constexpr int kSlots = 6;

std::u16string wide(const std::string& s) {
    std::u16string out;
    for (unsigned char c : s) out += char16_t(c < 0x80 ? c : '?');
    return out;
}

std::string narrow(const std::u16string& s) {
    std::string out;
    for (char16_t c : s) out += c < 0x80 ? char(c) : '?';
    return out;
}

std::string slot(const char* name, int k) {
    char id[32];
    std::snprintf(id, sizeof id, name, k);
    return id;
}

// A car block's identity for the car views: what its dress is made from.
std::string carKey(const net::lan::CarBlock& b) {
    std::string key = b.carId;
    char colours[80];
    std::snprintf(colours, sizeof colours, "/%08x/%08x/%08x/%08x/%08x/", b.paintBase, b.paintMetallic, b.paintPearl,
                  b.neon, b.rim);
    key += colours;
    key.append(reinterpret_cast<const char*>(b.visual.data()), b.visual.size());
    key.append(reinterpret_cast<const char*>(b.performance.data()), b.performance.size());
    return key;
}

bool pointToPoint(const std::string& route) {
    return game::routeKind(route) == game::RouteKind::PointToPoint;
}

// The setup page each stage of 2..7 is (the host fills a page and sets its
// stage; 3, the time limit, is no page of a LAN race).
std::optional<game::CustomPage> pageOf(int stage) {
    switch (stage) {
        case 2:
            return game::CustomPage::District;
        case 4:
            return game::CustomPage::Route;
        case 5:
            return game::CustomPage::Laps;
        case 6:
            return game::CustomPage::TimeOfDay;
        case 7:
            return game::CustomPage::Weather;
        default:
            return std::nullopt;
    }
}

int stageOf(game::CustomPage page) {
    switch (page) {
        case game::CustomPage::District:
            return 2;
        case game::CustomPage::Route:
            return 4;
        case game::CustomPage::Laps:
            return 5;
        case game::CustomPage::TimeOfDay:
            return 6;
        case game::CustomPage::Weather:
            return 7;
        default:
            return -1;
    }
}

} // namespace

LanScreens::LanScreens(gfx::Device& device, const std::vector<std::string>& strings, const std::string& installDir,
                       bool widescreen, CustomScreens& custom)
    : device_(device), strings_(strings), installDir_(installDir), custom_(custom), widescreen_(widescreen) {}

LanScreens::~LanScreens() = default;

const game::PartsData& LanScreens::parts() {
    if (!parts_) parts_ = std::make_unique<game::PartsData>(game::loadPartsData(installDir_));
    return *parts_;
}

std::string LanScreens::line(size_t n) const {
    return n < strings_.size() ? strings_[n] : std::string();
}

bool LanScreens::leftLost() const {
    return game_ && game_->session().leftLost();
}

void LanScreens::close() {
    if (closing_) closing_();
    if (game_) game_->session().leave();
    game_.reset();
    joining_ = false;
    custom_.setShared(false);
}

// --- The game list ------------------------------------------------------------------

bool LanScreens::startNetwork() {
    if (!game_) {
        std::string error;
        game_ = LanGame::open(ports_, &error);
        if (!game_) {
            core::logError("lan: the network could not be started: " + error);
            return false;
        }
    }
    custom_.setShared(true);
    return true;
}

bool LanScreens::openSearch(play::FrontEndWindow& w) {
    online_ = false;
    if (!startNetwork()) return false;
    if (game_->session().inSession()) game_->session().leave();
    game_->transport().startSearch();
    refresh_ = 0;
    joining_ = false;
    fillGames(w);
    return true;
}

void LanScreens::fillGames(play::FrontEndWindow& w) {
    frontend::Menu* menu = w.menus().find("GAMELIST");
    if (!menu || !game_) return;
    // The highlight stays on its game (by its address) as the list is built again.
    std::optional<net::Address> kept;
    const std::vector<net::lan::FoundGame>& games = game_->transport().games();
    if (const frontend::MenuItem* item = menu->selectedItem(); item && item->value >= 0) {
        if (size_t(item->value) < shown_.size()) kept = shown_[size_t(item->value)];
    }
    shown_.clear();
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    int select = 0;
    const auto add = [&](const std::string& caption, float value) {
        captions.push_back(caption);
        frontend::MenuItem item;
        item.caption = caption;
        item.action = "game";
        item.value = value;
        items.push_back(item);
    };
    add(line(kNewGame), -1);
    for (const net::lan::FoundGame& g : games) {
        if (kept && g.joinAt == *kept) select = int(items.size());
        add(narrow(g.name) + " (" + std::to_string(g.players) + "/" + std::to_string(g.most) + ")",
            float(shown_.size()));
        shown_.push_back(g.joinAt);
    }
    w.screen().setMenuItems("GAMELIST", captions);
    menu->setItems(items);
    menu->select(select);
}

LanScreens::Ask LanScreens::stepSearch(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds,
                                       const std::string& profileName, float seconds) {
    if (!game_ || joining_) return {};
    refresh_ += seconds;
    if (refresh_ > 1.0f) {
        refresh_ = 0;
        fillGames(w);
    }
    if (code == frontend::UiCode::Back) {
        sounds.play("CLICK");
        close();
        return {"back", "", false, ""};
    }
    if (code != frontend::UiCode::Select) return {};
    const frontend::Menu* menu = w.menus().find("GAMELIST");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item) return {};
    net::lan::LanSession& session = game_->session();
    if (session.inSession()) session.leave();
    const std::string name = profileName.empty() ? std::string("PLAYER") : profileName;
    const net::lan::LocalPlayer me{name.substr(0, kMostNameChars), {}};
    sounds.play("CLICK");
    if (item->value < 0) {
        session.host(wide(name.substr(0, kMostGameChars)), {me}, kMostPlayers);
        return {"host", "", false, ""};
    }
    // The game by its address (the list may have changed since it was built).
    const size_t shown = size_t(item->value);
    for (const net::lan::FoundGame& g : game_->transport().games()) {
        if (shown < shown_.size() && g.joinAt == shown_[shown]) {
            session.join(g, {me});
            joining_ = true;
            return {"", "lan_joining", false, ""};
        }
    }
    return {};
}

// --- The lobby ----------------------------------------------------------------------

void LanScreens::openLobby(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    s.setVisible("CLIENTTEXT", false);
    if (!hosting()) {
        s.setVisible("SELECTA", false);
        s.setVisible("SEL_TEXT", false);
    }
    // No friends, players or ratings off line.
    for (const char* id : {"FRIENDS_BUT", "FRIENDS_TEXT", "PLAYERS_BUT", "PLAYERS_TEXT"}) s.setVisible(id, false);
    for (int k = 1; k <= kSlots; ++k) {
        s.setVisible(slot("RATING%d", k), false);
        s.setVisible(slot("RATING_LABEL%d", k), false);
    }
    fillSlots(w);
}

void LanScreens::fillSlots(play::FrontEndWindow& w) {
    if (!game_) return;
    const net::lan::LanSession& session = game_->session();
    if (session.stage() > net::lan::stage::kLobby) return;
    const std::vector<net::lan::SessionPlayer>& players = session.players();
    // By lobby points, most first (equal points keep their order).
    std::vector<size_t> sorted(players.size());
    for (size_t i = 0; i < sorted.size(); ++i) sorted[i] = i;
    std::stable_sort(sorted.begin(), sorted.end(),
                     [&](size_t a, size_t b) { return players[a].values.points > players[b].values.points; });
    scene::UiScreen& s = w.screen();
    for (int k = 1; k <= kSlots; ++k) {
        const size_t at = size_t(k - 1);
        const net::lan::SessionPlayer* p = at < sorted.size() ? &players[sorted[at]] : nullptr;
        s.setText(slot("SLOT%dNAME", k), p ? p->name : std::string());
        s.setText(slot("POINTS%d", k), p ? std::to_string(p->values.points) : std::string());
        s.setText(slot("RACES%d", k), p ? std::to_string(p->values.races) : std::string());
        s.setVisible(slot("VOICE%d", k), false);
        // A machine's second player: the CPU icon. The host machine's first
        // player: the player icon, by the game's test (the unsorted list's
        // player at the slot's place is a first player: docs/formats/front-end.md).
        s.setVisible(slot("CPU%d", k), p && p->index > 0);
        const bool hostMachine =
            p && ((p->mine() && session.hosting()) || (!p->mine() && p->machine == net::lan::LanTransport::kHost));
        s.setVisible(slot("PLAYERICON%d", k), hostMachine && at < players.size() && players[at].index == 0);
    }
}

LanScreens::Ask LanScreens::stepLobby(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    fillSlots(w);
    if (code != frontend::UiCode::Select || !hosting() || game_->session().stage() != net::lan::stage::kLobby)
        return {};
    // The host's SELECT: the car group, on every machine (no fewest players).
    sounds.play("CLICK");
    game_->session().setStage(net::lan::stage::kCarGroup);
    return {"select", "", false, ""};
}

// --- The group and the setup, shared ------------------------------------------------

void LanScreens::openGroups(play::FrontEndWindow& w) {
    sentGroup_ = -1;
    if (!inSession() || hosting()) return;
    w.screen().setText("TITLE", line(kPleaseWait));
    w.screen().setVisible("SEL_TEXT", false);
    w.screen().setVisible("SELECTA", false);
}

void LanScreens::stepGroups(play::FrontEndWindow& w) {
    if (!inSession()) return;
    net::lan::LanSession& session = game_->session();
    if (!hosting()) {
        custom_.followGroup(w, session.setUp().carGroup);
        return;
    }
    // The host's highlighted group, sent as it changes.
    if (custom_.choices().group != sentGroup_) {
        sentGroup_ = custom_.choices().group;
        session.setCarGroup(sentGroup_);
    }
}

void LanScreens::openSetup(play::FrontEndWindow& w) {
    sentStage_ = sentLaps_ = sentTime_ = sentWeather_ = -1;
    sentDistrict_.clear();
    sentRoute_.clear();
    if (!inSession()) return;
    if (!hosting()) {
        w.screen().setText("INSTRUCTION", line(kPleaseWait));
        for (const char* id : {"HELP", "SEL_TEXT", "SELECTA"}) w.screen().setVisible(id, false);
        return;
    }
    // The host's start: 3 laps, a 3-minute limit, a time of day of the
    // first three at random (never night), dry.
    static std::minstd_rand random{std::random_device{}()};
    const int timeOfDay = 1 + int(random() % 3);
    custom_.setConditions(timeOfDay, false);
    net::lan::LanSession& session = game_->session();
    session.setLaps(sentLaps_ = 3);
    session.setTimeLimit(3);
    session.setTimeOfDay(sentTime_ = timeOfDay);
    session.setWeather(sentWeather_ = 1);
}

void LanScreens::stepSetup(play::FrontEndWindow& w) {
    if (!inSession()) return;
    net::lan::LanSession& session = game_->session();
    const net::lan::RaceSettings& set = session.setUp();
    if (!hosting()) {
        const std::optional<game::CustomPage> page = pageOf(session.stage());
        custom_.followSetup(w, page.value_or(custom_.page()), set.district, set.route, set.laps, set.timeOfDay,
                            set.weather == 2);
        return;
    }
    // The host: the page's stage as it fills, each value as it changes.
    const int stage = stageOf(custom_.page());
    if (stage > 0 && stage != sentStage_) session.setStage(sentStage_ = stage);
    const game::CustomChoices& c = custom_.choices();
    if (!c.district.empty() && c.district != sentDistrict_) session.setDistrict(sentDistrict_ = c.district);
    if (!c.route.empty() && c.route != sentRoute_) session.setRoute(sentRoute_ = c.route);
    if (c.laps != sentLaps_) session.setLaps(sentLaps_ = c.laps);
    if (c.timeOfDay != sentTime_) session.setTimeOfDay(sentTime_ = c.timeOfDay);
    if ((c.wet ? 2 : 1) != sentWeather_) session.setWeather(sentWeather_ = c.wet ? 2 : 1);
}

void LanScreens::setupDone() {
    if (hosting()) game_->session().setStage(net::lan::stage::kCarChoice);
}

// --- The car choice -----------------------------------------------------------------

void LanScreens::openCarChoice(play::FrontEndWindow& w) {
    if (!inSession()) return;
    net::lan::LanSession& session = game_->session();
    scene::UiScreen& s = w.screen();
    for (int k = 1; k <= kSlots; ++k) {
        s.setVisible(slot("READY%d", k), false);
        s.setVisible(slot("NOTREADY%d", k), true);
        s.setText(slot("NAME%d", k), "");
        s.setVisible(slot("VOICE%d", k), false);
        s.setVisible(slot("PS2_CAR%d", k), false);
        // Its car turning: in at 3/4 of a turn, 0.4 rad a second, seen from
        // 180 cm up and 5 m back with the lens at zoom 1 (the style's angles
        // negated); no reflection or disc, a neon's glow.
        CarView& view = views_[size_t(k - 1)];
        if (!view.turntable) {
            play::TurntableView::Style style;
            style.startYaw = -2.356f;
            style.spin = -0.4f;
            style.eye = {0, 180, -500};
            style.zoom = 1.0f;
            style.mirror = false;
            style.disc = false;
            view.turntable = std::make_unique<play::TurntableView>(device_, installDir_, widescreen_, style);
        }
        view.turntable->restart();
        view.shown.clear();
        s.setView(slot("CAR3D%d", k), [this, k](gfx::Device& d, const scene::UiScreen::ViewRect& r) {
            const CarView& v = views_[size_t(k - 1)];
            if (v.turntable && !v.shown.empty()) v.turntable->draw(d, r);
        });
    }
    const net::lan::RaceSettings& set = session.setUp();
    s.setText("LOCATION", custom_.districtCaption(set.district));
    // ROUTE: POINT-TO-POINT, else the route's number (the first of 1..4 in
    // its name); " Reversed" after either.
    const bool p2p = pointToPoint(set.route);
    std::string route = p2p ? line(kPointToPoint) : std::string();
    if (!p2p) {
        const size_t at = set.route.find_first_of("1234");
        if (at != std::string::npos) route = set.route.substr(at, 1);
    }
    if (game::routeReversed(set.route)) route += " " + line(kReversed);
    s.setText("ROUTE", route);
    // A point-to-point is one lap: the host says so.
    if (p2p && hosting()) session.setLaps(1);
    s.setText("LAPS", p2p ? std::string("-") : std::to_string(set.laps));
    // This machine's car: the group's car the car screen last showed.
    const auto [entry, look] = custom_.sharedCar();
    if (!entry.car.empty()) session.chooseCar(0, play::carBlockOf(play::carRecordOf(entry, look)));
    showCars(w);
}

void LanScreens::showCars(play::FrontEndWindow& w) {
    const net::lan::LanSession& session = game_->session();
    const std::vector<net::lan::SessionPlayer>& players = session.players();
    scene::UiScreen& s = w.screen();
    for (int k = 1; k <= kSlots; ++k) {
        const net::lan::SessionPlayer* p = size_t(k - 1) < players.size() ? &players[size_t(k - 1)] : nullptr;
        s.setText(slot("NAME%d", k), p ? p->name : std::string());
        s.setVisible(slot("READY%d", k), p && p->values.ready);
        s.setVisible(slot("NOTREADY%d", k), p && !p->values.ready);
        s.setText(slot("CARNAME%d", k), p && !p->car.carId.empty() ? custom_.carCaption(p->car.carId) : std::string());
        // The car, as the race will dress it, when its block changes.
        CarView& view = views_[size_t(k - 1)];
        const std::string key = p && !p->car.carId.empty() ? carKey(p->car) : std::string();
        if (key != view.shown) {
            view.shown = key;
            if (!key.empty() && view.turntable) {
                view.turntable->show(p->car.carId, play::lanCar(p->car, p->name, parts().catalogue).look);
            }
        }
    }
    // CHANGE CAR while this machine's player is not ready.
    const net::lan::SessionPlayer* me = session.player(net::lan::LanTransport::kThisMachine, 0);
    const bool ready = me && me->values.ready;
    for (const char* id : {"CARSEL_AUTOMOD", "CARSEL_AUTOMOD_TEXT"}) s.setVisible(id, !ready);
    // The launch count: shown under 15 s, "1" in its last second.
    std::string count;
    if (session.countdownRunning()) {
        const float left = session.countdownLeft();
        if (left < 1.0f)
            count = "1";
        else if (left < 15.0f)
            count = std::to_string(int(left) + 1);
    }
    s.setText("COUNTDOWN", count);
}

LanScreens::Ask LanScreens::stepCarChoice(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    if (!inSession()) return {};
    net::lan::LanSession& session = game_->session();
    const net::lan::SessionPlayer* me = session.player(net::lan::LanTransport::kThisMachine, 0);
    const bool ready = me && me->values.ready;
    if (code == frontend::UiCode::Select) {
        sounds.play("CLICK");
        session.setReady(0, !ready);
    } else if (code == frontend::UiCode::Select2 && !ready) {
        sounds.play("SELECT");
        custom_.keepCar();
        return {"change", "", false, ""};
    }
    showCars(w);
    return {};
}

void LanScreens::stepViews(play::FrontEndWindow& w, float seconds) {
    for (int k = 1; k <= kSlots; ++k) {
        CarView& view = views_[size_t(k - 1)];
        if (!view.turntable || view.shown.empty()) {
            w.screen().setAlpha(slot("CARFADE%d", k), 1.0f);
            continue;
        }
        view.turntable->step(seconds);
        w.screen().setAlpha(slot("CARFADE%d", k), 1.0f - view.turntable->visibility());
    }
}

void LanScreens::releaseViews() {
    for (CarView& view : views_) {
        view.turntable.reset();
        view.shown.clear();
    }
}

void LanScreens::setWidescreen(bool on) {
    widescreen_ = on;
    for (CarView& view : views_) {
        if (view.turntable) view.turntable->setWidescreen(on);
    }
}

// --- The session --------------------------------------------------------------------

std::string LanScreens::stageWindow() const {
    if (!inSession()) return {};
    const int stage = game_->session().stage();
    if (stage == net::lan::stage::kLobby) return "link_lobby";
    if (stage == net::lan::stage::kCarGroup) return "instant_manu";
    if (stage <= net::lan::stage::kLastSetUp) return "instant_setup";
    if (stage == net::lan::stage::kCarChoice) return "link_selcar";
    return "custom_loader";
}

std::string LanScreens::askLeave() {
    if (!inSession()) return {};
    net::lan::LanSession& session = game_->session();
    // BACK at the car choice also takes the ready back (every driver of this
    // machine's: an online career team's).
    if (session.stage() == net::lan::stage::kCarChoice) {
        for (uint32_t k = 0; k < 3; ++k) {
            if (session.player(net::lan::LanTransport::kThisMachine, k)) session.setReady(k, false);
        }
    }
    if (!session.hosting()) return "lan_leave_client";
    return session.stage() == net::lan::stage::kLobby ? "lan_leave_lobby" : "lan_leave_host";
}

LanScreens::Ask LanScreens::leave() {
    if (!game_) return {};
    net::lan::LanSession& session = game_->session();
    // The host past the lobby takes everyone back to it.
    if (session.hosting() && session.stage() > net::lan::stage::kLobby) {
        session.setStage(net::lan::stage::kLobby);
        return {};
    }
    session.leave();
    if (!online_) game_->transport().startSearch();
    return {"", "", false, listWindow()};
}

LanScreens::Ask LanScreens::events(const std::vector<net::lan::SessionEvent>& events) {
    using K = net::lan::SessionEvent::Kind;
    Ask ask;
    for (const net::lan::SessionEvent& e : events) {
        switch (e.kind) {
            case K::Joined:
                if (joining_) {
                    joining_ = false;
                    ask = {"", "", true, "link_lobby"};
                }
                break;
            case K::Refused:
            case K::JoinTimedOut:
                joining_ = false;
                if (game_ && !online_) game_->transport().startSearch();
                ask = {"", e.kind == K::Refused ? "lan_full" : "lan_failed", true, ""};
                break;
            case K::Ended:
                if (game_ && !online_) game_->transport().startSearch();
                ask = {"", e.timedOut ? "lan_failed" : "lan_host_left", true, listWindow()};
                break;
            default:
                break;
        }
    }
    return ask;
}

// --- The race -----------------------------------------------------------------------

bool LanScreens::buildRace() {
    race_.reset();
    entries_.clear();
    looks_.clear();
    cars_.clear();
    if (!inSession()) return false;
    net::lan::LanSession& session = game_->session();
    // The racers in grid order.
    std::vector<const net::lan::SessionPlayer*> grid;
    for (const net::lan::SessionPlayer& p : session.players()) {
        if (!p.values.notRacing) grid.push_back(&p);
    }
    std::stable_sort(grid.begin(), grid.end(),
                     [](const auto* a, const auto* b) { return a->values.gridSlot < b->values.gridSlot; });
    if (grid.empty()) return false;
    const game::PartsData& data = parts();
    const net::lan::RaceSettings& set = session.setUp();
    game::RaceSpec spec;
    spec.custom = true;
    // An online career game's type is the host's (the car group's message);
    // a LAN game's always a race.
    const net::lan::CareerRaceType careerType =
        session.career().on ? net::lan::careerRaceType(set.carGroup) : net::lan::CareerRaceType::Circuit;
    const bool sprint = careerType == net::lan::CareerRaceType::Sprint;
    const bool showOff = careerType == net::lan::CareerRaceType::ShowOff;
    spec.type = sprint ? "Sprint" : showOff ? "ShowOff" : "Circuit";
    spec.location = set.route;
    spec.laps = sprint || showOff || pointToPoint(set.route) ? 1 : std::max(set.laps, 1);
    static const char* const kTimes[] = {"Morning", "Afternoon", "Evening", "Night"};
    // (A Show Off always by morning and dry, as the custom race's.)
    spec.time = kTimes[showOff ? 0 : std::clamp(set.timeOfDay, 1, 4) - 1];
    spec.weather = set.weather == 2 && !showOff ? "Wet" : "Dry";
    int opponent = 1;
    std::string log;
    for (const net::lan::SessionPlayer* p : grid) {
        play::LanCar car = play::lanCar(p->car, p->name, data.catalogue);
        car.entry.player = p->mine() && p->index == 0 && !session.watchOnly();
        car.entry.driver = car.entry.player ? 0 : opponent++;
        game::RaceSpecCar specCar;
        specCar.driver = car.entry.driver;
        specCar.car = car.entry.car;
        spec.cars.push_back(specCar);
        entries_.push_back(car.entry);
        looks_.push_back(car.look);
        cars_.emplace_back(p->machine, p->index);
        log += " " + p->name + ":" + car.entry.car;
    }
    // Points by place but a Show Off's; the leader's notices in a race only.
    session.setRules({!showOff, careerType == net::lan::CareerRaceType::Circuit});
    race_ = std::move(spec);
    core::logInfo("lan race: " + race_->location + ", " + std::to_string(race_->laps) + " laps, " + race_->time + ", " +
                  race_->weather + ";" + log);
    return true;
}

} // namespace engstrom
