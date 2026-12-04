#include "career_advice_screen.h"

#include "career_text.h"
#include "core/text.h"

namespace engstrom {

namespace advice = game::career::advice;

std::string CareerAdviceScreen::line(int n) const {
    return n > 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

void CareerAdviceScreen::open(play::FrontEndWindow& w, game::career::Career& career) {
    career_ = &career;
    const game::career::AdviceKind kind = career.advice.current;
    auto& s = w.screen();
    // The body and the tip are paragraphs, wrapped at their boxes.
    s.setMultiline("ADVICE", true);
    s.setMultiline("TIP", true);
    s.setText("ADVICE", line(advice::bodyLine(kind)));
    s.setText("TOPIC", line(advice::titleLine(kind)));
    s.setText("TIP", line(advice::tipLine(kind)));
    // The crew the advice is about: its logo and its leader (none for the
    // cash, prototype and car advice).
    const int crew = advice::shownCrew(career, kind);
    for (const char* id : {"LOGO", "LEADER", "LEADER_BORDER"}) s.setVisible(id, crew >= 0);
    if (crew >= 0) {
        s.setTexture("LOGO", career.crewLogo(crew));
        s.setTexture("LEADER", careerLeaderTexture(crew));
    }
    focus_ = std::make_unique<frontend::ButtonFocus>(s.window());
    focus_->focus("NO");
    for (const std::string& id : focus_->buttons()) s.setHighlighted(id, focus_->focused(id));
}

bool CareerAdviceScreen::step(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    if (!focus_ || !career_) return false;
    if (focus_->step(code)) {
        sounds.play("SELECT");
        for (const std::string& id : focus_->buttons()) w.screen().setHighlighted(id, focus_->focused(id));
        return false;
    }
    // Only SELECT answers (the game's screen takes nothing else).
    if (code != frontend::UiCode::Select) return false;
    sounds.play("CLICK");
    advice::answer(*career_, !focus_->focused("NO"));
    return true;
}

} // namespace engstrom
