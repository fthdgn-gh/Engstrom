#pragma once

// One of the game's UI windows (ui.dat windows\<name>.ui) drawn over the
// frame: boxes with their textures, text in the game's bitmap fonts,
// dials and meters. The game code that owns the window fills it through the
// element ids (setText, setValue, ...), as the game's own screens do.
// Formats: docs/formats/ui-windows.md.
//
// Drawn by their owners: 3D views, movies, menus' navigation, transitions
// other than FADEIN (UiScreen::setLooks). Not drawn yet: the vertical part
// of per-corner vertex colours on boxes (meters blend theirs along the bar).

#include "assets/frontend/hud_size.h"
#include "assets/frontend/languages.h"
#include "assets/frontend/ui_window.h"
#include "assets/graphics/d8f_font.h"
#include "core/game_files.h"
#include "gfx/device.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace scene {

class UiScreen {
public:
    // Loads window `name` and its captions in `language` (english, french,
    // german, italian, spanish) from ui.dat. Throws when the window is missing.
    // `mods` false: it and its textures and fonts as installed, no mod's.
    UiScreen(gfx::Device& device, const std::string& installDir, const std::string& name,
             const std::string& language = {}, bool mods = true);
    ~UiScreen();
    UiScreen(const UiScreen&) = delete;
    UiScreen& operator=(const UiScreen&) = delete;

    const assets::UiWindow& window() const { return window_; }

    // How the 4:3 layout meets a wider screen. Stretched: as the game does,
    // every element widened with the screen. Anchored: a 4:3 layout whose
    // left-hand elements keep to the screen's left edge, right-hand ones to
    // the right and the middle ones centred; full-width ones still stretch.
    enum class Layout { Stretched, Anchored };
    void setLayout(Layout layout) { layout_ = layout; }
    // Stretched on a screen wider than 16:9 (a HUD's): the 16:9 layout's
    // left-hand elements keep to the screen's left edge and right-hand ones
    // to its right, as Anchored parts them, at their 16:9 shapes; the rest
    // stay centred.
    void setWideEdges(bool on) { wideEdges_ = on; }
    // Draws over the whole frame, not the layout area (gfx::DrawCall::
    // wholeFrame): drawText's pixels are then the window's (the race's touch
    // keys, in the side strips past 16:9).
    void setWholeFrame(bool on) { wholeFrame_ = on; }
    // The touch form (a HUD while touch is the device in use): elements
    // with a `TouchPlace x y w h` (the port's; docs/port/modding.md, "Menus
    // and HUD") are drawn there, which side they keep to taken from that
    // place; a place set by code (setRect) still wins.
    void setTouchForm(bool on) { touchForm_ = on; }
    // `HudColour panel|text|bright [alpha]` (the port's): an element takes
    // that one of the car's HUD colours (a text its text colour, the rest
    // their colour), its alpha times alpha / 255 if given.
    void setHudColours(const float panel[4], const float text[4], const float bright[4], int seat = 1);
    bool touchForm() const { return touchForm_; }
    // The window `size` times as big, a race HUD's (assets::hudPlaces): what
    // code places and the touch form's places stay. docs/port/accessibility.md.
    void setHudSize(float size) { hudSize_ = size; }
    // A menu's text up to `most` times as big, each line, row and paragraph
    // as far as its own box has room (docs/port/accessibility.md).
    void setTextGrowth(float most) { mostGrowth_ = most; }
    // drawText's slant: each glyph leans right this many pixels a pixel up
    // from the baseline (0: upright; the touch keys' labels on slanted
    // panels).
    void setTextSlant(float slant) { slant_ = slant; }

    // How big text is. Native: as the game, the font file for the screen
    // (the largest of 640, 800, 1024, 1280 and 1600 whose 4:3 size the
    // screen holds in both directions) drawn at its own pixel
    // size, so text keeps its size while the boxes scale. Scaled: that file
    // stretched with the layout.
    // Native: the game's font files for the screen at their own size
    // (below 720 lines the port's finer files at a fraction of it:
    // nativeTextFactor). Scaled: the files for the layout's width,
    // stretched to it.
    enum class TextSize { Native, Scaled };
    void setTextSize(TextSize size) { textSize_ = size; }

    // What code sets on an element, by id (any case); unknown ids are ignored.
    bool has(const std::string& id) const { return window_.find(id) != nullptr; }
    // An element the window's file lacks, made by code (the game's HUD makes
    // some when it opens); drawn after the file's.
    void addElement(const assets::UiElement& element) { window_.elements.push_back(element); }
    // ...drawn right after the element `after` (at the end if there is none).
    void insertElement(const std::string& after, const assets::UiElement& element);
    void setText(const std::string& id, const std::string& text);  // instead of its caption
    // The window's caption line `line` (its language file), empty when none.
    std::string caption(int line) const {
        return line >= 0 && size_t(line) < captions_.size() ? captions_[size_t(line)] : std::string();
    }
    // The caption a property names at `at`: a line's number, or (the port's,
    // for mods) `@<name>`, a text of strings.toml (assets::portText).
    std::string captionOf(const assets::UiProperty* p, size_t at) const;
    // Caption line `line` replaced: for each element showing it (two
    // elements may share an id, never a line).
    void setCaption(int line, const std::string& text) {
        if (line >= 0 && size_t(line) < captions_.size()) captions_[size_t(line)] = text;
    }
    void setVisible(const std::string& id, bool visible);
    // Not hidden by setVisible (the file's own state otherwise).
    bool visible(const std::string& id) const;
    // A text or button drawn highlighted (its HighFont), as the focused
    // button is; until set, as the file says (its `Highlight` line).
    void setHighlighted(const std::string& id, bool highlighted);
    void setSelected(const std::string& id, int item);  // a menu's highlighted item (0-based)
    int selected(const std::string& id) { return state(id).selected; }
    // A menu's items as text, in place of its AddItem captions (the HUD's
    // lists: Show Off's moves).
    void setMenuItems(const std::string& id, std::vector<std::string> items) {
        state(id).hasItems = true;
        state(id).items = std::move(items);
    }
    // The code-set items' textures, item by item (a tick menu's yes / no;
    // "" none), drawn selected or not alike.
    void setMenuItemTextures(const std::string& id, std::vector<std::string> textures) {
        state(id).itemTextures = std::move(textures);
        state(id).itemHighTextures.clear();
    }
    // A textured item's colour, multiplying its texture (a neon's or a
    // dial's colour swatch), 0xAARRGGBB.
    void setMenuItemColours(const std::string& id, std::vector<uint32_t> colours) {
        state(id).itemColours = std::move(colours);
    }
    // Code-set items' text colours, item by item (0xRRGGBB; 0: the menu's
    // own, disabled or not); the highlighted item keeps its highlight.
    void setMenuItemTextColours(const std::string& id, std::vector<uint32_t> colours) {
        state(id).itemTextColours = std::move(colours);
    }
    // A tree's rows (a vertical menu): each item's level, its caption
    // indented a step a level, with guide lines to its parent's row.
    void setMenuItemDepths(const std::string& id, std::vector<int> depths) { state(id).itemDepths = std::move(depths); }
    // ... and with another texture for the highlighted item (a maker's logo
    // off and on).
    void setMenuItemTextures(const std::string& id, std::vector<std::string> textures,
                             std::vector<std::string> highlighted) {
        state(id).itemTextures = std::move(textures);
        state(id).itemHighTextures = std::move(highlighted);
    }
    // Takes a menu's items with that action word (any case) out of the
    // window, as the game's code erases items (the pause menu's online rows).
    void eraseMenuItem(const std::string& id, const std::string& action);
    // Copies a menu's item `index` (its AddItem or AddTexturedItem line) in
    // after itself (code adding rows; the options menu's bars).
    void duplicateMenuItem(const std::string& id, size_t index);
    // Removes a menu's row `index` (the bars of a list, which have no action).
    void eraseMenuItemAt(const std::string& id, size_t index);
    // An Autoscroll text from its start again (its block at the bottom).
    void restartScroll(const std::string& id) { state(id).textScroll = 0.0f; }
    // A menu's items' captions as the window's language file gives them.
    std::vector<std::string> menuCaptions(const std::string& id) const;
    // The captions it shows now: those set by code, or else its own.
    std::vector<std::string> shownCaptions(const std::string& id) const;
    // A menu's items' actions (each AddItem's third word, lower case, e.g.
    // "restart"; "" where it has none), in order.
    std::vector<std::string> menuActions(const std::string& id) const;
    bool verticalMenu(const std::string& id) const;  // MenuType not HORIZONTAL
    // A dial's needle (0 at its start angle, 1 at its end; beyond 1 past
    // it) or a meter's fill (0..1).
    void setValue(const std::string& id, float value);  // a meter's, a dial's, a slider's (0..1)
    // A ColourChart's cursor: its cell (columns across, of `columns`; 23
    // rows down) and its pulse (0..1).
    void setChartCursor(const std::string& id, int column, int row, int columns, float pulse) {
        State& s = state(id);
        s.chartCursor[0] = column, s.chartCursor[1] = row, s.chartCursor[2] = columns;
        s.chartPulse = pulse;
    }
    void setTexture(const std::string& id, const std::string& texture);  // a box's (empty: its own)
    // Colours (r, g, b, a in 0..1) instead of the file's: the box, the text,
    // a dial's needle.
    void setColour(const std::string& id, const float rgba[4]);
    void setTextColour(const std::string& id, const float rgba[4]);
    // A button's text colour while highlighted (else setTextColour's or its
    // HighFont's).
    void setHighTextColour(const std::string& id, const float rgba[4]);
    void setNeedleColour(const std::string& id, const float rgba[4]);
    void setAlpha(const std::string& id, float alpha);  // multiplies everything it draws (1: as set)
    // Where it is (x, y, width, height as fractions of the screen) instead
    // of the file's rectangle.
    void setRect(const std::string& id, float x, float y, float width, float height);
    // Every element whose top is in [fromY, toY) moved down by `dy` (screen
    // fractions; a page laid out again from another's rows, ids repeating).
    void moveElements(float fromY, float toY, float dy);
    // A box's texture coordinates instead of the file's UVs (u0 > u1 mirrors).
    void setUVs(const std::string& id, float u0, float u1, float v0, float v1);
    // Switches the element's font to one advance for every character but
    // spaces: `units` x the screen width / 640 pixels (the game's font slot
    // 4). The game shares one font object
    // between every element using it, so this applies to all of them.
    void setFixedWidth(const std::string& id, float units);

    // A 3D element (Begin3d, e.g. the race map) is drawn by its owner: the
    // callback gets the element's rectangle when the window draws it, in
    // its place among the elements.
    struct ViewRect {
        float rect[4] = {};  // x, y, width, height, pixels
        float screenWidth = 0, screenHeight = 0;
        float aspect = 1;  // width over height in the layout's 4:3 units
    };
    using View = std::function<void(gfx::Device&, const ViewRect&)>;
    void setView(const std::string& id, View view);

    // How each element looks this frame when the window's transitions are
    // played by its owner (frontend::WindowTransitions), in the window's
    // element order: an offset in screen widths and heights, alpha and size
    // multipliers, a white flash over a box, or not drawn. Once set, draw()
    // no longer applies the window's FADEIN lines itself
    // (docs/formats/front-end.md, "Transitions").
    struct ElementLook {
        float dx = 0, dy = 0;
        float alpha = 1, size = 1;
        float flash = 0;
        bool hidden = false;
    };
    void setLooks(std::vector<ElementLook> looks) { looks_ = std::move(looks); }

    // A menu's state from its owner (frontend::Menu): the selected item, the
    // eased position, how far the rows have slid in, the top row and
    // whether the list is scrolling, the selected caption's alpha, and the
    // disabled items. Without one the menu shows the selection set by
    // setSelected(), eased here, every row in.
    struct MenuView {
        int selected = 0;
        float position = 0;
        float revealed = 1e9f;
        int top = 0;
        bool scrolling = false;
        float captionAlpha = 1;
        std::vector<bool> disabled;
        int help = -1;  // the selected item's help caption line (its HelpText ticker), -1 none
    };
    void setMenuView(const std::string& id, MenuView view);
    // The window opened (again): its tickers start over.
    void restartTickers();
    // While a message box is open the windows behind it draw only their
    // elements whose id contains "FRAME_" (docs/formats/front-end.md, "Each
    // frame").
    void setFramesOnly(bool on) { framesOnly_ = on; }
    // Lines over the window, drawn after its elements (a screen's own
    // drawing, as the respect graph's): ends in the layout's fractions.
    struct Line {
        float x1 = 0, y1 = 0, x2 = 0, y2 = 0;  // fractions of the screen (pixels with `pixels`)
        float colour[4] = {1, 1, 1, 1};
        float width = 3;      // pixels, downwards (at the text's size: UiScreen::draw)
        bool shadow = true;   // a 1-pixel black shadow one pixel right, three down
        bool pixels = false;  // the ends in screen pixels, not scaled
    };
    void setLines(std::vector<Line> lines) { lines_ = std::move(lines); }
    // The prompt pictures for the device in use (docs/port/frontend.md,
    // "Prompts"): for a texture name the windows use for a key prompt
    // (ui_selecta, ui_back...), a picture file of the port's to show instead
    // (a PNG); empty: the game's own. For every screen.
    static void setPromptPictures(std::function<std::string(const std::string&)> resolve);
    // Letters (UTF-8) of texts that come from no file of the game's, such as
    // the titles of players' music (play::MusicPlayer), that the game's fonts
    // may lack: every font baked after this gets them (assets::addLetters),
    // those of another alphabet from `font` (a TrueType file's bytes). For
    // every screen.
    static void setTextLetters(std::string letters, std::vector<uint8_t> font);
    // What the last draw put where, in the pixels it was drawn at: each
    // menu row in view, and each element showing a texture (a key prompt
    // among them), front to back as drawn. For a touch to find what it is
    // on (docs/port/touch.md).
    struct Drawn {
        float x = 0, y = 0, w = 0, h = 0;
        std::string element;  // its id as written
        int row = -1;         // a menu's row; -1: the element itself
        bool across = false;  // a horizontal menu's row (LEFT / RIGHT between them)
        std::string texture;  // lower case; "" none
        bool button = false;  // a Button element (focus among them: frontend::ButtonFocus)
        // "meter" or "slider": a horizontal bar whose value (setValue) a
        // finger can set; "colourchart": a chart whose cell it can; "" else.
        std::string bar;
    };
    const std::vector<Drawn>& drawn() const { return drawn_; }
    // Where the last draw put text element `id` (any case; its box, in the
    // same pixels), none if it was not drawn. (The name keyboard's text: the
    // system's keyboard keeps it in view, docs/port/touch.md.)
    std::optional<Drawn> textPlace(const std::string& id) const;
    // A menu whose rows the code fits to its box (the high scores' names):
    // a row too wide loses its last character and gains "..." until it fits.
    void setMenuFit(const std::string& id, bool on) { state(id).fitRows = on; }
    // A text the window's code makes Multiline: lines at line feeds, wrapped
    // at the rectangle's width, from its top (no window file says so).
    void setMultiline(const std::string& id, bool on) { state(id).multiline = on; }
    // The picture a Movie element shows (play::MoviePlayer's texture); 0: none.
    void setMovieTexture(const std::string& id, gfx::TextureId texture) { state(id).movie = texture; }

    // Draws the window over the frame, `seconds` after it opened (for its
    // fade-ins), on a screen of `width` x `height` pixels.
    void draw(gfx::Device& device, float width, float height, float seconds);
    // Text no element holds (the game's code draws some, such as the track
    // intro's caption): `fontName`'s file for the screen at its own size,
    // the pen starting at `x` on `baseline` (pixels).
    void drawText(gfx::Device& device, float width, float height, const std::string& fontName, float x, float baseline,
                  const std::string& text, const float rgba[4]);
    // drawText's width of `text`, pixels.
    float textWidth(float width, float height, const std::string& fontName, const std::string& text);
    // How many times its size drawText's text is drawn on a screen of
    // `width` x `height` (1 below 2160 lines, 2 at 3840 x 2160): the pixel
    // steps the game's code puts from the screen's edges scale by it.
    static float textScale(float width, float height);
    // A step of `pixels` the game's code puts between drawText lines in
    // `fontName`, for that screen: the game's own where its 800 font files
    // are drawn, and in proportion to the text where larger files (or
    // textScale) draw it bigger, as the game's fixed steps overlapped there.
    float textStep(float width, float height, const std::string& fontName, float pixels);

private:
    struct State {
        bool visible = true;
        int highlight = -1;  // 1 highlighted, 0 not, -1 as the file says
        bool hasText = false;
        bool multiline = false;          // set by the window's code: line feeds break lines, long lines wrap
        bool fitRows = false;            // a menu's rows cut to its box ("...")
        mutable float textScroll = 0;    // an Autoscroll text's offset, pixels (it rises 30 a second)
        mutable float ghostTime = 1.5f;  // a highlighted text's ghost cycle (1.5 s down to 0, again)
        gfx::TextureId movie = 0;        // a Movie element's current picture
        std::string text;
        float value = 0.0f;
        int chartCursor[3] = {0, 0, 49};  // a ColourChart's cursor column, row, and its columns
        float chartPulse = 0;
        std::string texture;
        std::vector<std::string> itemTextures;      // setMenuItemTextures
        std::vector<std::string> itemHighTextures;  // its highlighted ones (none: the same)
        std::vector<uint32_t> itemColours;          // setMenuItemColours (0xAARRGGBB; none: white)
        std::vector<uint32_t> itemTextColours;      // setMenuItemTextColours (0xRRGGBB; 0: the font's)
        std::vector<int> itemDepths;                // setMenuItemDepths
        bool hasColour = false, hasTextColour = false, hasNeedleColour = false, hasRect = false;
        bool hasHighTextColour = false;
        float colour[4] = {}, textColour[4] = {}, needleColour[4] = {}, highTextColour[4] = {};
        mutable float pulse = 1.0f;  // a highlighted Button's text pulse: 1 down to -1 at 3 a second
        float alpha = 1.0f;
        float rect[4] = {};
        bool hasUVs = false;
        float uvs[4] = {};       // u0, u1, v0, v1
        int selected = 0;        // a menu's highlighted item
        float scroll = -1;       // where a menu's row sits (eases to `selected`; -1 until first drawn)
        float arrowSpread = -1;  // AutoArrows' distance from the centre (-1 until first drawn)
        bool hasItems = false;
        std::vector<std::string> items;  // a menu's items set by code (setMenuItems)
        // A ticker's run (a Ticker element's, or a menu's HelpText line):
        // what it shows and for what (restarted when either changes), its
        // offset from the right edge, fade in and speed ramp.
        struct Ticker {
            std::string text;
            int key = -1;
            bool started = false;
            float offset = 0, fade = 0, ramp = 0, loop = 0;
        };
        mutable Ticker ticker, help;
    };
    float lastDraw_ = -1;  // draw()'s `seconds` last time (the menus' easing)
    float frameTime_ = 0;  // seconds since then
    struct Span {          // an element's horizontal placement, pixels
        float x = 0, width = 0;
        float scale = 0;  // pixels per screen fraction across
    };
    struct Font {
        assets::D8fFont data;
        int screenWidth = 640;  // the width the file is drawn for (a TrueType font's: baked for)
        std::vector<gfx::TextureId> pages;
    };

    State& state(const std::string& id);
    // How much bigger text `width` pixels wide at `scale` is drawn in a room (setTextGrowth).
    float growthIn(const Font& f, float scale, float width, float roomWidth, float roomHeight) const;
    void readPlaces();  // the elements' Place and TouchPlace (after the mods' changes)
    // A Meter with the port's gauge properties (MeterArc, MeterSegments,
    // MeterBackColour, MeterRedFrom) in its box: whether it had any.
    bool portMeter(gfx::Device& device, const assets::UiElement& e, const State& s, float x, float y, float w, float h,
                   float alpha, bool additive) const;
    // From an element's x and width (fractions). Edges: which of its sides
    // may reach the screen's (Stretched on a screen wider than 16:9): 0
    // none, 1 either, 2 only both together. `homeX`, `homeWidth`: the
    // element's own in its window file, which side it keeps to (Anchored,
    // setWideEdges; a width of 0: by x and width).
    Span span(float x, float width, int edges = 0, float homeX = 0.0f, float homeWidth = 0.0f) const;
    // The width the windows are laid out across: the screen's, at most 16:9
    // (Stretched; the screen's when Anchored).
    float areaWidth() const { return layout_ == Layout::Stretched ? std::min(width_, height_ * 16.0f / 9.0f) : width_; }
    gfx::TextureId texture(const std::string& name);
    const Font* font(const std::string& name, int fileWidth);
    // A window's font for text laid across `scaleWidth` pixels, and the
    // scale its glyphs are drawn at. "<file>@<size>" names a TrueType or
    // OpenType font (fonts/<file>.ttf or .otf in ui.dat's folder, a mod's;
    // `size` its height on a 640 x 480 screen), baked for the width and
    // drawn 1:1, so it is sharp on any screen; other names the game's.
    const Font* textFont(const std::string& name, float scaleWidth, float& scale);
    std::optional<std::vector<uint8_t>> readLanguageFile(const assets::Language& language, const std::string& name);
    void addLanguageLetters(assets::D8fFont& font);
    const Font* trueTypeFont(const std::string& name, float scaleWidth);
    int fontWidth(float width, float height) const;        // which font files a screen uses
    int nativeFontWidth(float width, float height) const;  // the files native text uses (finer below 720 lines)
    // cornerColours (optional): top left, top right, bottom left, bottom
    // right, interpolated across the quad in place of `colour`.
    void quad(gfx::Device& device, const float corners[4][2], gfx::TextureId texture, const float uv[4],
              const float colour[4], bool additive, const float (*cornerColours)[4] = nullptr) const;
    void rect(gfx::Device& device, float x, float y, float w, float h, gfx::TextureId texture, const float uv[4],
              const float colour[4], bool additive, const float (*cornerColours)[4] = nullptr) const;
    const Font* fontFor(const assets::UiProperty* fontProp, float scaleWidth, float& scale);
    float measure(const Font& f, float scale, const std::vector<uint32_t>& cps) const;
    void drawMenu(gfx::Device& device, const assets::UiElement& e, State& s, float x, float y, float w, float h,
                  float alpha, float seconds);
    void text(gfx::Device& device, const assets::UiElement& e, const State& state, const Span& span, float top,
              float height, const std::string& s, float alpha);
    // A ticker (docs/formats/ui-windows.md, "Tickers"): `s` in font
    // `fontName` and `colour` scrolling right to left through the rectangle
    // (pixels), clipped to it; `key` restarts it when it changes, as a new
    // text does.
    void ticker(gfx::Device& device, State::Ticker& t, const std::string& fontName, const float colour[4],
                const Span& sp, float top, float height, const std::string& s, int key, float speed, float alpha);
    // Draws `cps` from `pen` on `baseline` (pixels); `fixedAdvance` > 0: that
    // advance (in the font's units) for every character but ' ' and '_'.
    void glyphs(gfx::Device& device, const Font& f, float scale, float pen, float baseline,
                const std::vector<uint32_t>& cps, const float colour[4], float fixedAdvance);
    // A highlighted text's ghost copy (docs/formats/ui-windows.md, "The
    // highlight's ghosts"): glyph i at alpha min(i / 200, cap), grown by
    // `grow` x (1 - i / 200) pixels on every side.
    struct Ghost {
        float cap = 0, grow = 0;
    };
    void ghostGlyphs(gfx::Device& device, const Font& f, float scale, float pen, float baseline,
                     const std::vector<uint32_t>& cps, const float colour[4], float fixedAdvance, const Ghost& ghost);

    gfx::Device& device_;
    core::GameFiles files_;
    std::string installDir_;
    bool mods_ = true;
    assets::UiWindow window_;
    std::vector<std::string> captions_;
    std::vector<uint8_t> lettersFont_;           // the language's `font`, read once a font needs it
    std::map<std::string, State> states_;        // by lower-case id
    std::vector<ElementLook> looks_;             // by element index; empty: the window's own fade-ins
    std::map<std::string, MenuView> menuViews_;  // by lower-case id
    std::vector<Drawn> drawn_;                   // by the last draw
    std::vector<Drawn> texts_;                   // its text elements' boxes (textPlace)
    bool framesOnly_ = false;
    std::vector<Line> lines_;
    float clip_[4] = {0, 0, 0, 0};              // the scissor of the menu being drawn (fractions; width 0: none)
    std::map<std::string, View> views_;         // by lower-case id
    std::map<std::string, float> fixedWidths_;  // by lower-case font name: units at 640 wide
    std::map<std::string, gfx::TextureId> textures_;
    // Each texture's own filtering, from its .ddt (ui_hud_pan is point
    // sampled: crisp borders); others (fonts) linear.
    std::map<gfx::TextureId, gfx::Sampler> samplers_;
    std::map<std::string, std::unique_ptr<Font>> fonts_;
    gfx::MeshId quad_ = 0;
    float width_ = 1280, height_ = 720;  // the screen being drawn, pixels
    bool touchForm_ = false;
    // By element index: its TouchPlace (x, y, width, height), if it has one.
    std::vector<std::optional<std::array<float, 4>>> touchPlaces_;
    Layout layout_ = Layout::Stretched;
    bool wideEdges_ = false;
    float hudSize_ = 1.0f;
    std::vector<assets::HudPlace> hudPlaces_;  // by element index, for hudSize_
    float mostGrowth_ = 1.0f;                  // setTextGrowth
    float textGrowth_ = 1.0f;                  // the element's being drawn
    bool wholeFrame_ = false;
    float slant_ = 0.0f;
    TextSize textSize_ = TextSize::Native;
};

} // namespace scene
