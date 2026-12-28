#include "arcade_screens.h"

#include "assets/car/car_tool_settings.h"
#include "assets/frontend/high_scores.h"
#include "assets/frontend/languages.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/arcade/challenge_progress.h"
#include "game/hud/accessibility.h"
#include "game/hud/race_hud.h"
#include "game/race/car_looks.h"
#include "game/race/car_value.h"

#include <algorithm>
#include <array>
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
std::array<float, 4> completedColour() {
    return game::accessibility().colour(game::Signal::Good, 0xff32ff32);
}

} // namespace

ArcadeScreens::ArcadeScreens(gfx::Device& device, const std::string& installDir,
                             const std::vector<std::string>& strings, bool widescreen, assets::ChallengeList challenges)
    : ArcadeScreens(device, installDir, strings, widescreen) {
    races_ = challenges.races;
    challenges_ = std::move(challenges);
    setChallengesWon({});
}

void ArcadeScreens::setChallengesWon(const std::vector<std::string>& won) {
    if (!challenges_) return;
    wonBefore_ = won;
    progress_ = std::make_unique<game::ArcadeProgress>(game::challengeProgress(*challenges_, won));
}

std::vector<std::string> ArcadeScreens::challengesWon() const {
    return challenges_ ? game::challengesWon(*challenges_, *progress_, wonBefore_) : std::vector<std::string>();
}

bool ArcadeScreens::choose(const std::string& challenge) {
    constexpr size_t kPer = assets::ChallengeList::kPerSeries;
    for (size_t i = 0; challenges_ && i < races_.races.size(); ++i) {
        if (challenges_->id(i) != challenge) continue;
        series_ = int(i / kPer);
        race_ = int(i % kPer);
        progress_->setLastSeries(series_);
        kind_ = challenges_->series[size_t(series_)].type;
        return true;
    }
    return false;
}

std::string ArcadeScreens::menuName() const {
    if (!challenges_ || challenges_->menu.empty()) return assets::portText("challenges.menu");
    const std::string text = assets::portText(challenges_->menu);
    return text.empty() ? challenges_->menu : text;
}

void ArcadeScreens::showPicture(play::FrontEndWindow& w, int series) {
    if (challenges_) {
        showPicture(w, challenges_->series[size_t(series)].picture, series);
    } else {
        w.screen().setTexture("IMAGEBOX1", "UI_ARCADE_IMAGE" + std::to_string(series + 1));
    }
}

void ArcadeScreens::showPicture(play::FrontEndWindow& w, const assets::ChallengePicture& picture, int series) {
    if (!picture_) picture_ = std::make_unique<SeriesPicture>(device_, installDir_, widescreen_);
    assets::ChallengePicture shown = picture;
    if (shown.art.empty()) shown.art = "UI_ARCADE_LOADING";
    // The car of the series' last challenge: the player's, or the rival's it
    // is all about when the rivals wear their crew's colours.
    const assets::ArcadeRace* last = progress_->race(series, int(assets::ChallengeList::kPerSeries) - 1);
    const size_t at = !last ? 0 : last->crewLooks ? last->cars.size() - 1 : playerAt(*last);
    const bool car = last && shown.hasPose && at < last->cars.size();
    picture_->show(w, shown, car ? last->number : 0, car ? last->cars[at].car : std::string(),
                   car ? raceLook(*last, at) : assets::CarLook{});
}

ArcadeScreens::ArcadeScreens(gfx::Device& device, const std::string& installDir,
                             const std::vector<std::string>& strings, bool widescreen)
    : strings_(strings), installDir_(installDir), device_(device), widescreen_(widescreen) {
    core::GameFiles files(installDir);
    files.mount("scripts.dat");
    try {
        if (auto text = files.read("arcaderaces.txt")) {
            races_ = assets::parseArcadeRaces(std::string(text->begin(), text->end()), "arcaderaces.txt");
        }
        if (auto defs = assets::loadCarDefs(files)) cars_ = std::move(*defs);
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
    if (challenges_) {
        const assets::ChallengeSeries& c = challenges_->series[size_t(series)];
        const std::string text = assets::portText(c.name);
        return text.empty() ? c.name : text;
    }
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

// --- The Challenge Series' kinds ---------------------------------------------------

std::string ArcadeScreens::kindName(const std::string& type) const {
    if (type == assets::ChallengeList::kArcade) return menuName();
    if (type == "ShowOff") return line(kChallengeNames + 3);  // the game's own word, in every language
    return assets::portText(type == "TimedLap"     ? "challenges.time_trial"
                            : type == "PerfectLap" ? "challenges.perfect_lap"
                            : type == "Speed"      ? "challenges.speed"
                                                   : "challenges.speed_sprint");
}

void ArcadeScreens::openKinds(play::FrontEndWindow& w) {
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    int select = 0;
    for (const std::string& type : challenges_->types()) {
        if (type == kind_) select = int(items.size());
        captions.push_back(kindName(type));
        frontend::MenuItem item;
        item.caption = captions.back();
        item.value = float(items.size());
        item.action = "kind";
        items.push_back(item);
    }
    w.screen().setText("TITLE", assets::portText("challenges.menu"));
    w.screen().setText("CHOOSE_CHAMPIONSHIP", assets::portText("challenges.choose"));
    w.screen().setMenuItems("CHAMPIONSHIP_MENU", captions);
    if (frontend::Menu* menu = w.menus().find("CHAMPIONSHIP_MENU")) {
        menu->setItems(items);
        menu->select(select);
    }
    for (const char* id : {"LOCKED", "LOCKEDBOX"}) w.screen().setVisible(id, false);
    showKind(w);
}

void ArcadeScreens::showKind(play::FrontEndWindow& w) {
    const frontend::Menu* menu = w.menus().find("CHAMPIONSHIP_MENU");
    const std::vector<std::string> types = challenges_->types();
    if (!menu || types.empty()) return;
    kind_ = types[size_t(std::clamp(menu->selected(), 0, int(types.size()) - 1))];
    // Its picture, and how many of its series are won.
    int done = 0, all = 0, of = -1;
    const auto kind = std::find_if(challenges_->kinds.begin(), challenges_->kinds.end(),
                                   [&](const assets::ChallengeKind& k) { return k.type == kind_; });
    for (int s = 0; s < progress_->seriesCount(); ++s) {
        if (challenges_->series[size_t(s)].type != kind_) continue;
        done += progress_->completedCount(s) == int(assets::ChallengeList::kPerSeries);
        ++all;
        if (of < 0 || (kind != challenges_->kinds.end() && challenges_->series[size_t(s)].id == kind->series)) of = s;
    }
    showPicture(w, kind != challenges_->kinds.end() ? kind->picture : assets::ChallengePicture{}, of);
    w.screen().setText("COMPLETED", std::to_string(done) + " / " + std::to_string(all) + " " +
                                        assets::portText("challenges.series_done"));
    w.screen().setTextColour("COMPLETED", done == all ? completedColour().data() : kWhite);
}

ArcadeScreens::Choice ArcadeScreens::stepKinds(play::FrontEndWindow& w, frontend::UiCode code) {
    showKind(w);
    if (code == frontend::UiCode::Back) return Choice::Back;
    return code == frontend::UiCode::Select ? Choice::Enter : Choice::None;
}

// --- The series list -------------------------------------------------------------

void ArcadeScreens::openSeries(play::FrontEndWindow& w) {
    // One entry per series shown, disabled when it cannot be entered; it
    // reopens on the series last chosen.
    if (challenges_ && kind_.empty() && !challenges_->series.empty()) kind_ = challenges_->series.front().type;
    listed_.clear();
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    int select = 0;
    for (int s = 0; s < progress_->seriesCount(); ++s) {
        if (!progress_->shown(s)) continue;
        if (challenges_ && challenges_->series[size_t(s)].type != kind_) continue;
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
    if (challenges_) w.screen().setText("TITLE", kindName(kind_));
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
    showPicture(w, s);
    const bool locked = !progress_->open(s);
    w.screen().setVisible("LOCKED", locked);
    w.screen().setVisible("LOCKEDBOX", locked);
    w.screen().setVisible("COMPLETED", !locked);
    if (progress_->completed(s, 4)) {
        w.screen().setText("COMPLETED", line(kCompleted));
        w.screen().setTextColour("COMPLETED", completedColour().data());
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
    w.screen().setView("CAR3D", [this](gfx::Device& d, const scene::UiScreen::ViewRect& r) {
        if (turntable_) turntable_->draw(d, r);  // (releaseViews() may have let it go)
    });
    turntable_->restart();
    turntableRace_ = -1;
    // The map: the city and the selected race's route, drawn in MAP3D.
    if (!map_) map_ = std::make_unique<play::RoutePreview>(device_, installDir_, widescreen_);
    w.screen().setView("MAP3D", [this](gfx::Device& d, const scene::UiScreen::ViewRect& r) {
        if (map_) map_->draw(d, r);  // (releaseViews() may have let it go)
    });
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
        if (r && !r->name.empty()) {
            const std::string own = assets::portText(r->name);
            type = own.empty() ? r->name : own;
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
        // A ladder's locked race before the fifth: the cross in its tick's place.
        const bool crossed = i < 4 && progress_->locked(series_, i);
        w.screen().setTexture(tick, crossed ? "ui_cross" : "UI_TICK");
        w.screen().setVisible(tick, crossed || progress_->completed(series_, i));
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
        turntable_->show(player->car, raceLook(*r, playerAt(*r)));
        if (map_) map_->select(r->location);
    }
    // The challenges show their target instead of the opponents.
    const bool challenge =
        type == "timedlap" || type == "perfectlap" || type == "speed" || type == "showoff" || r->finishSpeed > 0.0f;
    for (const char* id : {"OPPONENTS", "OPPONENTSTEXT"}) w.screen().setVisible(id, !challenge);
    for (const char* id : {"TARGET", "TARGETVAL"}) w.screen().setVisible(id, challenge);
    if (challenge) {
        std::string target;
        if (r->finishSpeed > 0.0f) {
            target = std::to_string(int(r->finishSpeed)) + " " + line(kMph);
        } else if (type == "speed") {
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

size_t ArcadeScreens::playerAt(const assets::ArcadeRace& race) {
    const assets::ArcadeRaceCar* player = race.player();
    return player ? size_t(player - race.cars.data()) : race.cars.size();
}

const assets::CarLook& ArcadeScreens::raceLook(const assets::ArcadeRace& race, size_t at) {
    const auto known = looks_.find({race.number, at});
    if (known != looks_.end()) return known->second;
    if (!parts_) parts_ = std::make_unique<game::PartsData>(game::loadPartsData(installDir_));
    const game::RaceSpec spec = game::raceSpec(race);
    const std::vector<game::RaceEntry> entries =
        game::arcadeEntries(spec, game::loadCrews(installDir_), &parts_->catalogue);
    const std::vector<assets::CarLook> looks =
        game::arcadeLooks(spec, entries, parts_->carDefs, parts_->catalogue, game::loadLookTables(installDir_));
    return looks_[{race.number, at}] = at < looks.size() ? looks[at] : assets::CarLook{};
}

void ArcadeScreens::stepRaceViews(play::FrontEndWindow& w, float seconds) {
    if (picture_) picture_->step(seconds);
    if (map_) map_->step(seconds);
    if (!turntable_ || !w.screen().has("CAR3D")) return;
    turntable_->step(seconds);
    w.screen().setAlpha("FADEBOX", 1.0f - turntable_->visibility());
}

int ArcadeScreens::previewBhp(const assets::ArcadeRace& race) {
    const auto known = bhp_.find(race.number);
    if (known != bhp_.end()) return known->second;
    if (!parts_) parts_ = std::make_unique<game::PartsData>(game::loadPartsData(installDir_));
    return bhp_[race.number] = game::arcadePreviewBhp(game::raceSpec(race), *parts_, installDir_);
}

void ArcadeScreens::openLoading(play::FrontEndWindow& w, bool afterRace, game::LoadingTips& tips) {
    // The tip by type (game::LoadingTips); the series' art.
    if (!afterRace) {
        showPicture(w, series_);
    } else {
        w.screen().setTexture("IMAGEBOX1", "");
        for (const char* id : {"SERIES_CAR", "SERIES_NAME"}) w.screen().setVisible(id, false);
    }
    const assets::ArcadeRace* r = chosenRace();
    const size_t tip = tips.pick({r ? game::raceSpec(*r).type : std::string(), false, false});
    w.screen().setText("TIP_MSG", line(tip));
    w.screen().setMultiline("TIP_MSG", true);
}

game::ArcadeProgress::News ArcadeScreens::finishRace(const std::vector<game::ArcadeProgress::Result>& results) {
    // Each finish is judged as it came (the first run, each retry); the news
    // of all of them.
    news_ = {};
    won_ = false;
    const assets::ArcadeRace* r = chosenRace();
    // With the win-all cheat, the race is won whatever came of it (the
    // game's pass rule, and ABANDON calling it with a win).
    std::vector<game::ArcadeProgress::Result> judged = results;
    if (winAll_ && judged.empty()) judged.push_back({});
    for (const game::ArcadeProgress::Result& result : judged) {
        if (!r || !(winAll_ || game::ArcadeProgress::passed(*r, result))) continue;
        const game::ArcadeProgress::News n = progress_->won(series_, race_);
        won_ = true;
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
    // Extreme Nitrous race, nor over a mod's series: it tells of cars and
    // tracks for CUSTOM RACE, which those do not unlock.
    constexpr size_t kFinal = 1899, kComplete = 1901, kNewSeries = 1903, kArcade = 1905;
    size_t title = 0;
    if (news_.seriesComplete) title = kComplete;
    if (news_.newSeries) title = kNewSeries;
    if (news_.finalRaceUnlocked) title = kFinal;
    if (news_.arcadeComplete) {
        // A mod's hidden series open then: say so, it is not over yet.
        bool hidden = false;
        for (int s = 0; challenges_ && s < progress_->seriesCount(); ++s)
            hidden = hidden || progress_->kind(s) == game::ArcadeProgress::Kind::Developer;
        title = hidden ? kNewSeries : kArcade;
    }
    if (challenges_) w.screen().setText("TITLE", menuName());  // the game's: ARCADE RESULTS
    const bool allChallenges = challenges_ && challenges_->menu.empty() && news_.arcadeComplete;
    w.screen().setText("TITLE2", allChallenges ? assets::portText("challenges.complete") : title ? line(title) : "");
    const bool special = progress_->kind(series_) != game::ArcadeProgress::Kind::Normal;
    w.screen().setText("COMMENT", title && !special && !challenges_ ? line(title + 1) : "");
    w.screen().setMultiline("COMMENT", true);
    showPicture(w, series_);
    w.screen().setTexture("IMAGEBOX2", challenges_ ? challenges_->series[size_t(series_)].picture.art
                                                   : "UI_ARCADE_IMAGE" + std::to_string(series_ + 1));
}

ArcadeScreens::Choice ArcadeScreens::stepRaces(play::FrontEndWindow& w, frontend::UiCode code) {
    showRace(w);
    if (code == frontend::UiCode::Back) return Choice::Back;
    if (code != frontend::UiCode::Select) return Choice::None;
    return progress_->locked(series_, race_) ? Choice::Locked : Choice::Enter;
}

void ArcadeScreens::releaseViews() {
    turntable_.reset();
    map_.reset();
    if (picture_) picture_->release();
}

} // namespace engstrom
