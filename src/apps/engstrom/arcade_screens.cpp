#include "arcade_screens.h"

#include "assets/frontend/high_scores.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/hud/race_hud.h"
#include "game/race/car_looks.h"
#include "game/race/car_value.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace engstrom {

namespace {

// english.txt lines (docs/formats/game-modes.md, "Series and progress").
constexpr size_t kSeriesNames = 1888, kDeveloperNames = 1943, kExtremeNames = 1948;
constexpr size_t kCompleted = 338, kMorning = 67, kClear = 71, kWet = 72, kNotApplicable = 432;
constexpr size_t kPointToPoint = 150, kCircuit = 151, kSprint = 152, kChallengeNames = 1815;
constexpr size_t kDistricts = 576, kReversed = 127, kShowoffRoute = 599, kSprintRoute = 600, kP2pRoute = 601,
                 kP2pReversedRoute = 1972, kMph = 1494, kBhp = 484;
constexpr int kRoutesPerDistrict = 12;
const float kWhite[4] = {1, 1, 1, 1};
const float kGreen[4] = {0x32 / 255.0f, 1, 0x32 / 255.0f, 1};

} // namespace

ArcadeScreens::ArcadeScreens(gfx::Device& device, const std::string& installDir,
                             const std::vector<std::string>& strings, bool widescreen)
    : strings_(strings), installDir_(installDir), device_(device), widescreen_(widescreen) {
    core::GameFiles files(installDir);
    files.mount("scripts.dat");
    try {
        if (auto text = files.read("arcaderaces.txt")) {
            races_ = assets::parseArcadeRaces(std::string(text->begin(), text->end()), "arcaderaces.txt");
        }
        if (auto defs = files.read("cardefs.txt")) cars_ = assets::parseCarDefs(*defs);
        routes_ = assets::readRouteList();
    } catch (const std::exception& e) {
        core::logWarning(std::string("arcade: ") + e.what());
    }
    progress_ = std::make_unique<game::ArcadeProgress>(races_);
}

std::string ArcadeScreens::line(size_t n) const {
    return n < strings_.size() ? strings_[n] : std::string();
}

std::string ArcadeScreens::seriesName(int series) const {
    // Named by its kind, numbered among its kind.
    int k = 0;
    for (int s = 0; s < series; ++s) k += progress_->kind(s) == progress_->kind(series);
    switch (progress_->kind(series)) {
        case game::ArcadeProgress::Kind::Developer:
            return line(kDeveloperNames + size_t(k));
        case game::ArcadeProgress::Kind::ExtremeNitro:
            return line(kExtremeNames + size_t(k));
        case game::ArcadeProgress::Kind::Normal:
            break;
    }
    return line(kSeriesNames + size_t(k));
}

// --- The series list -------------------------------------------------------------

void ArcadeScreens::openSeries(play::FrontEndWindow& w) {
    // One entry per series shown, disabled when it cannot be entered; it
    // reopens on the series last chosen.
    listed_.clear();
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    int select = 0;
    for (int s = 0; s < progress_->seriesCount(); ++s) {
        if (!progress_->shown(s)) continue;
        if (s == progress_->lastSeries()) select = int(listed_.size());
        listed_.push_back(s);
        captions.push_back(seriesName(s));
        frontend::MenuItem item;
        item.caption = captions.back();
        item.value = float(s);
        item.action = "series";
        item.enabled = progress_->open(s);
        items.push_back(item);
    }
    w.screen().setMenuItems("CHAMPIONSHIP_MENU", captions);
    if (frontend::Menu* menu = w.menus().find("CHAMPIONSHIP_MENU")) {
        menu->setItems(items);
        menu->select(select);
    }
    showSeries(w);
}

void ArcadeScreens::showSeries(play::FrontEndWindow& w) {
    const frontend::Menu* menu = w.menus().find("CHAMPIONSHIP_MENU");
    if (!menu || listed_.empty()) return;
    const int s = listed_[size_t(std::clamp(menu->selected(), 0, int(listed_.size()) - 1))];
    series_ = s;
    progress_->setLastSeries(s);
    char art[32];
    std::snprintf(art, sizeof art, "UI_ARCADE_IMAGE%d", s + 1);
    w.screen().setTexture("IMAGEBOX1", art);
    const bool locked = !progress_->open(s);
    w.screen().setVisible("LOCKED", locked);
    w.screen().setVisible("LOCKEDBOX", locked);
    w.screen().setVisible("COMPLETED", !locked);
    if (progress_->completed(s, 4)) {
        w.screen().setText("COMPLETED", line(kCompleted));
        w.screen().setTextColour("COMPLETED", kGreen);
    } else {
        w.screen().setText("COMPLETED", std::to_string(progress_->completedCount(s)) + " / 5 " + line(kCompleted));
        w.screen().setTextColour("COMPLETED", kWhite);
    }
}

ArcadeScreens::Choice ArcadeScreens::stepSeries(play::FrontEndWindow& w, frontend::UiCode code) {
    showSeries(w);
    if (code == frontend::UiCode::Back) return Choice::Back;
    if (code != frontend::UiCode::Select) return Choice::None;
    return progress_->open(series_) ? Choice::Enter : Choice::Locked;
}

// --- The race list ------------------------------------------------------------------

void ArcadeScreens::openRaces(play::FrontEndWindow& w) {
    // The turntable: made once, drawn in CAR3D; each opening starts it from
    // its first fade (the car comes in again).
    if (!turntable_) turntable_ = std::make_unique<play::TurntableView>(device_, installDir_, widescreen_);
    play::TurntableView* turntable = turntable_.get();
    w.screen().setView("CAR3D",
                       [turntable](gfx::Device& d, const scene::UiScreen::ViewRect& r) { turntable->draw(d, r); });
    turntable_->restart();
    turntableRace_ = -1;
    // The map: the city and the series' routes, drawn in MAP3D.
    if (!map_) map_ = std::make_unique<play::RoutePreview>(device_, installDir_, widescreen_);
    std::vector<std::string> locations;
    for (int i = 0; i < 5; ++i) {
        if (const assets::ArcadeRace* r = progress_->race(series_, i)) locations.push_back(r->location);
    }
    map_->load(locations);
    play::RoutePreview* map = map_.get();
    w.screen().setView("MAP3D", [map](gfx::Device& d, const scene::UiScreen::ViewRect& r) { map->draw(d, r); });
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    for (int i = 0; i < 5; ++i) {
        const assets::ArcadeRace* r = progress_->race(series_, i);
        std::string type;
        if (r) {
            const std::string t = core::toLower(r->type);
            // A circuit on a point-to-point route reads POINT-TO-POINT.
            int slot = -1;
            for (size_t k = 0; k < routes_.size(); ++k) {
                if (core::toLower(routes_[k]) == core::toLower(r->location)) slot = int(k);
            }
            const bool p2pRoute = slot > 0 && (slot - 1) % kRoutesPerDistrict >= 10;
            type = t == "timedlap"          ? line(kChallengeNames)
                   : t == "perfectlap"      ? line(kChallengeNames + 1)
                   : t == "speed"           ? line(kChallengeNames + 2)
                   : t == "showoff"         ? line(kChallengeNames + 3)
                   : t == "p2p" || p2pRoute ? line(kPointToPoint)
                   : t == "sprint"          ? line(kSprint)
                                            : line(kCircuit);
        }
        captions.push_back(std::to_string(i + 1) + " " + type);
        frontend::MenuItem item;
        item.caption = captions.back();
        item.value = float(i);
        item.action = "race";
        item.enabled = r && !progress_->locked(series_, i);
        items.push_back(item);
        char tick[16];
        std::snprintf(tick, sizeof tick, "TICK%d", i + 1);
        w.screen().setVisible(tick, progress_->completed(series_, i));
    }
    // The cross on race 5's box while it is locked.
    w.screen().setVisible("CROSS", progress_->locked(series_, 4));
    w.screen().setMenuItems("RACE_MENU", captions);
    if (frontend::Menu* menu = w.menus().find("RACE_MENU")) {
        menu->setItems(items);
        menu->select(progress_->firstToPlay(series_));
    }
    w.screen().setText("CHALLENGE", seriesName(series_));
    showRace(w);
}

void ArcadeScreens::showRace(play::FrontEndWindow& w) {
    const frontend::Menu* menu = w.menus().find("RACE_MENU");
    if (!menu) return;
    race_ = menu->selected();
    const assets::ArcadeRace* r = progress_->race(series_, race_);
    if (!r) return;
    const std::string type = core::toLower(r->type);
    int slot = -1;
    for (size_t k = 0; k < routes_.size(); ++k) {
        if (core::toLower(routes_[k]) == core::toLower(r->location)) slot = int(k);
    }
    const int district = slot > 0 ? (slot - 1) / kRoutesPerDistrict : -1;
    const int number = slot > 0 ? (slot - 1) % kRoutesPerDistrict : -1;
    // Laps: a circuit on a circuit route; otherwise "NA".
    w.screen().setText("LAP",
                       type == "circuit" && number >= 0 && number < 8 ? std::to_string(r->laps) : line(kNotApplicable));
    const std::string time = core::toLower(r->time);
    w.screen().setText("TIME", line(time == "afternoon" ? kMorning + 1
                                    : time == "evening" ? kMorning + 2
                                    : time == "night"   ? kMorning + 3
                                                        : kMorning));
    w.screen().setText("WEATHER", line(core::toLower(r->weather) == "dry" ? kClear : kWet));
    w.screen().setText("OPPONENTS", std::to_string(std::max(0, int(r->cars.size()) - 1)));
    w.screen().setText("WORLD_NAME", district >= 0 ? line(kDistricts + size_t(district)) : r->location);
    std::string route;
    if (number >= 0 && number < 4) {
        route = "ROUTE " + std::to_string(number + 1);
    } else if (number >= 4 && number < 8) {
        route = "ROUTE " + std::to_string(number - 3) + " " + line(kReversed);
    } else if (number >= 8) {
        route = line(number == 8    ? kShowoffRoute
                     : number == 9  ? kSprintRoute
                     : number == 10 ? kP2pRoute
                                    : kP2pReversedRoute);
    }
    w.screen().setText("ROUTE", route);
    // The player's car: its name in cardefs.txt and its bhp, as the list
    // builds the car (english.txt 484 "bhp").
    const assets::ArcadeRaceCar* player = r->player();
    const assets::CarDef* def = player ? cars_.find(player->car) : nullptr;
    std::string car = def ? def->displayName : player ? player->car : "";
    if (const int bhp = previewBhp(*r); bhp > 0) car += " (" + std::to_string(bhp) + " " + line(kBhp) + ")";
    w.screen().setText("CAR", car);
    // The turntable takes a new car when the selection changes.
    if (turntable_ && player && r->number != turntableRace_) {
        turntableRace_ = r->number;
        turntable_->show(player->car, playerLook(*r));
        if (map_) map_->select(r->location);
    }
    // The challenges show their target instead of the opponents.
    const bool challenge = type == "timedlap" || type == "perfectlap" || type == "speed" || type == "showoff";
    for (const char* id : {"OPPONENTS", "OPPONENTSTEXT"}) w.screen().setVisible(id, !challenge);
    for (const char* id : {"TARGET", "TARGETVAL"}) w.screen().setVisible(id, challenge);
    if (challenge) {
        std::string target;
        if (type == "speed") {
            target = std::to_string(int(r->challenge)) + " " + line(kMph);
        } else if (type == "showoff") {
            target = core::withThousands(int(r->challenge));
        } else {
            target = game::formatRaceTime(r->challenge);  // the HUD's time format
        }
        w.screen().setText("TARGETVAL", target);
    }
}

// --- Loading, results ---------------------------------------------------------------

ArcadeScreens::~ArcadeScreens() = default;

const assets::CarLook& ArcadeScreens::playerLook(const assets::ArcadeRace& race) {
    const auto known = looks_.find(race.number);
    if (known != looks_.end()) return known->second;
    if (!parts_) parts_ = std::make_unique<game::PartsData>(game::loadPartsData(installDir_));
    assets::CarLook look;
    const game::RaceSpec spec = game::raceSpec(race);
    const std::vector<game::RaceEntry> entries =
        game::arcadeEntries(spec, game::loadCrews(installDir_), &parts_->catalogue);
    const std::vector<assets::CarLook> looks =
        game::arcadeLooks(spec, entries, parts_->carDefs, parts_->catalogue, game::loadLookTables(installDir_));
    for (size_t i = 0; i < entries.size() && i < looks.size(); ++i) {
        if (entries[i].player) look = looks[i];
    }
    return looks_[race.number] = look;
}

void ArcadeScreens::stepRaceViews(play::FrontEndWindow& w, float seconds) {
    if (map_) map_->step(seconds);
    if (!turntable_) return;
    turntable_->step(seconds);
    w.screen().setAlpha("FADEBOX", 1.0f - turntable_->visibility());
}

int ArcadeScreens::previewBhp(const assets::ArcadeRace& race) {
    const auto known = bhp_.find(race.number);
    if (known != bhp_.end()) return known->second;
    if (!parts_) parts_ = std::make_unique<game::PartsData>(game::loadPartsData(installDir_));
    return bhp_[race.number] = game::arcadePreviewBhp(game::raceSpec(race), *parts_, installDir_);
}

void ArcadeScreens::openLoading(play::FrontEndWindow& w, bool afterRace) {
    // docs/formats/game-modes.md, "Series and progress": the tip by type;
    // circuit and point-to-point races take the 13 general tips in turn.
    char art[32];
    std::snprintf(art, sizeof art, "UI_ARCADE_IMAGE%d", series_ + 1);
    w.screen().setTexture("IMAGEBOX1", afterRace ? "" : art);
    const assets::ArcadeRace* r = chosenRace();
    const std::string type = r ? core::toLower(r->type) : "";
    constexpr size_t kGeneralTips = 1849, kShowOffTips[3] = {77, 1878, 1879};
    size_t tip;
    if (type == "sprint") {
        tip = 73;
    } else if (type == "perfectlap") {
        tip = 74;
    } else if (type == "speed") {
        tip = 75;
    } else if (type == "timedlap") {
        tip = 76;
    } else if (type == "showoff") {
        tip = kShowOffTips[std::rand() % 3];
    } else {
        generalTip_ = generalTip_ < 0 ? std::rand() % 13 : (generalTip_ + 1) % 13;
        tip = kGeneralTips + size_t(generalTip_);
    }
    w.screen().setText("TIP_MSG", line(tip));
    w.screen().setMultiline("TIP_MSG", true);
}

game::ArcadeProgress::News ArcadeScreens::finishRace(const std::vector<game::ArcadeProgress::Result>& results) {
    // Each finish is judged as it came (the first run, each retry); the news
    // of all of them.
    news_ = {};
    const assets::ArcadeRace* r = chosenRace();
    // With the win-all cheat, the race is won whatever came of it (the
    // game's pass rule, and ABANDON calling it with a win).
    std::vector<game::ArcadeProgress::Result> judged = results;
    if (winAll_ && judged.empty()) judged.push_back({});
    for (const game::ArcadeProgress::Result& result : judged) {
        if (!r || !(winAll_ || game::ArcadeProgress::passed(*r, result))) continue;
        const game::ArcadeProgress::News n = progress_->won(series_, race_);
        news_.seriesComplete = news_.seriesComplete || n.seriesComplete;
        news_.finalRaceUnlocked = news_.finalRaceUnlocked || n.finalRaceUnlocked;
        news_.newSeries = news_.newSeries || n.newSeries;
        news_.arcadeComplete = news_.arcadeComplete || n.arcadeComplete;
    }
    return news_;
}

void ArcadeScreens::openResults(play::FrontEndWindow& w) {
    // The title and comment of each piece of news, a later one replacing an
    // earlier (english.txt 1899-1906); no comment after a developer or
    // Extreme Nitrous race.
    constexpr size_t kFinal = 1899, kComplete = 1901, kNewSeries = 1903, kArcade = 1905;
    size_t title = 0;
    if (news_.seriesComplete) title = kComplete;
    if (news_.newSeries) title = kNewSeries;
    if (news_.finalRaceUnlocked) title = kFinal;
    if (news_.arcadeComplete) title = kArcade;
    w.screen().setText("TITLE2", title ? line(title) : "");
    const bool special = progress_->kind(series_) != game::ArcadeProgress::Kind::Normal;
    w.screen().setText("COMMENT", title && !special ? line(title + 1) : "");
    w.screen().setMultiline("COMMENT", true);
    char art[32];
    std::snprintf(art, sizeof art, "UI_ARCADE_IMAGE%d", series_ + 1);
    w.screen().setTexture("IMAGEBOX1", art);
    w.screen().setTexture("IMAGEBOX2", art);
}

ArcadeScreens::Choice ArcadeScreens::stepRaces(play::FrontEndWindow& w, frontend::UiCode code) {
    showRace(w);
    if (code == frontend::UiCode::Back) return Choice::Back;
    if (code != frontend::UiCode::Select) return Choice::None;
    return progress_->locked(series_, race_) ? Choice::Locked : Choice::Enter;
}

} // namespace engstrom
