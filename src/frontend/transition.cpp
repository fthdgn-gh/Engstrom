#include "frontend/transition.h"

#include "core/text.h"

#include <algorithm>

namespace frontend {

Transition::Effect Transition::effectNamed(const std::string& word) {
    const std::string w = core::toUpper(word);
    if (w == "SLIDE_LR") return Effect::SlideLR;
    if (w == "SLIDE_RL") return Effect::SlideRL;
    if (w == "SLIDE_TB") return Effect::SlideTB;
    if (w == "SLIDE_BT") return Effect::SlideBT;
    if (w == "GROW") return Effect::Grow;
    if (w == "FALSH") return Effect::Flash;
    if (w.rfind("GROW_", 0) == 0 || w == "SLIDE_LRBT" || w == "SLIDE_RLBT" || w == "SLIDE_LRTB" || w == "SLIDE_RLTB") {
        return Effect::Still;
    }
    return Effect::FadeIn;  // FADEIN, and any word the game does not know
}

Transition::Transition(Effect effect, float duration, float delay, bool loop)
    : effect_(effect), duration_(std::max(0.0f, duration)), delay_(std::max(0.0f, delay)), loop_(loop) {
    restart();
}

void Transition::restart() {
    out_ = false;
    remaining_ = duration_;
    delayLeft_ = delay_;
}

void Transition::startExit() {
    out_ = true;
    remaining_ = duration_;
    delayLeft_ = 0.0f;
}

void Transition::advance(float seconds) {
    if (delayLeft_ > 0.0f) {
        delayLeft_ -= seconds;
        return;
    }
    if (remaining_ <= 0.0f) return;
    remaining_ -= seconds;
    if (remaining_ <= 0.0f) {
        remaining_ = 0.0f;
        if (loop_) restart();
    }
}

void Transition::finish() {
    remaining_ = 0.0f;
    delayLeft_ = 0.0f;
}

bool Transition::running() const {
    return delayLeft_ > 0.0f || remaining_ > 0.0f;
}

float Transition::progress() const {
    if (duration_ <= 0.0f) return delayLeft_ > 0.0f ? 0.0f : 1.0f;
    return std::clamp(1.0f - remaining_ / duration_, 0.0f, 1.0f);
}

Transition::Look Transition::look() const {
    Look l;
    if (effect_ == Effect::Still) return l;
    const float p = delayLeft_ > 0.0f ? 0.0f : progress();
    if (out_ && p >= 1.0f) {
        l.hidden = true;  // gone
        return l;
    }
    const float in = out_ ? 1.0f - p : p;  // 1: in place, 0: at the start of the way in
    switch (effect_) {
        case Effect::SlideLR:
            l.dx = -(1.0f - in);
            break;
        case Effect::SlideRL:
            l.dx = 1.0f - in;
            break;
        case Effect::SlideTB:
            l.dy = -(1.0f - in);
            break;
        case Effect::SlideBT:
            l.dy = 1.0f - in;
            break;
        case Effect::FadeIn:
            l.alpha = in;
            break;
        case Effect::Grow:
            l.size = in;
            if (!out_) l.alpha = in;  // going out it only shrinks
            break;
        case Effect::Flash:
            // A box is not drawn during its delay; then a white flash over it
            // fades out (in reverse going out).
            if (!out_ && delayLeft_ > 0.0f) l.hidden = true;
            l.flash = 1.0f - in;
            break;
        case Effect::Still:
            break;
    }
    return l;
}

} // namespace frontend
