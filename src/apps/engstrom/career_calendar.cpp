#include "career_calendar.h"

#include "career_text.h"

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
constexpr uint32_t kAttendOnlyText = 0xffecec00, kNoEntryText = 0xffff3232;
constexpr float kEase = 0.21f;           // the highlight box's share of the way each 1/60 s
constexpr float kBlinkPerSecond = 4.0f;  // its alpha: a triangle wave, 0.5 s

float blink = 1.0f;  // the game keeps it between visits

} // namespace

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
                boxColour(w, id, e.attending[0] ? kAttending : !x.allowed ? kNoEntry : betOnly ? kBetOnly : kCanRace);
                if (focused) {
                    selectedEvent_ = slot;
                    fillFlyer(w, e);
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
                    s.setVisible("HostEventText", true);
                    s.setVisible("Sel_but", true);
                    s.setVisible("FLYERNOENTRYTEXT2", true);
                    s.setText("FLYERNOENTRYTEXT2", line(1918));
                    textColour(w, "FLYERNOENTRYTEXT2", 0xffffffff);
                    s.setMultiline("FLYERNOENTRYTEXT2", true);
                }
            }
            if (date == st.clock.today) boxColour(w, id, kToday);
        }
    }
    s.setText("MONTH_YEAR",
              onCell ? line(128 + focusedMonth % 12) + " " + line(613) + " " + std::to_string(focusedMonth / 12 + 1)
                     : std::string());
}

void CareerCalendar::fillFlyer(play::FrontEndWindow& w, const Event& e) {
    // docs/formats/career.md, "The flyer".
    scene::UiScreen& s = w.screen();
    const game::career::CareerData& d = career_.data();
    const auto show = [&](const char* id, bool on) { s.setVisible(id, on); };
    for (const auto& el : s.window().elements) {
        if (el.id.find("FLYER") != std::string::npos) s.setVisible(el.id, true);
    }
    // The text colour: by the event, else the host crew's flyer colour.
    uint32_t colour = 0xffffffff;
    if (e.pinkSlip || e.crewChallenge)
        colour = 0xffd4d4d4;
    else if (e.partsPrizeOn)
        colour = 0xffffffff;
    else if (e.prototype)
        colour = 0xffff3232;
    else if ((e.country || e.make) && e.host != 0)
        colour = 0xffffffff;
    else if (e.host != 0)
        colour = d.flyerColours[e.host];
    // Open: a player-hosted event's colour is its crew logo's (PlayerFontColour);
    // the port leaves it white.
    const auto text = [&](const char* id, const std::string& t) {
        s.setText(id, t);
        textColour(w, id, colour);
    };
    show("EventFee", e.host != 0);
    show("FlyerClass", e.host != 0);
    show("FlyerBHP", e.host != 0);
    show("EventPlayerFee", e.host == 0);
    show("FlyerPlayerClass", e.host == 0);
    show("FlyerPlayerLogo", e.host == 0);
    static const char* const kFlyers[9] = {"",
                                           "ui_flyer_UrbanMaulerz",
                                           "ui_flyer_AWB",
                                           "ui_flyer_Vixens",
                                           "ui_flyer_WildCats",
                                           "ui_flyer_OmegaTau",
                                           "ui_flyer_UrbanChaos",
                                           "ui_flyer_Lords",
                                           "ui_flyer_Legion"};
    std::string main = e.host >= 1 && e.host <= 8 ? kFlyers[e.host] : "ui_flyer_player1";
    if (e.partsPrizeOn) {
        main = "ui_flyer_PartSponsor";
        static const char* const kParts[10] = {
            "ui_part_suspension", "ui_part_backbox", "ui_part_nitro", "ui_part_turbo",     "ui_part_",
            "ui_part_brakes",     "ui_part_tyres",   "ui_part_",      "ui_part_airfilter", "ui_part_"};
        s.setTexture("FLYERMOD", e.prizeCategory >= 1 && e.prizeCategory <= 9 ? kParts[e.prizeCategory] : kParts[0]);
    }
    show("FLYERMOD", e.partsPrizeOn != 0);
    for (const char* id : {"FlyerCarMake", "FlyerCarTerritory", "FlyerSpecial", "FlyerSpecial2", "FlyerProt"})
        show(id, false);
    if (e.pinkSlip) {
        main = "ui_flyer_PinkSlip";
        text("FLYERPROT", line(1814));
        show("FLYERPROT", true);
    }
    if (e.country && e.host != 0) {
        main = "ui_flyer_CarSponsor";
        show("FLYERCARTERRITORY", true);
        s.setTexture("FLYERCARTERRITORY", e.country == 2   ? "ui_flag_usa"
                                          : e.country == 3 ? "ui_flag_euro"
                                          : e.country == 4 ? "ui_flag_oz"
                                                           : "ui_flag_japan");
    }
    static const char* const kMakes[18] = {"ui_None",    "ui_Honda",   "ui_Toyota", "ui_Mitsubishi", "ui_Mazda",
                                           "ui_Nissan",  "ui_Subaru",  "ui_Ford",   "ui_Fiat",       "ui_VW",
                                           "ui_Peugeot", "ui_Renault", "ui_opel",   "ui_Chevy",      "ui_Pontiac",
                                           "ui_Dodge",   "ui_Holden",  "ui_Acura"};
    if (e.make && e.host != 0) {
        main = "ui_flyer_CarSponsor";
        show("FLYERCARMAKE", true);
        s.setTexture("FLYERCARMAKE", kMakes[std::clamp(e.make, 0, 17)]);
    }
    if (e.model && e.host != 0) {
        main = "ui_flyer_CarSponsor";
        const int make = e.model > 0 && e.model < game::career::kCarTable ? d.cars[size_t(e.model)].make : 0;
        text("FLYERSPECIAL2", line(193 + make) + " " + line(211 + e.model));
        s.setMultiline("FLYERSPECIAL2", true);
        show("FLYERSPECIAL2", true);
        show("FLYERCARMAKE", true);
        s.setTexture("FLYERCARMAKE", kMakes[std::clamp(make, 0, 17)]);
    }
    // Can the player go?
    for (const char* id : {"FlyerNoEntry", "FlyerNoEntryText", "FlyerNoEntryText2"}) show(id, false);
    const game::career::Entry x = career_.entry(e);
    if (x.allowed && (x.reason == 0 || x.reason == 1 || x.reason == 4 || x.reason == 7)) {
        show("FLYERNOENTRY", true);
        show("FLYERNOENTRYTEXT", true);
        s.setText("FLYERNOENTRYTEXT", x.reason == 4 ? line(1884) + "  " + line(1880) : line(1880 + x.reason));
        s.setMultiline("FLYERNOENTRYTEXT", true);
        textColour(w, "FLYERNOENTRYTEXT", kAttendOnlyText);
        if (x.reason == 1) {
            s.setText("FLYERNOENTRYTEXT2", e.country ? line(1966)
                                           : e.make  ? line(1965)
                                                     : line(1935) + std::to_string(e.carClass + 1));
            textColour(w, "FLYERNOENTRYTEXT2", kAttendOnlyText);
            s.setMultiline("FLYERNOENTRYTEXT2", true);
            show("FLYERNOENTRYTEXT2", true);
        }
    } else if (!x.allowed) {
        show("FLYERNOENTRY", true);
        show("FLYERNOENTRYTEXT", true);
        s.setMultiline("FLYERNOENTRYTEXT", true);
        s.setText("FLYERNOENTRYTEXT", line(1880 + x.reason));
        textColour(w, "FLYERNOENTRYTEXT", kNoEntryText);
        if (x.reason == 3) {
            s.setMultiline("FLYERNOENTRYTEXT2", true);
            s.setText("FLYERNOENTRYTEXT2", line(1519 + e.host));
            textColour(w, "FLYERNOENTRYTEXT2", kNoEntryText);
            show("FLYERNOENTRYTEXT2", true);
        }
    }
    if (e.partsPrizeOn) {
        text("FLYERSPECIAL", line(1797));
        s.setMultiline("FLYERSPECIAL", true);
        show("FLYERSPECIAL", true);
        text("FLYERSPECIAL2", line(1794));
        s.setMultiline("FLYERSPECIAL2", true);
        show("FLYERSPECIAL2", true);
    }
    if (e.prototype) {
        main = "ui_flyer_Prototype";
        text("FLYERPROT", line(1796));
        show("FLYERPROT", true);
        text("FLYERSPECIAL2", line(1795));
        s.setMultiline("FLYERSPECIAL2", true);
        show("FLYERSPECIAL2", true);
    }
    s.setTexture("FLYERMAIN", main);
    text("FLYERRACETYPE", line(147 + e.type));
    // The power range of the class.
    if (e.carClass == 8) {
        show("FLYERBHP", false);
    } else {
        static const int kLow[8] = {800, 700, 600, 500, 400, 300, 200, 0};
        static const int kHigh[8] = {1200, 799, 699, 599, 499, 399, 299, 199};
        const int c = std::clamp(e.carClass, 0, 7);
        text("FLYERBHP", std::to_string(kLow[c]) + "-" + std::to_string(kHigh[c]) + " bhp");
    }
    text("FLYERCLASS", line(604 + std::clamp(e.carClass, 0, 8)));
    if (e.type == int(EventType::ShowOff) || e.crewChallenge) show("FLYERCLASS", false);
    s.setText("FLYERPLAYERCLASS", line(604 + std::clamp(e.carClass, 0, 8)));
    if (e.race.driversPerCrew > 1) {
        text("FLYERTEAM", line(491 + e.race.driversPerCrew));
    } else {
        show("FLYERTEAM", false);
    }
    char laps[64];
    if (e.type == int(EventType::Sprint) || e.type == int(EventType::PointToPoint)) {
        std::snprintf(laps, sizeof laps, "%.1fkm", double(e.race.km));
        text("FLYERLAPS", laps);
    } else {
        std::snprintf(laps, sizeof laps, " %d (%.1fkm)", int(int8_t(e.race.laps)), double(e.race.km));
        text("FLYERLAPS", line(174) + laps);
    }
    s.setMultiline("FLYERLAPS", false);
    if (e.type == int(EventType::ShowOff)) {
        text("FLYERLAPS", line(1819));
        s.setMultiline("FLYERLAPS", true);
    }
    const std::string fee = e.fee == 0 ? line(165) : careerMoney(e.fee);
    text("EVENTFEE", fee);
    text("EVENTPLAYERFEE", fee);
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
    static const char* const kLeaders[9] = {"ui_crewmember_00",  "ui_leader_tk",    "ui_leader_biggi",
                                            "ui_leader_shystie", "ui_leader_maria", "ui_leader_jack",
                                            "ui_leader_melody",  "ui_leader_poppa", "ui_leader_carlos"};
    s.setTexture("CD_LEADER", kLeaders[host]);
    s.setText("CD_NAME", cd.file.members.empty() ? std::string() : cd.file.members[0].shortName);
    s.setText("CD_CREW", line(108 + host));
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
