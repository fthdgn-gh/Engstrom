#include "career_calendar.h"

#include "career_flyer.h"
#include "career_text.h"
#include "game/hud/accessibility.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace engstrom {

namespace {

using game::career::Date;
using game::career::Event;
using game::career::EventType;

// A colour as the game writes it, 0xAARRGGBB, as the UI takes it.
void argb(uint32_t c, float out[4]) {
    out[0] = float((c >> 16) & 0xff) / 255.0f;
    out[1] = float((c >> 8) & 0xff) / 255.0f;
    out[2] = float(c & 0xff) / 255.0f;
    out[3] = float(c >> 24) / 255.0f;
}
void boxColour(play::FrontEndWindow& w, const std::string& id, uint32_t c) {
    float f[4];
    argb(c, f);
    w.screen().setColour(id, f);
}
void textColour(play::FrontEndWindow& w, const std::string& id, uint32_t c) {
    float f[4];
    argb(c, f);
    w.screen().setTextColour(id, f);
}
std::string cellId(int column, int row) {
    return "D" + std::to_string(column) + "-" + std::to_string(row);
}

// docs/formats/career.md, "The calendar": the cells' colours.
constexpr uint32_t kOddMonth = 0xfaffffff, kEvenMonth = 0xfa9bd0e2, kCellBox = 0x329bd0e2;
constexpr uint32_t kPastText = 0xfa373737, kPastBox = 0xfa000000, kToday = 0x9b00b4ff;
constexpr uint32_t kAttending = 0x9bffffff, kCanRace = 0x9b32ff32, kBetOnly = 0x9bd2d200, kNoEntry = 0x9b7d0000;
// Today's where a mod's "good" may be its blue.
constexpr uint32_t kTodayDarker = 0xfa003c78;

// A day the player cannot enter: a mod's "bad" at half its brightness, as
// the game's red is there, so the days differ in more than their hue.
uint32_t noEntry(uint32_t own) {
    const game::Accessibility& a = game::accessibility();
    if (!a.colours[size_t(game::Signal::Bad)]) return own;
    const uint32_t c = a.argb(game::Signal::Bad, own);
    return (c & 0xff000000u) | (c >> 1 & 0x007f7f7fu);
}

constexpr float kEase = 0.21f;           // the highlight box's share of the way each 1/60 s
constexpr float kBlinkPerSecond = 4.0f;  // its alpha: a triangle wave, 0.5 s

float blink = 1.0f;  // the game keeps it between visits

} // namespace

void openCalendarKey(play::FrontEndWindow& w) {
    const game::Accessibility& a = game::accessibility();
    // (The window's YELLOW is its green sample, its GREEN the yellow one.)
    const std::pair<const char*, game::Signal> keys[] = {
        {"YELLOW", game::Signal::Good}, {"GREEN", game::Signal::Caution}, {"RED", game::Signal::Bad}};
    for (const auto& [id, signal] : keys) {
        if (a.colours[size_t(signal)]) {
            boxColour(w, id, signal == game::Signal::Bad ? noEntry(0xff000000) : a.argb(signal, 0xff000000));
        }
    }
}

CareerCalendar::CareerCalendar(game::career::Career& career, const std::vector<std::string>& strings)
    : career_(career), strings_(strings) {}

std::string CareerCalendar::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

bool CareerCalendar::focusedCell(int& column, int& row) const {
    const std::string& f = focus_ ? focus_->focused() : std::string();
    // D<c>-<r>
    if (f.size() != 4 || (f[0] != 'D' && f[0] != 'd') || f[2] != '-') return false;
    column = f[1] - '0';
    row = f[3] - '0';
    return column >= 0 && column < 7 && row >= 0 && row < 5;
}

bool CareerCalendar::open(play::FrontEndWindow& w, bool backToToday) {
    const bool completed = career_.openCalendar();
    if (start_ < 0 || backToToday) start_ = career_.state().clock.dayCount / 7 * 7;
    focus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    // The highlight on today.
    const int today = career_.state().clock.dayCount - start_;
    focus_->focus(cellId(today % 7, std::clamp(today / 7, 0, 4)));
    lastFocus_ = focus_->focused();
    draw(w);
    if (const assets::UiElement* cell = w.screen().window().find(lastFocus_)) {
        boxX_ = targetX_ = cell->x;
        boxY_ = targetY_ = cell->y;
    }
    w.screen().setVisible("SELECT", true);
    return completed;
}

void CareerCalendar::focusEvent(play::FrontEndWindow& w, int slot) {
    // (HOST's advice has no event: the calendar stays on today.)
    if (!focus_ || slot < 0 || slot >= game::career::kEvents) return;
    const game::career::CareerState& st = career_.state();
    const game::career::Event& e = st.events[size_t(slot)];
    if (!e.used) return;
    // The event's day, counted from the career's first (events lie ahead).
    for (int day = st.clock.dayCount; day < st.clock.dayCount + 400; ++day) {
        if (game::career::addDays({0, 0}, day) != e.date) continue;
        // Today's five weeks stay in view when the event is among them.
        if (day < start_ || day >= start_ + 35) start_ = day / 7 * 7;
        focus_->focus(cellId((day - start_) % 7, (day - start_) / 7));
        lastFocus_ = focus_->focused();
        draw(w);
        if (const assets::UiElement* cell = w.screen().window().find(lastFocus_)) {
            boxX_ = targetX_ = cell->x;
            boxY_ = targetY_ = cell->y;
        }
        return;
    }
}

void CareerCalendar::focusNextEvent(play::FrontEndWindow& w, EventKind kind) {
    if (!focus_) return;
    const game::career::CareerState& st = career_.state();
    const int today = st.clock.dayCount - start_;
    for (int i = std::max(today, 0); i < 35; ++i) {
        const Date date = game::career::addDays({0, 0}, start_ + i);
        for (const game::career::Event& e : st.events) {
            if (!e.open() || e.date != date) continue;
            // (the ones the player can race, the green cells, with a grid
            // walk: a race, no challenge; one driver a crew or more, a pink
            // slip or none, as asked)
            const game::career::Entry x = career_.entry(e);
            if (!x.allowed || x.reason == 0 || x.reason == 1 || x.reason == 4 || x.reason == 7) continue;
            using T = game::career::EventType;
            const bool team = kind == EventKind::Team, pinkSlip = kind == EventKind::PinkSlip;
            if (T(e.type) == T::ShowOff || T(e.type) == T::CrewChallenge || (e.race.driversPerCrew > 1) != team ||
                e.race.crewCount < 2 || bool(e.pinkSlip) != pinkSlip || e.crewChallenge)
                continue;
            focus_->focus(cellId(i % 7, i / 7));
            draw(w);
            return;
        }
    }
}

void CareerCalendar::draw(play::FrontEndWindow& w) {
    // docs/formats/career.md, "The calendar".
    scene::UiScreen& s = w.screen();
    const game::career::CareerState& st = career_.state();
    selectedEvent_ = -1;
    hostDay_ = false;
    scrollOn_ = false;
    for (const auto& e : s.window().elements) {
        if (e.id.find("FLYER") != std::string::npos) s.setVisible(e.id, false);
        if (e.id.find("CD_") != std::string::npos) s.setVisible(e.id, false);
    }
    s.setVisible("CrewInfoBG", false);
    int fc = -1, fr = -1;
    const bool onCell = focusedCell(fc, fr);
    if (onCell) {
        s.setVisible("EnterEventText", false);
        s.setVisible("HostEventText", false);
        s.setVisible("Sel_but", false);
    }
    s.setText("CASH", careerMoney(st.player.money));
    s.setText("DATE", careerDate(st.clock.today, strings_));
    s.setText("EventFee", "");
    s.setText("EventPlayerFee", "");

    Date date = game::career::addDays({0, 0}, start_);
    int focusedMonth = 0;
    const game::Accessibility& a = game::accessibility();
    for (int row = 0; row < 5; ++row) {
        for (int column = 0; column < 7; ++column, date = game::career::addDays(date, 1)) {
            const std::string id = cellId(column, row);
            const bool focused = onCell && column == fc && row == fr;
            if (focused) focusedMonth = date.month;
            s.setText(id, std::to_string(date.day + 1));
            textColour(w, id, date.month % 2 ? kOddMonth : kEvenMonth);
            boxColour(w, id, kCellBox);
            if (date.before(st.clock.today)) {
                textColour(w, id, kPastText);
                boxColour(w, id, kPastBox);
                if (row > 0) scrollOn_ = true;  // a past day below the first row: the view moves on
            }
            int slot = -1;
            for (int k = 0; k < game::career::kEvents; ++k) {
                const Event& e = st.events[size_t(k)];
                if (e.used && e.date == date) {
                    slot = k;
                    break;
                }
            }
            if (slot >= 0) {
                const Event& e = st.events[size_t(slot)];
                const game::career::Entry x = career_.entry(e);
                const bool betOnly = x.reason == 0 || x.reason == 1 || x.reason == 4 || x.reason == 7;
                boxColour(w, id,
                          e.attending[0] ? kAttending
                          : !x.allowed   ? noEntry(kNoEntry)
                          : betOnly      ? a.argb(game::Signal::Caution, kBetOnly)
                                         : a.argb(game::Signal::Good, kCanRace));
                if (focused) {
                    selectedEvent_ = slot;
                    fillCareerFlyer(w, career_, strings_, e);
                    fillCrewPanel(w, e.host);
                    if (x.allowed) {
                        s.setVisible("EnterEventText", true);
                        s.setVisible("Sel_but", true);
                    }
                }
            } else if (focused) {
                // A day after today with no event: the player may host one,
                // when none of theirs and no special event is open.
                bool blocked = false;
                for (const Event& e : st.events) {
                    blocked |= e.open() && (e.host == 0 || e.hostChallenge || e.pinkSlip || e.crewChallenge);
                }
                if (!blocked && st.clock.today.before(date)) {
                    hostDay_ = true;
                    hostDate_ = date;
                    s.setVisible("HostEventText", true);
                    s.setVisible("Sel_but", true);
                    s.setVisible("FLYERNOENTRYTEXT2", true);
                    s.setText("FLYERNOENTRYTEXT2", line(1918));
                    textColour(w, "FLYERNOENTRYTEXT2", 0xffffffff);
                    s.setMultiline("FLYERNOENTRYTEXT2", true);
                }
            }
            if (date == st.clock.today) boxColour(w, id, a.colours[size_t(game::Signal::Good)] ? kTodayDarker : kToday);
        }
    }
    s.setText("MONTH_YEAR",
              onCell ? line(128 + focusedMonth % 12) + " " + line(613) + " " + std::to_string(focusedMonth / 12 + 1)
                     : std::string());
}

void CareerCalendar::fillCrewPanel(play::FrontEndWindow& w, int host) {
    // docs/formats/career.md, "The calendar": the host crew's panel.
    if (host <= 0 || host >= game::career::kCrews) return;
    scene::UiScreen& s = w.screen();
    const game::career::CareerData& d = career_.data();
    const game::career::CrewState& crew = career_.state().crews[size_t(host)];
    const game::career::CrewData& cd = d.crews[size_t(host)];
    for (const auto& e : s.window().elements) {
        if (e.id.find("CD_") != std::string::npos) s.setVisible(e.id, true);
    }
    s.setVisible("CrewInfoBG", true);
    s.setTexture("CD_LEADER", careerLeaderTexture(host));
    s.setText("CD_NAME", cd.file.members.empty() ? std::string() : cd.file.members[0].shortName);
    s.setText("CD_CREW",
              host == 0 && !career_.playerCrew().name.empty() ? career_.playerCrew().name : line(108 + host));
    const int district = cd.file.circuits.empty() ? 0 : d.districtOf(cd.file.circuits[0].track);
    s.setText("CD_LOCATION", line(575 + district));
    // What the crew respects most (its largest factor, damage aside).
    int best = 0;
    float most = std::max(0.0f, cd.file.respectFactor[0]);
    for (int k : {1, 2, 4, 5, 6, 7, 8, 9}) {
        if (cd.file.respectFactor[size_t(k)] > most) {
            most = cd.file.respectFactor[size_t(k)];
            best = k;
        }
    }
    s.setText("CD_RESPECTS", line(297 + best));
    s.setValue("CD_RESPECT_METER", std::min(float(crew.respect) / 1500.0f, 1.0f));
}

CareerCalendar::Choice CareerCalendar::step(play::FrontEndWindow& w, frontend::UiCode code,
                                            frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!focus_) return Choice::None;
    game::career::CareerState& st = career_.state();
    if (scrollOn_) {
        start_ += 7;
        sounds.play("CLICK");
        draw(w);
    }
    int column = -1, row = -1;
    focusedCell(column, row);
    switch (code) {
        case C::Back:
            return Choice::Back;
        case C::Up:
        case C::Down: {
            // At the top or bottom row the view moves a week (back no further
            // than today's week, on no more than 25 days past today).
            const bool up = code == C::Up;
            if ((up && row == 0 && start_ >= st.clock.dayCount) ||
                (!up && row == 4 && start_ <= st.clock.dayCount + 25)) {
                start_ = std::max(0, start_ + (up ? -7 : 7));
                sounds.play("CLICK");
                draw(w);
                return Choice::None;
            }
            break;
        }
        case C::Select2:  // KEY
            sounds.play("CLICK");
            return Choice::Key;
        case C::Select3: {  // SKIP DAY
            sounds.play("CLICK");
            for (const Event& e : st.events) {
                if (e.open() && e.date == st.clock.today && (e.hostChallenge || e.pinkSlip || e.crewChallenge))
                    return Choice::SpecialAhead;
            }
            career_.advanceDay();
            draw(w);
            return Choice::None;
        }
        case C::Select: {
            if (hostDay_) return Choice::Host;
            if (selectedEvent_ < 0) return Choice::None;
            const Event& chosen = st.events[size_t(selectedEvent_)];
            if (!career_.entry(chosen).allowed) return Choice::None;
            // A special event before it must not be skipped.
            for (const Event& e : st.events) {
                if (e.open() && e.date.before(chosen.date) && (e.hostChallenge || e.pinkSlip || e.crewChallenge))
                    return Choice::SpecialAhead;
            }
            return Choice::AskGo;
        }
        default:
            break;
    }
    if (focus_->step(code)) {
        sounds.play("SELECT");
        draw(w);
        if (const assets::UiElement* cell = w.screen().window().find(focus_->focused())) {
            targetX_ = cell->x;
            targetY_ = cell->y;
            // Round the week's edge the box jumps.
            const std::string& now = focus_->focused();
            const bool wrap = lastFocus_.size() == 4 && now.size() == 4 &&
                              ((lastFocus_[1] == '0' && now[1] == '6') || (lastFocus_[1] == '6' && now[1] == '0'));
            if (wrap) {
                boxX_ = targetX_;
                boxY_ = targetY_;
            }
        }
        lastFocus_ = focus_->focused();
    }
    return Choice::None;
}

void CareerCalendar::animate(play::FrontEndWindow& w, float seconds) {
    // Eased per 1/60 s step and blinking as the game's.
    stepClock_ += seconds;
    while (stepClock_ >= 1.0f / 60.0f) {
        stepClock_ -= 1.0f / 60.0f;
        boxX_ += (targetX_ - boxX_) * kEase;
        boxY_ += (targetY_ - boxY_) * kEase;
        blink -= kBlinkPerSecond / 60.0f;
        if (blink < -1.0f) blink = 1.0f;
    }
    scene::UiScreen& s = w.screen();
    if (const assets::UiElement* box = s.window().find("SELECT"))
        s.setRect("SELECT", boxX_, boxY_, box->width, box->height);
    s.setAlpha("SELECT", std::clamp(std::fabs(blink), 0.0f, 1.0f));
}

int CareerCalendar::goToEvent() {
    if (selectedEvent_ < 0) return -1;
    career_.travelTo(selectedEvent_);
    return selectedEvent_;
}

} // namespace engstrom
