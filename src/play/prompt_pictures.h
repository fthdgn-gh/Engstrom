#pragma once

// The pad's pictures for the game's key prompts (docs/port/frontend.md,
// "Prompts"): config/prompts.toml names the UI action each prompt texture
// stands for; with a pad in use the prompt shows the glyph of the pad
// control bound to that action, cut from the sheet data/prompts/<layout>.png
// next to the executable (its cells named in <layout>.toml;
// tools/make_prompts.py draws them), the layout being the pad's face
// buttons: letters, letters-mirrored or shapes. Its [pairs]: a texture of
// the game's own keys shown as the two controls bound to two driving
// actions, keyboard keys (the sheet keys.png) or pad ones.

#include "input/controls.h"
#include "input/prompt_device.h"

#include <map>
#include <string>
#include <vector>

namespace play {

class PromptPictures {
public:
    // `controls`: the maps in use (their UI map's pad bindings); `portDir`:
    // the folder with data/.
    PromptPictures(const std::vector<input::ActionMap>& controls, std::string portDir);

    // The picture for prompt texture `texture` (any case) on `device`, as
    // "sheet.png@x,y,w,h" (a glyph's cell, pixels): the pad control's, or
    // the keyboard key's (a key cap); empty: the game's own picture (no
    // binding or no glyph for it). A pair's: its two glyphs, "a|b"
    // (scene::UiScreen lays them side by side).
    std::string picture(const std::string& texture, const input::PromptDevice& device) const;
    // The UI action a prompt texture stands for (SELECT, BACK...); empty:
    // none (a touch on it does what that key does).
    std::string action(const std::string& texture) const;

private:
    std::string portDir_;
    std::map<std::string, std::string> places_;   // texture (lower case) -> the control's place (south, lt...)
    std::map<std::string, std::string> keys_;     // texture (lower case) -> its key (return, escape...)
    std::map<std::string, std::string> actions_;  // texture (lower case) -> its UI action
    struct Pair {
        std::string keys[2], places[2];  // the keyboard keys' names (lower case), the pad controls' places
    };
    std::map<std::string, Pair> pairs_;  // texture (lower case) -> its two controls
    // Each sheet's glyphs: sheet (letters, keys...) -> glyph name -> "file@x,y,w,h".
    std::map<std::string, std::map<std::string, std::string>> glyphs_;
    std::string glyph(const std::string& sheet, const std::string& name) const;  // empty: none
};

} // namespace play
