#pragma once

// The pad's pictures for the game's key prompts (docs/port/frontend.md,
// "Prompts"): config/prompts.toml names the UI action each prompt texture
// stands for; with a pad in use the prompt shows the picture of the pad
// control bound to that action, data/prompts/<layout>/<control>.png next to
// the executable (tools/make_prompts.py draws them), the layout being the
// pad's face buttons: letters, letters-mirrored or shapes. Its [pairs]: a
// texture of the game's own keys shown as the two controls bound to two
// driving actions, keyboard keys (data/prompts/keys/<key>.png) or pad ones.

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

    // The picture file for prompt texture `texture` (any case) on `device`;
    // empty: the game's own picture (the keyboard, or no pad binding). A
    // pair's: its two files, "a|b" (scene::UiScreen lays them side by side).
    std::string picture(const std::string& texture, const input::PromptDevice& device) const;

private:
    std::string portDir_;
    std::map<std::string, std::string> places_;  // texture (lower case) -> the control's place (south, lt...)
    struct Pair {
        std::string keys[2], places[2];  // the keyboard keys' names (lower case), the pad controls' places
    };
    std::map<std::string, Pair> pairs_;                 // texture (lower case) -> its two controls
    mutable std::map<std::string, std::string> found_;  // a pair's answer by texture and device (files looked up once)
};

} // namespace play
