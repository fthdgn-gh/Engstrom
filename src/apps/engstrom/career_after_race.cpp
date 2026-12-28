#include "career_after_race.h"

#include "career_text.h"
#include "core/text.h"
#include "game/hud/accessibility.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace engstrom {

namespace {

using game::career::Award;
using game::career::kCrews;
using game::career::RespectNote;

constexpr float kStep = 1.0f / 60.0f;  // the game's per-update steps run on this tick
constexpr int kDamage = 3;  // the respect category whose decrease has its own chip

// Respect gained green, lost red.
void respectColour(scene::UiScreen& s, const std::string& id, bool gained) {
    const game::Accessibility& a = game::accessibility();
    s.setTextColour(
        id, (gained ? a.colour(game::Signal::Good, 0xff32ff32) : a.colour(game::Signal::Bad, 0xffff3232)).data());
}

// The game's note types: 0..9 up by category, 10..19 down, 20..23 a right
// gained, 24..27 lost.
int noteType(const RespectNote& n) {
    switch (n.kind) {
        case RespectNote::Kind::Up:
            return n.category;
        case RespectNote::Kind::Down:
            return 10 + n.category;
        case RespectNote::Kind::Granted:
            return 20 + n.category;
        case RespectNote::Kind::Revoked:
            return 24 + n.category;
    }
    return 0;
}

// "+%d" from `plusFrom` up, else "%d" (the chips write "+0", the counters "0").
std::string signedNumber(int v, int plusFrom = 1) {
    return (v >= plusFrom ? "+" : "") + std::to_string(v);
}

} // namespace

std::string CareerAfterRace::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

// --- The race summary --------------------------------------------------------------

void CareerAfterRace::openSummary(play::FrontEndWindow& w, game::career::Career& career) {
    career_ = &career;
    award_ = 0;
    w.screen().setText("CASH", careerMoney(career.state().player.money));
    w.screen().setText("DATE", careerDate(career.state().clock.today, strings_));
    showAward(w);
}

void CareerAfterRace::showAward(play::FrontEndWindow& w) {
    // docs/formats/career.md, "After the results": one award.
    scene::UiScreen& s = w.screen();
    for (const char* id :
         {"SPONSORNAME", "SPONSORTYPE", "CARLOGO", "LOGO", "LEADER", "LEADERBORDER", "CREWPIC", "CREWBORDER"})
        s.setVisible(id, false);
    const auto& awards = career_->awards();
    if (award_ >= awards.size()) return;
    const Award& a = awards[award_];
    const game::career::CareerData& d = career_->data();
    const auto carName = [&](int car) {
        if (car < 0 || car >= int(d.cars.size())) return std::string();
        const game::career::CareerCar& c = d.cars[size_t(car)];
        return d.makeText(c.make, [this](int n) { return line(n); }) + " " + (c.def ? c.def->displayName : c.id);
    };
    const auto makeLogo = [&](int car) {
        const game::career::CareerCar& c = d.cars[size_t(std::clamp(car, 0, int(d.cars.size()) - 1))];
        return c.def ? "ui_" + core::toLower(c.def->manufacturer) : std::string();
    };
    switch (a.kind) {
        case Award::Kind::PrototypePart: {
            static const char* const kKinds[10] = {"ui_suspension_on", "ui_backbox_on", "ui_nitro_on", "ui_turbo_on",
                                                   "ui_wheel_on",      "ui_brake_on",   "ui_tyre_on",  "ui_ice_on",
                                                   "ui_airfilter_on",  "ui_gears_on"};
            s.setVisible("SPONSORTYPE", true);
            s.setTexture("SPONSORTYPE", kKinds[std::clamp(a.detail, 0, 9)]);
            // Open: the maker's logo (UI_<maker>_ON) by the game's maker list.
            s.setText("TYPE", line(537));
            s.setText("COMMENT", carName(a.car));
            break;
        }
        case Award::Kind::Unlocked:
            s.setVisible("CARLOGO", true);
            s.setTexture("CARLOGO", makeLogo(a.value));
            s.setText("TYPE", line(1788));
            s.setText("COMMENT", line(1789) + carName(a.value));
            break;
        case Award::Kind::CrewChallenge:
            for (const char* id : {"LOGO", "LEADER", "LEADERBORDER"}) s.setVisible(id, true);
            s.setTexture("LOGO", career_->crewLogo(a.value));
            s.setTexture("LEADER", careerLeaderTexture(a.value));
            s.setText("TYPE", line(538));
            s.setText("COMMENT", line(539));
            break;
        case Award::Kind::SkillUp:
        case Award::Kind::SkillDown: {
            const bool up = a.kind == Award::Kind::SkillUp;
            s.setVisible("CREWPIC", true);
            s.setVisible("CREWBORDER", true);
            char texture[32];
            std::snprintf(texture, sizeof texture, "ui_crewmember_%02d", a.value);
            s.setTexture("CREWPIC", texture);
            s.setText("TYPE", line(up ? 540 : 541));
            const auto& mates = d.mates;
            const std::string name = a.value >= 0 && a.value < int(mates.size()) ? mates[size_t(a.value)].name : "";
            s.setText("COMMENT", name + line(up ? 307 : 310));
            break;
        }
    }
}

bool CareerAfterRace::stepSummary(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    if (code != frontend::UiCode::Select) return false;
    sounds.play("CLICK");
    if (++award_ >= career_->awards().size()) {
        career_->awards().clear();
        return true;
    }
    showAward(w);
    return false;
}

// --- The respect update ------------------------------------------------------------

void CareerAfterRace::openRespect(play::FrontEndWindow& w, game::career::Career& career) {
    career_ = &career;
    scene::UiScreen& s = w.screen();
    const auto& notes = career.respectNotes();
    // Each crew's meter and value as they were before the notes.
    std::array<int, kCrews> before{};
    for (int c = 1; c < kCrews; ++c) before[size_t(c)] = career.state().crews[size_t(c)].respect;
    for (auto it = notes.rbegin(); it != notes.rend(); ++it) before[size_t(it->crew)] = it->respectBefore;
    for (int c = 1; c < kCrews; ++c) {
        const std::string n = std::to_string(c);
        // (LOGOn are the leaders' photos, as the window has them.)
        s.setValue("METER" + n, std::min(float(before[size_t(c)]) / 1500.0f, 1.0f));
        s.setText("VAL" + n, core::withThousands(before[size_t(c)]));
        s.setVisible("FADE" + n, false);
    }
    // The chips: each crew's damage decrease and the rest, leaving the
    // icon 0.2 s apart by crew and 0.1 s by chip.
    const assets::UiElement* icon = s.window().find("RESPECT_ICON");
    const assets::UiElement* first = s.window().find("COMP11");
    startX_ = icon ? icon->x + icon->width * 0.5f - (first ? first->width * 0.5f : 0.0f) : 0.0f;
    startY_ = icon ? icon->y + icon->height * 0.5f - (first ? first->height * 0.5f : 0.0f) : 0.0f;
    pool_ = 0;
    for (int c = 1; c < kCrews; ++c) {
        for (int j = 0; j < 2; ++j) {
            Chip& chip = chips_[size_t(c)][size_t(j)];
            chip = Chip{};
            chip.timer = -(0.2f * float(c) + 0.1f * float(j));
            const std::string id = "COMP" + std::to_string(c) + std::to_string(j + 1);
            if (const assets::UiElement* e = s.window().find(id)) {
                chip.homeX = e->x;
                chip.homeY = e->y;
                chip.w = e->width;
                chip.h = e->height;
            }
            s.setVisible(id, false);
        }
    }
    for (const RespectNote& n : notes) {
        const int t = noteType(n);
        if (t > 19) continue;
        Chip& chip = chips_[size_t(n.crew)][t == 10 + kDamage ? 1 : 0];
        chip.value = int(n.change);  // a later note for the same chip replaces it
        chip.noted = true;
    }
    for (int c = 1; c < kCrews; ++c) {
        for (int j = 0; j < 2; ++j) {
            const Chip& chip = chips_[size_t(c)][size_t(j)];
            const std::string id = "COMP" + std::to_string(c) + std::to_string(j + 1);
            // Only a noted chip gets a text; the others keep the window's (none).
            s.setText(id, chip.noted ? signedNumber(chip.value, 0) : std::string());
            respectColour(s, id, chip.value >= 0);
            pool_ += float(chip.value);
        }
    }
    // Open: the game's pool is a total of its own; the port counts the chips.
    s.setText("COUNTER", signedNumber(int(pool_)));
    respectColour(s, "COUNTER", pool_ > 0);
    for (const char* id : {"COMMENT", "TYPE"}) s.setVisible(id, false);
    s.setVisible("COUNTER", true);
    s.setVisible("SEL2_BUT", true);
    s.setVisible("SEL2_TEXT", true);
    note_ = 0;
    intro_ = 2.0f;
    pause_ = 1.0f;
    skipAll_ = true;
    endMode_ = notes.empty();
    started_ = false;
    blink_ = blink2_ = 0;
}

void CareerAfterRace::showNote(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const auto& notes = career_->respectNotes();
    if (note_ >= notes.size()) return;
    const RespectNote& n = notes[note_];
    const int t = noteType(n);
    for (int c = 1; c < kCrews; ++c) s.setVisible("FADE" + std::to_string(c), c != n.crew);
    const std::string crew =
        n.crew == 0 && !career_->playerCrew().name.empty() ? career_->playerCrew().name : line(108 + n.crew);
    if (t <= 9) {
        s.setText("TYPE", line(533));
        respectColour(s, "TYPE", true);
        s.setText("COMMENT", crew + line(277 + t));
    } else if (t <= 19) {
        s.setText("TYPE", line(534));
        respectColour(s, "TYPE", false);
        s.setText("COMMENT", crew + line(287 + t - 10));
    } else if (t <= 23) {
        s.setText("TYPE", line(535));
        respectColour(s, "TYPE", true);
        s.setText("COMMENT", crew + line(269 + t - 20));
    } else {
        s.setText("TYPE", line(536));
        respectColour(s, "TYPE", false);
        s.setText("COMMENT", crew + line(273 + t - 24));
    }
    respectColour(s, "COUNTER", t <= 9 || (t >= 20 && t <= 23));
    // The crew's leader says it: gained or lost respect (damage its own
    // line), a right gained or lost; a circuit's respect only for crew 1.
    // Open: the player's crew (the game would read before the bank).
    if (speak_ && n.crew >= 1) {
        int b = -1;
        if (t <= 9)
            b = t == 4 && n.crew > 1 ? -1 : 30;
        else if (t <= 19)
            b = t == 13 ? 32 : t == 14 && n.crew > 1 ? -1 : 31;
        else
            b = t + 2;
        if (b >= 0) speak_((n.crew - 1) * 33 + b);
    }
    shown_ = float(n.respectBefore);
    left_ = t <= 19 ? n.change : 0.0f;
    delay_ = t >= 20 ? 1.5f : 0.5f;
    titleBlink_ = 0.75f;
}

void CareerAfterRace::finishNote(play::FrontEndWindow& w) {
    // NEXT: this note's crew snaps to its value; the next note, or the end.
    scene::UiScreen& s = w.screen();
    const auto& notes = career_->respectNotes();
    if (note_ < notes.size()) {
        const RespectNote& n = notes[note_];
        if (noteType(n) <= 19) {
            const int value = std::max(0, int(float(n.respectBefore) + n.change));
            s.setText("VAL" + std::to_string(n.crew), core::withThousands(value));
            s.setValue("METER" + std::to_string(n.crew), std::min(float(value) / 1500.0f, 1.0f));
        }
    }
    s.setText("COUNTER", "");
    if (++note_ >= notes.size()) {
        if (speak_) speak_(-1);
        for (int c = 1; c < kCrews; ++c) s.setVisible("FADE" + std::to_string(c), false);
        for (const char* id : {"ATTENDTITLE", "RACETITLE", "ILLEGALTITLE", "HOSTTITLE", "NUM1", "NUM2", "NUM3", "NUM4"})
            s.setVisible(id, true);
        for (const char* id : {"COMMENT", "RESPECT_ICON", "TYPE"}) s.setVisible(id, false);
        endMode_ = true;
        return;
    }
    showNote(w);
}

void CareerAfterRace::stepNote(play::FrontEndWindow& w) {
    // One tick of the note on screen: its kind blinks, then the change
    // counts in, 6 % of the rest a tick.
    scene::UiScreen& s = w.screen();
    const auto& notes = career_->respectNotes();
    if (note_ >= notes.size()) return;
    const RespectNote& n = notes[note_];
    const int t = noteType(n);
    blink2_ += kStep;
    if (blink2_ > 0.25f) blink2_ -= 0.25f;
    static const char* const kTitles[4][2] = {
        {"ATTENDTITLE", "NUM1"}, {"RACETITLE", "NUM2"}, {"ILLEGALTITLE", "NUM3"}, {"HOSTTITLE", "NUM4"}};
    titleBlink_ -= kStep;
    if (titleBlink_ > 0) {
        s.setVisible("TYPE", blink2_ <= 0.1f);
        for (const auto& pair : kTitles) {
            s.setVisible(pair[0], true);
            s.setVisible(pair[1], true);
        }
        return;
    }
    s.setVisible("TYPE", true);
    delay_ -= kStep;
    if (t <= 19) {
        if (delay_ < 0) {
            const float d = left_ * 0.06f;
            left_ -= d;
            shown_ += d;
        }
        if (std::fabs(left_) < 1.0f) {
            shown_ = std::max(0.0f, float(n.respectBefore) + n.change);
            left_ = 0;
        }
        s.setText("COUNTER", signedNumber(int(left_)));
        s.setText("VAL" + std::to_string(n.crew), core::withThousands(int(std::max(shown_, 0.0f))));
        s.setValue("METER" + std::to_string(n.crew), std::min(shown_ / 1500.0f, 1.0f));
    } else {
        // A right: its title and threshold blink.
        const int right = (t - 20) % 4;
        for (int k = 0; k < 4; ++k) {
            const bool on = k == right && blink2_ > 0.1f;
            s.setVisible(kTitles[k][0], on);
            s.setVisible(kTitles[k][1], on);
        }
    }
}

bool CareerAfterRace::stepRespect(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    scene::UiScreen& s = w.screen();
    blink_ += kStep;
    if (blink_ > 0.3f) blink_ = 0;
    // SKIP ALL: every note applied; the chips home.
    if (code == C::Select2 && skipAll_) {
        sounds.play("CLICK");
        skipAll_ = false;
        s.setVisible("SEL2_BUT", false);
        s.setVisible("SEL2_TEXT", false);
        intro_ = pause_ = 0;
        while (!endMode_) finishNote(w);
        for (auto& crew : chips_) {
            for (Chip& chip : crew) chip.timer = 2.0f;
        }
        for (int c = 1; c < kCrews; ++c)
            for (int j = 1; j <= 2; ++j) s.setVisible("COMP" + std::to_string(c) + std::to_string(j), false);
        return false;
    }
    // The icon blinks for 2 s (SELECT skips it).
    if (intro_ > 0) {
        if (code == C::Select) {
            intro_ = pause_ = 0;
            for (const char* id : {"COMMENT", "TYPE", "COUNTER"}) s.setVisible(id, true);
            showNote(w);
            started_ = true;
            for (auto& crew : chips_) {
                for (Chip& chip : crew) chip.timer = 2.0f;
            }
            return false;
        }
        intro_ -= kStep;
        s.setVisible("RESPECT_ICON", blink_ > 0.2f);
        return false;
    }
    // The chips fly home, the counter running the total down.
    s.setVisible("RESPECT_ICON", !endMode_);
    bool home = true;
    for (int c = 1; c < kCrews; ++c) {
        for (int j = 0; j < 2; ++j) {
            Chip& chip = chips_[size_t(c)][size_t(j)];
            const std::string id = "COMP" + std::to_string(c) + std::to_string(j + 1);
            if (!endMode_) s.setVisible(id, true);
            const float was = chip.timer;
            chip.timer = std::min(chip.timer + kStep, 1.0f);
            if (was < 0 && chip.timer >= 0) {
                pool_ -= float(chip.value);
                if (c == kCrews - 1 && j == 1) pool_ = 0;
                sounds.play("SWOOSH");
                s.setText("COUNTER", signedNumber(int(pool_)));
                respectColour(s, "COUNTER", pool_ > 0);
            }
            const float k = std::max(chip.timer, 0.0f);
            s.setRect(id, startX_ + (chip.homeX - startX_) * k, startY_ + (chip.homeY - startY_) * k, chip.w, chip.h);
            home &= chip.timer >= 1.0f;
        }
    }
    if (!home) return false;
    if (!started_) {
        s.setVisible("COUNTER", false);
        pause_ -= kStep;
        if (pause_ > 0) return false;
        started_ = true;
        for (const char* id : {"COMMENT", "TYPE", "COUNTER"}) s.setVisible(id, true);
        showNote(w);
        return false;
    }
    if (code == C::Select) {
        sounds.play("CLICK");
        if (endMode_) return true;
        finishNote(w);
        return false;
    }
    if (!endMode_) stepNote(w);
    return false;
}

// --- The popup ---------------------------------------------------------------------

void CareerAfterRace::setPopup(int crew, int before, int change, std::string comment) {
    popupCrew_ = crew;
    popupShown_ = float(before);
    popupLeft_ = float(change);
    popupFinal_ = float(before + change);
    popupComment_ = std::move(comment);
}

void CareerAfterRace::openPopup(play::FrontEndWindow& w, game::career::Career& career) {
    career_ = &career;
    scene::UiScreen& s = w.screen();
    s.setTexture("LOGO", career.crewLogo(popupCrew_));
    s.setTexture("LEADER", careerLeaderTexture(popupCrew_));
    s.setText("TITLE", line(popupLeft_ > 0 ? 533 : 534));
    s.setText("COMMENT", popupComment_);
    popupDelay_ = 1.5f;
    popupHold_ = 2.5f;
    popupOut_ = false;
}

bool CareerAfterRace::stepPopup(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    // docs/formats/career.md, "After the results": after 1.5 s the change
    // counts in (10 a tick while more than 50 is left, else 0.5); 2.5 s
    // later it closes itself; SELECT or BACK close it once counted.
    scene::UiScreen& s = w.screen();
    if ((code == frontend::UiCode::Select || code == frontend::UiCode::Back) && popupLeft_ == 0.0f) {
        sounds.play("CLICK");
        return true;
    }
    if (popupHold_ < 0) return true;
    if (popupDelay_ >= 0) {
        popupDelay_ -= kStep;
    } else if (popupLeft_ == 0.0f) {
        if (popupHold_ < 0.75f && !popupOut_) {
            w.transitions().startExit();
            popupOut_ = true;
        }
        popupShown_ = popupFinal_;
        popupHold_ -= kStep;
    } else {
        sounds.play("SWOOSH");
        const float step = std::fabs(popupLeft_) > 50.0f ? 10.0f : 0.5f;
        if (popupLeft_ > 0) {
            popupLeft_ -= step;
            popupShown_ += step;
        } else {
            popupLeft_ += step;
            popupShown_ -= step;
        }
        if (std::fabs(popupLeft_) < 0.6f) popupLeft_ = 0;
    }
    s.setValue("METER", std::min(popupShown_ / 1500.0f, 1.0f));
    s.setText("CHANGE", signedNumber(int(popupLeft_)));
    s.setText("VALUE", core::withThousands(int(std::max(popupShown_, 0.0f))));
    return false;
}

} // namespace engstrom
