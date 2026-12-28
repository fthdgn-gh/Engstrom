#include "career_host_screens.h"

#include "assets/frontend/high_scores.h"
#include "assets/frontend/languages.h"
#include "career_text.h"
#include "core/text.h"
#include "game/hud/accessibility.h"

#include <cstdio>

namespace engstrom {

namespace {

// docs/formats/career.md, "Hosting": the texts' colours (0xAARRGGBB).
constexpr uint32_t kWhite = 0xffffffff, kRed = 0xffbc381d, kDarkRed = 0xffba381d, kGrey = 0xff646432;

using Setting = game::career::Hosting::Setting;

const game::career::RouteRef* chosenRoute(const game::career::CareerData& d, const game::career::Hosting& h) {
    const game::career::CrewData& l = d.crews[size_t(h.location)];
    const auto& list = h.raceType == 4 ? l.circuits : h.raceType == 5 ? l.sprints : l.p2p;
    return h.route >= 0 && h.route < int(list.size()) ? &list[size_t(h.route)] : nullptr;
}

// "$3k", as the game writes a prize here; a mod's prices may need the rest: "$2.25k".
std::string thousands(int dollars) {
    char text[32];
    std::snprintf(text, sizeof text, "$%gk", double(dollars) / 1000.0);
    return text;
}

} // namespace

CareerHostScreens::CareerHostScreens(gfx::Device& device, std::string gameDir, const std::vector<std::string>& strings,
                                     bool widescreen)
    : device_(device), gameDir_(std::move(gameDir)), strings_(strings), widescreen_(widescreen) {}

CareerHostScreens::~CareerHostScreens() = default;

std::string CareerHostScreens::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

void CareerHostScreens::colour(play::FrontEndWindow& w, const char* id, uint32_t argb) const {
    if (argb == kRed || argb == kDarkRed) argb = game::accessibility().argb(game::Signal::Bad, argb);
    const float rgba[4] = {float((argb >> 16) & 0xff) / 255.0f, float((argb >> 8) & 0xff) / 255.0f,
                           float(argb & 0xff) / 255.0f, float(argb >> 24) / 255.0f};
    w.screen().setTextColour(id, rgba);
}

void CareerHostScreens::begin(game::career::Career& career, game::career::Date date) {
    // The criterion's kind is kept from the last setup (the game does not
    // reset it).
    const int criteriaType = hosting_ ? hosting_->criteriaType : 0;
    career_ = &career;
    hosting_ = std::make_unique<game::career::Hosting>(career, date);
    hosting_->criteriaType = criteriaType;
}

CareerHostScreens::Choice CareerHostScreens::refuse(int error) {
    refusal_ = error == 6   ? assets::portText("hosting.no-more-pinks")
               : error == 7 ? assets::portText("hosting.garage-full")
               : error == 9 ? assets::portText("hosting.no-pinks-yet")
               : error == 8 ? assets::portText("hosting.no-car")
                            : line(error == 5 ? 1996 : 476 + error);
    return Choice::Refused;
}

std::string CareerHostScreens::ruleText() const {
    switch (hosting_->rule) {
        case game::career::Hosting::Rule::Elimination:
            return assets::portText("hosting.elimination");
        case game::career::Hosting::Rule::Championship:
            return assets::portText("hosting.championship");
        case game::career::Hosting::Rule::PinkSlip:
            return line(141);
        default:
            return assets::portText("hosting.standard");
    }
}

std::string CareerHostScreens::cost() const {
    return hosting_ ? careerMoney(hosting_->trackCost()) : std::string();
}

int CareerHostScreens::create() {
    return hosting_ ? hosting_->create() : -1;
}

void CareerHostScreens::showMap(play::FrontEndWindow& w, bool route) {
    // The city; on the race and summary the chosen route on it. Open: the
    // setup's view centred on the location's district.
    if (!map_) map_ = std::make_unique<play::RoutePreview>(device_, gameDir_, widescreen_);
    std::string location;
    if (route) {
        const game::career::RouteRef* r =
            stop_ > 0 ? hosting_->stopRoute(stop_ - 1) : chosenRoute(career_->data(), *hosting_);
        const int id = r ? r->id : 0;
        location = id > 0 && size_t(id) < routes_.size() ? routes_[size_t(id)] : std::string();
    }
    map_->select(location);
    w.screen().setView("MAP3D", [this](gfx::Device& dev, const scene::UiScreen::ViewRect& r) {
        if (map_) map_->draw(dev, r);  // (releaseViews() may have let it go)
    });
}

void CareerHostScreens::animate(float seconds) {
    if (map_) map_->step(seconds);
}

// --- The meet's settings -------------------------------------------------------------

void CareerHostScreens::openSetup(play::FrontEndWindow& w) {
    if (!hosting_) return;
    // Each opening starts again from the defaults (the criterion's kind
    // kept).
    const int criteriaType = hosting_->criteriaType;
    hosting_ = std::make_unique<game::career::Hosting>(*career_, hosting_->date());
    hosting_->criteriaType = criteriaType;
    if (!setupFocus_) setupFocus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    w.screen().setText("CASH", careerMoney(career_->state().player.money));
    showMap(w, false);
    showSetup(w);
}

std::string CareerHostScreens::locationText(int location) const {
    const game::career::CareerData& d = career_->data();
    const game::career::CrewData& l = d.crews[size_t(location)];
    const std::string crew =
        location == 0 && !career_->playerCrew().name.empty() ? career_->playerCrew().name : line(108 + location);
    const int district = l.file.circuits.empty() ? 0 : d.districtOf(l.file.circuits[0].track);
    return crew + " (" + line(575 + district) + ")";
}

void CareerHostScreens::showSetup(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const game::career::Hosting& h = *hosting_;
    const int error = h.meetError();
    // The location: its crew (the player's own name for theirs) and the
    // district of its first circuit.
    s.setText("TYPETEXT", line(140 + h.meetType));
    s.setText("LOCATIONTEXT", locationText(h.location));
    colour(w, "LOCATIONTEXT", error == 1 ? kRed : kWhite);
    s.setText("BHPTEXT", line(604 + h.carClass) + " (" + std::to_string(careerClassLow(h.carClass)) + " - " +
                             std::to_string(careerClassHigh(h.carClass)) + line(484) + ")");
    s.setText("CRITERIATYPETEXT", line(184 + h.criteriaType));
    s.setText("CRITERIATEXT", h.criteriaType == 1 ? line(188 + h.country)
                              : h.criteriaType == 2
                                  ? career_->data().makeText(h.make, [this](int n) { return line(n); })
                                  : line(164));
    const uint32_t criterion = error == 5 ? kDarkRed : kWhite;
    for (const char* id : {"BHPTEXT", "CRITERIATYPETEXT"}) colour(w, id, criterion);
    colour(w, "CRITERIATEXT", h.criteriaType == 0 ? kGrey : criterion);
    s.setText("COSTVALUE", careerMoney(h.trackCost()));
    s.setText("CASHVALUE", careerMoney(career_->state().player.money));
    colour(w, "CASHVALUE", error == 2 ? kRed : kWhite);
    const int coming = h.attendance();
    s.setText("ATTENDANCE", std::to_string(coming));
    colour(w, "ATTENDANCE", coming < h.crewsNeeded() ? kRed : kWhite);
    for (const std::string& id : setupFocus_->buttons()) s.setHighlighted(id, setupFocus_->focused(id));
}

CareerHostScreens::Choice CareerHostScreens::stepSetup(play::FrontEndWindow& w, frontend::UiCode code,
                                                       frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!hosting_ || !setupFocus_) return Choice::None;
    if (code == C::Up || code == C::Down) {
        if (setupFocus_->step(code)) showSetup(w);
        return Choice::None;
    }
    if (code == C::Left || code == C::Right) {
        // Every press clicks, changed or not.
        sounds.play("CLICK");
        const int delta = code == C::Left ? -1 : 1;
        const auto& f = *setupFocus_;
        if (f.focused("Type")) hosting_->change(Setting::MeetType, delta);
        if (f.focused("Location")) hosting_->change(Setting::Location, delta);
        if (f.focused("CriteriaType")) hosting_->change(Setting::CriteriaType, delta);
        if (f.focused("Criteria")) hosting_->change(Setting::Criteria, delta);
        if (f.focused("carclass")) hosting_->change(Setting::CarClass, delta);
        showSetup(w);
        if (f.focused("Location")) showMap(w, false);
        return Choice::None;
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Cancel;
    }
    if (code != C::Select) return Choice::None;
    sounds.play("CLICK");
    if (const int error = hosting_->meetError()) return refuse(error);
    return Choice::Next;
}

// --- The race ------------------------------------------------------------------------

void CareerHostScreens::openRace(play::FrontEndWindow& w) {
    if (!hosting_) return;
    hosting_->startRace();
    if (!raceFocus_) raceFocus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    // RACE TYPE, which the layout leads nowhere, is chosen where mods offer
    // more than the game's own.
    const bool rules = hosting_->rules().size() > 1;
    raceFocus_->setNeighbour("Route", frontend::UiCode::Up, rules ? "Type" : "");
    raceFocus_->setNeighbour("Type", frontend::UiCode::Down, "Route");
    raceFocus_->focus(rules ? "Type" : "Route");
    w.screen().setText("CASH", careerMoney(career_->state().player.money));
    routes_ = assets::readNumberedList("record-routes.toml");
    openStop(w, 0);
}

void CareerHostScreens::openStop(play::FrontEndWindow& w, size_t stop) {
    scene::UiScreen& s = w.screen();
    stop_ = stop;
    s.setText("TITLE",
              s.caption(12) +
                  (stop > 0 ? "  " + std::to_string(stop + 1) + "/" + std::to_string(hosting_->races) : std::string()));
    // The rows' own names (CREWNUM's follows the race type).
    s.setText("Type", stop > 0 ? "" : s.caption(13));
    s.setText("Route", stop > 0 ? assets::portText("hosting.location") : s.caption(3));
    s.setText("Laps", s.caption(stop > 0 ? 3 : 4));
    if (stop > 0) raceFocus_->focus("Route");
    showMap(w, true);
    stop > 0 ? showStop(w) : showRace(w);
}

std::string CareerHostScreens::lapsText(int laps, float km) const {
    // Miles: x 0.625, as the game's.
    const float distance = float(laps) * km;
    char text[64];
    if (miles_)
        std::snprintf(text, sizeof text, "%d (%.1fm)", laps, double(distance * 0.625f));
    else
        std::snprintf(text, sizeof text, "%d (%.1fkm)", laps, double(distance));
    return text;
}

void CareerHostScreens::showStop(play::FrontEndWindow& w) {
    // A later race: its district on ROUTE's row, its route on LAPS', its laps
    // on CREW NUMBER's.
    scene::UiScreen& s = w.screen();
    const game::career::Hosting& h = *hosting_;
    const game::career::Hosting::Stop& stop = h.stops[stop_ - 1];
    const int circuits = int(career_->data().crews[size_t(stop.location)].circuits.size());
    s.setText("TYPETEXT", "");
    s.setText("ROUTETEXT", locationText(stop.location));
    const int p2p = stop.route - circuits;
    const bool reversed = p2p >= 0 ? p2p > 0 : stop.route > 3;
    s.setText("LAPSTEXT", (p2p >= 0 ? line(143) : std::to_string(reversed ? stop.route - 3 : stop.route + 1)) +
                              (reversed ? " (" + line(127) + ")" : ""));
    const game::career::RouteRef* r = h.stopRoute(stop_ - 1);
    s.setText("CREWNUM", s.caption(4));
    s.setText("NUMCREWTEXT", lapsText(h.stopLaps(stop_ - 1), r ? r->km : 0.0f));
    colour(w, "ROUTETEXT", h.mayHost(stop.location) ? kWhite : kRed);  // (as on the meet's own page)
    colour(w, "LAPSTEXT", kWhite);
    colour(w, "NUMCREWTEXT", h.stopCircuit(stop_ - 1) ? kWhite : kGrey);
    s.setText("COSTVALUE", careerMoney(h.trackCost()));
    s.setText("CASHVALUE", careerMoney(career_->state().player.money));
    colour(w, "CASHVALUE", h.raceError() == 2 ? kRed : kWhite);
    for (const std::string& id : raceFocus_->buttons()) s.setHighlighted(id, raceFocus_->focused(id));
}

std::string CareerHostScreens::routeText(bool shortForm) const {
    // "1", "1 (Reversed)" (point-to-point); others "n", past the fourth the
    // reversed ones counted again. The summary writes " R".
    const game::career::Hosting& h = *hosting_;
    const std::string reversed = shortForm ? " R" : " (" + line(127) + ")";
    if (h.raceType == 3) return "1" + std::string(h.route > 0 ? reversed : "");
    return h.route <= 3 ? std::to_string(h.route + 1) : std::to_string(h.route - 3) + reversed;
}

void CareerHostScreens::showRace(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const game::career::Hosting& h = *hosting_;
    const bool sprint = h.raceType == 5, circuit = h.raceType == 4;
    if (h.championship()) hosting_->proposeStops(routes_);
    s.setText("TYPETEXT", h.rules().size() > 1 ? ruleText() : line(140 + h.raceType));
    s.setText("ROUTETEXT", routeText(false));
    colour(w, "ROUTETEXT", sprint ? kGrey : kWhite);
    s.setText("LAPSTEXT", lapsText(circuit ? h.laps() : 1, h.routeKm()));
    colour(w, "LAPSTEXT", circuit && !h.elimination() ? kWhite : kGrey);
    // A sprint takes one driver a crew.
    if (sprint || h.oneDriver()) hosting_->drivers = 1;
    if (h.pinkSlip()) {
        // CREW NUMBER is the crew to race.
        const int error = h.raceError();
        s.setText("CREWNUM", assets::portText("hosting.rival"));
        s.setText("NUMCREWTEXT", line(108 + h.rival));
        colour(w, "NUMCREWTEXT", error == 6 || error == 9 ? kRed : kWhite);
    } else if (h.championship()) {
        // ... or a championship's races.
        s.setText("CREWNUM", assets::portText("championship.races"));
        s.setText("NUMCREWTEXT", std::to_string(h.races));
        colour(w, "NUMCREWTEXT", kWhite);
    } else {
        s.setText("CREWNUM", s.caption(5));  // its own
        s.setText("NUMCREWTEXT", line(491 + h.drivers));
        colour(w, "NUMCREWTEXT", sprint || h.elimination() ? kGrey : kWhite);
    }
    // "1st $3,000", "2nd ...", "3rd ...".
    const auto prizes = h.shownPrizes();
    for (int i = 0; i < 3; ++i) {
        s.setText("PRIZEMONEYTEXT" + std::to_string(i + 1),
                  h.pinkSlip() ? (i == 0 ? line(141) : std::string())
                               : std::to_string(i + 1) + line(37 + i) + " $" + core::withThousands(prizes[size_t(i)]));
    }
    s.setText("COSTVALUE", careerMoney(h.trackCost()));
    s.setText("CASHVALUE", careerMoney(career_->state().player.money));
    colour(w, "CASHVALUE", h.raceError() == 2 ? kRed : kWhite);
    const int coming = h.attendance();
    s.setText("ATTENDANCE", std::to_string(coming));
    colour(w, "ATTENDANCE", coming < h.crewsNeeded() ? kRed : kWhite);
    for (const std::string& id : raceFocus_->buttons()) s.setHighlighted(id, raceFocus_->focused(id));
}

CareerHostScreens::Choice CareerHostScreens::stepRace(play::FrontEndWindow& w, frontend::UiCode code,
                                                      frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!hosting_ || !raceFocus_) return Choice::None;
    if (stop_ > 0) {
        if (code == C::Up || code == C::Down) {
            const char* const rows[] = {"Route", "Laps", "Crewnum"};
            int row = raceFocus_->focused("Crewnum") ? 2 : raceFocus_->focused("Laps") ? 1 : 0;
            row = std::clamp(row + (code == C::Up ? -1 : 1), 0, 2);
            raceFocus_->focus(rows[row]);
            showStop(w);
        } else if (code == C::Left || code == C::Right) {
            sounds.play("CLICK");
            using S = game::career::Hosting::StopSetting;
            const S row = raceFocus_->focused("Route") ? S::Location : raceFocus_->focused("Laps") ? S::Route : S::Laps;
            hosting_->changeStop(stop_ - 1, row, code == C::Left ? -1 : 1);
            showStop(w);
            if (row != S::Laps) showMap(w, true);
        } else if (code == C::Back) {
            sounds.play("CLICK");
            openStop(w, stop_ - 1);
        } else if (code == C::Select) {
            sounds.play("CLICK");
            if (const int error = hosting_->stopError(stop_ - 1)) return refuse(error);
            if (stop_ >= hosting_->stops.size()) return Choice::Next;
            openStop(w, stop_ + 1);
        }
        return Choice::None;
    }
    if (code == C::Up || code == C::Down) {
        if (raceFocus_->step(code)) showRace(w);
        return Choice::None;
    }
    if (code == C::Left || code == C::Right) {
        sounds.play("CLICK");
        const int delta = code == C::Left ? -1 : 1;
        const auto& f = *raceFocus_;
        const int route = hosting_->route;
        if (f.focused("Type"))
            hosting_->change(hosting_->rules().size() > 1 ? Setting::Rule : Setting::RaceType, delta);
        if (f.focused("Route")) hosting_->change(Setting::Route, delta);
        if (f.focused("Laps")) hosting_->change(Setting::Laps, delta);
        if (f.focused("Crewnum")) hosting_->change(Setting::Drivers, delta);
        if (f.focused("prize")) hosting_->change(Setting::Prize, delta);
        showRace(w);
        if (hosting_->route != route) showMap(w, true);
        return Choice::None;
    }
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Cancel;
    }
    if (code != C::Select) return Choice::None;
    sounds.play("CLICK");
    if (const int error = hosting_->raceError()) return refuse(error);
    if (hosting_->championship() && !hosting_->stops.empty()) {
        openStop(w, 1);
        return Choice::None;
    }
    return Choice::Next;
}

// --- The summary ---------------------------------------------------------------------

void CareerHostScreens::openSummary(play::FrontEndWindow& w) {
    if (!hosting_) return;
    stop_ = 0;  // (its map the meet's own race)
    w.screen().setText("CASH", careerMoney(career_->state().player.money));
    showMap(w, true);
    showSummary(w);
}

void CareerHostScreens::showSummary(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const game::career::Hosting& h = *hosting_;
    const game::career::CareerData& d = career_->data();
    const game::career::CrewData& l = d.crews[size_t(h.location)];
    const int district = l.file.circuits.empty() ? 0 : d.districtOf(l.file.circuits[0].track);
    s.setText("LOCATION", line(575 + district));
    s.setText("EVENT", h.championship() ? ruleText() + " (" + std::to_string(h.races) + ")"
                       : h.rule != game::career::Hosting::Rule::Standard ? ruleText()
                                                                         : line(140 + h.meetType));
    s.setText("RACE1TYPE", line(140 + h.raceType));
    s.setText("RACE1ROUTE", routeText(true));
    s.setText("RACE1LAPS", h.raceType == 4 ? std::to_string(h.laps()) : "-");
    s.setText("RACE1NUMCREW", h.pinkSlip() ? line(108 + h.rival) : std::to_string(h.drivers));
    const auto prizes = h.shownPrizes();
    const char* ids[3] = {"RACE11ST", "RACE12ND", "RACE13RD"};
    for (int i = 0; i < 3; ++i) s.setText(ids[i], h.pinkSlip() ? "" : thousands(prizes[size_t(i)]));
    s.setText("COSTVALUE", careerMoney(h.trackCost()));
    const int error = h.finalError();
    s.setText("CASHVALUE", careerMoney(career_->state().player.money));
    colour(w, "CASHVALUE", error == 2 ? kRed : kWhite);
    s.setText("ATTENDANCE", std::to_string(h.attendance()));
    colour(w, "ATTENDANCE", error == 4 ? kRed : kWhite);
}

CareerHostScreens::Choice CareerHostScreens::stepSummary(play::FrontEndWindow& w, frontend::UiCode code,
                                                         frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    (void)w;
    if (!hosting_) return Choice::None;
    if (code == C::Back) {
        sounds.play("CLICK");
        return Choice::Cancel;
    }
    if (code != C::Select) return Choice::None;
    sounds.play("CLICK");
    if (const int error = hosting_->finalError()) return refuse(error);
    return Choice::AskCreate;
}

void CareerHostScreens::releaseViews() {
    map_.reset();
}

} // namespace engstrom
