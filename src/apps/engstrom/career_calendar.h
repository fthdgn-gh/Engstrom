#pragma once

// The career's event calendar (`cmscalendar`; docs/formats/career.md,
// "The calendar"): five weeks of days coloured by their events, the
// highlight box, the event's flyer and its host's crew panel; SKIP DAY,
// KEY, OK (going to an event) and BACK.

#include "frontend/button_focus.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "game/career/career.h"
#include "play/front_end_window.h"

#include <memory>
#include <string>
#include <vector>

namespace engstrom {

class CareerCalendar {
public:
    CareerCalendar(game::career::Career& career, const std::vector<std::string>& strings);

    // The window opened: the calendar's own events (the career's
    // openCalendar), the view on today's week when asked, the cells drawn.
    // True when the career has just been completed.
    bool open(play::FrontEndWindow& w, bool backToToday);

    enum class Choice {
        None,
        Back,          // to the hub
        Key,           // the calendar key
        SpecialAhead,  // "You are trying to skip past a special event" (603)
        AskGo,         // "GO TO EVENT?"
        Host,          // a free day after today: host an event there
    };
    Choice step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds);
    // The highlight box: eases and blinks every 1/60 s step.
    void animate(play::FrontEndWindow& w, float seconds);
    // "GO TO EVENT?" answered yes: the days pass up to its date. The event's
    // slot, for the meeting.
    int goToEvent();
    // The day HOST chose (the focused free day).
    game::career::Date hostDate() const { return hostDate_; }
    // The day redrawn after a change elsewhere (a skipped day).
    void redraw(play::FrontEndWindow& w) { draw(w); }

    // (Testing: --keys `event`) the highlight on the next event in view the
    // player can race with a grid walk: a plain race (one driver a crew), a
    // pink slip's, or a team race.
    enum class EventKind { Plain, PinkSlip, Team };
    void focusNextEvent(play::FrontEndWindow& w, EventKind kind = EventKind::Plain);
    // The view moved to event `slot`'s week and its day focused (an advice
    // followed; docs/formats/career.md, "Advice").
    void focusEvent(play::FrontEndWindow& w, int slot);

private:
    void draw(play::FrontEndWindow& w);
    void fillCrewPanel(play::FrontEndWindow& w, int host);
    std::string line(int n) const;
    // The focused cell's column and row, -1 when the focus is not a cell.
    bool focusedCell(int& column, int& row) const;

    game::career::Career& career_;
    const std::vector<std::string>& strings_;
    std::unique_ptr<frontend::ButtonFocus> focus_;
    int start_ = -1;          // the first day shown (days since the career began), a multiple of 7
    int selectedEvent_ = -1;  // the focused cell's event slot
    bool hostDay_ = false;    // the focused cell is a day the player could host on
    game::career::Date hostDate_;
    bool scrollOn_ = false;  // a past day shows below the first row: one week on
    float boxX_ = 0, boxY_ = 0, targetX_ = 0, targetY_ = 0;
    std::string lastFocus_;
    float stepClock_ = 0;
};

// The KEY page (cmscalendarhelp) opens: its samples as the days are coloured.
void openCalendarKey(play::FrontEndWindow& w);

} // namespace engstrom
