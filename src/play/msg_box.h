#pragma once

// A message box (msgbox.ui; docs/formats/front-end.md, "Message boxes"): a
// YES/NO question that starts on NO, or a note with OK. Its whole text in
// MSG_DATA, the brackets on the selected answer; BACK does nothing. The
// front end's and a race's boxes.

#include "frontend/navigator.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "play/front_end_window.h"
#include "play/movie_player.h"
#include "play/screen_settings.h"

#include <string>

namespace play {

class MsgBox {
public:
    enum class Choices { Ok, YesNo, None };  // None: a notice the code closes (JOINING GAME...)
    // `navigator`: where the box's menu selection is remembered.
    MsgBox(gfx::Device& device, const ScreenSettings& settings, const std::string& text, Choices choices,
           const frontend::Navigator& navigator);

    Choices choices() const { return choices_; }
    // A question that starts on YES (most start on NO).
    void startOnYes();

    // One step: the box takes input once its transitions are over. A move
    // plays SELECT; SELECT plays CLICK and answers.
    enum class Answer { None, Yes, No, Ok };
    Answer step(frontend::UiCode code, float seconds, frontend::UiSounds& sounds);

    // A tap at x, y (as FrontEndWindow::touched takes it): the keys it
    // stands for. An OK box: anywhere, SELECT; YES / NO: the other row, a
    // move to it; the chosen one or a prompt, its key.
    frontend::UiKeys tap(float x, float y, const std::function<std::string(const std::string&)>& promptAction,
                         float reach) const;

    void draw(gfx::Device& device, MoviePlayer& movies, float width, float height, float seconds, float frameSeconds) {
        window_.draw(device, movies, width, height, seconds, frameSeconds);
    }

private:
    Choices choices_;
    FrontEndWindow window_;
};

} // namespace play
