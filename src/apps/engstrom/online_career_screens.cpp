#include "online_career_screens.h"

// docs/formats/front-end.md, "Online career".

#include "career_text.h"
#include "core/text.h"
#include "game/career/career.h"

#include <algorithm>

namespace engstrom {

namespace {

using game::career::CareerField;
using game::career::kOnlineAny;

// english.txt lines.
constexpr int kNoCareer = 660, kNoCars = 665, kPublic = 691, kPrivate = 692, kBhp = 484, kTeams = 491,
              kCriteriaTypes = 184, kTerritories = 188, kNone = 164, kYes = 105, kNo = 106, kAny = 668, kWaiting = 667,
              kRacing = 666;

// The values' colours (0xAARRGGBB): yellow, red when the career cannot
// enter such a game.
constexpr uint32_t kYellow = 0xffecc003, kRed = 0xffbc381d;

void textColour(play::FrontEndWindow& w, const char* id, bool bad) {
    const uint32_t c = bad ? kRed : kYellow;
    const float f[4] = {float((c >> 16) & 0xff) / 255.0f, float((c >> 8) & 0xff) / 255.0f, float(c & 0xff) / 255.0f,
                        float(c >> 24) / 255.0f};
    w.screen().setTextColour(id, f);
}

// The buttons' fields.
struct Button {
    const char* id;
    CareerField field;
};
constexpr Button kButtons[] = {
    {"B_ACCESS", CareerField::Access},
    {"B_MIN_PLAYERS", CareerField::MinPlayers},
    {"B_STATUS", CareerField::Status},
    {"B_TEAM_RACE", CareerField::Team},
    {"B_UPPER_CLASS", CareerField::Upper},
    {"B_LOWER_CLASS", CareerField::Lower},
    {"B_CRITERIA_TYPE", CareerField::CriteriaType},
    {"B_CRITERIA", CareerField::Criteria},
    {"B_PINKSLIP", CareerField::PinkSlip},
    {"B_COLLISION", CareerField::Collision},
};

const Button* buttonOf(const std::string& id) {
    for (const Button& b : kButtons) {
        if (core::toUpper(id) == b.id) return &b;
    }
    return nullptr;
}

} // namespace

std::string OnlineCareerScreens::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

game::career::OnlineGarage OnlineCareerScreens::garage() const {
    game::career::OnlineGarage g;
    if (!career_) return g;
    const game::career::CareerState& s = career_->state();
    const game::career::CareerData& d = career_->data();
    for (const game::career::CarRecord& r : s.garage) {
        game::career::OnlineGarage::Car c;
        c.model = d.carIndex(r.id());
        c.carClass = d.classOf(r.bhp);
        if (c.model > 0 && size_t(c.model) < d.cars.size()) {
            c.territory = d.cars[size_t(c.model)].country;
            c.make = d.cars[size_t(c.model)].make;
        }
        g.cars.push_back(c);
    }
    g.crew = std::max(1, s.player.mateCount);
    g.full = int(s.garage.size()) >= game::career::kGarageSize;
    return g;
}

int OnlineCareerScreens::refused() const {
    if (!career_) return kNoCareer;
    return career_->state().garage.empty() ? kNoCars : 0;
}

std::string OnlineCareerScreens::classText(int carClass, bool high) const {
    // UPPER shows its class's top power, LOWER its bottom.
    return std::to_string(high ? careerClassHigh(carClass) : careerClassLow(carClass)) + " " + line(kBhp);
}

std::string OnlineCareerScreens::teamText(int team) const {
    return team == kOnlineAny ? line(kAny) : line(kTeams + std::clamp(team, 0, 3));
}

std::string OnlineCareerScreens::criteriaTypeText(int type) const {
    return type == kOnlineAny ? line(kAny) : line(kCriteriaTypes + std::clamp(type, 0, 3));
}

std::string OnlineCareerScreens::criteriaText(int type, int value) const {
    if (type == kOnlineAny || value == kOnlineAny) return line(kAny);
    const auto text = [this](int n) { return line(n); };
    switch (type) {
        case 1:
            return line(kTerritories + std::clamp(value, 0, 4));
        case 2:
            return career_ ? career_->data().makeText(value, text) : line(193 + std::clamp(value, 0, 17));
        case 3:
            return career_ ? career_->data().carText(value, text) : line(211 + std::clamp(value, 0, 52));
        default:
            return line(kNone);
    }
}

void OnlineCareerScreens::fitClasses(int& lower, int& upper) const {
    // The classes kept within the garage's: its best and weakest cars'.
    if (!career_) return;
    float best = 0, worst = 10000;
    for (const game::career::CarRecord& r : career_->state().garage) {
        best = std::max(best, r.bhp);
        worst = std::min(worst, r.bhp);
    }
    if (worst >= 10000) worst = 10;
    const game::career::CareerData& d = career_->data();
    game::career::fitClasses(lower, upper, d.classOf(best), d.classOf(worst));
}

void OnlineCareerScreens::save() const {
    if (!store_.save) return;
    assets::OnlineCareerChoices c = store_.load ? store_.load() : assets::OnlineCareerChoices{};
    c.create = {game_.access,       game_.team,     game_.lower,    game_.upper,
                game_.criteriaType, game_.criteria, game_.pinkSlip, game_.collision};
    c.search = {search_.minPlayers,   search_.status,   search_.team,     search_.lower,    search_.upper,
                search_.criteriaType, search_.criteria, search_.pinkSlip, search_.collision};
    store_.save(c);
}

// --- CREATE ---------------------------------------------------------------------------

void OnlineCareerScreens::openCreate(play::FrontEndWindow& w) {
    const assets::OnlineCareerChoices c = store_.load ? store_.load() : assets::OnlineCareerChoices{};
    game_ = {c.create[0], c.create[1], c.create[2], c.create[3], c.create[4], c.create[5], 0, c.create[7]};
    // (PINK SLIP is always NO on opening.)
    game_.team = std::clamp(game_.team, 1, 3);
    fitClasses(game_.lower, game_.upper);
    focus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    showCreate(w);
}

void OnlineCareerScreens::showCreate(play::FrontEndWindow& w) const {
    scene::UiScreen& s = w.screen();
    const game::career::OnlineCareerGame& c = game_;
    const game::career::OnlineGarage g = garage();
    s.setText("ACCESS", line(c.access ? kPrivate : kPublic));
    s.setText("TEAM_RACE", teamText(c.team));
    s.setText("UPPER_CLASS", classText(c.upper, true));
    s.setText("LOWER_CLASS", classText(c.lower, false));
    s.setText("CRITERIA_TYPE", criteriaTypeText(c.criteriaType));
    s.setText("CRITERIA", c.criteriaType == 0 ? line(kNone) : criteriaText(c.criteriaType, c.criteria));
    s.setText("PINKSLIP", line(c.pinkSlip ? kYes : kNo));
    s.setText("COLLISION", line(c.collision ? kYes : kNo));
    textColour(w, "TEAM_RACE", std::max(c.team, 1) > g.crew);
    const bool criterion = !game::career::hasCriterionCars(g, c.team, c.criteriaType, c.criteria);
    for (const char* id : {"CRITERIA", "CRITERIA_TYPE"}) textColour(w, id, criterion);
    const bool range = !game::career::hasQualifyingCars(g, c.team, c.lower, c.upper, c.criteriaType, c.criteria);
    for (const char* id : {"UPPER_CLASS", "LOWER_CLASS"}) textColour(w, id, range);
    textColour(w, "PINKSLIP", c.pinkSlip && g.full);
    if (!focus_) return;
    for (const std::string& id : focus_->buttons()) s.setHighlighted(id, focus_->focused(id));
    if (focus_->focused().empty()) return;
    const bool onSubmit = focus_->focused("B_SUBMIT");
    for (const char* id : {"ARROW1", "ARROW2", "CHANGETEXT"}) s.setVisible(id, !onSubmit);
    for (const char* id : {"SEL_BUT", "SEL_TEXT"}) s.setVisible(id, onSubmit);
}

OnlineCareerScreens::Ask OnlineCareerScreens::stepCreate(play::FrontEndWindow& w, frontend::UiCode code,
                                                         frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!focus_) return {};
    if (code == C::Back) {
        sounds.play("CLICK");
        return {Ask::Kind::Back, 0};
    }
    if (code == C::Up || code == C::Down) {
        if (focus_->step(code)) sounds.play("SELECT");
        showCreate(w);
        return {};
    }
    if (code == C::Left || code == C::Right) {
        if (const Button* b = buttonOf(focus_->focused())) {
            if (game::career::stepField(game_, b->field, code == C::Right ? 1 : -1)) sounds.play("CLICK");
        }
        showCreate(w);
        return {};
    }
    if (code != C::Select || !focus_->focused("B_SUBMIT")) return {};
    // A pink slip needs autosave on (the original's box has no text).
    if (game_.pinkSlip && store_.autosave && !store_.autosave()) return {Ask::Kind::Message, -1};
    if (const int problem = game::career::entryProblem(garage(), game_)) return {Ask::Kind::Message, problem};
    sounds.play("CLICK");
    save();
    return {Ask::Kind::Host, 0};
}

// --- SEARCH ---------------------------------------------------------------------------

void OnlineCareerScreens::openSearch(play::FrontEndWindow& w) {
    const assets::OnlineCareerChoices c = store_.load ? store_.load() : assets::OnlineCareerChoices{};
    const auto& v = c.search;
    search_ = {v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]};
    fitClasses(search_.lower, search_.upper);
    focus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    showSearch(w);
}

void OnlineCareerScreens::showSearch(play::FrontEndWindow& w) const {
    scene::UiScreen& s = w.screen();
    const game::career::OnlineCareerSearch& c = search_;
    const game::career::OnlineGarage g = garage();
    const auto anyOr = [&](int v, const std::string& text) { return v == kOnlineAny ? line(kAny) : text; };
    s.setText("MIN_PLAYERS", std::to_string(c.minPlayers));
    s.setText("STATUS", anyOr(c.status, line(c.status == 0 ? kWaiting : kRacing)));
    s.setText("TEAM_RACE", teamText(c.team));
    s.setText("UPPER_CLASS", classText(c.upper, true));
    s.setText("LOWER_CLASS", classText(c.lower, false));
    s.setText("CRITERIA_TYPE", criteriaTypeText(c.criteriaType));
    s.setText("CRITERIA", c.criteriaType == 0 ? line(kNone) : criteriaText(c.criteriaType, c.criteria));
    s.setText("PINKSLIP", anyOr(c.pinkSlip, line(c.pinkSlip ? kYes : kNo)));
    s.setText("COLLISION", anyOr(c.collision, line(c.collision ? kYes : kNo)));
    textColour(w, "TEAM_RACE", c.team != kOnlineAny && c.team > g.crew);
    const bool criterion = c.criteriaType != kOnlineAny && c.criteria != kOnlineAny &&
                           !game::career::hasCriterionCars(g, c.team, c.criteriaType, c.criteria);
    for (const char* id : {"CRITERIA", "CRITERIA_TYPE"}) textColour(w, id, criterion);
    const bool range = !game::career::hasQualifyingCars(g, c.team, c.lower, c.upper, c.criteriaType, c.criteria);
    for (const char* id : {"UPPER_CLASS", "LOWER_CLASS"}) textColour(w, id, range);
    textColour(w, "PINKSLIP", c.pinkSlip == 1 && g.full);
    if (!focus_) return;
    for (const std::string& id : focus_->buttons()) s.setHighlighted(id, focus_->focused(id));
    if (focus_->focused().empty()) return;
    const bool onSubmit = focus_->focused("B_SUBMIT");
    for (const char* id : {"ARROW1", "ARROW2", "CHANGETEXT"}) s.setVisible(id, !onSubmit);
    for (const char* id : {"SEL_BUT", "SEL_TEXT"}) s.setVisible(id, onSubmit);
}

OnlineCareerScreens::Ask OnlineCareerScreens::stepSearch(play::FrontEndWindow& w, frontend::UiCode code,
                                                         frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!focus_) return {};
    if (code == C::Back) {
        sounds.play("CLICK");
        return {Ask::Kind::Back, 0};
    }
    if (code == C::Up || code == C::Down) {
        if (focus_->step(code)) sounds.play("SELECT");
        showSearch(w);
        return {};
    }
    if (code == C::Left || code == C::Right) {
        if (const Button* b = buttonOf(focus_->focused())) {
            if (game::career::stepField(search_, b->field, code == C::Right ? 1 : -1)) sounds.play("CLICK");
        }
        showSearch(w);
        return {};
    }
    if (code != C::Select || !focus_->focused("B_SUBMIT")) return {};
    if (search_.pinkSlip && store_.autosave && !store_.autosave()) return {Ask::Kind::Message, -1};
    if (const int problem = game::career::entryProblem(garage(), search_)) return {Ask::Kind::Message, problem};
    sounds.play("CLICK");
    save();
    return {Ask::Kind::Search, 0};
}

net::online::CareerCriteria OnlineCareerScreens::criteria() const {
    const game::career::OnlineCareerSearch& s = search_;
    return {s.minPlayers, s.status, s.team, s.lower, s.upper, s.criteriaType, s.criteria, s.pinkSlip, s.collision};
}

// --- the results ----------------------------------------------------------------------

game::career::OnlineCareerGame OnlineCareerScreens::settingsOf(const net::online::FoundGame& g) {
    game::career::OnlineCareerGame c;
    c.access = g.isPrivate ? 1 : 0;
    c.team = std::clamp(g.team, 1, 3);
    c.lower = std::clamp(g.lower, 0, 7);
    c.upper = std::clamp(g.upper, 0, 7);
    c.criteriaType = g.criteriaType;
    c.criteria = g.criteria;
    c.pinkSlip = g.pinkSlip;
    c.collision = g.collision;
    return c;
}

bool OnlineCareerScreens::rowEnabled(const net::online::FoundGame& g) const {
    game::career::OnlineCareerGame c = settingsOf(g);
    c.pinkSlip = 0;  // (the rows' test leaves the full garage out)
    return career_ && game::career::entryProblem(garage(), c) == 0;
}

int OnlineCareerScreens::joinRefused(const net::online::FoundGame& g) const {
    if (const int r = refused()) return r;
    return game::career::entryProblem(garage(), settingsOf(g));
}

void OnlineCareerScreens::showDetails(play::FrontEndWindow& w, const net::online::FoundGame* g) const {
    scene::UiScreen& s = w.screen();
    static const char* const kIds[] = {"TEAM_RACE", "UPPER_CLASS", "LOWER_CLASS", "CRITERIA_TYPE",
                                       "CRITERIA",  "PINKSLIP",    "M_STATUS"};
    if (!g) {
        for (const char* id : kIds) s.setText(id, "");
        return;
    }
    s.setText("TEAM_RACE", teamText(std::clamp(g->team, 0, 3)));
    s.setText("UPPER_CLASS", classText(g->upper, true));
    s.setText("LOWER_CLASS", classText(g->lower, false));
    s.setText("CRITERIA_TYPE", criteriaTypeText(std::clamp(g->criteriaType, 0, 3)));
    s.setText("CRITERIA", g->criteriaType == 0  ? line(kNone)
                          : g->criteriaType > 3 ? std::string()
                                                : criteriaText(g->criteriaType, g->criteria));
    s.setText("PINKSLIP", line(g->pinkSlip ? kYes : kNo));
    s.setText("M_STATUS", line(g->playing ? kRacing : kWaiting));
}

} // namespace engstrom
