#pragma once

// The front end's input: what the UI action map holds this step, turned into
// one input code, with the game's repeat for held directions
// (docs/formats/front-end.md, "Input").

#include <array>
#include <string>

namespace frontend {

enum class UiCode {
    None,
    Up,
    Down,
    Left,
    Right,
    Select,  // SELECT or START
    Select2,
    Select3,
    Select4,
    Select5,
    Select6,
    Select7,
    Back,  // BACK or BACK2
};

// The UI actions this step: directions while held, buttons on the step their
// press starts.
struct UiKeys {
    bool left = false, right = false, up = false, down = false;
    bool start = false, select = false, back = false;
    std::array<bool, 6> extra{};  // SELECT2 .. SELECT7
};

// The keys a UI action (SELECT, START, BACK, BACK2, SELECT2..SELECT7, UP, DOWN,
// LEFT, RIGHT) is:
// a key prompt's, as a touch on it presses it.
UiKeys keysFor(const std::string& action);

class UiInput {
public:
    // One step of `seconds`: the code it gives (None most steps). A held
    // direction gives its code, then nothing for 0.25 s (0.075 s when it is
    // the direction given last); a button pressed this step wins.
    UiCode step(const UiKeys& keys, float seconds);

private:
    float wait_ = 0;  // seconds before a direction can give its code again
    UiCode last_ = UiCode::None;
};

} // namespace frontend
