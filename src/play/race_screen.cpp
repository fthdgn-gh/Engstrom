#include "play/race_screen.h"

#include "assets/car/car_defs.h"
#include "assets/car/car_tool_settings.h"
#include "assets/frontend/game_text.h"
#include "assets/frontend/high_scores.h"
#include "assets/frontend/languages.h"
#include "assets/track/district.h"
#include "assets/track/intro_camera.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/hud/accessibility.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace play {

namespace {

constexpr const char* kMapTitleFont = "concielian12";

// The district's name, and that of the one joined to it.
std::string districtTitle(const std::string& track) {
    const auto names = assets::readByTrack("districts.toml");
    const auto name = [&](const std::string& t) {
        const auto it = names.find(core::toLower(t));
        return core::toUpper(it == names.end() ? t : it->second);
    };
    const std::string joined = assets::joinedTrack(track);
    return joined.empty() ? name(track) : name(track) + " / " + name(joined);
}

} // namespace

RaceScreen::RaceScreen(gfx::Device& device, const ScreenSettings& o, const scene::TrackModel* track, RaceDriver* driver,
                       const game::RaceSpec* race, const SprintSeries* series, game::RespectFeed* respect)
    : respect_(respect),
      driver_(driver),
      width_(o.layoutWidth()),
      height_(float(o.windowHeight)),
      device_(&device),
      gameDir_(o.gameDir),
      options_(o) {
    series_ = series;
    // (A replay keeps the live race's respect for its results.)
    if (respect_ && !(driver && driver->replaying())) respect_->start();
    if (race) raceType_ = race->type;
    freeRoam_ = race && race->freeRoam;
    std::string window = o.uiWindow;
    watcher_ = window == "hud_spectator";
    // The HUD window by race type (race-hud.md, "Who fills it"): sprints
    // hud_sprint, the challenges (TimedLap, PerfectLap, Speed) and a custom
    // race's SOLO run hud_solo.
    // Split screen: hud_split, a half for each player (docs/formats/split-screen.md).
    if (window.empty() && driver && !o.debugHud && driver->session().seats() > 1) window = "hud_split";
    if (window.empty() && driver && !o.debugHud) {
        const bool challenge = driver->session().challenge() != game::RaceSession::Challenge::None;
        window = race && race->heats()             ? "hud_sprint"
                 : race && race->type == "ShowOff" ? "hud_cruise"
                 : challenge                       ? "hud_solo"
                 : race && (race->type == "Solo" || race->type == "TestDrive")
                     ? "hud_solo"  // a custom race's SOLO run, the career's test drive
                     : "hud_race";
    }
    if (!window.empty()) {
        screen_ = std::make_unique<scene::UiScreen>(device, o.gameDir, window);
        if (o.uiAnchored) screen_->setLayout(scene::UiScreen::Layout::Anchored);
        if (o.uiScaledText) screen_->setTextSize(scene::UiScreen::TextSize::Scaled);
        // Past 16:9 the HUD's corners keep to the screen's (docs/port/frontend.md).
        screen_->setWideEdges(true);
        if (driver) screen_->setHudSize(game::accessibility().hudSize);
    }
    // The race map in the window's MAP3D element (hud_race and the like).
    if (screen_ && driver && track && screen_->window().find("MAP3D")) {
        try {
            raceMap_ = driver->roadLines().empty()
                           ? std::make_unique<scene::RaceMap>(device, o.gameDir, track->world())
                           : std::make_unique<scene::RaceMap>(device, o.gameDir, driver->roadLines());
            if (const gfx::Atmosphere* atm = track->atmosphere()) raceMap_->setLights(*atm);
            screen_->setView("MAP3D", [this](gfx::Device& d, const scene::UiScreen::ViewRect& r) {
                raceMap_->draw(d, r.rect, r.screenWidth, r.screenHeight, r.aspect, driver_->position(),
                               driver_->forward(), driver_->mapMarkers());
            });
        } catch (const std::exception& e) {
            core::logWarning(std::string("no race map: ") + e.what());
        }
    }
    // (A LAN watcher's hud_spectator has no HUD of its own: the game's text only.)
    if (screen_ && driver && track && !watcher_) openRaceHud(o, *track, race);
    if (watcher_) {
        core::GameFiles files(o.gameDir);
        files.mount("scripts.dat");
        strings_ = assets::readGameText(files);
    }
    if (screen_ && split()) blank_ = std::make_unique<scene::UiScreen>(device, o.gameDir, "blank_split");
    // TRACK MAP off: the game hides every element whose name has "MAP".
    if (!o.trackMap) hideMap();
    if (screen_ && race && race->freeRoam) {
        if (driver && track && !driver->roadLines().empty()) {
            scene::RoadLines roads = driver->roadLines();
            toMap_ = o.city.value_or(core::Mat4::identity());
            for (auto& road : roads) {
                for (auto& p : road) {
                    const core::Vec3 at = toMap_.transformPoint({p[0], p[1], p[2]});
                    p = {at.x, at.y, at.z};
                }
            }
            districtMap_ = std::make_unique<scene::DistrictMap>(device, roads);
            districtName_ = o.city ? "ANGEL CITY" : districtTitle(track->track());
        }
        // No laps, no records (a mod's HUD may add its own panels to them).
        for (const assets::UiElement& e : screen_->window().elements) {
            const std::string id = core::toUpper(e.id);
            for (const char* part : {"TIME", "RECORD", "WORLD", "BEST", "CURRENT", "SPLIT", "WRONGWAY"}) {
                if (id.find(part) != std::string::npos) screen_->setVisible(e.id, false);
            }
        }
    }
    if (driver && (o.debugHud || (!raceHud_ && !watcher_))) debugHud_ = std::make_unique<Hud>(device);
    hudTime_ = driver ? driver->time() : 0.0f;
}

void RaceScreen::hideMap() {
    if (!screen_) return;
    for (const assets::UiElement& e : screen_->window().elements) {
        if (core::toUpper(e.id).find("MAP") == std::string::npos) continue;
        screen_->setVisible(e.id, false);
        mapHidden_.push_back(e.id);
    }
}

// Sprints have no arrow, the speed challenge no text; a LAN watcher
// (hud_spectator) neither: it drives nothing.
bool RaceScreen::aidArrow(bool driverAids) const {
    return raceType_ != "Sprint" && !freeRoam_ && driverAids && !watcher_;
}

bool RaceScreen::aidText(bool driverAids) const {
    return raceType_ != "Speed" && !freeRoam_ && driverAids && !watcher_;
}

void RaceScreen::setOptions(bool kph, bool trackMap, bool driverAids) {
    if (raceHud_ && driver_ && (kph != options_.kph || driverAids != options_.driverAids)) {
        raceHud_->setPlayerOptions(driver_->session(), !kph, aidArrow(driverAids), aidText(driverAids));
        if (secondHud_) secondHud_->setPlayerOptions(driver_->session(), !kph, aidArrow(driverAids), false);
    }
    // TRACK MAP back on shows what turning it off hid (what the game does
    // mid-race: open).
    if (trackMap != options_.trackMap) {
        if (!trackMap) {
            hideMap();
        } else if (screen_) {
            for (const std::string& id : mapHidden_) screen_->setVisible(id, true);
            mapHidden_.clear();
        }
    }
    options_.kph = kph;
    options_.trackMap = trackMap;
    options_.driverAids = driverAids;
}

void RaceScreen::openRaceHud(const ScreenSettings& o, const scene::TrackModel& track, const game::RaceSpec* race) {
    core::GameFiles files(o.gameDir);
    files.mount("scripts.dat");
    std::vector<std::string> strings;
    strings = assets::readGameText(files);
    strings_ = strings;
    game::RaceHud::Options hud;
    hud.mph = !o.kph;
    // (Show Off: type 4, kept; SOLO's record panel stays.)
    hud.fadeRecords = !race || (race->type != "Sprint" && race->type != "ShowOff" && race->type != "Solo" &&
                                race->type != "TestDrive");
    hud.aidArrow = aidArrow(o.driverAids);
    hud.splits = !race || race->type != "Sprint";
    hud.countdown = !freeRoam_;
    hud.feed = !race || race->type == "Circuit" || race->type == "P2P";
    hud.aidText = aidText(o.driverAids);
    hud.sprint = race && race->type == "Sprint";
    hud.heats = 0;  // (a speed sprint has none)
    if (series_) {
        hud.heat = series_->heat;
        hud.heats = series_->heats;
    }
    if (auto defs = assets::loadCarDefs(files)) {
        carDefs_ = std::make_unique<assets::CarDefs>(std::move(*defs));
        const assets::CarDefs& carDefs = *carDefs_;
        if (o.hudColour >= 0 && size_t(o.hudColour) < carDefs.dialColours.size()) {
            const assets::DialColour& c = carDefs.dialColours[size_t(o.hudColour)];
            std::copy(c.panel, c.panel + 3, hud.panel);
            std::copy(c.text, c.text + 3, hud.text);
        } else if (o.hudOwnColours) {
            std::copy(o.hudPanel, o.hudPanel + 3, hud.panel);
            std::copy(o.hudText, o.hudText + 3, hud.text);
        }
    }
    if (!o.records.empty()) {
        std::ifstream in(o.records, std::ios::binary);
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        try {
            // The records follow the game's route table, kept in the port's
            // config next to the executable.
            const auto records = assets::parseHighScores(data);
            const std::vector<std::string> routes = assets::readRouteList();
            if (routes.empty()) throw std::runtime_error("no config/record-routes.toml");
            for (size_t i = 0; i < routes.size() && i < records.size(); ++i) {
                if (core::toLower(routes[i]) != core::toLower(track.world())) continue;
                if (race && race->type == "ShowOff") {
                    hud.topScore = int(records[i].time);  // a cruise route keeps its top score there
                } else if (records[i].set()) {
                    hud.lapRecord = records[i].time;
                }
            }
            core::logInfo("lap record for " + track.world() + ": " +
                          (hud.lapRecord < 300.0f ? game::formatRaceTime(hud.lapRecord) : "none"));
        } catch (const std::exception& e) {
            core::logWarning(std::string("lap records: ") + e.what());
        }
    }
    hudWindow_ = std::make_unique<HudWindow>(*screen_);
    if (split()) {
        // Each player their half, player 1's units and aids for both; no
        // race feed, split times or aid text (docs/formats/split-screen.md).
        hud.feed = hud.splits = hud.aidText = false;
        hud.fadeRecords = false;
        hud.splitSeat = 1;
        secondWindow_ = std::make_unique<game::SeatWindow>(*hudWindow_);
        secondHud_ = std::make_unique<game::RaceHud>(*secondWindow_, strings, hud);
        secondHud_->open(driver_->session(), driver_->session().seatIndex(1));
        hud.splitSeat = 0;
    }
    std::copy(hud.panel, hud.panel + 3, hudPanel_);
    std::copy(hud.text, hud.text + 3, hudText_);
    raceHud_ = std::make_unique<game::RaceHud>(*hudWindow_, std::move(strings), hud);
    for (int i = 0; i < driver_->session().carCount(); ++i) raceHud_->setCarColour(i, driver_->carColour(i));
    raceHud_->open(driver_->session(), driver_->viewedIndex());
}

bool RaceScreen::split() const {
    return driver_ && driver_->session().seats() > 1;
}

namespace {

// The game's text line `i`, or "".
std::string line(const std::vector<std::string>& strings, size_t i) {
    return i < strings.size() ? strings[i] : std::string();
}

// The finish screens' respect (docs/formats/race-hud.md, "Respect at the
// finish"): "+n" in green above 0, else "n" in red.
void showRespect(scene::UiScreen& s, const std::string& id, float value) {
    // The sign and colour by the value itself, the number truncated: a
    // flight's last fraction reads a green "+0".
    static constexpr float kGreen[4] = {0x32 / 255.0f, 1, 0x32 / 255.0f, 1};
    static constexpr float kRed[4] = {1, 0x32 / 255.0f, 0x32 / 255.0f, 1};
    const std::string number = std::to_string(int(value));
    s.setText(id, value > 0.0f ? "+" + number : number);
    const game::Accessibility& a = game::accessibility();
    s.setTextColour(id,
                    (value > 0.0f ? a.colour(game::Signal::Good, kGreen) : a.colour(game::Signal::Bad, kRed)).data());
}

constexpr size_t kTextCarCollection = 297, kTextBestCar = 298;

} // namespace

void RaceScreen::finish(gfx::Device& device, float opened) {
    // The player's finish: the camera's cut makes the HUD swap hud_race for
    // hud_race_complete; after 5 s the game asks for hud_race_results
    // (docs/formats/race-hud.md, "The finish").
    const game::RaceSession& session = driver_->session();
    const int player = session.playerIndex();
    if (!session.over() || !raceHud_) return;
    const float now = driver_->time();
    if (series_) {
        if (!results_) {
            finishedAt_ = now;
            results_ = std::make_unique<scene::UiScreen>(device, gameDir_, "hud_sprint_results");
            resultsJustOpened_ = Results::Sprint;
            if (options_.uiAnchored) results_->setLayout(scene::UiScreen::Layout::Anchored);
            if (options_.uiScaledText) results_->setTextSize(scene::UiScreen::TextSize::Scaled);
            results_->setTextGrowth(game::accessibility().menuText);
            resultsOpened_ = opened;
            for (const char* id : {"LARGE", "NEXTHEAT"}) results_->setVisible(id, false);
            // A sprint's respect so far (its best car and collection come
            // as the results close).
            showFinishRespect(*results_, respect_ ? respect_->estimate() : 0);
        }
        fillSprintResults();
        return;
    }
    if (finishedAt_ < 0.0f && session.seats() > 1) {
        // Split screen has no hud_race_complete: once both players are in,
        // the results (docs/formats/split-screen.md, "Race end").
        finishedAt_ = now - 5.0f;
    }
    if (finishedAt_ < 0.0f) {
        finishedAt_ = now;
        completeOpened_ = opened;
        complete_ = std::make_unique<scene::UiScreen>(device, gameDir_, "hud_race_complete");
        if (options_.uiAnchored) complete_->setLayout(scene::UiScreen::Layout::Anchored);
        if (options_.uiScaledText) complete_->setTextSize(scene::UiScreen::TextSize::Scaled);
        complete_->setTextGrowth(game::accessibility().menuText);
        // When it opens: "WINNER" (81) for first place, else "RACE
        // OVER" (82); the place as a digit, its suffix (37..40) and " place" (41).
        const int place = player >= 0 ? session.car(player).place : 0;
        if (player < 0) {
            // A watched race: "RACE OVER" (82), no place.
            complete_->setText("MSG", line(strings_, 82));
            complete_->setText("POS", "");
        } else if (const game::ShowOff* so = session.showOff()) {
            // Show Off's time up: "TIME UP" (83) and the score.
            complete_->setText("MSG", line(strings_, 83));
            complete_->setText("POS", line(strings_, 176) + " " + core::withThousands(int(so->score())));
        } else if (session.challenge() != game::RaceSession::Challenge::None) {
            // A challenge: "CHALLENGE FAILED" (382), or
            // "CHALLENGE COMPLETED" (381) over the best lap.
            const bool failed = session.challengeFailed();
            complete_->setText("MSG", line(strings_, failed ? 382 : 381));
            complete_->setText("POS", failed ? "" : game::formatRaceTime(session.car(player).race.bestLap()));
        } else {
            const bool out = player >= 0 && session.car(player).out;
            complete_->setText("MSG", out ? assets::portText("elimination.out") : line(strings_, place == 1 ? 81 : 82));
            const size_t suffix = place == 1 ? 37 : place == 2 ? 38 : place == 3 ? 39 : 40;
            complete_->setText("POS", std::to_string(place) + line(strings_, suffix) + line(strings_, 41));
        }
        // A career race's respect: the race's, then the best car's and the
        // car collection's each on its own line (when not 0), flying into it.
        respectAtFinish_ = respect_ && respect_->shownAtFinish();
        if (respectAtFinish_) {
            respectTotal_ = float(respect_->estimate());
            respectBestCar_ = float(respect_->bestCar());
            respectCollection_ = float(respect_->collection());
            bestCarLine_ = respectBestCar_ != 0.0f;
            collectionLine_ = respectCollection_ != 0.0f;
            bestCarHold_ = collectionHold_ = 1.0f;
            respectDelay_ = bestCarLine_ || collectionLine_ ? 1.5f : 0.0f;
            respectBlink_ = 0;
            respectFinal_ = respect_->estimate() + respect_->bestCar() + respect_->collection();
            respectClock_ = now;
            if (collectionLine_ && sound_) sound_("CLICK");
            for (const char* id : {"RESPMSG", "RESPCOUNTER"}) complete_->setText(id, "");
        } else {
            for (const char* id : {"RESPECT_ICON", "COUNTER", "RESPMSG", "RESPCOUNTER"})
                complete_->setVisible(id, false);
        }
    }
    // The window's 5 s start once the respect lines are in.
    if (complete_ && respectAtFinish_) {
        const float seconds = now - respectClock_;
        respectClock_ = now;
        if (respectLines(seconds)) finishedAt_ = now;
    }
    const float left = 5.0f - (now - finishedAt_);
    if (complete_ && left >= 0.0f) {
        // The place fades out over the timer's last 2 to 1 s (the WINNER stays).
        if (left < 2.0f) complete_->setAlpha("POS", std::clamp(left - 1.0f, 0.0f, 1.0f));
        return;
    }
    if (const game::ShowOff* so = session.showOff()) {
        // hud_cruise_results when it opens: the final score, RETRY,
        // REPLAY, CONTINUE (its top score checked as a record: TrackSession).
        if (!results_) {
            results_ = std::make_unique<scene::UiScreen>(device, gameDir_, "hud_cruise_results");
            if (options_.uiAnchored) results_->setLayout(scene::UiScreen::Layout::Anchored);
            if (options_.uiScaledText) results_->setTextSize(scene::UiScreen::TextSize::Scaled);
            results_->setTextGrowth(game::accessibility().menuText);
            resultsOpened_ = opened;
            complete_.reset();
            for (const char* id : {"MPLAY1", "MPLAY2", "MPLAY3"}) results_->setVisible(id, false);
            showFinishRespect(*results_, respectFinal_);
            results_->setText("SCORE", core::withThousands(int(so->score())));
            resultsJustOpened_ = Results::ShowOff;
            results_->setSelected("MENU", 2);  // CONTINUE, as the other results
        }
        return;
    }
    const bool challenge = session.challenge() != game::RaceSession::Challenge::None;
    if (!results_ && challenge) {
        // hud_challenge_results when it opens: msg1 the verdict, msg2
        // why (by the finish reason), or the best lap (Speed: "WELL DONE").
        results_ = std::make_unique<scene::UiScreen>(device, gameDir_, "hud_challenge_results");
        if (options_.uiAnchored) results_->setLayout(scene::UiScreen::Layout::Anchored);
        if (options_.uiScaledText) results_->setTextSize(scene::UiScreen::TextSize::Scaled);
        results_->setTextGrowth(game::accessibility().menuText);
        resultsOpened_ = opened;
        complete_.reset();
        const bool failed = session.challengeFailed();
        results_->setText("msg1", line(strings_, failed ? 382 : 381));
        std::string why;
        switch (session.finishReason()) {
            case game::RaceSession::OutOfTime:
                why = line(strings_, 378);
                break;  // OUT OF TIME
            case game::RaceSession::Crashed:
                why = line(strings_, 377);
                break;  // CAR DAMAGED
            case game::RaceSession::TooSlow:
                why = line(strings_, 379);
                break;  // YOU ARE TOO SLOW
            case game::RaceSession::SpeedNotReached:
                why = line(strings_, 380);
                break;  // TARGET SPEED NOT REACHED
            default:
                why = session.challenge() == game::RaceSession::Challenge::Speed ||
                              session.challenge() == game::RaceSession::Challenge::FinishSpeed
                          ? line(strings_, 376)  // WELL DONE
                          : game::formatRaceTime(session.car(player).race.bestLap());
        }
        if (session.challenge() == game::RaceSession::Challenge::FinishSpeed) {
            // The speed over the line beside the one it asks, in the player's units.
            const float unit = options_.kph ? 1.609f : 1.0f;
            const int asked = int(std::lround(session.challengeTarget() * unit));
            int drove = int(session.lineSpeed() * unit);
            if (failed) drove = std::min(drove, asked - 1);
            why = assets::portText("challenges.line_speed") + ": " + std::to_string(drove) + " / " +
                  std::to_string(asked) + " " + line(strings_, options_.kph ? 1495 : 1494);
        }
        results_->setText("msg2", why);
        results_->setSelected("MENU", 2);  // CONTINUE, as the race results (not decoded)
        return;
    }
    if (challenge) return;
    if (!results_) {
        results_ = openRaceResults();
        resultsJustOpened_ = Results::Race;
        resultsOpened_ = opened;
        complete_.reset();
        // The respect earned is the career's (not shown in a quick or arcade race).
        showFinishRespect(*results_, respectFinal_);
        // RETRY, REPLAY, CONTINUE with CONTINUE highlighted (a gameplay
        // video; the game's default selection is not decoded); a career
        // race's has no RETRY.
        // (A championship's: REPLAY is on its standings.)
        if (career_ || lan_ || championship_) results_->eraseMenuItem("MENU", "restart");
        if (championship_) results_->eraseMenuItem("MENU", "replay");
        if (lan_) {
            results_->eraseMenuItem("MENU", "replay");
            const size_t line = lan_ == 1 ? 2007 : 2008;
            results_->setMenuItems("MENU", {line < strings_.size() ? strings_[line] : std::string()});
        }
        results_->setSelected("MENU", int(results_->menuActions("MENU").size()) - 1);
    }
    if (!standingsUp_) fillResults();
}

std::unique_ptr<scene::UiScreen> RaceScreen::openRaceResults() {
    auto s = std::make_unique<scene::UiScreen>(*device_, gameDir_, "hud_race_results");
    if (options_.uiAnchored) s->setLayout(scene::UiScreen::Layout::Anchored);
    if (options_.uiScaledText) s->setTextSize(scene::UiScreen::TextSize::Scaled);
    s->setTextGrowth(game::accessibility().menuText);
    return s;
}

std::vector<int> RaceScreen::places() const {
    std::vector<int> out;
    const game::RaceSession& session = driver_->session();
    for (int i = 0; i < session.carCount(); ++i) out.push_back(session.car(i).place);
    return out;
}

void RaceScreen::showStandings(const std::vector<int>& places) {
    // hud_race_results again, its rows the championship's: the points in the
    // time's place.
    if (!championship_ || !results_) return;
    game::Championship after = *championship_;
    after.add(places);
    results_ = openRaceResults();
    resultsOpened_ = hudOpened_;
    standingsUp_ = true;
    showFinishRespect(*results_, 0);
    results_->eraseMenuItem("MENU", "restart");
    results_->setSelected("MENU", int(results_->menuActions("MENU").size()) - 1);
    results_->setText("TITLE", after.over() ? assets::portText("championship.final")
                                            : assets::portText("championship.standings") + " " +
                                                  std::to_string(after.race()) + "/" + std::to_string(after.races()));
    const game::RaceSession& session = driver_->session();
    const std::vector<int> order = after.standings();
    for (int row = 0; row < 6; ++row) {
        const std::string n = std::to_string(row);
        const bool on = row < int(order.size()) && order[size_t(row)] < session.carCount();
        for (const char* id : {"POSBAR", "POS", "NAME", "TEAM", "CAR", "TIME"}) results_->setVisible(id + n, on);
        if (!on) continue;
        const int who = order[size_t(row)];
        const game::RaceSession::Car& c = session.car(who);
        const assets::CarDef* def = carDefs_ ? carDefs_->find(c.name) : nullptr;
        results_->setText("NAME" + n, c.driverName);
        results_->setText("TEAM" + n, c.crew <= 0 && !options_.crewName.empty()
                                          ? options_.crewName
                                          : line(strings_, 108 + size_t(std::max(0, c.crew))));
        results_->setText("CAR" + n, def ? def->displayName : c.name);
        results_->setText("TIME" + n,
                          std::to_string(after.points(size_t(who))) + " " + assets::portText("championship.points"));
    }
}

void RaceScreen::showFinishRespect(scene::UiScreen& s, int value) {
    const bool shown = respect_ && respect_->shownAtFinish();
    for (const char* id : {"RESPECT_ICON", "COUNTER"}) s.setVisible(id, shown);
    if (shown) showRespect(s, "COUNTER", float(value));
}

bool RaceScreen::respectLines(float seconds) {
    // hud_race_complete: after 1.5 s "Best Car" then "Car Collection", each
    // blinking for 1 s with its respect, which then flies into the total
    // (3 a second, as it shrinks) with a swoosh; then the total is exact.
    scene::UiScreen& s = *complete_;
    constexpr float kBlinkCycle = 0.3f, kBlinkOn = 0.15f, kRate = 3.0f;
    respectBlink_ += seconds;
    if (respectBlink_ > kBlinkCycle) respectBlink_ = 0;
    showRespect(s, "COUNTER", respectTotal_);
    if (respectDelay_ > 0.0f) {
        respectDelay_ -= seconds;
        return true;
    }
    const auto fly = [&](float& value, float& hold, bool& on, size_t text) {
        showRespect(s, "RESPCOUNTER", value);
        s.setText("RESPMSG", line(strings_, text));
        s.setVisible("RESPCOUNTER", true);
        if (hold > 0.0f) {
            hold -= seconds;
            s.setVisible("RESPMSG", respectBlink_ <= kBlinkOn);
            // (The game asks for the swoosh every update of the flight;
            // once a line here: open whether its sound restarts.)
            if (hold <= 0.0f && sound_) sound_("SWOOSH");
            return;
        }
        s.setVisible("RESPMSG", true);
        if (std::fabs(value) > 0.5f) {
            respectTotal_ += seconds * value * kRate;
            value -= value * seconds * kRate;
        } else {
            on = false;
        }
    };
    if (bestCarLine_) {
        fly(respectBestCar_, bestCarHold_, bestCarLine_, kTextBestCar);
        return true;
    }
    if (collectionLine_) {
        fly(respectCollection_, collectionHold_, collectionLine_, kTextCarCollection);
        return true;
    }
    respectTotal_ = float(respectFinal_);
    showRespect(s, "COUNTER", float(respectFinal_));
    for (const char* id : {"RESPMSG", "RESPCOUNTER"}) s.setVisible(id, false);
    return false;
}

std::vector<int> RaceScreen::heatPoints() const {
    // A heat's points: 6, 4 and 2 for the first three (game-modes.md, "Sprint").
    const game::RaceSession& session = driver_->session();
    std::vector<int> points(size_t(session.carCount()), 0);
    for (int i = 0; i < session.carCount(); ++i) {
        const game::RaceSession::Car& c = session.car(i);
        if (c.finished && c.place >= 1 && c.place <= 3) points[size_t(i)] = 8 - 2 * c.place;
    }
    return points;
}

std::vector<float> RaceScreen::heatTimes() const {
    const game::RaceSession& session = driver_->session();
    std::vector<float> times(size_t(session.carCount()), 0.0f);
    for (int i = 0; i < session.carCount(); ++i) {
        if (session.car(i).finished) times[size_t(i)] = session.car(i).race.raceTime();
    }
    return times;
}

void RaceScreen::fillSprintResults() {
    // hud_sprint_results, when it opens and as it updates: four rows,
    // each a car's place, driver, crew, car and "points - (time)". In a heat
    // the finishing order with the points so far and the heat's time (GUESS:
    // which time the row shows); after the last, every car by its points,
    // ties by the total time.
    const game::RaceSession& session = driver_->session();
    const std::vector<int> heat = heatPoints();
    const std::vector<float> times = heatTimes();
    const bool last = series_->heat + 1 >= series_->heats;
    std::vector<int> order;
    std::vector<int> points(size_t(session.carCount()), 0);
    std::vector<float> total(size_t(session.carCount()), 0.0f);
    for (int i = 0; i < session.carCount(); ++i) {
        const size_t k = size_t(i);
        points[k] = (k < series_->points.size() ? series_->points[k] : 0) + heat[k];
        total[k] = (k < series_->times.size() ? series_->times[k] : 0.0f) + times[k];
    }
    if (last) {
        for (int i = 0; i < session.carCount(); ++i) {
            if (session.car(i).finished) order.push_back(i);
        }
        std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
            if (points[size_t(a)] != points[size_t(b)]) return points[size_t(a)] > points[size_t(b)];
            return total[size_t(a)] < total[size_t(b)];
        });
    } else {
        order.assign(size_t(session.finishers()), -1);
        for (int i = 0; i < session.carCount(); ++i) {
            const game::RaceSession::Car& c = session.car(i);
            if (c.finished && c.place >= 1 && c.place <= int(order.size())) order[size_t(c.place - 1)] = i;
        }
    }
    for (int row = 0; row < 4; ++row) {
        const std::string n = std::to_string(row);
        const bool inField = row < session.carCount();
        for (const char* id : {"POSBAR", "POS", "NAME", "TEAM", "CAR", "TIME"}) results_->setVisible(id + n, inField);
        const int who = row < int(order.size()) ? order[size_t(row)] : -1;
        if (who < 0) {
            for (const char* id : {"NAME", "TEAM", "CAR", "TIME"}) results_->setText(id + n, "");
            continue;
        }
        const game::RaceSession::Car& c = session.car(who);
        const assets::CarDef* def = carDefs_ ? carDefs_->find(c.name) : nullptr;
        results_->setText("NAME" + n, c.driverName);
        results_->setText("TEAM" + n, c.crew <= 0 && !options_.crewName.empty()
                                          ? options_.crewName
                                          : line(strings_, 108 + size_t(std::max(0, c.crew))));
        results_->setText("CAR" + n, def ? def->displayName : c.name);
        const float shown = last ? total[size_t(who)] : times[size_t(who)];
        results_->setText("TIME" + n, std::to_string(points[size_t(who)]) + " - (" + game::formatRaceTime(shown) + ")");
    }
}

void RaceScreen::fillResults() {
    // Refilled as cars finish: row i the
    // i-th finisher: driver, crew (english.txt 108 + crew), car and race
    // time; rows past the field hidden. Rows for cars still racing show
    // dashes (the game's TEAM column takes the time's); a crew race's and
    // a network race's are left blank (their rows' columns: open).
    const game::RaceSession& session = driver_->session();
    bool crewRace = false;  // (the player's crew mates racing)
    for (int i = 0; i < session.carCount(); ++i) {
        const game::RaceSession::Car& c = session.car(i);
        crewRace = crewRace || (c.crew == 0 && c.member != 0 && !c.player);
    }
    const bool dashes = !options_.network && !crewRace;
    // (An elimination fills it from the bottom.)
    std::vector<int> order(size_t(session.carCount()), -1);
    for (int i = 0; i < session.carCount(); ++i) {
        const game::RaceSession::Car& c = session.car(i);
        if (c.finished && c.place >= 1 && c.place <= int(order.size())) order[size_t(c.place - 1)] = i;
    }
    for (int row = 0; row < 6; ++row) {
        const std::string n = std::to_string(row);
        const bool inField = row < session.carCount();
        for (const char* id : {"POSBAR", "POS", "NAME", "TEAM", "CAR", "TIME"}) results_->setVisible(id + n, inField);
        const int who = row < int(order.size()) ? order[size_t(row)] : -1;
        if (who < 0) {
            results_->setText("NAME" + n, dashes ? "----------" : "");
            results_->setText("TEAM" + n, dashes ? "--:--:--" : "");
            results_->setText("CAR" + n, dashes ? "----------" : "");
            results_->setText("TIME" + n, dashes ? "--:--:--" : "");
            continue;
        }
        const game::RaceSession::Car& c = session.car(who);
        const assets::CarDef* def = carDefs_ ? carDefs_->find(c.name) : nullptr;
        results_->setText("NAME" + n, c.driverName);  // (the player's own name is in the save: not read)
        // (Split screen leaves the TEAM column empty.)
        results_->setText("TEAM" + n, session.seats() > 1 ? std::string()
                                      : c.crew <= 0 && !options_.crewName.empty()
                                          ? options_.crewName
                                          : line(strings_, 108 + size_t(std::max(0, c.crew))));
        results_->setText("CAR" + n, def ? def->displayName : c.name);
        results_->setText("TIME" + n, game::formatRaceTime(c.race.raceTime()));
    }
}

void RaceScreen::draw(gfx::Device& device, bool showHud, bool hideWindow, float opened) {
    hudOpened_ = opened;
    if (championship_ && !championshipTold_ && driver_ && !driver_->replaying() &&
        driver_->session().raceTime() > 0.0f) {
        championshipTold_ = true;
        notice(assets::portText("championship.menu") + " " + std::to_string(championship_->race() + 1) + "/" +
                   std::to_string(championship_->races()),
               4.0f);
    }
    if (debugHud_ && showHud) {
        debugHud_->draw(device, driver_->session(), driver_->recording(), driver_->replaying());
    }
    if (raceHud_) {
        const float seconds = std::max(0.0f, driver_->time() - hudTime_);
        raceHud_->update(driver_->session(), driver_->viewedIndex(), seconds);
        if (secondHud_) secondHud_->update(driver_->session(), driver_->session().seatIndex(1), seconds);
        // A career race's respect, while the race's own HUD is up.
        if (respect_ && !complete_ && !results_ && !driver_->replaying()) {
            respect_->update(driver_->session(), series_ ? &series_->points : nullptr, seconds);
            raceHud_->respect(*respect_, seconds);
        }
        hudTime_ = driver_->time();
    }
    if (driver_ && device_) finish(device, opened);
    if (results_) {
        if (showHud) results_->draw(device, width_, height_, opened - resultsOpened_);
        if (tapRow_ >= 0) tapDrawn_ = true;
        return;
    }
    if (complete_) {
        if (showHud) complete_->draw(device, width_, height_, opened - completeOpened_);
        return;
    }
    if (mapOpen_) {  // in the HUD's place, whose gauges it would cross
        drawDistrictMap(device);
        return;
    }
    if (screen_ && (showHud || !raceHud_) && !hideWindow) screen_->draw(device, width_, height_, opened);
    if (blank_ && hideWindow) blank_->draw(device, width_, height_, opened);
}

void RaceScreen::drawDistrictMap(gfx::Device& device) {
    const std::vector<scene::RaceMap::Marker> cars = driver_->mapMarkers();  // the player's last
    if (cars.empty()) return;
    // (Between the touch keys while they are there.)
    const bool touch = screen_ && screen_->touchForm();
    const float room[4] = {0.1f, 0.1f, 0.9f, 0.92f}, between[4] = {0.21f, 0.18f, 0.73f, 0.94f};
    districtMap_->draw(device, width_, height_, touch ? between : room, toMap_.transformPoint(driver_->position()),
                       toMap_.transformPoint(driver_->forward()) - toMap_.transformPoint({0, 0, 0}),
                       cars.back().colour);
    if (!screen_) return;
    const float white[4] = {1, 1, 1, 1};
    const float w = screen_->textWidth(width_, height_, kMapTitleFont, districtName_);
    screen_->drawText(device, width_, height_, kMapTitleFont, std::trunc((width_ - w) * 0.5f),
                      std::trunc(height_ * (touch ? 0.155f : 0.075f)), districtName_, white);
}

void RaceScreen::tap(float x, float y) {
    if (!results_) return;
    if (series_) {
        tapSelect_ = true;
        return;
    }
    for (const scene::UiScreen::Drawn& d : results_->drawn()) {
        if (d.row < 0 || x < d.x || x >= d.x + d.w || y < d.y || y >= d.y + d.h) continue;
        if (d.row == results_->selected("MENU")) {
            tapSelect_ = true;
        } else {
            results_->setSelected("MENU", d.row);
            tapRow_ = d.row, tapDrawn_ = false;
        }
        return;
    }
}

void RaceScreen::hover(float x, float y) {
    if (!results_ || series_) return;
    for (const scene::UiScreen::Drawn& d : results_->drawn()) {
        if (d.row < 0 || x < d.x || x >= d.x + d.w || y < d.y || y >= d.y + d.h) continue;
        if (d.row != results_->selected("MENU")) results_->setSelected("MENU", d.row);
        return;
    }
}

RaceScreen::Choice RaceScreen::menu(const input::Actions& ui) {
    // A press, not a hold: an action counts on the frame it starts (the
    // keys held when the window opens wait to be let go).
    const auto pressed = [&](const char* action, bool& held) {
        const bool now = ui.active(action);
        const bool press = now && !held;
        held = now;
        return press;
    };
    const bool left = pressed("LEFT", leftHeld_), right = pressed("RIGHT", rightHeld_);
    const bool up = pressed("UP", upHeld_), down = pressed("DOWN", downHeld_);
    bool select = pressed("SELECT", selectHeld_) || std::exchange(tapSelect_, false);
    if (!results_) return Choice::None;
    // A row a tap took, now drawn: chosen if it is still the one taken.
    if (tapRow_ >= 0 && tapDrawn_) {
        select = select || results_->selected("MENU") == tapRow_;
        tapRow_ = -1;
    }
    if (series_) {
        // hud_sprint_results' OK: NEXT HEAT shows, then the
        // next heat starts (restart_race); after the last heat it is over.
        if (!select) return Choice::None;
        if (series_->heat + 1 >= series_->heats) return Choice::Continue;
        if (!nextHeatShown_) {
            nextHeatShown_ = true;
            results_->setVisible("NEXTHEAT", true);
            return Choice::None;
        }
        return Choice::NextHeat;
    }
    const std::vector<std::string> actions = results_->menuActions("MENU");
    if (actions.empty()) return Choice::None;
    int item = std::clamp(results_->selected("MENU"), 0, int(actions.size()) - 1);
    // Along a horizontal menu with LEFT / RIGHT, a vertical one with UP / DOWN.
    const bool vertical = results_->verticalMenu("MENU");
    if (vertical ? up : left) item = std::max(0, item - 1);
    if (vertical ? down : right) item = std::min(int(actions.size()) - 1, item + 1);
    results_->setSelected("MENU", item);
    if (!select) return Choice::None;
    const std::string& action = actions[size_t(item)];
    if (action == "restart") return Choice::Retry;
    if (action == "replay") return Choice::Replay;
    if (action == "quit") return championship_ && !standingsUp_ ? Choice::Standings : Choice::Continue;
    core::logWarning("results menu: no action for \"" + action + "\"");
    return Choice::None;
}

} // namespace play
