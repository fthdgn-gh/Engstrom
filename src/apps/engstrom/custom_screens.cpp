#include "custom_screens.h"

#include "assets/car/car_tool_settings.h"
#include "assets/frontend/car_groups.h"
#include "assets/frontend/high_scores.h"
#include "assets/frontend/languages.h"
#include "assets/frontend/profile_save.h"
#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/sections.h"
#include "core/text.h"
#include "game/race/car_looks.h"
#include "game/race/car_value.h"
#include "game/race/fitted_parts.h"
#include "game/race/race_track.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace engstrom {

namespace {

// english.txt lines (docs/formats/game-modes.md, "Custom race").
constexpr size_t kDistricts = 576, kRoute = 126, kReversed = 127, kPointToPoint = 150, kLaps = 175, kLap = 1940,
                 kCars = 65, kTimes = 67, kWeathers = 71, kAllCars = 1910, kBhp = 484;
constexpr int kAllCarsGroup = 7;

using game::CustomPage;
using game::CustomType;

} // namespace

CustomScreens::CustomScreens(gfx::Device& device, const std::string& installDir,
                             const std::vector<std::string>& strings, bool widescreen,
                             const game::ArcadeProgress& progress, const assets::ArcadeRaces& races)
    : device_(device),
      installDir_(installDir),
      strings_(strings),
      widescreen_(widescreen),
      progress_(progress),
      races_(races),
      random_(std::random_device{}()),
      uiFiles_(installDir) {
    core::GameFiles files(installDir);
    files.mount("scripts.dat");
    try {
        if (auto text = files.read("arcadeunlock.txt")) {
            groups_ = assets::parseCarGroups(std::string(text->begin(), text->end()), "arcadeunlock.txt");
        }
        assets::addModCarGroups(groups_);
        if (auto defs = assets::loadCarDefs(files)) cars_ = std::move(*defs);
        // The game's saves lock only its own cars: any other (a mod's, a
        // modding tool's) is never locked.
        const std::vector<std::string> stock = assets::stockCarIds();
        for (const assets::CarDef& c : cars_.cars) unsaved_.insert(core::toLower(c.id));
        for (const std::string& id : stock) unsaved_.erase(core::toLower(id));
        assets::addToolCarGroups(groups_, cars_, stock);
        if (auto data = files.read("arcadecollection.txt")) collection_ = assets::parseCarCollection(*data);
        if (auto data = core::GameFiles::readConfig("custom-race.toml")) {
            const toml::table config = core::parseConfig({data->begin(), data->end()}, "custom-race.toml");
            if (const toml::node* list = config.get("districts")) districts_ = core::configList(*list);
            racedDistricts_ = districts_.size();
            if (const toml::node* list = config.get("free_roam_districts")) {
                for (const std::string& d : core::configList(*list)) districts_.push_back(d);
            }
        }
    } catch (const std::exception& e) {
        core::logWarning(std::string("custom race: ") + e.what());
    }
    seed_ = uint32_t(random_());
    uiFiles_.mount("ui.dat");
}

CustomScreens::~CustomScreens() = default;

std::string CustomScreens::line(size_t n) const {
    return n < strings_.size() ? strings_[n] : std::string();
}

const std::vector<std::string>& CustomScreens::groupCars() const {
    static const std::vector<std::string> none;
    return size_t(choices_.group) < groups_.size() ? groups_[size_t(choices_.group)] : none;
}

std::vector<std::string> CustomScreens::groupCarNames(int group) const {
    std::vector<std::string> names;
    if (group < 0 || size_t(group) >= groups_.size()) return names;
    for (const std::string& car : groups_[size_t(group)]) {
        const assets::CarDef* def = cars_.find(car);
        names.push_back(def ? def->displayName : car);
    }
    return names;
}

std::string CustomScreens::carName(const std::string& car) const {
    const assets::CarDef* def = cars_.find(car);
    return def ? def->displayName : car;
}

std::unique_ptr<game::ArcadeUnlocks> CustomScreens::makeUnlocks() const {
    if (shared_) return std::make_unique<game::ArcadeUnlocks>(game::ArcadeUnlocks::everything());
    if (!save_) return std::make_unique<game::ArcadeUnlocks>(progress_, races_);
    return std::make_unique<game::ArcadeUnlocks>(progress_, races_, *save_, assets::readNumberedList("car-table.toml"),
                                                 assets::readRouteList());
}

bool CustomScreens::carLocked(const std::string& car) const {
    // A mod's car past the game's places: the save has no lock for it.
    if (unsaved_.count(core::toLower(car))) return false;
    return !unlocks_ || !unlocks_->carUnlocked(car);
}

// --- The car group ------------------------------------------------------------------

void CustomScreens::openGroups(play::FrontEndWindow& w) {
    // What the arcade has unlocked so far; every car back to stock.
    unlocks_ = makeUnlocks();
    mods_.clear();
    frontend::Menu* menu = w.menus().find("MENU");
    if (menu && firstVisit_) {
        // The first visit opens on the first group with an unlocked car.
        firstVisit_ = false;
        for (size_t g = 0; g < groups_.size(); ++g) {
            const auto& cars = groups_[g];
            if (std::any_of(cars.begin(), cars.end(), [&](const std::string& c) { return !carLocked(c); })) {
                menu->select(int(g));
                break;
            }
        }
    }
    showGroup(w);
}

void CustomScreens::showGroup(play::FrontEndWindow& w) {
    const frontend::Menu* menu = w.menus().find("MENU");
    if (!menu) return;
    choices_.group = std::max(menu->selected(), 0);
    // CARS IN GROUP: the group's cars, the locked ones disabled; ALL CARS
    // one line of its own.
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    const auto add = [&](const std::string& caption, bool enabled) {
        captions.push_back(caption);
        frontend::MenuItem item;
        item.caption = caption;
        item.action = "none";
        item.enabled = enabled;
        items.push_back(item);
    };
    if (choices_.group == kAllCarsGroup) {
        add(line(kAllCars), true);
    } else {
        for (const std::string& car : groupCars()) {
            const assets::CarDef* def = cars_.find(car);
            add(def ? def->displayName : car, !carLocked(car));
        }
    }
    w.screen().setMenuItems("CARMENU", captions);
    // The list is centred on its middle row (the game selects it) and
    // drops its highlight animation, so that row looks like the others.
    if (frontend::Menu* list = w.menus().find("CARMENU")) {
        list->setItems(items);
        list->select(int(items.size() / 2));
        list->dropHighlight();
    }
}

CustomScreens::Choice CustomScreens::stepGroups(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds&) {
    const int before = choices_.group;
    showGroup(w);
    // The car list only shows: it keeps its middle row.
    if (before == choices_.group) {
        if (frontend::Menu* list = w.menus().find("CARMENU")) list->select(int(list->items().size() / 2));
    }
    if (code == frontend::UiCode::Back) return Choice::Back;
    return code == frontend::UiCode::Select ? Choice::Enter : Choice::None;
}

// --- The car ------------------------------------------------------------------------

void CustomScreens::openCar(play::FrontEndWindow& w) {
    if (!unlocks_) unlocks_ = makeUnlocks();
    colourIndex_ = 0;  // UP / DOWN start from the palette's first entry each visit
    const std::vector<std::string>& cars = groupCars();
    if (carSlot_ >= cars.size()) carSlot_ = 0;
    // A locked car gives way to the group's last unlocked one.
    if (!cars.empty() && carLocked(cars[carSlot_])) {
        for (size_t i = 0; i < cars.size(); ++i) {
            if (!carLocked(cars[i])) carSlot_ = i;
        }
    }
    // PROTOTYPE-MOD once every normal arcade race is done.
    prototypes_ = progress_.allNormalDone();
    scene::UiScreen& s = w.screen();
    for (const assets::UiElement& e : s.window().elements) {
        if (core::toUpper(e.id).find("PROT_") != std::string::npos) s.setVisible(e.id, prototypes_);
    }
    for (const char* id : {"MODDING_BOX", "MODDING_TEXT", "COUNTDOWN"}) s.setVisible(id, false);
    if (!turntable_) turntable_ = std::make_unique<play::TurntableView>(device_, installDir_, widescreen_);
    s.setView("FRAME_CAR3D", [this](gfx::Device& d, const scene::UiScreen::ViewRect& r) {
        if (turntable_) turntable_->draw(d, r);  // (releaseViews() may have let it go)
    });
    turntable_->restart();
    shownCar_.clear();
    showCar(w);
}

assets::CarLook CustomScreens::carLook() {
    // The player's car as the race will dress it: the same draws (seed_).
    game::CustomChoices::Car car;
    car.car = choices_.car;
    car.modLevel = choices_.modLevel;
    car.paint = choices_.paint;
    car.hasColour = choices_.hasColour;
    car.colour = choices_.colour;
    return lookOf(car, seed_);
}

assets::CarLook CustomScreens::lookOf(const game::CustomChoices::Car& car, uint32_t seed) {
    return dressed(car, seed).second;
}

std::pair<game::RaceEntry, assets::CarLook> CustomScreens::dressed(const game::CustomChoices::Car& car, uint32_t seed) {
    game::RaceSpec one;
    game::RaceSpecCar player;
    player.car = car.car;
    player.modLevel = car.modLevel;
    player.paint = car.paint;
    player.hasColour = car.hasColour;
    player.colour = car.colour;
    one.cars.push_back(player);
    one.decal = one.wheel = -1;  // the car's own
    one.custom = true;
    one.seed = seed;
    if (!parts_) parts_ = std::make_unique<game::PartsData>(game::loadPartsData(installDir_));
    const std::vector<game::RaceEntry> entries = game::arcadeEntries(one, {}, &parts_->catalogue);
    const std::vector<assets::CarLook> looks =
        game::arcadeLooks(one, entries, parts_->carDefs, parts_->catalogue, game::loadLookTables(installDir_));
    if (entries.empty() || looks.empty()) return {};
    return {entries[0], looks[0]};
}

std::string CustomScreens::flagFor(const std::string& country) {
    // (The screen asks every step: the file is read once.)
    if (!flags_) {
        flags_.emplace();
        if (auto data = core::GameFiles::readConfig("car-flags.toml")) {
            try {
                const toml::table config = core::parseConfig({data->begin(), data->end()}, "car-flags.toml");
                for (const auto& [key, node] : config) (*flags_)[std::string(key.str())] = core::configText(node);
            } catch (const std::exception& e) {
                core::logWarning(e.what());
            }
        }
    }
    auto found = flags_->find(core::toLower(country));
    if (found == flags_->end() || found->second.empty()) found = flags_->find("other");
    return found != flags_->end() ? found->second : std::string();
}

bool CustomScreens::hasLogo(const std::string& maker) {
    if (maker.empty()) return false;
    if (auto known = logos_.find(maker); known != logos_.end()) return known->second;
    return logos_[maker] = uiFiles_.read("textures\\ui_" + maker + ".ddt").has_value() ||
                           uiFiles_.read("textures\\ui_" + maker + ".dds").has_value();
}

int CustomScreens::driveClass(const std::string& car) {
    // The game's car class (its cornering factor for the opponents): 0
    // FWD, 1 RWD, 2 4WD.
    if (auto known = classes_.find(car); known != classes_.end()) return known->second;
    int c = 0;
    try {
        if (!parts_) parts_ = std::make_unique<game::PartsData>(game::loadPartsData(installDir_));
        const game::RaceCar r = game::loadCarDynamics(installDir_, car, {}, parts_.get());
        c = r.cornering > 1.05f ? 2 : r.cornering < 0.975f ? 1 : 0;
    } catch (const std::exception&) {
    }
    return classes_[car] = c;
}

int CustomScreens::carBhp(const std::string& car, int modLevel, int partsLevel) {
    const std::string key = car + "/" + std::to_string(modLevel) + "/" + std::to_string(partsLevel);
    if (auto known = bhp_.find(key); known != bhp_.end()) return known->second;
    if (!parts_) parts_ = std::make_unique<game::PartsData>(game::loadPartsData(installDir_));
    // Every part of a level does the same to the engine: any draw will do.
    game::FittedParts parts;
    std::minstd_rand random(1);
    int horn = 1;
    if (partsLevel >= 0) {
        parts = game::randomParts(parts_->catalogue, false, partsLevel, random, horn);
    } else {
        parts = game::arcadeParts(parts_->catalogue, modLevel, random, horn);
    }
    int bhp = 0;
    try {
        const game::RaceCar c = game::loadCarDynamics(installDir_, car, parts, parts_.get());
        bhp = game::carBhp(c.dynamics, c.upgrades.turbo);
    } catch (const std::exception&) {
    }
    return bhp_[key] = bhp;
}

void CustomScreens::pickShown() {
    const std::vector<std::string>& cars = groupCars();
    if (cars.empty()) return;
    choices_.car = cars[carSlot_ % cars.size()];
    choices_.modLevel = mods_[choices_.car];
    // Its colour: the palette entry UP / DOWN gave it this session, else its
    // own (arcadecollection.txt).
    const auto chosen = paint_.find(choices_.car);
    choices_.paint = chosen != paint_.end() ? chosen->second : -1;
    const auto dial = dials_.find(choices_.car);
    choices_.dialColour = dial != dials_.end() ? dial->second : -1;
    const auto own = collection_.find(core::toLower(choices_.car));
    choices_.hasColour = own != collection_.end();
    if (choices_.hasColour) choices_.colour = own->second;
}

void CustomScreens::showCar(play::FrontEndWindow& w) {
    if (groupCars().empty()) return;
    pickShown();
    scene::UiScreen& s = w.screen();
    const assets::CarDef* def = cars_.find(choices_.car);
    s.setText("CARNAME", def ? def->displayName : choices_.car);
    // The maker's logo (ui_<maker>) and the country's flag
    // (config/car-flags.toml), from its MANUFACTURER line; a maker the
    // install has no logo for hides both (the port's choice).
    const std::string maker = def ? core::toLower(def->manufacturer) : std::string();
    const bool known = hasLogo(maker);
    s.setVisible("CARLOGO", known);
    s.setVisible("CARORIGIN", known);
    if (known) {
        s.setTexture("CARLOGO", "ui_" + maker);
        s.setTexture("CARORIGIN", flagFor(def->country));
    }
    // Its drive: FWD, RWD or 4WD (english.txt 1830..1832) by its class.
    constexpr size_t kDriveTypes = 1830;
    s.setText("DRIVE", line(kDriveTypes + size_t(driveClass(choices_.car))));
    char bhp[48];
    std::snprintf(bhp, sizeof bhp, "%d ", carBhp(choices_.car, choices_.modLevel, -1));
    s.setText("BHP", bhp + line(kBhp));
    const bool locked = carLocked(choices_.car);
    // A locked car: its LOCKED notice (Open: which of the screen's elements
    // the game hides then).
    s.setVisible("LOCKED", locked);
    s.setVisible("LOCKED_TEXT", locked);
    const std::string shown = choices_.car + "/" + std::to_string(choices_.paint) + "/" +
                              std::to_string(choices_.modLevel) + "/" + std::to_string(seed_);
    if (turntable_ && shown != shownCar_) {
        shownCar_ = shown;
        turntable_->show(choices_.car, carLook());
    }
}

CustomScreens::Choice CustomScreens::stepCar(play::FrontEndWindow& w, frontend::UiCode code,
                                             frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    const std::vector<std::string>& cars = groupCars();
    const int paints = std::max(int(cars_.paints.size()), 1);
    const bool locked = carLocked(choices_.car);
    switch (code) {
        case C::Up:
        case C::Down:
            // The screen's one index through the palette (0 as it opens), the
            // car taking the entry and HUD colours drawn at random (the
            // game's every repaint; docs/formats/game-modes.md, "Custom race").
            colourIndex_ = (colourIndex_ + (code == C::Up ? 1 : paints - 1)) % paints;
            paint_[choices_.car] = colourIndex_;
            if (!cars_.dialColours.empty()) dials_[choices_.car] = int(random_() % cars_.dialColours.size());
            sounds.play("CLICK");
            break;
        case C::Left:
        case C::Right:
            if (!cars.empty()) carSlot_ = (carSlot_ + (code == C::Right ? 1 : cars.size() - 1)) % cars.size();
            sounds.play("SELECT");
            break;
        case C::Select2:  // AUTO-MOD: every category a part of level 2
        case C::Select3:  // CLEAR MODS
        case C::Select4:  // PROTOTYPE-MOD: the best parts
            if (locked || (code == C::Select4 && !prototypes_)) break;
            mods_[choices_.car] = code == C::Select2 ? 2 : code == C::Select3 ? 0 : 4;
            seed_ = uint32_t(random_());
            break;
        case C::Select:
            if (locked) return Choice::Locked;
            if (choices_.modLevel == 0 && !shared_) return Choice::AskMod;  // (no AUTO-MOD CAR? in the LAN game)
            return Choice::Enter;
        case C::Back:
            return Choice::Back;
        default:
            break;
    }
    showCar(w);
    return Choice::None;
}

CustomScreens::Choice CustomScreens::answerMod(play::FrontEndWindow& w, bool yes) {
    if (!yes) return Choice::Enter;
    mods_[choices_.car] = 2;
    seed_ = uint32_t(random_());
    showCar(w);
    return Choice::None;
}

// --- The race type --------------------------------------------------------------------

void CustomScreens::openType(play::FrontEndWindow& w) {
    // It opens on the type of the last race.
    frontend::Menu* menu = w.menus().find("MENU");
    if (!menu) return;
    const char* action = choices_.type == CustomType::Sprint         ? "sprint"
                         : choices_.type == CustomType::ShowOff      ? "cruise"
                         : choices_.type == CustomType::Solo         ? "solo"
                         : choices_.type == CustomType::FreeRoam     ? "freeroam"
                         : choices_.type == CustomType::Elimination  ? "elimination"
                         : choices_.type == CustomType::Championship ? "championship"
                                                                     : "race";
    if (const int i = menu->find(action); i >= 0) menu->select(i);
}

CustomScreens::Choice CustomScreens::stepType(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds&) {
    if (code == frontend::UiCode::Back) return Choice::Back;
    if (code != frontend::UiCode::Select) return Choice::None;
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item) return Choice::None;
    const std::string a = core::toLower(item->action);
    choices_.type = a == "sprint"         ? CustomType::Sprint
                    : a == "cruise"       ? CustomType::ShowOff
                    : a == "solo"         ? CustomType::Solo
                    : a == "freeroam"     ? CustomType::FreeRoam
                    : a == "elimination"  ? CustomType::Elimination
                    : a == "championship" ? CustomType::Championship
                                          : CustomType::Race;
    if (choices_.type == CustomType::ShowOff) tutorialAsked_ = false;  // asked again for each pick
    return Choice::Enter;
}

// --- The setup --------------------------------------------------------------------------

const std::vector<std::string>& CustomScreens::districtRoutes(int district) {
    auto known = routes_.find(district);
    if (known != routes_.end()) return known->second;
    std::vector<std::string> worlds;
    if (size_t(district) < districts_.size()) worlds = game::trackRoutes(installDir_, districts_[size_t(district)]);
    return routes_[district] = worlds;
}

bool CustomScreens::askTutorial() {
    if (choices_.type != CustomType::ShowOff || tutorialAsked_) return false;
    tutorialAsked_ = true;
    return true;
}

void CustomScreens::openSetup(play::FrontEndWindow& w) {
    if (!unlocks_) unlocks_ = makeUnlocks();
    game::resetCustomSetup(choices_);
    page_ = CustomPage::District;
    if (choices_.type == CustomType::Championship) {
        page_ = CustomPage::Races;
        cupRoutes_.clear();
        cupLaps_.clear();
        cupRace_ = 0;
        cupSeed_ = uint32_t(random_());
    }
    w.screen().setVisible("LOCKED_TRACK", false);
    // The districts with a route of the type; the map shows the route
    // selected (its model read then).
    listedDistricts_.clear();
    const size_t offered = choices_.type == CustomType::FreeRoam ? districts_.size() : racedDistricts_;
    if (size_t(lastDistrict_) >= offered) lastDistrict_ = 0;
    for (int d = 0; d < int(offered); ++d) {
        if (game::districtOffers(districtRoutes(d), choices_.type, *unlocks_)) listedDistricts_.push_back(d);
    }
    if (!map_) map_ = std::make_unique<play::RoutePreview>(device_, installDir_, widescreen_);
    w.screen().setView("MAP3D", [this](gfx::Device& d, const scene::UiScreen::ViewRect& r) {
        if (map_) map_->draw(d, r);  // (releaseViews() may have let it go)
    });
    showPage(w);
}

int CustomScreens::districtOf(const std::string& route) {
    for (const int d : listedDistricts_) {
        const std::vector<std::string>& worlds = districtRoutes(d);
        if (std::find(worlds.begin(), worlds.end(), route) != worlds.end()) return d;
    }
    return lastDistrict_;
}

void CustomScreens::openCupRace(size_t race) {
    // The race's district and route as chosen, else drawn in the first one's
    // district; the pages start on them (and the laps on the race's before).
    cupRace_ = race;
    if (race < cupLaps_.size()) choices_.laps = cupLaps_[race];
    std::string route = race < cupRoutes_.size() ? cupRoutes_[race] : std::string();
    if (route.empty() && !cupRoutes_.empty()) {
        const std::string& first = cupRoutes_.front();
        const auto drawn = game::championshipRoutes(
            first, game::customRoutes(districtRoutes(districtOf(first)), choices_.type, *unlocks_), choices_.races,
            cupSeed_);
        if (race < drawn.size()) route = drawn[race];
    }
    if (route.empty()) return;
    choices_.route = route;
    lastDistrict_ = districtOf(route);
}

void CustomScreens::showPage(play::FrontEndWindow& w) {
    // Which of a championship's races its district, route and laps are for.
    const bool cup = choices_.type == CustomType::Championship &&
                     (page_ == CustomPage::District || page_ == CustomPage::Route || page_ == CustomPage::Laps);
    if (cup || cupTitle_) {
        w.screen().setText("TITLE", w.screen().caption(2) + (cup ? "  " + std::to_string(cupRace_ + 1) + "/" +
                                                                       std::to_string(choices_.races)
                                                                 : std::string()));
    }
    cupTitle_ = cup;
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    int select = 0;
    const auto add = [&](const std::string& caption, float value) {
        captions.push_back(caption);
        frontend::MenuItem item;
        item.caption = caption;
        item.value = value;
        item.action = "choice";
        items.push_back(item);
    };
    const auto count = [](int n, const std::string& word) { return std::to_string(n) + " " + word; };
    switch (page_) {
        case CustomPage::District:
            for (size_t i = 0; i < listedDistricts_.size(); ++i) {
                add(line(kDistricts + size_t(listedDistricts_[i])), float(listedDistricts_[i]));
                if (listedDistricts_[i] == lastDistrict_) select = int(i);
            }
            break;
        case CustomPage::Route: {
            // ROUTE n (its place in the .tdf), ROUTE n Reversed (counted
            // among the reversed), POINT-TO-POINT (Reversed).
            const std::vector<std::string>& worlds = districtRoutes(choices_.district.empty() ? 0 : lastDistrict_);
            listedRoutes_ = game::customRoutes(worlds, choices_.type, *unlocks_);
            int reversedCount = 0;
            for (size_t i = 0; i < worlds.size(); ++i) {
                const std::string& r = worlds[i];
                const bool rev = game::routeReversed(r);
                if (rev) ++reversedCount;
                if (std::find(listedRoutes_.begin(), listedRoutes_.end(), r) == listedRoutes_.end()) continue;
                std::string caption;
                if (game::routeKind(r) == game::RouteKind::PointToPoint) {
                    caption = line(kPointToPoint) + (rev ? " " + line(kReversed) : "");
                } else {
                    caption = line(kRoute) + " " + std::to_string(rev ? reversedCount : int(i) + 1) +
                              (rev ? " " + line(kReversed) : "");
                }
                if (core::toLower(r) == core::toLower(choices_.route)) select = int(items.size());
                add(caption, float(i));
            }
            break;
        }
        case CustomPage::Laps:
            for (int n = 1; n <= 6; ++n) add(count(n, line(n == 1 ? kLap : kLaps)), float(n));
            select = choices_.laps - 1;
            break;
        case CustomPage::TimeOfDay:
            for (int i = 0; i < 4; ++i) add(line(kTimes + size_t(i)), float(i + 1));
            select = choices_.timeOfDay - 1;
            break;
        case CustomPage::Weather:
            for (int i = 0; i < 2; ++i) add(line(kWeathers + size_t(i)), float(i + 1));
            select = choices_.wet ? 1 : 0;
            break;
        case CustomPage::Cars: {
            const int most = game::maxCustomOpponents(choices_.type, choices_.timeOfDay, choices_.wet);
            for (int i = 1; i <= most; ++i) add(count(i + 1, line(kCars)), float(i));
            select = choices_.opponents > most ? most - 1 : choices_.opponents - 1;
            break;
        }
        case CustomPage::Races:
            for (const int n : game::readChampionshipSettings().races) {
                if (n == choices_.races) select = int(items.size());
                add(assets::portText("championship.races") + " " + std::to_string(n), float(n));
            }
            break;
        case CustomPage::Go:
            break;
    }
    w.screen().setMenuItems("MENU", captions);
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        menu->setItems(items);
        menu->select(std::clamp(select, 0, std::max(int(items.size()) - 1, 0)));
    }
    lastSelected_ = -1;
    pageChanged(w);
}

void CustomScreens::pageChanged(play::FrontEndWindow& w) {
    // The highlighted item is the choice at once (a page's start included).
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item || menu->selected() == lastSelected_) return;
    lastSelected_ = menu->selected();
    const int value = int(item->value);
    switch (page_) {
        case CustomPage::District: {
            lastDistrict_ = value;
            choices_.district = size_t(value) < districts_.size() ? districts_[size_t(value)] : "";
            // The map: a Sprint's or Show Off's the district's route of its
            // kind (the race takes it); a race's the first the route page
            // lists (unlocked: the map has only those; a locked first route
            // left the map empty).
            const std::vector<std::string>& worlds = districtRoutes(value);
            std::optional<std::string> shown;
            if (choices_.type == CustomType::Sprint || choices_.type == CustomType::ShowOff) {
                shown = game::firstRouteOf(
                    worlds, choices_.type == CustomType::Sprint ? game::RouteKind::Sprint : game::RouteKind::Cruise);
            } else if (choices_.type == CustomType::FreeRoam) {
                shown = game::firstRouteOf(worlds, game::RouteKind::Circuit);  // (the cruise route has no map)
            } else if (const auto listed = game::customRoutes(worlds, choices_.type, *unlocks_); !listed.empty()) {
                shown = listed.front();
            }
            if (shown && map_) map_->select(*shown);
            break;
        }
        case CustomPage::Route: {
            const std::vector<std::string>& worlds = districtRoutes(lastDistrict_);
            if (size_t(value) < worlds.size()) choices_.route = worlds[size_t(value)];
            if (map_) map_->select(choices_.route);
            break;
        }
        case CustomPage::Laps:
            choices_.laps = value;
            break;
        case CustomPage::TimeOfDay:
            choices_.timeOfDay = value;
            break;
        case CustomPage::Weather:
            choices_.wet = value == 2;
            break;
        case CustomPage::Cars:
            choices_.opponents = value;
            break;
        case CustomPage::Races:
            choices_.races = value;
            break;
        case CustomPage::Go:
            break;
    }
}

CustomScreens::Choice CustomScreens::stepSetup(play::FrontEndWindow& w, frontend::UiCode code,
                                               frontend::UiSounds& sounds) {
    pageChanged(w);
    if (code == frontend::UiCode::Back) {
        sounds.play("CLICK");
        if (choices_.type == CustomType::Championship &&
            (page_ == CustomPage::TimeOfDay || (page_ == CustomPage::District && cupRace_ > 0))) {
            // The end of the race before: its laps, or its point-to-point route.
            openCupRace(page_ == CustomPage::District ? cupRace_ - 1 : cupRace_);
            page_ =
                game::routeKind(choices_.route) == game::RouteKind::PointToPoint ? CustomPage::Route : CustomPage::Laps;
            showPage(w);
            return Choice::None;
        }
        const auto previous = game::previousCustomPage(choices_.type, page_);
        if (!previous) return Choice::Back;
        page_ = *previous;
        showPage(w);
        return Choice::None;
    }
    if (code != frontend::UiCode::Select) return Choice::None;
    const frontend::Menu* menu = w.menus().find("MENU");
    if (!menu || !menu->selectedItem()) return Choice::None;
    sounds.play("CLICK");
    const bool p2p = game::routeKind(choices_.route) == game::RouteKind::PointToPoint;
    if (choices_.type == CustomType::Championship) {
        if (page_ == CustomPage::Races) {
            cupRoutes_.resize(std::min(cupRoutes_.size(), size_t(choices_.races)));
            cupLaps_.resize(std::min(cupLaps_.size(), size_t(choices_.races)));
            openCupRace(0);
        } else if (page_ == CustomPage::Laps || (page_ == CustomPage::Route && p2p)) {
            cupRoutes_.resize(std::max(cupRoutes_.size(), cupRace_ + 1));
            cupRoutes_[cupRace_] = choices_.route;
            cupLaps_.resize(cupRoutes_.size(), choices_.laps);
            cupLaps_[cupRace_] = choices_.laps;
            if (cupRace_ + 1 < size_t(choices_.races)) {
                openCupRace(cupRace_ + 1);
                page_ = CustomPage::District;
                showPage(w);
                return Choice::None;
            }
        }
    }
    CustomPage next = game::nextCustomPage(choices_.type, page_, p2p, choices_.players);
    if (shared_ && next == CustomPage::Cars) next = CustomPage::Go;  // the LAN game has no opponents
    if (next != CustomPage::Go) {
        page_ = next;
        showPage(w);
        return Choice::None;
    }
    // Sprint and Show Off take the district's route of their kind (an
    // online career game's too: the session sends it).
    if (choices_.type == CustomType::Sprint || choices_.type == CustomType::ShowOff) {
        const auto route =
            game::firstRouteOf(districtRoutes(lastDistrict_),
                               choices_.type == CustomType::Sprint ? game::RouteKind::Sprint : game::RouteKind::Cruise);
        if (!route) return Choice::Locked;
        choices_.route = *route;
    }
    if (choices_.type == CustomType::FreeRoam) {
        const auto start = game::firstRouteOf(districtRoutes(lastDistrict_), game::RouteKind::Cruise);
        if (!start) return Choice::Locked;
        choices_.route = *start;
    }
    if (shared_) return Choice::Go;  // (the LAN game builds its race from the session)
    build();
    return Choice::Go;
}

void CustomScreens::build() {
    const auto bhp = [this](const std::string& car, int modLevel, int partsLevel) {
        return carBhp(car, modLevel, partsLevel);
    };
    championship_.reset();
    if (choices_.type == CustomType::Championship && choices_.players == 1) {
        const game::ChampionshipSettings settings = game::readChampionshipSettings();
        championship_ = std::make_unique<game::Championship>(cupRoutes_, cupLaps_, settings.points);
    }
    race_ = std::make_unique<game::RaceSpec>(
        game::buildCustomRace(choices_, groupCars(), int(cars_.paints.size()), bhp, random_));
    race_->seed = seed_;  // the player's car as the car screen showed it
    if (championship_) championship_->set(*race_);
    std::string grid;
    for (const game::RaceSpecCar& c : race_->cars) grid += " " + c.car;
    core::logInfo("custom race: " + race_->type + " " + race_->location + ", " + std::to_string(race_->laps) +
                  " laps," + grid + "; HUD colours " +
                  (choices_.dialColour >= 0 ? std::to_string(choices_.dialColour) : std::string("the car's own")));
}

bool CustomScreens::championshipRaceEnded(const std::vector<int>& places) {
    if (!championship_ || !race_) return false;
    if (!places.empty()) championship_->add(places);
    if (places.empty() || championship_->over()) {
        championship_.reset();
        return false;
    }
    championship_->set(*race_);
    core::logInfo("championship: race " + std::to_string(championship_->race() + 1) + ", " + race_->location);
    return true;
}

void CustomScreens::stepViews(play::FrontEndWindow& w, float seconds) {
    if (map_) map_->step(seconds);
    if (turntable_) {
        static core::Section& turning = core::section("menu step: turntable");
        const core::SectionTimer timer(turning);
        turntable_->step(seconds);
        w.screen().setAlpha("CARFADE", 1.0f - turntable_->visibility());
    }
}

// --- The LAN game's set-up ----------------------------------------------------------

void CustomScreens::setShared(bool shared) {
    if (shared == shared_) return;
    shared_ = shared;
    unlocks_.reset();  // made again as the screens open: everything open, or the player's own
    followed_.clear();
    if (shared) {
        choices_.players = 1;
        choices_.type = CustomType::Race;
        choices_.opponents = 0;
    }
}

void CustomScreens::followType(play::FrontEndWindow& w, CustomType type) {
    choices_.type = type;
    frontend::Menu* menu = w.menus().find("MENU");
    if (!menu) return;
    const char* action = type == CustomType::Sprint ? "sprint" : type == CustomType::ShowOff ? "cruise" : "race";
    if (const int i = menu->find(action); i >= 0 && i != menu->selected()) menu->select(i);
}

void CustomScreens::followGroup(play::FrontEndWindow& w, int group) {
    frontend::Menu* menu = w.menus().find("MENU");
    if (!menu || group < 0 || size_t(group) >= menu->items().size() || menu->selected() == group) return;
    menu->select(group);
    showGroup(w);
}

void CustomScreens::followSetup(play::FrontEndWindow& w, CustomPage page, const std::string& district,
                                const std::string& route, int laps, int timeOfDay, bool wet) {
    const std::string key = std::to_string(int(page)) + "/" + district + "/" + route + "/" + std::to_string(laps) +
                            "/" + std::to_string(timeOfDay) + "/" + (wet ? "wet" : "dry");
    if (key == followed_) return;
    followed_ = key;
    for (size_t d = 0; d < districts_.size(); ++d) {
        if (core::toLower(districts_[d]) == core::toLower(district)) lastDistrict_ = int(d);
    }
    if (!district.empty()) choices_.district = district;
    if (!route.empty()) choices_.route = route;
    if (laps >= 1 && laps <= 6) choices_.laps = laps;
    if (timeOfDay >= 1 && timeOfDay <= 4) choices_.timeOfDay = timeOfDay;
    choices_.wet = wet;
    page_ = page;
    showPage(w);
}

std::string CustomScreens::districtCaption(const std::string& district) const {
    for (size_t d = 0; d < districts_.size(); ++d) {
        if (core::toLower(districts_[d]) == core::toLower(district)) return line(kDistricts + d);
    }
    return district;
}

std::string CustomScreens::carCaption(const std::string& car) const {
    const assets::CarDef* def = cars_.find(car);
    return def ? def->displayName : car;
}

std::pair<game::RaceEntry, assets::CarLook> CustomScreens::sharedCar() {
    if (!unlocks_) unlocks_ = makeUnlocks();
    if (groupCars().empty()) return {};
    if (carSlot_ >= groupCars().size()) carSlot_ = 0;
    pickShown();
    game::CustomChoices::Car car;
    car.car = choices_.car;
    car.paint = choices_.paint;
    car.hasColour = choices_.paint < 0 && choices_.hasColour;
    car.colour = choices_.colour;
    car.dialColour = choices_.dialColour;
    car.modLevel = choices_.modLevel;
    return dressed(car, seed_);
}

// --- Loading --------------------------------------------------------------------------

void CustomScreens::openLoading(play::FrontEndWindow& w, game::LoadingTips& tips) {
    // The tip by the race's type (game::LoadingTips).
    const char* type = choices_.type == CustomType::Sprint    ? "Sprint"
                       : choices_.type == CustomType::ShowOff ? "ShowOff"
                                                              : "Circuit";
    const size_t tip = tips.pick({type, false, false});
    w.screen().setText("TIP_MSG", line(tip));
    w.screen().setMultiline("TIP_MSG", true);
}

void CustomScreens::releaseViews() {
    turntable_.reset();
    map_.reset();
    for (SplitPlayer& p : split_) p.turntable.reset();
}

} // namespace engstrom
