#pragma once

// An element's transition: how it comes in when its window opens, or goes
// out when the window's logic asks (docs/formats/front-end.md,
// "Transitions"). Pure state: the drawing code asks look() and applies it.

#include <string>

namespace frontend {

class Transition {
public:
    enum class Effect {
        Still,  // GROW_* and the diagonal slides: the game animates nothing
        SlideLR,
        SlideRL,
        SlideTB,
        SlideBT,
        FadeIn,
        Grow,
        Flash,  // the data's FALSH
    };
    // The effect a `Transition` line names (any case); an unknown word fades
    // in, as in the game.
    static Effect effectNamed(const std::string& word);

    Transition() = default;
    Transition(Effect effect, float duration, float delay, bool loop);

    // Coming in again from the start (the window opened).
    void restart();
    // Going out from now, no delay (the window's logic asked).
    void startExit();
    // Progress by `seconds`: the delay first, then the duration. Advances
    // only while the element is drawn, so call it after drawing.
    void advance(float seconds);
    // Straight to the end (any input while transitions run).
    void finish();

    bool running() const;  // its delay or duration not over yet
    bool exiting() const { return out_; }
    float progress() const;  // 0..1

    // How the element looks now: an offset in screen widths and heights,
    // alpha and size multipliers, a white flash over a box (0..1), and
    // whether it is not drawn at all.
    struct Look {
        float dx = 0, dy = 0;
        float alpha = 1, size = 1;
        float flash = 0;
        bool hidden = false;
    };
    Look look() const;

private:
    Effect effect_ = Effect::Still;
    float duration_ = 0, delay_ = 0;
    bool loop_ = false;
    float remaining_ = 0, delayLeft_ = 0;
    bool out_ = false;
};

} // namespace frontend
