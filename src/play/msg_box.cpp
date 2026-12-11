#include "play/msg_box.h"

#include "core/text.h"

namespace play {

namespace {

// The box's parts by its kind of choice: a YES/NO question, or a note to
// continue from.
const char* const kYesNoHidden[] = {"MSG_CANCEL", "MSG_CONTINUE", "MSG_CONTINUE_ICON", "PROGRESS_BAR", "ANIM"};
const char* const kOkHidden[] = {"MSG_CANCEL", "MSG_MENU",        "MSG_MENU_BACK", "PROGRESS_BAR", "SEL_BUT",
                                 "SEL_TEXT",   "MSG_BOTTOMPANEL", "MSG_ANILINE3",  "ANIM"};

} // namespace

MsgBox::MsgBox(gfx::Device& device, const ScreenSettings& settings, const std::string& text, Choices choices,
               const frontend::Navigator& navigator)
    : choices_(choices), window_(device, settings, "msgbox") {
    scene::UiScreen& box = window_.screen();
    if (choices == Choices::YesNo) {
        for (const char* id : kYesNoHidden) box.setVisible(id, false);
    } else {
        for (const char* id : kOkHidden) box.setVisible(id, false);
    }
    if (choices == Choices::None) {
        for (const char* id : {"MSG_CONTINUE", "MSG_CONTINUE_ICON"}) box.setVisible(id, false);
    }
    // The whole text in MSG_DATA, Multiline; the title empty; the brackets
    // (MSG_MENU_BACK's items) on the selected answer.
    box.setText("MSG_DATA", text);
    box.setMultiline("MSG_DATA", true);
    box.setText("TITLE", "");
    window_.menus().follow("MSG_MENU_BACK", "MSG_MENU");
    window_.opened(navigator);
    // A question starts on NO.
    frontend::Menu* menu = window_.menus().find("MSG_MENU");
    frontend::Menu* back = window_.menus().find("MSG_MENU_BACK");
    if (menu) menu->select(menu->find("no"));
    if (menu && back) back->follow(menu->selected());
}

void MsgBox::startOnYes() {
    frontend::Menu* menu = window_.menus().find("MSG_MENU");
    frontend::Menu* back = window_.menus().find("MSG_MENU_BACK");
    if (menu) menu->select(menu->find("yes"));
    if (menu && back) back->follow(menu->selected());
}

MsgBox::Answer MsgBox::step(frontend::UiCode code, float seconds, frontend::UiSounds& sounds) {
    // Input while the box comes in completes its transitions and counts at
    // once, as in every window (docs/formats/front-end.md, "Input").
    const frontend::Menu::Step moved = window_.step(code, seconds);
    if (moved.moved) sounds.play("SELECT");
    if (code != frontend::UiCode::Select || choices_ == Choices::None) return Answer::None;
    sounds.play("CLICK");
    if (choices_ == Choices::Ok) return Answer::Ok;
    const frontend::Menu* menu = window_.menus().find("MSG_MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    return item && core::toLower(item->action) == "yes" ? Answer::Yes : Answer::No;
}

frontend::UiKeys MsgBox::tap(float x, float y, const std::function<std::string(const std::string&)>& promptAction,
                             float reach) const {
    const FrontEndWindow::Touched t = window_.touched(x, y, promptAction, reach);
    if (!t.action.empty()) return frontend::keysFor(t.action);
    frontend::UiKeys keys;
    if (choices_ == Choices::Ok || (t.row >= 0 && t.row == t.selected)) {
        keys.select = true;
    } else if (t.row >= 0) {
        (t.row < t.selected ? keys.up : keys.down) = true;  // (the two rows: one move)
    }
    return keys;
}

} // namespace play
