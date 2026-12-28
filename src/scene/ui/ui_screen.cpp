#include "scene/ui/ui_screen.h"

#include "assets/frontend/languages.h"
#include "assets/graphics/game_texture.h"
#include "assets/graphics/letter_marks.h"
#include "assets/graphics/truetype_font.h"

#include "assets/frontend/ui_patch.h"
#include "assets/graphics/ddt_texture.h"
#include "core/layers.h"
#include "core/log.h"
#include "core/png.h"
#include "core/text.h"
#include "scene/gpu_upload.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <set>
#include <stdexcept>

namespace scene {

namespace {

float number(const assets::UiProperty* p, size_t i, float fallback = 0.0f) {
    return p && i < p->values.size() ? std::strtof(p->values[i].c_str(), nullptr) : fallback;
}

// "A R G B" (0..255) from values[first..first+3] as r, g, b, a (0..1).
void colourOf(const assets::UiProperty* p, size_t first, float out[4]) {
    out[0] = number(p, first + 1, 255.0f) / 255.0f;
    out[1] = number(p, first + 2, 255.0f) / 255.0f;
    out[2] = number(p, first + 3, 255.0f) / 255.0f;
    out[3] = number(p, first, 255.0f) / 255.0f;
}

// UTF-8 to code points.
std::vector<uint32_t> codePoints(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        uint32_t cp = extra == 0 ? c : c & (0x3f >> extra);
        ++i;
        for (; extra > 0 && i < s.size(); --extra, ++i) cp = (cp << 6) | (static_cast<unsigned char>(s[i]) & 0x3f);
        out.push_back(cp);
    }
    return out;
}

// FADEIN duration delay: how far it has faded in after `seconds` (others: in).
float fadeIn(const assets::UiElement& e, float seconds) {
    const assets::UiProperty* t = e.find("Transition");
    if (!t || t->values.empty() || core::toLower(t->values[0]) != "fadein") return 1.0f;
    const float duration = number(t, 1), delay = number(t, 2);
    if (duration <= 0.0f) return seconds >= delay ? 1.0f : 0.0f;
    return std::clamp((seconds - delay) / duration, 0.0f, 1.0f);
}

// The font files' screen sizes (the game picks the largest the screen
// holds in both directions).
constexpr int kFontSizes[][2] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 960}, {1600, 1200}};

// Native text is the game's font files for the screen x this factor, drawn
// at 1 / it (UiScreen::nativeFontWidth). Both the port's:
// - below 720 lines (the PS Vita's 544), 2: the files for twice the screen
//   at half their size. The same proportions as the game's rule (at 960 x
//   544 the 640 files are to the layout what the 1280 ones are at 1920 x
//   1080), with the finer files' letters instead of 12-pixel ones (the game
//   would draw the 640 files);
// - from 2160 lines (4K), 1 / n for n whole 1080s: the game's text for the
//   screen n times smaller, n times its size (at 3840 x 2160 the 1280 files
//   twice over, as the game's at 1920 x 1080). Past its 1600 files the
//   game's text would shrink to the boxes; a whole multiple keeps its
//   proportions and its pixels sharp;
// - 1 between: the game's own.
float nativeTextFactor(float height) {
    if (height < 720.0f) return 2.0f;
    if (height >= 2160.0f) return 1.0f / std::floor(height / 1080.0f);
    return 1.0f;
}

// The size the native font files are drawn at (UiScreen::nativeFontWidth).
float nativeDrawScale(float, float height) {
    return 1.0f / nativeTextFactor(height);
}

// How much bigger than the game's 800 font files text is drawn (`drawnWidth`:
// the drawn file's screen width x its draw scale), at least 1. The game's
// code moves and spaces some things by fixed pixels, sized for its smaller
// files (arrows beside a choice, scrolling text, graph strokes): the port
// scales them by this so they keep to the text, the game's own where its
// 800 files (or smaller) are drawn.
float overGameText(float drawnWidth) {
    return std::max(1.0f, drawnWidth / 800.0f);
}

} // namespace

UiScreen::UiScreen(gfx::Device& device, const std::string& installDir, const std::string& name,
                   const std::string& language, bool mods)
    : device_(device), files_(installDir), installDir_(installDir), mods_(mods) {
    if (!mods) files_.ignoreMods();
    files_.mount("ui.dat");
    const std::string lower = core::toLower(name);
    auto text = files_.read("windows\\" + lower + ".ui");
    if (!text) throw std::runtime_error("no window " + name + " in ui.dat");
    window_ = assets::parseUiWindow(std::string(text->begin(), text->end()), name);
    // The mods' changes to it (config/ui.toml).
    if (mods) assets::patchUiWindow(window_, lower);
    readPlaces();
    // The captions in the game's language (assets::language()), or a
    // language named here; English's where the install has none.
    assets::Language chosen = assets::language();
    if (!language.empty()) {
        for (const assets::Language& l : assets::loadLanguages()) {
            if (l.id == core::toLower(language)) chosen = l;
        }
    }
    auto captions = readLanguageFile(chosen, "windows\\" + chosen.captions + "\\" + lower + "." + chosen.extension);
    const assets::Language& english = assets::englishLanguage();
    if (!captions) captions = files_.read("windows\\" + english.captions + "\\" + lower + "." + english.extension);
    if (captions) captions_ = assets::parseUiCaptions(*captions);
    if (chosen.added) {
        // A mod's language may have only some of a window's lines.
        captions = files_.read("windows\\" + english.captions + "\\" + lower + "." + english.extension);
        if (captions) assets::fillText(captions_, assets::parseUiCaptions(*captions));
    }
    // A unit quad; each draw places it with its model matrix.
    std::vector<gfx::Vertex> v(4);
    const float corners[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int i = 0; i < 4; ++i) {
        v[size_t(i)] = gfx::Vertex{};
        v[size_t(i)].position[0] = corners[i][0];
        v[size_t(i)].position[1] = corners[i][1];
        v[size_t(i)].uv[0] = corners[i][0];
        v[size_t(i)].uv[1] = corners[i][1];
        std::memset(v[size_t(i)].colour, 255, sizeof v[size_t(i)].colour);
    }
    // Split along the top right - bottom left diagonal, as the game's quads
    // (their corners in strip order, docs/formats/front-end.md).
    quad_ = device_.createMesh(v, {0, 1, 3, 1, 2, 3});
}

UiScreen::~UiScreen() {
    device_.destroyMesh(quad_);
    for (auto& [name, tex] : textures_) {
        if (tex) device_.destroyTexture(tex);
    }
    for (auto& [name, font] : fonts_) {
        if (!font) continue;
        for (gfx::TextureId page : font->pages) device_.destroyTexture(page);
    }
}

UiScreen::State& UiScreen::state(const std::string& id) {
    return states_[core::toLower(id)];
}

void UiScreen::setText(const std::string& id, const std::string& text) {
    State& s = state(id);
    s.hasText = true;
    s.text = text;
    s.ghostTime = 1.5f;  // the ghosts' cycle starts again
}

void UiScreen::setVisible(const std::string& id, bool visible) {
    state(id).visible = visible;
}

void UiScreen::setHighlighted(const std::string& id, bool highlighted) {
    state(id).highlight = highlighted ? 1 : 0;
}

void UiScreen::setMenuView(const std::string& id, MenuView view) {
    menuViews_[core::toLower(id)] = std::move(view);
}

void UiScreen::restartTickers() {
    for (auto& [id, s] : states_) {
        s.ticker.started = false;
        s.help.started = false;
    }
}

void UiScreen::setSelected(const std::string& id, int item) {
    state(id).selected = item;
}

void UiScreen::eraseMenuItem(const std::string& id, const std::string& action) {
    for (assets::UiElement& e : window_.elements) {
        if (core::toLower(e.id) != core::toLower(id)) continue;
        const std::string wanted = core::toLower(action);
        auto& props = e.properties;
        props.erase(std::remove_if(props.begin(), props.end(),
                                   [&](const assets::UiProperty& p) {
                                       const std::string key = core::toLower(p.key);
                                       const size_t at = key == "additem" ? 2 : key == "addtextureditem" ? 4 : 0;
                                       return at != 0 && p.values.size() > at && core::toLower(p.values[at]) == wanted;
                                   }),
                    props.end());
    }
}

void UiScreen::eraseMenuItemAt(const std::string& id, size_t index) {
    for (assets::UiElement& e : window_.elements) {
        if (core::toLower(e.id) != core::toLower(id)) continue;
        size_t n = 0;
        for (auto it = e.properties.begin(); it != e.properties.end(); ++it) {
            const std::string key = core::toLower(it->key);
            if (key != "additem" && key != "addtextureditem") continue;
            if (n++ == index) {
                e.properties.erase(it);
                return;
            }
        }
    }
}

void UiScreen::insertElement(const std::string& after, const assets::UiElement& element) {
    auto& all = window_.elements;
    auto at = std::find_if(all.begin(), all.end(),
                           [&](const assets::UiElement& e) { return core::toLower(e.id) == core::toLower(after); });
    all.insert(at == all.end() ? at : at + 1, element);
}

void UiScreen::duplicateMenuItem(const std::string& id, size_t index) {
    for (assets::UiElement& e : window_.elements) {
        if (core::toLower(e.id) != core::toLower(id)) continue;
        size_t n = 0;
        for (size_t i = 0; i < e.properties.size(); ++i) {
            const std::string key = core::toLower(e.properties[i].key);
            if (key != "additem" && key != "addtextureditem") continue;
            if (n++ != index) continue;
            const assets::UiProperty copy = e.properties[i];
            e.properties.insert(e.properties.begin() + std::ptrdiff_t(i) + 1, copy);
            return;
        }
    }
}

std::string UiScreen::captionOf(const assets::UiProperty* p, size_t at) const {
    if (!p || at >= p->values.size()) return {};
    const std::string& word = p->values[at];
    if (word.size() > 1 && word[0] == '@') return assets::portText(word.substr(1));
    return caption(std::atoi(word.c_str()));
}

std::vector<std::string> UiScreen::menuCaptions(const std::string& id) const {
    std::vector<std::string> out;
    const assets::UiElement* e = window_.find(id);
    if (!e) return out;
    for (const assets::UiProperty& p : e->properties) {
        const std::string key = core::toLower(p.key);
        const size_t at = key == "additem" ? 0 : key == "addtextureditem" ? 2 : std::string::npos;
        if (at == std::string::npos) continue;
        out.push_back(captionOf(&p, at));
    }
    return out;
}

std::vector<std::string> UiScreen::shownCaptions(const std::string& id) const {
    const auto set = states_.find(core::toLower(id));
    return set != states_.end() && set->second.hasItems ? set->second.items : menuCaptions(id);
}

std::vector<std::string> UiScreen::menuActions(const std::string& id) const {
    std::vector<std::string> out;
    const assets::UiElement* e = window_.find(id);
    if (!e) return out;
    for (const assets::UiProperty& p : e->properties) {
        // AddItem <caption> <n> <action> ..., AddTexturedItem <tex> <tex> <n> <n> <action> ...
        const std::string key = core::toLower(p.key);
        const size_t at = key == "additem" ? 2 : key == "addtextureditem" ? 4 : 0;
        if (at == 0 || p.values.empty()) continue;
        out.push_back(p.values.size() > at ? core::toLower(p.values[at]) : std::string());
    }
    return out;
}

bool UiScreen::verticalMenu(const std::string& id) const {
    const assets::UiElement* e = window_.find(id);
    const assets::UiProperty* type = e ? e->find("MenuType") : nullptr;
    return !(type && !type->values.empty() && core::toLower(type->values[0]) == "horizontal");
}

bool UiScreen::visible(const std::string& id) const {
    const auto it = states_.find(core::toLower(id));
    return it == states_.end() || it->second.visible;
}

std::optional<UiScreen::Drawn> UiScreen::textPlace(const std::string& id) const {
    const std::string wanted = core::toLower(id);
    for (const Drawn& d : texts_) {
        if (core::toLower(d.element) == wanted) return d;
    }
    return std::nullopt;
}

void UiScreen::setValue(const std::string& id, float value) {
    state(id).value = value;
}

void UiScreen::setTexture(const std::string& id, const std::string& texture) {
    state(id).texture = texture;
}

void UiScreen::setColour(const std::string& id, const float rgba[4]) {
    State& s = state(id);
    s.hasColour = true;
    std::copy(rgba, rgba + 4, s.colour);
}

void UiScreen::setTextColour(const std::string& id, const float rgba[4]) {
    State& s = state(id);
    s.hasTextColour = true;
    std::copy(rgba, rgba + 4, s.textColour);
}

void UiScreen::setHighTextColour(const std::string& id, const float rgba[4]) {
    State& s = state(id);
    s.hasHighTextColour = true;
    std::copy(rgba, rgba + 4, s.highTextColour);
}

void UiScreen::setNeedleColour(const std::string& id, const float rgba[4]) {
    State& s = state(id);
    s.hasNeedleColour = true;
    std::copy(rgba, rgba + 4, s.needleColour);
}

void UiScreen::setAlpha(const std::string& id, float alpha) {
    state(id).alpha = alpha;
}

void UiScreen::setUVs(const std::string& id, float u0, float u1, float v0, float v1) {
    State& s = state(id);
    s.hasUVs = true;
    s.uvs[0] = u0;
    s.uvs[1] = u1;
    s.uvs[2] = v0;
    s.uvs[3] = v1;
}

void UiScreen::moveElements(float fromY, float toY, float dy) {
    for (assets::UiElement& e : window_.elements) {
        if (e.y >= fromY && e.y < toY) e.y += dy;
    }
}

void UiScreen::setRect(const std::string& id, float x, float y, float width, float height) {
    State& s = state(id);
    s.hasRect = true;
    s.rect[0] = x;
    s.rect[1] = y;
    s.rect[2] = width;
    s.rect[3] = height;
}

void UiScreen::setFixedWidth(const std::string& id, float units) {
    const assets::UiElement* e = window_.find(id);
    if (!e) return;
    for (const char* key : {"Font", "HighFont"}) {
        const assets::UiProperty* p = e->find(key);
        // (Not a mod's TrueType font: the game's digital one's spacing.)
        if (p && !p->values.empty() && p->values[0].find('@') == std::string::npos) {
            fixedWidths_[core::toLower(p->values[0])] = units;
        }
    }
}

void UiScreen::setView(const std::string& id, View view) {
    views_[core::toLower(id)] = std::move(view);
}

namespace {

std::function<std::string(const std::string&)>& promptPictures() {
    static std::function<std::string(const std::string&)> resolve;
    return resolve;
}

struct TextLetters {
    std::string letters;
    std::vector<uint8_t> font;
};
TextLetters& textLetters() {
    static TextLetters t;
    return t;
}

} // namespace

void UiScreen::setPromptPictures(std::function<std::string(const std::string&)> resolve) {
    promptPictures() = std::move(resolve);
}

void UiScreen::setTextLetters(std::string letters, std::vector<uint8_t> font) {
    textLetters() = {std::move(letters), std::move(font)};
}

gfx::TextureId UiScreen::texture(const std::string& name) {
    const std::string lower = core::toLower(name);
    // A prompt shown for the device in use: the port's picture.
    if (promptPictures()) {
        if (const std::string file = promptPictures()(lower); !file.empty()) {
            const std::string key = "file:" + file;
            if (auto known = textures_.find(key); known != textures_.end()) return known->second;
            gfx::TextureId id = 0;
            uint32_t w = 0, h = 0;
            std::vector<uint8_t> rgba;
            // "a|b": the pictures side by side, cropped to their drawings
            // (a shared height) with a gap between, to fill a small slot.
            struct Part {
                uint32_t w = 0, h = 0;
                std::vector<uint8_t> rgba;
                uint32_t x0 = 0, x1 = 0, y0 = 0, y1 = 0;  // the drawing's bounds (alpha), x1/y1 past it
            };
            std::vector<Part> parts;
            bool read = true;
            for (size_t from = 0; read && from <= file.size();) {
                const size_t bar = std::min(file.find('|', from), file.size());
                Part part;
                // "sheet.png@x,y,w,h": that cell of the sheet (decoded once).
                const std::string spec = file.substr(from, bar - from);
                const size_t at = spec.rfind('@');
                int cell[4] = {0, 0, 0, 0};
                const bool cut = at != std::string::npos && std::sscanf(spec.c_str() + at + 1, "%d,%d,%d,%d", &cell[0],
                                                                        &cell[1], &cell[2], &cell[3]) == 4;
                const std::string path = cut ? spec.substr(0, at) : spec;
                struct Sheet {
                    uint32_t w = 0, h = 0;
                    std::vector<uint8_t> rgba;
                    bool ok = false;
                };
                static std::map<std::string, Sheet> sheets;  // read again when the mods change
                static unsigned readIn = core::layersGeneration();
                if (readIn != core::layersGeneration()) {
                    sheets.clear();
                    readIn = core::layersGeneration();
                }
                auto [found, fresh] = sheets.try_emplace(path);
                Sheet& sheet = found->second;
                if (fresh) {
                    const auto data = core::GameFiles::readFile(path);
                    sheet.ok = data && core::readPng(*data, sheet.w, sheet.h, sheet.rgba);
                }
                read = sheet.ok;
                if (read && !cut) {
                    part.w = sheet.w, part.h = sheet.h, part.rgba = sheet.rgba;
                } else if (read) {
                    read = cell[0] >= 0 && cell[1] >= 0 && cell[2] > 0 && cell[3] > 0 &&
                           uint32_t(cell[0] + cell[2]) <= sheet.w && uint32_t(cell[1] + cell[3]) <= sheet.h;
                    if (read) {
                        part.w = uint32_t(cell[2]), part.h = uint32_t(cell[3]);
                        part.rgba.resize(size_t(part.w) * part.h * 4);
                        for (uint32_t y = 0; y < part.h; ++y)
                            std::copy_n(sheet.rgba.data() + ((size_t(cell[1]) + y) * sheet.w + size_t(cell[0])) * 4,
                                        size_t(part.w) * 4, part.rgba.data() + size_t(y) * part.w * 4);
                    }
                }
                part.x0 = part.w, part.y0 = part.h;
                for (uint32_t y = 0; read && y < part.h; ++y) {
                    for (uint32_t x = 0; x < part.w; ++x) {
                        if (part.rgba[(size_t(y) * part.w + x) * 4 + 3] < 16) continue;
                        part.x0 = std::min(part.x0, x), part.x1 = std::max(part.x1, x + 1);
                        part.y0 = std::min(part.y0, y), part.y1 = std::max(part.y1, y + 1);
                    }
                }
                if (read && part.x1 == 0) part.x0 = 0, part.x1 = part.w, part.y0 = 0, part.y1 = part.h;
                parts.push_back(std::move(part));
                from = bar + 1;
            }
            if (parts.size() == 1 && read) {
                w = parts[0].w, h = parts[0].h;
                rgba = std::move(parts[0].rgba);
            } else if (read) {
                uint32_t top = UINT32_MAX, bottom = 0;
                for (const Part& p : parts) top = std::min(top, p.y0), bottom = std::max(bottom, p.y1);
                h = bottom - top;
                const uint32_t gap = h / 6;
                for (const Part& p : parts) w += (p.x1 - p.x0) + (w ? gap : 0);
                rgba.assign(size_t(w) * h * 4, 0);
                uint32_t at = 0;
                for (const Part& p : parts) {
                    if (at) at += gap;
                    for (uint32_t y = 0; y < h; ++y) {
                        if (top + y >= p.h) break;
                        std::copy_n(p.rgba.data() + (size_t(top + y) * p.w + p.x0) * 4, size_t(p.x1 - p.x0) * 4,
                                    rgba.data() + (size_t(y) * w + at) * 4);
                    }
                    at += p.x1 - p.x0;
                }
            }
            if (read && w > 0) {
                id = device_.createTexture(gfx::TextureFormat::RGBA8, {{w, h, rgba.data(), rgba.size()}});
                gfx::Sampler sampler;
                sampler.addressU = sampler.addressV = gfx::AddressMode::Clamp;
                samplers_[id] = sampler;
            } else {
                core::logWarning("prompt picture not found: " + file);
            }
            return textures_[key] = id;
        }
    }
    auto it = textures_.find(lower);
    if (it != textures_.end()) return it->second;
    gfx::TextureId id = 0;
    // The controller prompts (ui_selecta, ui_back...) exist only per language,
    // ui_selecta_e.ddt for English: tried when the plain name is missing, the
    // language's letter first (GUESS: how the game picks the language's copy
    // is not decoded).
    // A mod's picture in its place: ui/textures/<name>.png (ui.dat has none).
    if (auto png = files_.read("textures\\" + lower + ".png")) {
        uint32_t w = 0, h = 0;
        std::vector<uint8_t> rgba;
        if (core::readPng(*png, w, h, rgba) && w > 0 && h > 0) {
            id = device_.createTexture(gfx::TextureFormat::RGBA8, {{w, h, rgba.data(), rgba.size()}});
            gfx::Sampler sampler;
            sampler.addressU = sampler.addressV = gfx::AddressMode::Clamp;
            samplers_[id] = sampler;
            return textures_[lower] = id;
        }
        core::logWarning("ui texture " + name + ".png: not a PNG this reads");
    }
    // Engstrom's own: data/ui/<name>.png beside config/.
    if (lower.rfind("engstrom_", 0) == 0) {
        uint32_t w = 0, h = 0;
        std::vector<uint8_t> rgba;
        const auto png = core::GameFiles::readFile(
            (std::filesystem::path(core::layers().portDir) / "data" / "ui" / (lower + ".png")).string());
        if (png && core::readPng(*png, w, h, rgba) && w > 0 && h > 0) {
            id = device_.createTexture(gfx::TextureFormat::RGBA8, {{w, h, rgba.data(), rgba.size()}});
            gfx::Sampler sampler;
            sampler.addressU = sampler.addressV = gfx::AddressMode::Clamp;
            samplers_[id] = sampler;
            return textures_[lower] = id;
        }
    }
    auto data = files_.read("textures\\" + lower + ".ddt");
    if (!data) data = files_.read("textures\\" + lower + "_" + assets::language().letter + ".ddt");
    if (!data) data = files_.read("textures\\" + lower + "_e.ddt");
    // A modding tool's logo or picture may be a .dds (docs/port/modding.md).
    const auto dds = data ? std::nullopt : files_.read("textures\\" + lower + ".dds");
    if (data || dds) {
        try {
            const assets::DdtTexture ddt =
                data ? assets::parseDdt(*data, lower) : assets::textureFromDds(*dds, lower + ".dds");
            id = uploadTexture(device_, ddt);
            gfx::Sampler sampler = samplerFor(ddt);
            sampler.addressU = sampler.addressV = gfx::AddressMode::Clamp;  // (as drawn before; scrolls are split)
            samplers_[id] = sampler;
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    } else {
        core::logWarning("ui texture not found: " + name);
    }
    textures_[lower] = id;
    return id;
}

int UiScreen::nativeFontWidth(float width, float height) const {
    const float k = nativeTextFactor(height);
    return fontWidth(width * k, height * k);
}

int UiScreen::fontWidth(float width, float height) const {
    int file = kFontSizes[0][0];
    for (const auto& size : kFontSizes) {
        if (width >= float(size[0]) && height >= float(size[1])) file = size[0];
    }
    return file;
}

const UiScreen::Font* UiScreen::textFont(const std::string& name, float scaleWidth, float& scale) {
    scale = 1.0f;
    if (name.find('@') != std::string::npos) {
        const Font* f = trueTypeFont(name, scaleWidth);
        if (f) scale = scaleWidth / float(f->screenWidth);
        return f;
    }
    // Native: the screen's font files at their size. Scaled: the files for
    // the layout's width, stretched to it.
    const bool native = textSize_ == TextSize::Native;
    const Font* f = font(name, native ? nativeFontWidth(width_, height_) : fontWidth(scaleWidth, scaleWidth * 0.75f));
    if (f) scale = native ? nativeDrawScale(width_, height_) * textGrowth_ : scaleWidth / float(f->screenWidth);
    return f;
}

std::optional<std::vector<uint8_t>> UiScreen::readLanguageFile(const assets::Language& language,
                                                               const std::string& name) {
    if (mods_ || !language.added) return files_.read(name);
    // A window read without the mods (the MODS screen) still reads in a
    // language a mod added.
    core::GameFiles all(installDir_);
    all.mount("ui.dat");
    return all.read(name);
}

void UiScreen::addLanguageLetters(assets::D8fFont& font) {
    // A mod's language's letters that the font lacks.
    const assets::Language& l = assets::language();
    if (!l.letters.empty()) {
        if (!l.font.empty() && lettersFont_.empty()) {
            if (auto data = readLanguageFile(l, "fonts\\" + core::toLower(l.font) + ".ttf"))
                lettersFont_ = std::move(*data);
        }
        assets::addLetters(font, l.letters, lettersFont_);
    }
    // Then those of texts from no game file (players' music titles).
    const TextLetters& t = textLetters();
    if (!t.letters.empty()) assets::addLetters(font, t.letters, t.font);
}

const UiScreen::Font* UiScreen::trueTypeFont(const std::string& name, float scaleWidth) {
    // Baked again only as the width moves past 8 pixels (a resized window).
    const int width = std::max(64, int(std::lround(scaleWidth / 8.0f)) * 8);
    const std::string lower = core::toLower(name);
    const std::string key = lower + "_" + std::to_string(width);
    if (auto it = fonts_.find(key); it != fonts_.end()) return it->second.get();
    std::unique_ptr<Font> f;
    const size_t at = lower.find('@');
    const std::string file = lower.substr(0, at);
    float size = 0.0f;
    try {
        size = std::stof(lower.substr(at + 1));
    } catch (const std::exception&) {
    }
    auto data = files_.read("fonts\\" + file + ".ttf");
    if (!data) data = files_.read("fonts\\" + file + ".otf");
    if (!data || size <= 0.0f) {
        core::logWarning("ui font not found: " + name);
    } else {
        try {
            f = std::make_unique<Font>();
            f->data = assets::bakeTrueType(*data, size * float(width) / 640.0f, name);
            addLanguageLetters(f->data);
            f->screenWidth = width;
            for (const assets::D8fPage& p : f->data.pages) {
                const std::vector<uint8_t> rgba = f->data.rgba(p);
                f->pages.push_back(
                    device_.createTexture(gfx::TextureFormat::RGBA8, {{p.width, p.height, rgba.data(), rgba.size()}}));
            }
        } catch (const std::exception& e) {
            core::logWarning(e.what());
            f.reset();
        }
    }
    return (fonts_[key] = std::move(f)).get();
}

const UiScreen::Font* UiScreen::font(const std::string& name, int width) {
    if (name.find('@') != std::string::npos) return trueTypeFont(name, areaWidth());
    const std::string key = core::toLower(name) + "_" + std::to_string(width);
    auto it = fonts_.find(key);
    if (it != fonts_.end()) return it->second.get();
    std::unique_ptr<Font> f;
    if (auto data = files_.read("fonts\\" + key + ".d8f")) {
        try {
            f = std::make_unique<Font>();
            f->data = assets::parseD8f(*data, key);
            addLanguageLetters(f->data);
            f->screenWidth = width;
            for (const assets::D8fPage& p : f->data.pages) {
                // Through the font's palette: outlined fonts keep their
                // black ring, which the text colour does not tint.
                const std::vector<uint8_t> rgba = f->data.rgba(p);
                f->pages.push_back(
                    device_.createTexture(gfx::TextureFormat::RGBA8, {{p.width, p.height, rgba.data(), rgba.size()}}));
            }
        } catch (const std::exception& e) {
            core::logWarning(e.what());
            f.reset();
        }
    } else {
        core::logWarning("ui font not found: " + key);
    }
    return (fonts_[key] = std::move(f)).get();
}

void UiScreen::quad(gfx::Device& device, const float c[4][2], gfx::TextureId tex, const float uv[4],
                    const float colour[4], bool additive, const float (*cornerColours)[4]) const {
    // Screen pixels (y down) to clip space (-1..1, y up): the unit quad's
    // (0, 0), (1, 0) and (0, 1) corners go to c[0], c[1] and c[3].
    const auto clip = [&](const float p[2], float out[2]) {
        out[0] = p[0] / width_ * 2.0f - 1.0f;
        out[1] = 1.0f - p[1] / height_ * 2.0f;
    };
    float o[2], x[2], y[2];
    clip(c[0], o);
    clip(c[1], x);
    clip(c[3], y);
    gfx::DrawCall call;
    call.mesh = quad_;
    call.indexCount = 6;
    call.texture = tex;
    call.sampler = {gfx::Filter::Linear, gfx::Filter::Linear, gfx::Filter::Linear, gfx::AddressMode::Clamp,
                    gfx::AddressMode::Clamp};
    if (const auto it = samplers_.find(tex); it != samplers_.end()) call.sampler = it->second;
    call.shading = gfx::Shading::Unlit;
    call.blend = additive ? gfx::BlendMode::Additive : gfx::BlendMode::AlphaBlend;
    call.overlay = true;
    call.wholeFrame = wholeFrame_;
    std::copy(clip_, clip_ + 4, call.scissor);
    call.fog = false;
    // A range within one repeat of the texture but outside 0..1 (the car
    // screen's RIGHTARROW, `UVs 0.00 -1.00`: the left arrow flipped, as the
    // game's repeating sampler draws it) is moved into 0..1, the same
    // picture under the clamped sampler.
    float u0 = uv[0], v0 = uv[1], u1 = uv[2], v1 = uv[3];
    const auto intoRange = [](float& a, float& b) {
        const float base = std::floor(std::min(a, b));
        if (base != 0.0f && std::max(a, b) <= base + 1.0f) a -= base, b -= base;
    };
    intoRange(u0, u1);
    intoRange(v0, v1);
    call.uvOffset[0] = u0;
    call.uvOffset[1] = v0;
    call.uvScale[0] = u1 - u0;
    call.uvScale[1] = v1 - v0;
    std::memcpy(call.tint, colour, sizeof call.tint);
    if (cornerColours) {
        call.shading = gfx::Shading::Prelit;
        std::fill(call.tint, call.tint + 4, 1.0f);
        call.cornerColoured = true;
        std::memcpy(call.cornerColours, cornerColours, sizeof call.cornerColours);
    }
    call.model = core::Mat4::identity();
    call.model.m[0] = x[0] - o[0];
    call.model.m[1] = y[0] - o[0];
    call.model.m[3] = o[0];
    call.model.m[4] = x[1] - o[1];
    call.model.m[5] = y[1] - o[1];
    call.model.m[7] = o[1];
    // Corners that are no parallelogram (a ring's slice): the unit quad
    // mapped onto all four by a projective model (Heckbert's square to
    // quadrilateral), the divide by w done by the rasteriser.
    float z[2];
    clip(c[2], z);
    const float dx3 = o[0] - x[0] + z[0] - y[0], dy3 = o[1] - x[1] + z[1] - y[1];
    if (std::fabs(dx3) + std::fabs(dy3) > 1e-5f) {
        const float dx1 = x[0] - z[0], dx2 = y[0] - z[0], dy1 = x[1] - z[1], dy2 = y[1] - z[1];
        const float den = dx1 * dy2 - dx2 * dy1;
        if (std::fabs(den) > 1e-12f) {
            const float g = (dx3 * dy2 - dx2 * dy3) / den, hh = (dx1 * dy3 - dx3 * dy1) / den;
            call.model.m[0] = x[0] - o[0] + g * x[0];
            call.model.m[1] = y[0] - o[0] + hh * y[0];
            call.model.m[4] = x[1] - o[1] + g * x[1];
            call.model.m[5] = y[1] - o[1] + hh * y[1];
            call.model.m[12] = g;
            call.model.m[13] = hh;
        }
    }
    device.draw(call);
}

void UiScreen::rect(gfx::Device& device, float x, float y, float w, float h, gfx::TextureId tex, const float uv[4],
                    const float colour[4], bool additive, const float (*cornerColours)[4]) const {
    const float c[4][2] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
    quad(device, c, tex, uv, colour, additive, cornerColours);
}

bool UiScreen::portMeter(gfx::Device& device, const assets::UiElement& e, const State& s, float x, float y, float w,
                         float h, float alpha, bool additive) const {
    const assets::UiProperty* arc = e.find("MeterArc");
    const assets::UiProperty* seg = e.find("MeterSegments");
    const assets::UiProperty* backP = e.find("MeterBackColour");
    const assets::UiProperty* redP = e.find("MeterRedFrom");
    if (!arc && !seg && !backP && !redP) return false;
    // Lit: the element's Colour (or the one code or HudColour gave it);
    // unlit: MeterBackColour (none: not drawn); past MeterRedFrom's level
    // its colour instead, a third as strong where unlit.
    float lit[4] = {1, 1, 1, 1}, back[4] = {0, 0, 0, 0}, red[4] = {0, 0, 0, 0};
    if (const assets::UiProperty* c = e.find("Colour")) colourOf(c, 0, lit);
    if (s.hasColour) std::copy(s.colour, s.colour + 4, lit);
    if (backP) colourOf(backP, 0, back);
    float redFrom = 2.0f;
    if (redP) {
        redFrom = number(redP, 0, 2.0f);
        colourOf(redP, 1, red);
    }
    float dimRed[4] = {red[0], red[1], red[2], red[3] / 3.0f};
    const assets::UiProperty* kind = e.find("MeterType");
    const bool vertical = kind && !kind->values.empty() && core::toLower(kind->values[0]) == "vertical";
    const float full[4] = {0, 0, 1, 1};
    constexpr float kPi = 3.14159265f;
    // A stretch of the gauge, from share t0 to t1, in one colour.
    const auto piece = [&](float t0, float t1, const float colour[4]) {
        const float c4[4] = {colour[0], colour[1], colour[2], colour[3] * alpha};
        if (c4[3] <= 0.0f || t1 <= t0) return;
        if (!arc) {
            if (vertical) {
                rect(device, x, y + h * (1.0f - t1), w, h * (t1 - t0), 0, full, c4, additive);
            } else {
                rect(device, x + w * t0, y, w * (t1 - t0), h, 0, full, c4, additive);
            }
            return;
        }
        // MeterArc start sweep thickness: degrees from straight up,
        // clockwise; the ring's thickness a share of the radius. The ring
        // fills the box (an ellipse in a box that is not square on screen).
        const float start = number(arc, 0, -120.0f) * kPi / 180.0f, sweep = number(arc, 1, 240.0f) * kPi / 180.0f;
        const float inner = 1.0f - std::clamp(number(arc, 2, 0.2f), 0.01f, 1.0f);
        const float cx = x + w / 2, cy = y + h / 2, rx = w / 2, ry = h / 2;
        const int steps = std::max(1, int(std::ceil((t1 - t0) * std::fabs(sweep) / (3.0f * kPi / 180.0f))));
        for (int i = 0; i < steps; ++i) {
            const float a0 = start + sweep * (t0 + (t1 - t0) * float(i) / float(steps));
            const float a1 = start + sweep * (t0 + (t1 - t0) * float(i + 1) / float(steps));
            const float c[4][2] = {{cx + std::sin(a0) * rx, cy - std::cos(a0) * ry},
                                   {cx + std::sin(a1) * rx, cy - std::cos(a1) * ry},
                                   {cx + std::sin(a1) * rx * inner, cy - std::cos(a1) * ry * inner},
                                   {cx + std::sin(a0) * rx * inner, cy - std::cos(a0) * ry * inner}};
            quad(device, c, 0, full, c4, additive);
        }
    };
    const float level = std::clamp(s.value, 0.0f, 1.0f);
    const int n = seg ? std::max(1, int(number(seg, 0, 1.0f))) : 0;
    if (n > 0) {
        // MeterSegments n gap: n blocks, the gap a share of each; a block is
        // lit once the level reaches its middle.
        const float gap = std::clamp(number(seg, 1, 0.2f), 0.0f, 0.9f) / float(n);
        for (int k = 0; k < n; ++k) {
            const float t0 = float(k) / float(n), t1 = float(k + 1) / float(n);
            const bool on = level >= (t0 + t1) / 2, inRed = t0 >= redFrom - 1e-4f;
            piece(t0 + gap / 2, t1 - gap / 2, on ? (inRed ? red : lit) : (inRed ? dimRed : back));
        }
    } else {
        piece(0.0f, std::min(level, redFrom), lit);
        if (level > redFrom) piece(redFrom, level, red);
        piece(level, 1.0f, back);
        if (redFrom < 1.0f && level < 1.0f) piece(std::max(level, redFrom), 1.0f, dimRed);
    }
    return true;
}

void UiScreen::setHudColours(const float panel[4], const float text[4], const float bright[4], int seat) {
    for (const assets::UiElement& e : window_.elements) {
        const assets::UiProperty* p = e.find("HudColour");
        if (!p || p->values.empty()) continue;
        // Split screen: the element's seat (HudSeat, 1 when not given).
        if (int(number(e.find("HudSeat"), 0, 1.0f)) != seat) continue;
        const std::string which = core::toLower(p->values[0]);
        const float* from = which == "text" ? text : which == "bright" ? bright : panel;
        float rgba[4] = {from[0], from[1], from[2], from[3]};
        if (p->values.size() > 1) rgba[3] *= std::clamp(number(p, 1, 255.0f) / 255.0f, 0.0f, 1.0f);
        if (core::toLower(e.type) == "text" || core::toLower(e.type) == "button") {
            setTextColour(e.id, rgba);
        } else {
            setColour(e.id, rgba);
        }
    }
}

void UiScreen::readPlaces() {
    // Place (the port's, for a mod's ui.toml): the element moved; TouchPlace:
    // where the touch form draws it. Four numbers, fractions as the
    // element's own box.
    const auto four = [](const assets::UiProperty* p) -> std::optional<std::array<float, 4>> {
        if (!p || p->values.size() < 4) return std::nullopt;
        std::array<float, 4> r{};
        try {
            for (size_t i = 0; i < 4; ++i) r[i] = std::stof(p->values[i]);
        } catch (const std::exception&) {
            return std::nullopt;
        }
        return r;
    };
    touchPlaces_.assign(window_.elements.size(), std::nullopt);
    for (size_t i = 0; i < window_.elements.size(); ++i) {
        assets::UiElement& e = window_.elements[i];
        if (const auto r = four(e.find("Place"))) {
            e.x = (*r)[0], e.y = (*r)[1], e.width = (*r)[2], e.height = (*r)[3];
        }
        touchPlaces_[i] = four(e.find("TouchPlace"));
    }
}

UiScreen::Span UiScreen::span(float x, float width, int edges, float homeX, float homeWidth) const {
    if (homeWidth <= 0.0f) homeX = x, homeWidth = width;
    // The left-hand group's centres reach 0.24 and the right-hand group's
    // start at 0.80 (hud_race), so 0.3 and 0.7 part them.
    const float centre = homeX + homeWidth / 2;
    const int side = homeWidth >= 0.9f ? 0 : centre < 0.3f ? -1 : centre > 0.7f ? 1 : 0;
    if (layout_ == Layout::Stretched) {
        // The game's stretch, in a centred area no wider than 16:9 (the
        // port's, for wider screens: docs/port/frontend.md, "Wide screens");
        // with wideEdges_ the sides' groups in areas at the screen's edges.
        // A side at the area's edge (within 1 %) goes on to the screen's:
        // the frame art, bars and movies fill the width, text stays inside.
        const float area = areaWidth();
        const float offset = !wideEdges_ || side == 0 ? (width_ - area) / 2 : side < 0 ? 0.0f : width_ - area;
        float left = offset + x * area, right = offset + (x + width) * area;
        constexpr float kEdge = 0.01f;
        const bool atLeft = x <= kEdge, atRight = x + width >= 1.0f - kEdge;
        if (area < width_ && (edges == 1 || (edges == 2 && atLeft && atRight))) {
            if (atLeft) left = x * area;
            if (atRight) right = width_ - (1.0f - (x + width)) * area;
        }
        return {left, right - left, area};
    }
    // Anchored: a 4:3 area as high as the screen, placed by the element's
    // side (its own place when no home is given).
    const float base = std::min(width_, height_ * 4.0f / 3.0f);
    if (width >= 0.9f || base >= width_) return {x * width_, width * width_, width_};
    const float offset = side < 0 ? 0.0f : side > 0 ? width_ - base : (width_ - base) / 2;
    return {offset + x * base, width * base, base};
}

float UiScreen::growthIn(const Font& f, float scale, float width, float roomWidth, float roomHeight) const {
    if (mostGrowth_ <= 1.0f || width <= 0.0f) return 1.0f;
    // By the capitals, as the fonts' lines are much higher: they may fill
    // this much of the room, which leaves a gap to the next row. (A letter's
    // picture has a 2-pixel ring around it.)
    constexpr float kFilled = 0.7f;
    constexpr int kRing = 2;
    const assets::D8fGlyph* capital = f.data.find('H');
    const float height = capital ? float(capital->height - 2 * kRing) * scale : 0.0f;
    const float high = height > 0.0f ? kFilled * roomHeight / height : 1.0f;
    return std::clamp(std::min(roomWidth / width, high), 1.0f, mostGrowth_);
}

void UiScreen::ticker(gfx::Device& device, State::Ticker& t, const std::string& fontName, const float colour[4],
                      const Span& sp, float top, float height, const std::string& s, int key, float speed,
                      float alpha) {
    float scale = 1.0f;
    const Font* f = textFont(fontName, sp.scale, scale);
    if (!f) return;
    const std::vector<uint32_t> cps = codePoints(s);
    // (It scrolls: only its height is bound.)
    scale *= growthIn(*f, scale, 1.0f, mostGrowth_, height);
    const float textWidth = measure(*f, scale, cps);
    const float k = overGameText(float(f->screenWidth) * scale);  // the game's pixels at this text's size
    // A new text (or what it is for): back to the start, still and unseen.
    if (!t.started || t.text != s || t.key != key) {
        t.started = true;
        t.text = s;
        t.key = key;
        t.loop = textWidth + sp.width;
        t.offset = std::clamp(std::min(t.loop * 0.5f, 0.95f * sp.width), 0.0f, 550.0f * k);
        t.fade = 0.0f;
        t.ramp = 0.0f;
    }
    if (s.empty()) return;
    // A second's fade in where it starts; then the speed ramps up over a
    // second to `speed` x 400 pixels a second (at the text's size,
    // overGameText; the 550 too); past its loop it comes in at
    // the right edge again.
    if (alpha < 1.0f) {
        t.fade = 0.0f;  // (held while its window's transition runs)
    } else if (t.fade < 1.0f) {
        t.fade = std::min(1.0f, t.fade + frameTime_);
    } else {
        t.ramp = std::min(1.0f, t.ramp + frameTime_);
        t.offset += frameTime_ * speed * t.ramp * 400.0f * k;
        if (t.offset > t.loop) t.offset = 0.0f;
    }
    float savedClip[4];
    std::copy(clip_, clip_ + 4, savedClip);
    clip_[0] = sp.x / width_;
    clip_[1] = top / height_;
    clip_[2] = sp.width / width_;
    clip_[3] = height / height_;
    float c[4] = {colour[0], colour[1], colour[2], t.fade * alpha};
    const float lineHeight = float(f->data.lineHeight()) * scale;
    const float pen = sp.x + sp.width - 2.0f - t.offset;
    glyphs(device, *f, scale, std::trunc(pen), std::trunc(top + height * 0.5f + lineHeight * 0.3f), cps, c, 0.0f);
    std::copy(savedClip, savedClip + 4, clip_);
}

void UiScreen::text(gfx::Device& device, const assets::UiElement& e, const State& state, const Span& sp, float top,
                    float height, const std::string& s, float alpha) {
    const assets::UiProperty* fp = e.find("Font");
    // Highlighted (the focused button): its HighFont and colour, if it has one.
    const bool highlighted = state.highlight == 1 || (state.highlight < 0 && e.find("Highlight"));
    const assets::UiProperty* high = e.find("HighFont");
    if (highlighted && high && !high->values.empty()) fp = high;
    if (!fp || fp->values.empty() || s.empty()) return;
    float scale = 1.0f;
    const Font* f = textFont(fp->values[0], sp.scale, scale);
    if (!f) return;
    float colour[4];
    colourOf(fp, 1, colour);
    if (state.hasTextColour) std::copy(state.textColour, state.textColour + 4, colour);
    if (highlighted && state.hasHighTextColour) std::copy(state.highTextColour, state.highTextColour + 4, colour);
    colour[3] *= alpha;
    // A highlighted Button with a HighFont pulses: alpha |p| + 0.25 (0.25
    // to 1), p running 1 to -1 at 3 a second, every 2/3 s; a Text does not
    // (docs/formats/ui-windows.md, "The highlight's ghosts").
    if (highlighted && high && !high->values.empty() && core::toLower(e.type) == "button") {
        state.pulse -= 3.0f * frameTime_;
        if (state.pulse < -1.0f) state.pulse = 1.0f;
        colour[3] = std::min(colour[3], std::clamp(std::fabs(state.pulse) + 0.25f, 0.25f, 1.0f));
    }
    const std::vector<uint32_t> cps = codePoints(s);
    // A fixed-width font: every character but a space and '_' takes the
    // same advance (pixels on this screen, in the font's units here).
    const auto fixed = fixedWidths_.find(core::toLower(fp->values[0]));
    const float fixedAdvance =
        fixed == fixedWidths_.end()
            ? 0.0f
            : fixed->second * (textSize_ == TextSize::Native ? areaWidth() * textGrowth_ : sp.scale) / 640.0f / scale;
    const auto advanceOf = [&](uint32_t cp) {
        if (fixedAdvance > 0.0f && cp != ' ' && cp != '_') return fixedAdvance;
        return float(f->data.advance(cp));
    };
    // docs/formats/ui-windows.md, "Drawing a window (the port)": a line's
    // width is its advances ('_' none); left and right aligned lines keep 2
    // pixels from the edge, centred ones are centred; no Align is centred,
    // an unknown word left. Positions are truncated to whole pixels.
    constexpr float kTextInset = 2.0f;
    const float left = sp.x, w = sp.width;
    const assets::UiProperty* align = e.find("Align");
    const std::string a = align && !align->values.empty() ? core::toLower(align->values[0]) : "centre";
    const bool right = a == "right", centre = a == "centre" || a == "center";
    const auto widthOf = [&](const std::vector<uint32_t>& line) {
        float width = 0.0f;
        for (uint32_t cp : line) {
            if (cp != '_') width += advanceOf(cp);
        }
        return width * scale;
    };
    if (mostGrowth_ > 1.0f) {
        const float line = float(f->data.lineHeight()) * scale;
        if (!state.multiline) {
            scale *= growthIn(*f, scale, widthOf(cps), w - 2.0f * kTextInset, height);
        } else if (e.find("Autoscroll")) {
            scale *= mostGrowth_;
        } else {
            // The biggest that still wraps within the box, by twentieths.
            const float own = scale;
            const auto wrapped = [&] {
                int lines = 1;
                float pen = 0.0f, word = 0.0f;
                for (uint32_t cp : cps) {
                    if (cp == '\r') continue;
                    if (cp == '\n') {
                        ++lines, pen = word = 0.0f;
                        continue;
                    }
                    const float a = widthOf({cp});
                    pen += a, word = cp == ' ' ? 0.0f : word + a;
                    if (pen > w) ++lines, pen = word;
                }
                return lines;
            };
            for (float k = mostGrowth_; k > 1.0f; k -= 0.05f) {
                scale = own * k;
                if (float(wrapped()) * line * k <= height) break;
                scale = own;
            }
        }
    }
    // A highlighted Text with a HighFont: two ghost copies drift out from it
    // and fade, every 1.5 s (docs/formats/ui-windows.md, "The highlight's
    // ghosts"); the game's lengths are pixels at its render size, scaled
    // here from 1080 lines (the port's choice). Buttons have none.
    const bool ghosts = highlighted && high && !high->values.empty() && core::toLower(e.type) == "text";
    Ghost ghost;
    float spread = 0.0f;
    if (ghosts) {
        state.ghostTime -= frameTime_;
        if (state.ghostTime < 0.0f) state.ghostTime = 1.5f;
        const float t = state.ghostTime;
        if (t < 1.0f) {
            const float px = height_ / 1080.0f;
            spread = (1.0f - t * t) * float(cps.size()) * 7.0f * px;
            ghost.cap = t * 0.5f;
            ghost.grow = (1.0f - t) * 10.0f * px;
        }
    }
    const auto draw = [&](const std::vector<uint32_t>& line, float baseline) {
        const float width = widthOf(line);
        const float pen = right ? left + w - width - kTextInset : centre ? left + (w - width) / 2 : left + kTextInset;
        if (ghost.cap > 0.0f) {
            ghostGlyphs(device, *f, scale, std::trunc(pen) + spread, std::trunc(baseline), line, colour, fixedAdvance,
                        ghost);
            ghostGlyphs(device, *f, scale, std::trunc(pen) - spread, std::trunc(baseline), line, colour, fixedAdvance,
                        ghost);
        }
        glyphs(device, *f, scale, std::trunc(pen), std::trunc(baseline), line, colour, fixedAdvance);
    };
    const float lineHeight = float(f->data.lineHeight()) * scale;
    if (!state.multiline) {
        // One line (a line feed is not a break), its baseline the
        // rectangle's middle plus 0.325 of a line.
        draw(cps, top + height * 0.5f + lineHeight * 0.325f);
        return;
    }
    // Multiline (set by the window's code): lines split at line feeds and
    // wrapped at the rectangle's width, at the last space; from the top, a
    // line height apart. With Autoscroll (the credits) the block starts at
    // the rectangle's bottom and rises 30 pixels a second (at the text's
    // size, overGameText), clipped to the
    // rectangle; once it has all gone past the top it starts again.
    const bool autoscroll = e.find("Autoscroll") != nullptr;
    float savedClip[4];
    std::copy(clip_, clip_ + 4, savedClip);
    if (autoscroll) {
        state.textScroll += frameTime_ * 30.0f * overGameText(float(f->screenWidth) * scale);
        clip_[0] = left / width_;
        clip_[1] = top / height_;
        clip_[2] = w / width_;
        clip_[3] = height / height_;
    }
    const float limit = std::trunc(w);
    const float firstBaseline = autoscroll ? top + height + lineHeight - state.textScroll : top + lineHeight;
    float baseline = firstBaseline;
    std::vector<uint32_t> line;
    int taken = 0, space = -1;
    const auto flush = [&] {
        draw(line, baseline);
        baseline += lineHeight;
        line.clear();
        taken = 0;
        space = -1;
    };
    for (size_t i = 0; i < cps.size(); ++i) {
        const uint32_t c = cps[i];
        ++taken;
        if (c == '\r') continue;
        if (c == '\n') {
            flush();
            continue;
        }
        line.push_back(c);
        if (c == ' ') space = taken;
        if (widthOf(line) <= limit) continue;
        if (space > -1 && taken > space) {
            // Back to the last space: the line ends before it and the next
            // starts after it.
            const int back = taken - space;
            line.resize(line.size() - size_t(back) - 1);
            i -= size_t(back);
        }
        // (The space itself overflowing stays on the line; with no space the
        // character that overflowed stays.)
        flush();
    }
    flush();
    if (autoscroll) {
        if (height + (baseline - firstBaseline) < state.textScroll) state.textScroll = 0.0f;
        std::copy(savedClip, savedClip + 4, clip_);
    }
}

const UiScreen::Font* UiScreen::fontFor(const assets::UiProperty* fp, float scaleWidth, float& scale) {
    scale = 1.0f;
    if (!fp || fp->values.empty()) return nullptr;
    return textFont(fp->values[0], scaleWidth, scale);
}

float UiScreen::measure(const Font& f, float scale, const std::vector<uint32_t>& cps) const {
    // The sum of the advances, '_' taking none (the game's measure).
    float width = 0.0f;
    for (uint32_t cp : cps) {
        if (cp != '_') width += float(f.data.advance(cp));
    }
    return width * scale;
}

void UiScreen::drawMenu(gfx::Device& device, const assets::UiElement& e, State& s, float bx, float by, float bw,
                        float bh, float alpha, float seconds) {
    // docs/formats/front-end.md, "How a menu is drawn". bx, by, bw, bh: the
    // element's box in pixels (with its transition's offset).
    struct Item {
        std::string caption;
        std::string unselected, selected;  // textures ("" none)
        bool additive = false;
        float tint[3] = {1, 1, 1};
    };
    std::vector<Item> items;
    if (s.hasItems) {
        for (size_t i = 0; i < s.items.size(); ++i) {
            const std::string tex = i < s.itemTextures.size() ? s.itemTextures[i] : std::string();
            const std::string high = i < s.itemHighTextures.size() ? s.itemHighTextures[i] : tex;
            Item item{s.items[i], tex, high, false};
            if (i < s.itemColours.size()) {
                for (int k = 0; k < 3; ++k) item.tint[k] = float((s.itemColours[i] >> (16 - 8 * k)) & 0xff) / 255.0f;
            }
            items.push_back(item);
        }
    } else {
        for (const assets::UiProperty& p : e.properties) {
            const std::string key = core::toLower(p.key);
            const auto caption = [&](size_t at) { return captionOf(&p, at); };
            if (key == "additem") items.push_back({caption(0), {}, {}, false});
            if (key == "addtextureditem" && p.values.size() >= 2) {
                bool additive = false;
                for (size_t i = 6; i < p.values.size(); ++i)
                    additive = additive || core::toUpper(p.values[i]) == "ADDITIVE";
                // An empty name ("") draws nothing in that state.
                const auto name = [](const std::string& v) { return v == "\"\"" ? std::string() : v; };
                items.push_back({caption(2), name(p.values[0]), name(p.values[1]), additive});
            }
        }
    }
    const int count = int(items.size());
    if (count == 0) return;

    const auto view = menuViews_.find(core::toLower(e.id));
    MenuView v;
    if (view != menuViews_.end()) {
        v = view->second;
    } else {
        // No owner steps this menu (the race's windows): the selection set
        // by code, the position eased here, every row in.
        v.selected = std::clamp(s.selected, 0, count - 1);
        if (s.scroll < 0.0f) s.scroll = float(v.selected);
        s.scroll += (float(v.selected) - s.scroll) * std::min(1.0f, frameTime_ * 10.0f);
        v.position = s.scroll;
    }
    const int sel = std::clamp(v.selected, 0, count - 1);
    const float pos = v.position;
    const float d = float(sel) - pos;

    // Item sizes across the layout's area; the clip in screen fractions.
    const float W = areaWidth(), H = height_;
    const auto num = [&](const char* key, float fallback) { return number(e.find(key), 0, fallback); };
    const float ih = num("ItemHeight", 0.5f), hih = num("HighlightItemHeight", 0.0f);
    const float uo = num("UnselectedOffset", 0.0f);
    const int textXOffset = int(num("TextXOffset", 0.0f));
    const assets::UiProperty* typeProp = e.find("MenuType");
    const bool vertical =
        !(typeProp && !typeProp->values.empty() && core::toLower(typeProp->values[0]) == "horizontal");
    const bool centred = e.find("OptionCentered") != nullptr;
    const assets::UiProperty* align = e.find("Align");
    const std::string a = align && !align->values.empty() ? core::toLower(align->values[0]) : "centre";
    const int alignMode = a == "left" ? 1 : a == "right" ? 2 : a == "centre" || a == "center" ? 0 : 1;

    const assets::UiProperty* fontProp = e.find("Font");
    const assets::UiProperty* highProp = e.find("HighFont");
    float fontScale = 1.0f, highScale = 1.0f;
    const Font* font = fontFor(fontProp, bw, fontScale);
    const Font* high = fontFor(highProp, bw, highScale);
    float fontColour[4] = {1, 1, 1, 0.4f}, highColour[4] = {1, 1, 1, 1};  // without a colour: 0x66ffffff / white
    if (fontProp) colourOf(fontProp, 1, fontColour);
    if (highProp) colourOf(highProp, 1, highColour);

    if (mostGrowth_ > 1.0f) {
        // Every row alike: as big as the widest has room for in the box (a
        // horizontal menu's in its item) and the tallest in its row.
        const Font* mf = high ? high : font;
        const float ms = high ? highScale : fontScale;
        float wide = 0.0f;
        for (const Item& it : items) {
            if (mf) wide = std::max(wide, measure(*mf, ms, codePoints(it.caption)));
        }
        const float roomWidth = vertical || centred ? bw - 20.0f : W * ih, roomHeight = vertical ? ih * H : bh;
        float grown = mostGrowth_;
        if (font) grown = std::min(grown, growthIn(*font, fontScale, wide, roomWidth, roomHeight));
        if (high) grown = std::min(grown, growthIn(*high, highScale, wide, roomWidth, roomHeight));
        fontScale *= grown, highScale *= grown;
    }

    // The widest caption: AddItem takes its width + 20 (in HighFont, else
    // Font); a textured item its width, or IH x H when it has no caption.
    float widest = 0.0f;
    for (const Item& it : items) {
        const Font* mf = high ? high : font;
        const float ms = high ? highScale : fontScale;
        const bool textured = !it.unselected.empty() || !it.selected.empty();
        if (!it.caption.empty() && mf) {
            const float wdt = measure(*mf, ms, codePoints(it.caption));
            widest = std::max(widest, textured ? wdt : wdt + 20.0f);
        } else if (textured) {
            widest = ih * H;
        }
    }

    // ClipMenu: a vertical menu to the box's height across the whole
    // screen, a horizontal one to the box.
    const bool clip = e.find("ClipMenu") != nullptr;
    if (clip) {
        clip_[0] = vertical ? 0.0f : bx / width_;
        clip_[1] = by / H;
        clip_[2] = vertical ? 1.0f : bw / width_;
        clip_[3] = bh / H;
    }
    const float cx = bx + bw * 0.5f, cy = by + bh * 0.5f;
    const float pitch = ih * H + 3.0f;
    for (int i = 0; i < count; ++i) {
        const Item& it = items[size_t(i)];
        const bool selectedRow = i == sel;
        const Font* f = selectedRow ? high : font;
        const float fs = selectedRow ? highScale : fontScale;
        std::vector<uint32_t> cps = codePoints(it.caption);
        if (state(e.id).fitRows && f && measure(*f, fs, cps) > bw) {
            // Cut to the box: the last character off and "..." on until it fits.
            const std::vector<uint32_t> dots = {'.', '.', '.'};
            std::vector<uint32_t> cut = cps;
            std::vector<uint32_t> tried;
            do {
                if (!cut.empty()) cut.pop_back();
                tried = cut;
                tried.insert(tried.end(), dots.begin(), dots.end());
            } while (!cut.empty() && measure(*f, fs, tried) > bw);
            cps = tried;
        }
        const float capWidth = f && !cps.empty() ? measure(*f, fs, cps) : 0.0f;
        float x = alignMode == 1   ? bx + 10.0f
                  : alignMode == 2 ? bx + bw - 10.0f - capWidth - float(count * textXOffset)
                                   : cx - capWidth * 0.5f;
        float y = cy;
        if (vertical && !centred) {
            float top = by - float(v.top) * pitch;
            if (v.scrolling) top -= (pos - float(sel)) * pitch;
            y = top + float(i) * pitch + pitch * 0.5f;
            const float r = v.revealed - float(i);
            if (r < 1.0f) x -= (1.0f - r) * widest;
        } else if (vertical) {
            const float step = ih * H + 2.0f;
            y = cy + (float(i) - pos) * step;
            if (!selectedRow) {
                x += uo;
                y += (i < sel ? -1.0f : 1.0f) * (hih * H + 2.0f);
            }
        } else if (centred) {
            const float step = widest != 0.0f && W * ih < widest ? widest * 1.2f : W * ih + 10.0f;
            x += (float(i) - pos) * step;
            if (!selectedRow) y += uo;
        } else {
            x = x - float(count) * 0.5f * W * ih + float(i) * (W * ih + 3.0f) + 0.5f * ih * W;
        }
        // A tree's row (setMenuItemDepths): indented a step a level; a guide
        // from its parent's row down to it, and down past it to a later
        // sibling, and through it for an ancestor's later sibling.
        if (vertical && !centred && size_t(i) < s.itemDepths.size() && s.itemDepths[size_t(i)] > 0) {
            const std::vector<int>& depths = s.itemDepths;
            const int depth = depths[size_t(i)];
            const float step = pitch * 0.9f, x0 = x;
            x += float(depth) * step;
            const auto continues = [&](int level) {
                for (size_t j = size_t(i) + 1; j < depths.size() && int(j) < count; ++j) {
                    if (depths[j] < level) return false;
                    if (depths[j] == level) return true;
                }
                return false;
            };
            const float t = std::max(1.0f, std::round(pitch * 0.06f));
            const float guide[4] = {0.75f, 0.75f, 0.75f, alpha * 0.6f};
            const float full[4] = {0, 0, 1, 1};
            const float top = y - pitch * 0.5f, bottom = y + pitch * 0.5f;
            for (int level = 1; level <= depth; ++level) {
                const float gx = std::trunc(x0 + (float(level) - 1.0f) * step + step * 0.35f);
                const bool on = continues(level);
                if (level < depth) {
                    if (on) rect(device, gx, top, t, bottom - top, 0, full, guide, false);
                    continue;
                }
                rect(device, gx, top, t, (on ? bottom : y) - top, 0, full, guide, false);
                rect(device, gx, std::trunc(y), x - step * 0.2f - gx, t, 0, full, guide, false);
            }
        }

        // The row's place, for a touch: in view (inside a clipped menu's
        // box) and slid in.
        if (v.revealed - float(i) >= 1.0f) {
            const bool textured = !it.unselected.empty() || !it.selected.empty();
            Drawn row{bx, 0, bw, 0, e.id, i, !vertical, {}, false, {}};
            if (vertical) {
                const float tall = centred ? ih * H + 2.0f : pitch;
                row.y = y - tall * 0.5f, row.h = tall;
            } else {
                const float wide = centred && widest != 0.0f && W * ih < widest ? widest * 1.2f : W * ih;
                const float mid = textured ? x : x + capWidth * 0.5f;  // (a caption is drawn from x)
                row.x = mid - wide * 0.5f, row.w = wide, row.y = by, row.h = bh;
            }
            const bool seen = !clip || !vertical || (row.y + row.h * 0.5f >= by && row.y + row.h * 0.5f <= by + bh);
            if (seen) drawn_.push_back(row);
        }

        // A textured item: the box's width and a row high (vertical), or an
        // item wide and the box's height (horizontal).
        if (!it.unselected.empty() || !it.selected.empty()) {
            float x0, x1, y0, y1;
            if (vertical) {
                x0 = bx, x1 = bx + bw;
                y0 = y - ih * H * 0.5f, y1 = y + ih * H * 0.5f;
            } else {
                x0 = x - ih * W * 0.5f, x1 = x + ih * W * 0.5f;
                y0 = by, y1 = by + bh;
            }
            const float qw = x1 - x0, qh = y1 - y0;
            float colour[4] = {it.tint[0], it.tint[1], it.tint[2], alpha};
            std::string tex;
            if (selectedRow) {
                // Inset by 0.15 x the distance the position still has to go.
                const float k = 0.15f * std::fabs(d);
                x0 += k * qw, x1 -= k * qw, y0 += k * qh, y1 -= k * qh;
                // (A highlighted texture the game files lack: the item's own.
                // Open: what the game draws then; hudcolourmenu names a
                // ui_dial_choose that is not there.)
                tex = !it.selected.empty() && texture(it.selected) != 0 ? it.selected : it.unselected;
            } else {
                x0 += 0.15f * qw, x1 -= 0.15f * qw, y0 += 0.15f * qh, y1 -= 0.15f * qh;
                const float shift = (1.0f - std::fabs(d)) * uo;
                if (vertical) {
                    x0 += shift, x1 += shift;
                } else {
                    y0 += shift, y1 += shift;
                }
                colour[3] = std::min(colour[3], 0.5f);
                tex = it.unselected;
            }
            if (!tex.empty()) {
                const float full[4] = {0, 0, 1, 1};
                rect(device, x0, y0, x1 - x0, y1 - y0, texture(tex), full, colour, it.additive);
            }
        }

        // The caption: its baseline 0.3 of a line below the row's centre,
        // at whole pixels.
        if (!f || cps.empty()) continue;
        const bool enabled = size_t(i) >= v.disabled.size() || !v.disabled[size_t(i)];
        float colour[4];
        if (enabled) {
            std::copy(selectedRow ? highColour : fontColour, (selectedRow ? highColour : fontColour) + 4, colour);
            colour[3] = std::min(colour[3], alpha);
            if (selectedRow) colour[3] = std::min(colour[3], v.captionAlpha);
        } else {
            colour[0] = 41.0f / 255.0f, colour[1] = 69.0f / 255.0f, colour[2] = 82.0f / 255.0f, colour[3] = alpha;
        }
        // A colour code set for the row (setMenuItemTextColours), but for
        // the highlighted one, which shows as highlighted.
        if (size_t(i) < s.itemTextColours.size() && s.itemTextColours[size_t(i)] != 0 && !(enabled && selectedRow)) {
            for (int k = 0; k < 3; ++k)
                colour[k] = float((s.itemTextColours[size_t(i)] >> (16 - 8 * k)) & 0xff) / 255.0f;
        }
        const float baseline = y + 0.3f * float(f->data.lineHeight()) * fs;
        glyphs(device, *f, fs, std::trunc(x), std::trunc(baseline), cps, colour, 0.0f);
    }
    clip_[2] = 0.0f;  // the clip ends with the menu

    // AutoArrows (horizontal menus): either side of the box centre, the
    // spread easing toward the selected caption's half width.
    if (!vertical && widest != 0.0f && e.find("AutoArrows")) {
        const Font* af = high ? high : font;
        const float as = high ? highScale : fontScale;
        const float capWidth = af ? measure(*af, as, codePoints(items[size_t(sel)].caption)) : 0.0f;
        // The game's pixels (24 tall, 15 and 25 out), at the caption's size (overGameText).
        const float k = af ? overGameText(float(af->screenWidth) * as) : 1.0f;
        const float target = capWidth > 0.0f ? (capWidth + 15.0f * k) * 0.5f + 25.0f * k : widest;
        if (s.arrowSpread < 0.0f) s.arrowSpread = target;
        s.arrowSpread += (target - s.arrowSpread) * std::min(1.0f, frameTime_ * 10.0f);
        const float kArrow = 24.0f * k;
        const int cell = int(std::trunc(12.0f * seconds)) % 8;  // a 4 x 2 sheet, 12 cells a second
        const float uv[4] = {float(cell % 4) * 0.25f, float(cell / 4) * 0.5f, float(cell % 4 + 1) * 0.25f,
                             float(cell / 4 + 1) * 0.5f};
        const float white[4] = {1, 1, 1, alpha};
        if (sel != 0) {
            rect(device, cx - s.arrowSpread, cy - kArrow * 0.5f, kArrow * 0.5f, kArrow, texture("ui_arrow_left"), uv,
                 white, true);
        }
        if (sel < count - 1) {
            rect(device, cx + s.arrowSpread - kArrow * 0.5f, cy - kArrow * 0.5f, kArrow * 0.5f, kArrow,
                 texture("ui_arrow_right"), uv, white, true);
        }
    }
}

void UiScreen::glyphs(gfx::Device& device, const Font& f, float scale, float pen, float baseline,
                      const std::vector<uint32_t>& cps, const float colour[4], float fixedAdvance) {
    for (uint32_t cp : cps) {
        // A space moves the pen by the font's space width and draws nothing.
        if (cp != ' ') {
            const assets::D8fGlyph* g = f.data.find(cp);
            if (g && g->width > 0 && g->height > 0 && g->page < f.pages.size()) {
                const float uv[4] = {g->u0, g->v0, g->u1, g->v1};
                const float x = pen + float(g->xOffset) * scale, y = baseline + float(g->yOffset) * scale;
                const float w = float(g->width) * scale, h = float(g->height) * scale;
                if (slant_ != 0.0f) {
                    // Leaning about the baseline: its top right, its foot left.
                    const float top = (baseline - y) * slant_, foot = (baseline - y - h) * slant_;
                    const float c[4][2] = {{x + top, y}, {x + w + top, y}, {x + w + foot, y + h}, {x + foot, y + h}};
                    quad(device, c, f.pages[g->page], uv, colour, false, nullptr);
                } else {
                    rect(device, x, y, w, h, f.pages[g->page], uv, colour, false);
                }
            }
        }
        const float advance = fixedAdvance > 0.0f && cp != ' ' && cp != '_' ? fixedAdvance : float(f.data.advance(cp));
        pen += advance * scale;
    }
}

void UiScreen::ghostGlyphs(gfx::Device& device, const Font& f, float scale, float pen, float baseline,
                           const std::vector<uint32_t>& cps, const float colour[4], float fixedAdvance,
                           const Ghost& ghost) {
    float i = 0.0f;  // the character's number, spaces counted
    for (uint32_t cp : cps) {
        if (cp != ' ') {
            const assets::D8fGlyph* g = f.data.find(cp);
            if (g && g->width > 0 && g->height > 0 && g->page < f.pages.size()) {
                const float uv[4] = {g->u0, g->v0, g->u1, g->v1};
                const float grow = ghost.grow * (1.0f - i / 200.0f);
                const float rgba[4] = {colour[0], colour[1], colour[2], std::min({i / 200.0f, ghost.cap, colour[3]})};
                rect(device, pen + float(g->xOffset) * scale - grow, baseline + float(g->yOffset) * scale - grow,
                     float(g->width) * scale + 2.0f * grow, float(g->height) * scale + 2.0f * grow, f.pages[g->page],
                     uv, rgba, false);
            }
        }
        const float advance = fixedAdvance > 0.0f && cp != ' ' && cp != '_' ? fixedAdvance : float(f.data.advance(cp));
        pen += advance * scale;
        i += 1.0f;
    }
}

void UiScreen::drawText(gfx::Device& device, float width, float height, const std::string& fontName, float x,
                        float baseline, const std::string& s, const float rgba[4]) {
    width_ = std::max(width, 1.0f);
    height_ = std::max(height, 1.0f);
    const Font* f = font(fontName, nativeFontWidth(width_, height_));
    if (f) glyphs(device, *f, nativeDrawScale(width_, height_), x, baseline, codePoints(s), rgba, 0.0f);
}

float UiScreen::textScale(float width, float height) {
    return std::max(1.0f, nativeDrawScale(width, std::max(height, 1.0f)));
}

float UiScreen::textStep(float width, float height, const std::string& fontName, float pixels) {
    width = std::max(width, 1.0f);
    height = std::max(height, 1.0f);
    const Font* drawn = font(fontName, nativeFontWidth(width, height));
    const Font* base = font(fontName, 800);
    if (!drawn || !base || base->data.lineHeight() <= 0) return pixels * textScale(width, height);
    const float size =
        float(drawn->data.lineHeight()) * nativeDrawScale(width, height) / float(base->data.lineHeight());
    return pixels * std::max(size, 1.0f);
}

float UiScreen::textWidth(float width, float height, const std::string& fontName, const std::string& s) {
    width = std::max(width, 1.0f);
    height = std::max(height, 1.0f);
    const Font* f = font(fontName, nativeFontWidth(width, height));
    return f ? measure(*f, nativeDrawScale(width, height), codePoints(s)) : 0.0f;
}

void UiScreen::draw(gfx::Device& device, float width, float height, float seconds) {
    frameTime_ = lastDraw_ < 0.0f ? 0.0f : std::clamp(seconds - lastDraw_, 0.0f, 0.1f);
    lastDraw_ = seconds;
    width_ = std::max(width, 1.0f);
    height_ = std::max(height, 1.0f);
    drawn_.clear();
    texts_.clear();
    const float full[4] = {0, 0, 1, 1};
    if (hudSize_ > 1.0f && hudPlaces_.size() != window_.elements.size()) {
        hudPlaces_ = assets::hudPlaces(window_, hudSize_);  // (code adds elements as the HUD opens)
    }
    // Text set by code goes to the first element of an id only, as the
    // game's lookup by name finds (hud_cruise has two SCORE elements: the
    // readout and the MOVE POINTS label).
    std::set<std::string> named;
    for (size_t index = 0; index < window_.elements.size(); ++index) {
        const assets::UiElement& e = window_.elements[index];
        State& s = state(e.id);
        const bool firstOfId = named.insert(core::toLower(e.id)).second;
        if (!s.visible) continue;
        if (framesOnly_ && core::toUpper(e.id).find("FRAME_") == std::string::npos) continue;
        const ElementLook* look = index < looks_.size() ? &looks_[index] : nullptr;
        if (look && look->hidden) continue;
        const float alpha = (look ? look->alpha : fadeIn(e, seconds)) * s.alpha;
        if (alpha <= 0.0f) continue;
        const std::string type = core::toLower(e.type);
        // The touch form's place, which side it keeps to its own.
        const std::optional<std::array<float, 4>>* touch =
            touchForm_ && !s.hasRect && index < touchPlaces_.size() && touchPlaces_[index] ? &touchPlaces_[index]
                                                                                           : nullptr;
        const assets::HudPlace* grown =
            hudSize_ > 1.0f && !touchForm_ && !s.hasRect && index < hudPlaces_.size() ? &hudPlaces_[index] : nullptr;
        textGrowth_ = grown ? grown->size : 1.0f;
        // The touch form: only the messages, which have the middle to
        // themselves; the corners stay between the keys.
        if (hudSize_ > 1.0f && touchForm_ && type == "text" && assets::hudMessage(e)) textGrowth_ = hudSize_;
        const float* home = touch ? (*touch)->data() : grown ? grown->rect.data() : nullptr;
        const float ex = s.hasRect ? s.rect[0]
                         : home    ? home[0]
                                   : e.x,
                    ey = s.hasRect ? s.rect[1]
                         : home    ? home[1]
                                   : e.y;
        const float ew = s.hasRect ? s.rect[2]
                         : home    ? home[2]
                                   : e.width,
                    eh = s.hasRect ? s.rect[3]
                         : home    ? home[3]
                                   : e.height;
        // Boxes and movies may reach the screen's sides, a menu only when it
        // spans it (a bar list), text never.
        const int edges = type == "text" || type == "button" ? 0 : type == "menu" ? 2 : 1;
        // (Grown, it keeps to its own side.)
        Span sp = span(ex, ew, edges, touch ? home[0] : e.x, touch ? home[2] : e.width);
        // Text at a touch place of another height: its letters by as much.
        if (touch && type == "text" && e.height > 0.0f) sp.scale *= home[3] / e.height;
        if (type == "text") sp.scale *= textGrowth_;
        float x = sp.x, y = ey * height_, w = sp.width, h = eh * height_;
        if (look) {
            // Its transition: moved by a share of the screen, and (GROW)
            // shrunk about its centre by (1 - size)^2 of its size.
            x += look->dx * width_;
            y += look->dy * height_;
            if (look->size < 1.0f) {
                const float k = (1.0f - look->size) * (1.0f - look->size);
                x += w * k * 0.5f;
                y += h * k * 0.5f;
                w *= 1.0f - k;
                h *= 1.0f - k;
            }
            sp.x = x;
            sp.width = w;
        }
        const bool additive = e.find("Additive") != nullptr;
        if (type == "button") drawn_.push_back({x, y, w, h, e.id, -1, false, "", true, ""});
        if (type == "text") texts_.push_back({x, y, w, h, e.id});

        if (type == "movie") {
            // The movie's picture across the element (its Colour is not used).
            // Widened past the 16:9 area it keeps that area's shape: cut at
            // the top and bottom rather than stretched further.
            if (s.movie) {
                const float white[4] = {1, 1, 1, alpha};
                const float inArea = ew * sp.scale;
                const float keep = w > inArea && inArea > 0.0f ? inArea / w : 1.0f;
                const float cut[4] = {0.0f, 0.5f - keep * 0.5f, 1.0f, 0.5f + keep * 0.5f};
                rect(device, x, y, w, h, s.movie, cut, white, false);
            }
            continue;
        }
        if (type == "3d") {
            auto view = views_.find(core::toLower(e.id));
            if (view != views_.end() && view->second) {
                ViewRect r;
                r.rect[0] = x;
                r.rect[1] = y;
                r.rect[2] = w;
                r.rect[3] = h;
                r.screenWidth = width_;
                r.screenHeight = height_;
                r.aspect = eh > 0 ? ew * 4.0f / (eh * 3.0f) : 1.0f;
                view->second(device, r);
            }
            continue;
        }

        // The element's own box: its colour, and its texture (UVs: u0 u1 v0 v1).
        float colour[4];
        colourOf(e.find("Colour"), 0, colour);
        if (s.hasColour) std::copy(s.colour, s.colour + 4, colour);
        colour[3] *= alpha;
        const assets::UiProperty* tp = e.find("Texture");
        const std::string texName = !s.texture.empty() ? s.texture : tp && !tp->values.empty() ? tp->values[0] : "";
        if (!texName.empty() && type != "menu")
            drawn_.push_back({x, y, w, h, e.id, -1, false, core::toLower(texName), false, ""});
        if (type == "colourchart") drawn_.push_back({x, y, w, h, e.id, -1, false, "", false, type});
        if (type == "meter" || type == "slider") {
            const assets::UiProperty* k = e.find(type == "meter" ? "MeterType" : "SliderType");
            const bool vertical = k && !k->values.empty() && core::toLower(k->values[0]) == "vertical";
            if (!vertical) drawn_.push_back({x, y, w, h, e.id, -1, false, "", false, type});
        }
        const assets::UiProperty* uvs = e.find("UVs");
        float uv[4] = {number(uvs, 0, 0.0f), number(uvs, 2, 0.0f), number(uvs, 1, 1.0f), number(uvs, 3, 1.0f)};
        if (s.hasUVs) {  // (u0, v0, u1, v1) from u0 u1 v0 v1
            uv[0] = s.uvs[0];
            uv[1] = s.uvs[2];
            uv[2] = s.uvs[1];
            uv[3] = s.uvs[3];
        }
        // A prompt shown as the port's picture: the whole of it (the UVs
        // are the game's texture's).
        if (!texName.empty() && promptPictures() && !promptPictures()(core::toLower(texName)).empty()) {
            uv[0] = uv[1] = 0.0f;
            uv[2] = uv[3] = 1.0f;
        }
        // Animated <cols> <rows> <fps> (the loading spinner, the parts
        // screens' arrows): the texture is a grid of cells, numbered row by
        // row, and the one shown is trunc(fps x T) mod (cols x rows), T the
        // running time every window shares (never reset); its UVs are not
        // used (docs/formats/ui-windows.md, "Animated").
        if (const assets::UiProperty* anim = e.find("Animated")) {
            const int cols = std::max(1, int(number(anim, 0, 1.0f)));
            const int rows = std::max(1, int(number(anim, 1, 1.0f)));
            const double frames = std::floor(double(number(anim, 2, 0.0f)) * double(seconds));
            const int cells = cols * rows;
            const int cell = int(std::fmod(std::max(frames, 0.0), double(cells)));
            const int col = cell % cols, row = cell / cols;
            uv[0] = float(col) / float(cols);
            uv[1] = float(row) / float(rows);
            uv[2] = float(col + 1) / float(cols);
            uv[3] = float(row + 1) / float(rows);
        }
        // (A gauge, the port's meter, takes its Colour for its lit blocks: no box.)
        const bool gauge = type == "meter" && (e.find("MeterArc") || e.find("MeterSegments") ||
                                               e.find("MeterBackColour") || e.find("MeterRedFrom"));
        const bool drawsBox = (type == "box" || type == "text" || type == "meter" || type == "dial" ||
                               type == "button" || type == "menu" || type == "slider" || type == "colourchart") &&
                              !gauge;
        // VertexColour (its corners, A R G B), interpolated across the box,
        // and UVScroll (the texture's drift, its width a second): the
        // scrolled texture drawn in pieces split where it wraps (the footer's
        // animated stripe, don_ui_ani), each with its share of the corners.
        const assets::UiProperty* scroll = e.find("UVScroll");
        bool cornered = false;
        float corner[4][4];  // top left, top right, bottom left, bottom right
        for (auto& k : corner) std::copy(colour, colour + 4, k);
        for (const assets::UiProperty& p : e.properties) {
            if (core::toLower(p.key) != "vertexcolour" || p.values.empty()) continue;
            const std::string name = core::toLower(p.values[0]);
            const int at = name == "topleft"    ? 0
                           : name == "topright" ? 1
                           : name == "botleft"  ? 2
                           : name == "botright" ? 3
                                                : -1;
            if (at < 0) continue;
            colourOf(&p, 1, corner[at]);
            corner[at][3] *= alpha;
            cornered = true;
        }
        const gfx::TextureId boxTexture = texName.empty() ? 0 : texture(texName);
        if (drawsBox && (cornered || (scroll && boxTexture))) {
            const float drift = scroll ? number(scroll, 0, 0.0f) * seconds : 0.0f;
            // The u range, shifted, cut at each whole number (a wrap).
            const float uStart = uv[0] - drift, uEnd = uv[2] - drift;
            const auto piece = [&](float t0, float t1, const float puv[4]) {
                float pc[4][4];
                for (int i = 0; i < 4; ++i) {
                    pc[0][i] = corner[0][i] + (corner[1][i] - corner[0][i]) * t0;
                    pc[1][i] = corner[0][i] + (corner[1][i] - corner[0][i]) * t1;
                    pc[2][i] = corner[2][i] + (corner[3][i] - corner[2][i]) * t0;
                    pc[3][i] = corner[2][i] + (corner[3][i] - corner[2][i]) * t1;
                }
                rect(device, x + w * t0, y, w * (t1 - t0), h, boxTexture, boxTexture ? puv : full, colour, additive,
                     pc);
            };
            if (!scroll || !boxTexture || uEnd <= uStart) {
                piece(0.0f, 1.0f, uv);
            } else {
                float t0 = 0.0f;
                while (t0 < 1.0f) {
                    const float u0 = uStart + (uEnd - uStart) * t0;
                    const float base = std::floor(u0);
                    const float t1 = std::min(1.0f, (base + 1.0f - uStart) / (uEnd - uStart));
                    const float u1 = uStart + (uEnd - uStart) * t1;
                    const float puv[4] = {u0 - base, uv[1], std::min(1.0f, u1 - base), uv[3]};
                    if (t1 > t0) piece(t0, t1, puv);
                    if (t1 <= t0) break;
                    t0 = t1;
                }
            }
        } else if (drawsBox && colour[3] > 0.0f) {
            rect(device, x, y, w, h, texName.empty() ? 0 : texture(texName), texName.empty() ? full : uv, colour,
                 additive);
        }
        if (type == "slider") {
            // docs/formats/ui-windows.md, "Slider": the box is the bar; a
            // square knob, 0.8 x the bar's thickness, on the track (the bar
            // less 8 % of its length at each end) at the value.
            const bool vertical = [&] {
                const assets::UiProperty* t = e.find("SliderType");
                return t && !t->values.empty() && core::toUpper(t->values[0]) == "VERTICAL";
            }();
            const float along = vertical ? h : w, across = vertical ? w : h;
            const float k = 0.04f * along, half = 0.4f * across;
            const float from = (vertical ? y : x) + 2.0f * k, to = (vertical ? y + h : x + w) - 2.0f * k;
            const float at = from + (to - from) * std::clamp(s.value, 0.0f, 1.0f);
            const float cx = vertical ? x + 0.5f * w : at, cy = vertical ? at : y + 0.5f * h;
            float knob[4] = {1, 1, 1, 1};
            if (const assets::UiProperty* sc = e.find("SliderColour")) colourOf(sc, 0, knob);
            knob[3] *= alpha;
            const assets::UiProperty* kt = e.find("KnobTexture");
            const std::string knobTex = kt && !kt->values.empty() ? kt->values[0] : std::string("ui_sliderhandle");
            rect(device, cx - half, cy - half, 2.0f * half, 2.0f * half, texture(knobTex), full, knob, false);
        }
        if (type == "colourchart") {
            // docs/formats/ui-windows.md, "ColourChart": only the cursor, over
            // its cell grown with the pulse; opaque whatever the fade.
            const float cw = w / float(std::max(1, s.chartCursor[2])), ch = h / 23.0f;
            const float l = x + float(s.chartCursor[0]) * cw, t = y + float(s.chartCursor[1]) * ch;
            const float grow = s.chartPulse * cw, rise = 4.0f * s.chartPulse * std::clamp(ch, 0.0f, 10.0f);
            const float white[4] = {1, 1, 1, 1};
            rect(device, l - grow, t - rise, cw + 2.0f * grow, ch + 2.0f * rise, texture("ui_colourselect"), full,
                 white, false);
        }
        if (look && look->flash > 0.0f && type == "box") {
            const float white[4] = {1, 1, 1, look->flash};  // FALSH: a white flash over the box
            rect(device, x, y, w, h, 0, full, white, false);
        }

        if (type == "text" || type == "button") {
            std::string str = s.text;
            if (!s.hasText || !firstOfId) {
                str = captionOf(e.find("Caption"), 0);
            }
            text(device, e, s, sp, y, h, str, alpha);
        } else if (type == "ticker") {
            // docs/formats/ui-windows.md, "Tickers": its text (set by code,
            // else its Caption) in its Font, at TickerSpeed (0.25).
            std::string str = s.text;
            if (!s.hasText || !firstOfId) {
                str = captionOf(e.find("Caption"), 0);
            }
            const assets::UiProperty* fp = e.find("Font");
            if (fp && !fp->values.empty()) {
                float colour[4];
                colourOf(fp, 1, colour);
                if (s.hasTextColour) std::copy(s.textColour, s.textColour + 4, colour);
                ticker(device, s.ticker, fp->values[0], colour, sp, y, h, str, 0,
                       number(e.find("TickerSpeed"), 0, 0.25f), alpha);
            }
        } else if (type == "menu") {
            drawMenu(device, e, s, x, y, w, h, alpha, seconds);
            // Its HelpText: a ticker at its own place (screen fractions)
            // showing the selected item's help line, restarted at each move.
            const assets::UiProperty* hp = e.find("HelpText");
            const auto view = menuViews_.find(core::toLower(e.id));
            if (hp && hp->values.size() >= 5 && view != menuViews_.end()) {
                const std::string str = caption(view->second.help);
                float colour[4];
                colourOf(hp, 5, colour);
                const float hx = number(hp, 0, 0.0f), hy = number(hp, 1, 0.0f);
                const float hw = number(hp, 2, 0.0f), hh = number(hp, 3, 0.0f);
                const Span hs = span(hx, hw, 1);
                ticker(device, s.help, hp->values[4], colour, hs, hy * height_, hh * height_, str,
                       view->second.selected, 0.25f, alpha);
            }
        } else if (type == "meter") {
            if (portMeter(device, e, s, x, y, w, h, alpha, additive)) continue;
            // The fill: MeterTexture over the value's share of the width
            // (HORIZONTAL) or height (from the bottom), shaded from the
            // MeterVertexColour of one end to the other's. Drawn in slices
            // of one colour each (a corner not given takes its neighbour
            // across the bar's width, then white).
            const assets::UiProperty* mt = e.find("MeterTexture");
            const assets::UiProperty* kind = e.find("MeterType");
            const bool vertical = kind && !kind->values.empty() && core::toLower(kind->values[0]) == "vertical";
            float corners[4][4];  // top left, top right, bottom left, bottom right
            bool given[4] = {false, false, false, false};
            static const char* const kCorners[4] = {"topleft", "topright", "botleft", "botright"};
            for (const assets::UiProperty& p : e.properties) {
                if (core::toLower(p.key) != "metervertexcolour" || p.values.empty()) continue;
                for (int k = 0; k < 4; ++k) {
                    if (core::toLower(p.values[0]) == kCorners[k]) {
                        colourOf(&p, 1, corners[k]);
                        given[k] = true;
                    }
                }
            }
            // The neighbour across the width: TL-BL, TR-BR (horizontal);
            // TL-TR, BL-BR (vertical).
            const int across[4] = {vertical ? 1 : 2, vertical ? 0 : 3, vertical ? 3 : 0, vertical ? 2 : 1};
            for (int k = 0; k < 4; ++k) {
                if (given[k]) continue;
                for (int i = 0; i < 4; ++i) corners[k][i] = given[across[k]] ? corners[across[k]][i] : 1.0f;
            }
            // Start and end colours: the mean of the two corners at each end
            // (left/right, or bottom/top for a vertical meter).
            float from[4], to[4];
            for (int i = 0; i < 4; ++i) {
                from[i] = vertical ? (corners[2][i] + corners[3][i]) / 2 : (corners[0][i] + corners[2][i]) / 2;
                to[i] = vertical ? (corners[0][i] + corners[1][i]) / 2 : (corners[1][i] + corners[3][i]) / 2;
            }
            const gfx::TextureId mtex = mt && !mt->values.empty() ? texture(mt->values[0]) : 0;
            constexpr int kSlices = 32;
            const float level = std::clamp(s.value, 0.0f, 1.0f);
            const int slices = int(std::ceil(level * kSlices));
            for (int k = 0; k < slices; ++k) {
                const float t0 = float(k) / kSlices, t1 = std::min(float(k + 1) / kSlices, level);
                const float mid = (t0 + t1) / 2;
                float fill[4];
                for (int i = 0; i < 4; ++i) fill[i] = from[i] + (to[i] - from[i]) * mid;
                fill[3] *= alpha;
                if (vertical) {
                    const float fuv[4] = {uv[0], uv[3] - (uv[3] - uv[1]) * t1, uv[2], uv[3] - (uv[3] - uv[1]) * t0};
                    rect(device, x, y + h * (1.0f - t1), w, h * (t1 - t0), mtex, fuv, fill, additive);
                } else {
                    const float fuv[4] = {uv[0] + (uv[2] - uv[0]) * t0, uv[1], uv[0] + (uv[2] - uv[0]) * t1, uv[3]};
                    rect(device, x + w * t0, y, w * (t1 - t0), h, mtex, fuv, fill, additive);
                }
            }
        } else if (type == "dial") {
            // NeedleData: start and end angle (radians, 0 up, clockwise),
            // pivot x and y in the dial, length, width and the tail behind
            // the pivot, in the dial's height (reading, not checked).
            const assets::UiProperty* nd = e.find("NeedleData");
            const assets::UiProperty* nt = e.find("NeedleTexture");
            if (!nd || !nt || nt->values.empty()) continue;
            float needle[4];
            colourOf(nt, 1, needle);
            if (s.hasNeedleColour) std::copy(s.needleColour, s.needleColour + 4, needle);
            needle[3] *= alpha;
            const float angle = number(nd, 0) + (number(nd, 1) - number(nd, 0)) * s.value;
            const float px = x + w * number(nd, 2, 0.5f), py = y + h * number(nd, 3, 0.5f);
            const float length = h * number(nd, 4, 0.5f), half = h * number(nd, 5, 0.05f) / 2,
                        tail = h * number(nd, 6, 0.0f);
            // Across in 4:3 proportions, widened as the dial is (stretched).
            const float wide = sp.scale / (height_ * 4.0f / 3.0f);
            const float dx = std::sin(angle) * wide, dy = -std::cos(angle);  // along the needle (y down)
            const float sx = std::cos(angle) * wide, sy = std::sin(angle);   // across it
            // Corners: the texture's top (v = 0) at the tip.
            const float c[4][2] = {{px + dx * length - sx * half, py + dy * length - sy * half},
                                   {px + dx * length + sx * half, py + dy * length + sy * half},
                                   {px - dx * tail + sx * half, py - dy * tail + sy * half},
                                   {px - dx * tail - sx * half, py - dy * tail - sy * half}};
            quad(device, c, texture(nt->values[0]), full, needle, additive);
        }
    }
    // Lines drawn over the window by its code (the game's PostDraw lines): a
    // 3-pixel stroke and a 1-pixel black shadow one pixel right, three down;
    // those pixels at the size the text is drawn (overGameText).
    if (framesOnly_) return;
    const float black[4] = {0, 0, 0, 1};
    const float k = overGameText(float(nativeFontWidth(width_, height_)) * nativeDrawScale(width_, height_));
    for (const Line& l : lines_) {
        float x1 = l.x1, x2 = l.x2, y1 = l.y1, y2 = l.y2;
        if (!l.pixels) {
            const Span a = span(l.x1, 0.0f, 0), b = span(l.x2, 0.0f, 0);
            x1 = a.x, x2 = b.x, y1 = l.y1 * height_, y2 = l.y2 * height_;
        }
        const float w = l.width * k;
        const float stroke[4][2] = {{x1, y1}, {x2, y2}, {x2, y2 + w}, {x1, y1 + w}};
        const float shadow[4][2] = {
            {x1 + k, y1 + 3 * k}, {x2 + k, y2 + 3 * k}, {x2 + k, y2 + 4 * k}, {x1 + k, y1 + 4 * k}};
        if (l.shadow) quad(device, shadow, 0, full, black, false);
        quad(device, stroke, 0, full, l.colour, false);
    }
    textGrowth_ = 1.0f;
}

} // namespace scene
