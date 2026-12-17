#pragma once

// game::HudWindow onto a scene::UiScreen: how the race HUD's values reach
// the game's window.

#include "game/hud/race_hud.h"
#include "scene/ui/ui_screen.h"

namespace play {

class HudWindow final : public game::HudWindow {
public:
    explicit HudWindow(scene::UiScreen& screen) : screen_(screen) {}

    bool has(const std::string& id) const override { return screen_.has(id); }
    void setText(const std::string& id, const std::string& text) override { screen_.setText(id, text); }
    void setVisible(const std::string& id, bool visible) override { screen_.setVisible(id, visible); }
    void setValue(const std::string& id, float value) override { screen_.setValue(id, value); }
    void setTexture(const std::string& id, const std::string& texture) override { screen_.setTexture(id, texture); }
    void setColour(const std::string& id, const float rgba[4]) override { screen_.setColour(id, rgba); }
    void setTextColour(const std::string& id, const float rgba[4]) override { screen_.setTextColour(id, rgba); }
    void setNeedleColour(const std::string& id, const float rgba[4]) override { screen_.setNeedleColour(id, rgba); }
    void setAlpha(const std::string& id, float alpha) override { screen_.setAlpha(id, alpha); }
    void setHudColours(const float panel[4], const float text[4], const float bright[4], int seat) override {
        screen_.setHudColours(panel, text, bright, seat);
    }
    void setRect(const std::string& id, float x, float y, float width, float height) override {
        screen_.setRect(id, x, y, width, height);
    }
    void setFixedWidth(const std::string& id, float units) override { screen_.setFixedWidth(id, units); }
    void setMenuItems(const std::string& id, std::vector<std::string> items) override {
        screen_.setMenuItems(id, std::move(items));
    }
    void setSelected(const std::string& id, int item) override { screen_.setSelected(id, item); }
    void setUVs(const std::string& id, float u0, float u1, float v0, float v1) override {
        screen_.setUVs(id, u0, u1, v0, v1);
    }
    void addBox(const std::string& id, float x, float y, float width, float height,
                const std::string& texture) override {
        assets::UiElement e;
        e.type = "Box";
        e.id = id;
        e.x = x;
        e.y = y;
        e.width = width;
        e.height = height;
        e.properties.push_back({"Colour", {"255", "255", "255", "255"}});
        e.properties.push_back({"Texture", {texture}});
        screen_.addElement(e);
    }

private:
    scene::UiScreen& screen_;
};

} // namespace play
