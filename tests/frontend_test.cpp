// Tests for the front end's logic: input repeat, transitions, menus, moving
// between windows, the flow file, sound throttling (no GPU or game files).

#include "assets/frontend/hud_size.h"
#include "assets/frontend/ui_patch.h"
#include "core/byte_reader.h"
#include "frontend/button_focus.h"
#include "frontend/colour_chart.h"
#include "frontend/flow.h"
#include "frontend/menu.h"
#include "frontend/navigator.h"
#include "frontend/pointer_target.h"
#include "frontend/transition.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "frontend/window_menus.h"
#include "frontend/window_transitions.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace frontend;

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

bool near(float a, float b, float eps = 1e-4f) {
    return std::fabs(a - b) <= eps;
}

constexpr float kStep = 1.0f / 60.0f;

void testInput() {
    UiInput in;
    UiKeys down;
    down.down = true;
    // Held for 2 s at 60 steps a second: the first code at once, the
    // second after 0.25 s, then every 0.075 s.
    std::vector<int> at;
    for (int i = 0; i < 120; ++i) {
        if (in.step(down, kStep) == UiCode::Down) at.push_back(i);
    }
    check(!at.empty() && at[0] == 0, "a held direction gives its code at once");
    check(at.size() >= 2 && near(float(at[1] - at[0]) * kStep, 0.25f, 2.5f * kStep), "then waits about 0.25 s");
    check(at.size() >= 3 && near(float(at[2] - at[1]) * kStep, 0.075f, 2.5f * kStep),
          "then repeats about every 0.075 s");
    check(at.size() > 15, "a held key keeps stepping");
    UiKeys none;
    check(in.step(none, kStep) == UiCode::None, "letting go gives nothing");
    check(in.step(down, kStep) == UiCode::Down, "pressing again steps at once");
    UiKeys both = down;
    both.select = true;
    UiInput fresh;
    check(fresh.step(both, kStep) == UiCode::Select, "a button beats a direction in the same step");
    UiKeys extra;
    extra.extra[0] = true;
    check(fresh.step(extra, kStep) == UiCode::Select2, "SELECT2");
    UiKeys back;
    back.back = true;
    back.select = true;
    check(fresh.step(back, kStep) == UiCode::Back, "back beats select");
}

void testTransitions() {
    using E = Transition::Effect;
    check(Transition::effectNamed("slide_lr") == E::SlideLR, "names in any case");
    check(Transition::effectNamed("GROW_LEFT") == E::Still, "GROW_LEFT animates nothing");
    check(Transition::effectNamed("WHATEVER") == E::FadeIn, "an unknown word fades in");

    Transition t(E::SlideLR, 0.5f, 0.2f, false);
    check(near(t.look().dx, -1.0f), "during the delay a slide sits off screen");
    t.advance(0.2f);
    t.advance(0.25f);
    check(near(t.look().dx, -0.5f), "half way through, half way in");
    t.advance(0.3f);
    check(!t.running() && near(t.look().dx, 0.0f), "then in place");
    t.startExit();
    t.advance(0.25f);
    check(near(t.look().dx, -0.5f), "going out slides back the same way");
    t.advance(0.25f);
    check(t.look().hidden, "and is gone at the end");
    t.restart();
    check(!t.look().hidden && near(t.look().dx, -1.0f), "reopening plays it again");
    t.finish();
    check(!t.running() && near(t.look().dx, 0.0f), "finish jumps to the end");

    Transition f(E::FadeIn, 1.0f, 0.0f, false);
    f.advance(0.25f);
    check(near(f.look().alpha, 0.25f), "a fade's alpha is the progress");
    Transition g(E::Grow, 1.0f, 0.0f, false);
    g.advance(1.0f);
    g.startExit();
    g.advance(0.5f);
    check(near(g.look().size, 0.5f) && near(g.look().alpha, 1.0f), "GROW going out only shrinks");
    Transition still(E::Still, 0.5f, 0.2f, false);
    check(!still.look().hidden && near(still.look().alpha, 1.0f), "a still transition shows at once");
    Transition loop(E::FadeIn, 0.5f, 0.0f, true);
    loop.advance(0.6f);
    check(loop.running(), "LOOP starts again");
}

std::vector<MenuItem> items(int n) {
    std::vector<MenuItem> v;
    for (int i = 0; i < n; ++i) v.push_back({"item" + std::to_string(i), float(i), "a" + std::to_string(i)});
    return v;
}

void testMenu() {
    Menu m;
    m.setItems(items(8));
    m.select(0);
    check(!m.step(UiCode::Up, kStep).moved && m.selected() == 0, "UP on the first row stays (no wrap)");
    check(m.step(UiCode::Down, kStep).moved && m.selected() == 1, "DOWN moves down");
    m.select(7);
    check(!m.step(UiCode::Down, kStep).moved && m.selected() == 7, "DOWN on the last row stays");
    m.setEnabled(6, false);
    m.step(UiCode::Up, kStep);
    check(m.selected() == 5, "a vertical menu skips a disabled row");
    m.select(0);
    m.setEnabled(1, false);
    m.setEnabled(2, false);
    m.step(UiCode::Down, kStep);
    check(m.selected() == 3, "and several in a row");
    check(!m.step(UiCode::Left, kStep).moved, "LEFT does not move a vertical menu");
    check(m.find("A4") == 4, "find by action word, any case");

    Menu h(false);
    h.setItems(items(3));
    h.setEnabled(1, false);
    h.step(UiCode::Right, kStep);
    check(h.selected() == 1, "a horizontal menu does not skip disabled items");
    h.step(UiCode::Right, kStep);
    h.step(UiCode::Right, kStep);
    check(h.selected() == 2, "nor wrap");

    // The highlight eases at 10 per second.
    Menu e;
    e.setItems(items(8));
    e.select(0);
    e.step(UiCode::Down, 0.05f);
    check(near(e.position(), 0.5f), "the highlight eases half way in a step of 0.05 s");
    for (int i = 0; i < 120; ++i) e.step(UiCode::None, kStep);
    check(near(e.position(), 1.0f, 1e-3f), "and settles on the row");

    // Slide-in: 8 rows at 8 a second, one swoosh each, done in 1 s.
    Menu s;
    s.setItems(items(8));
    s.restartSlideIn();
    int swooshes = 0;
    int steps = 0;
    while (s.slidingIn() && steps < 600) {
        swooshes += s.step(UiCode::None, kStep).swooshes;
        ++steps;
    }
    check(swooshes == 8, "one swoosh per row");
    check(near(float(steps) * kStep, 1.0f, 2.0f * kStep), "eight rows come in over 1 s");
    s.restartSlideIn();
    s.step(UiCode::None, 0.0625f);  // half a row in
    check(near(s.rowShift(0), 0.5f) && near(s.rowShift(1), 1.5f), "rows shift by what is left of their way in");
    s.finishSlideIn();
    check(!s.slidingIn() && near(s.rowShift(7), 0.0f), "finish puts every row in place");

    Menu v;
    v.setItems(items(10));
    v.setVisibleRows(4);
    v.select(0);
    for (int i = 0; i < 4; ++i) v.step(UiCode::Down, kStep);
    check(v.topRow() == 0 && !v.scrolling(), "four rows below the top stay in view");
    v.step(UiCode::Down, kStep);
    check(v.selected() == 5 && v.topRow() == 1 && v.scrolling(), "the next one scrolls: top = selection - rows");
    v.step(UiCode::Up, kStep);
    check(v.topRow() == 1 && !v.scrolling(), "moving back inside the view does not scroll");
    for (int i = 0; i < 4; ++i) v.step(UiCode::Up, kStep);
    check(v.selected() == 0 && v.topRow() == 0 && v.scrolling(), "above the top: top = selection");

    // Bars without captions never swoosh; the first swoosh comes when a
    // whole row is in.
    Menu bars;
    std::vector<MenuItem> b(3);
    for (MenuItem& it : b) it.caption = "-1";
    bars.setItems(b);
    bars.restartSlideIn();
    int barSwooshes = 0;
    for (int i = 0; i < 60; ++i) barSwooshes += bars.step(UiCode::None, kStep).swooshes;
    check(barSwooshes == 0, "a list of bars never swooshes");
    Menu first;
    first.setItems(items(3));
    first.restartSlideIn();
    int firstAt = -1;
    for (int i = 0; i < 60 && firstAt < 0; ++i) {
        if (first.step(UiCode::None, kStep).swooshes > 0) firstAt = i;
    }
    check(firstAt >= 6 && firstAt <= 8, "the first swoosh after one row (1/8 s)");

    // The selected caption dims to a quarter and back every 2/3 s or so.
    Menu dim;
    dim.setItems(items(2));
    float lowest = 1.0f;
    int lowAt = -1, backAt = -1;
    for (int i = 0; i < 120; ++i) {
        dim.step(UiCode::None, kStep);
        if (dim.captionAlpha() < lowest - 1e-6f) {
            lowest = dim.captionAlpha();
            lowAt = i;
        }
        if (lowAt >= 0 && backAt < 0 && near(dim.captionAlpha(), 1.0f) && i > lowAt) backAt = i;
    }
    check(near(lowest, 0.25f, 0.05f), "the caption dims to a quarter");
    check(lowAt >= 18 && lowAt <= 22 && backAt > lowAt, "at the cycle's middle, then back to full");

    Menu leader, follower;
    leader.setItems(items(4));
    follower.setItems(items(4));
    leader.select(0);
    leader.step(UiCode::Down, kStep);
    follower.follow(leader.selected());
    check(follower.selected() == 1 && near(follower.position(), 1.0f), "a follower jumps to its leader's row");
}

void testNavigator() {
    Navigator n;
    std::vector<std::string> log;
    n.onOpen = [&](const std::string& w) { log.push_back("+" + w); };
    n.onClose = [&](const std::string& w) { log.push_back("-" + w); };
    n.request(Navigator::Move::SwitchTo, "start");
    n.request(Navigator::Move::SwitchTo, "menu");
    n.step();
    check(n.frozen() && n.stack().empty(), "a switch spends one step first, nothing updating");
    n.step();
    check(n.top() == "start", "then opens the first window asked for (the second request was dropped)");
    n.request(Navigator::Move::Open, "msg");
    n.step();
    check(n.stack().size() == 2 && n.top() == "msg", "open puts a window on top");
    n.request(Navigator::Move::Close);
    n.step();
    check(n.top() == "start", "close shows the one below");
    log.clear();
    n.request(Navigator::Move::Open, "a");
    n.step();
    n.request(Navigator::Move::SwitchTo, "menu");
    n.step();
    n.step();
    check(log == std::vector<std::string>({"+a", "-start", "-a", "+menu"}), "a switch closes everything bottom to top");
    log.clear();
    n.request(Navigator::Move::SwitchTo, "MENU");
    n.step();
    n.step();
    check(log.empty(), "switching to the bottom window does nothing");
    n.request(Navigator::Move::Reopen, "menu");
    n.step();
    n.step();
    check(log == std::vector<std::string>({"-menu", "+menu"}), "reopen opens it again even so");
    log.clear();
    bool done = false;
    n.request(Navigator::Move::SwitchAfterExit, "options");
    n.step([&] { return done; });
    n.step([&] { return done; });
    check(n.top() == "menu" && n.pending(), "switch after exit waits for the exit transitions");
    done = true;
    n.step([&] { return done; });
    check(n.top() == "options" && !n.pending(), "then switches");
    n.request(Navigator::Move::Replace, "audio");
    n.step();
    check(n.stack().size() == 1 && n.top() == "audio", "replace");
    // A window opening may ask for the next move (its overlay) in the same step.
    n.onOpen = [&](const std::string& w) {
        if (w == "loading") n.request(Navigator::Move::Overlay, "spinner");
    };
    n.request(Navigator::Move::Replace, "loading");
    n.step();
    n.step();
    check(n.top() == "loading" && n.overlay() == "spinner", "a move asked for while a window opens comes next");
    n.onOpen = nullptr;
    n.request(Navigator::Move::Overlay, "footer");
    n.step();
    check(n.overlay() == "footer", "overlay");
    n.remember("Menu", "MENU", 3);
    check(n.recall("menu", "menu", 0) == 3 && n.recall("menu", "other", 7) == 7, "selections kept by window");
    n.showMessage({"ARE YOU SURE?", Navigator::Message::Choices::YesNo, true, "quit"});
    check(n.message() && n.message()->tag == "quit", "a message box");
    n.closeMessage();
    check(!n.message(), "closed");
}

void testUiPatch() {
    assets::UiWindow w = assets::parseUiWindow(
        "[BeginUI]\n"
        "BeginMenu MENU 0 0 1 1\n Colour 0 0 0 0\n Font concielian14 255 255 255 255\n"
        " HighFont concielian16 255 0 180 255\nEndMenu\n"
        "BeginBox LINES 0 0 1 1\n VertexColour TOPLEFT 1 2 3 4\n Texture ui_a\n"
        " VertexColour BOTLEFT 5 6 7 8\nEndBox\n"
        "BeginBox BAND 0 0 1 1\n Texture ui_b\nEndBox\n",
        "menu");
    assets::patchUiWindow(w, "menu",
                          "[\"*\".BAND]\nColour = \"255 1 1 1\"\n"
                          "[menu.MENU]\nHighFont = \"255 255 0 200\"\nFont = \"goodtime11 1 2 3 4\"\n"
                          "[menu.LINES]\nVertexColour = [\"TOPLEFT 9 9 9 9\", \"TOPRIGHT 8 8 8 8\"]\n"
                          "[other.BAND]\nColour = \"0 0 0 0\"\n",
                          "test");
    const assets::UiElement* menu = w.find("MENU");
    check(menu->find("HighFont")->values == std::vector<std::string>{"concielian16", "255", "255", "0", "200"} &&
              menu->find("Font")->values[0] == "goodtime11",
          "ui patch: a font's colour alone keeps its name; a whole font line replaces it");
    const assets::UiElement* lines = w.find("LINES");
    check(lines->properties.size() == 3 && lines->properties[0].values[0] == "TOPLEFT" &&
              lines->properties[1].values[0] == "TOPRIGHT" && lines->properties[2].key == "Texture",
          "ui patch: a repeated property replaced whole, where it was");
    check(w.find("BAND")->find("Colour") && w.find("BAND")->find("Colour")->values[1] == "1",
          "ui patch: \"*\" for every window, a property added; another window's left out");
    assets::UiWindow plain = assets::parseUiWindow(
        "[BeginUI]\nBeginText T 0 0 1 1\n Font goodtime11 255 255 255 255\n Colour 5 6 7 8\n"
        " VertexColour TOPLEFT 5 6 7 8\nEndText\n",
        "x");
    assets::patchUiWindow(plain, "x",
                          "[recolour]\n\"255 255 255 255\" = \"255 9 9 9\"\n\"5 6 7 8\" = \"1 1 1 1\"\n"
                          "[x.T]\nColour = \"2 2 2 2\"\n",
                          "test");
    const assets::UiElement* t = plain.find("T");
    check(t->find("Font")->values[2] == "9" && t->find("VertexColour")->values[1] == "1" &&
              t->find("Colour")->values[0] == "2",
          "ui patch: [recolour] swaps fonts' and vertex colours, then an element's own line wins");
}

void testHudSize() {
    const auto near = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
    // A dial in the bottom right with its needle, a panel top right, a
    // message in the middle, a menu.
    const assets::UiWindow w = assets::parseUiWindow(
        "[BeginUI]\nBeginBox DIAL 0.7 0.7 0.2 0.2\nEndBox\nBeginDial NEEDLE 0.75 0.75 0.1 0.1\nEndDial\n"
        "BeginBox PANEL 0.7 0.1 0.2 0.1\nEndBox\nBeginText MSG1 0.1 0.3 0.8 0.05\nEndText\n"
        "BeginMenu MENU 0.2 0.2 0.5 0.3\nEndMenu\n",
        "hud");
    const auto same = assets::hudPlaces(w, 1.0f), big = assets::hudPlaces(w, 1.25f);
    check(same[0].size == 1.0f && near(same[0].rect[0], 0.7f) && near(same[3].rect[1], 0.3f),
          "hud size: 1 is the HUD's own");
    check(near(big[0].rect[0], 0.65f) && near(big[0].rect[0] + big[0].rect[2], 0.9f) &&
              near(big[0].rect[1] + big[0].rect[3], 0.9f),
          "hud size: a corner grows from its outer edges");
    check(near(big[1].rect[0] - big[0].rect[0], 0.0625f) && near(big[1].rect[2], 0.125f),
          "hud size: a needle stays in its dial");
    check(near(big[2].rect[1], 0.1f) && near(big[3].rect[0] + big[3].rect[2] / 2, 0.5f),
          "hud size: the top and the middle");
    check(big[4].size == 1.0f && near(big[4].rect[0], 0.2f), "hud size: a menu stays");
    check(assets::hudMessage(*w.find("MSG1")) && !assets::hudMessage(*w.find("PANEL")), "hud size: which are messages");
    // Two tall groups on a side: no bigger than both fit.
    const assets::UiWindow tall = assets::parseUiWindow(
        "[BeginUI]\nBeginBox A 0.1 0.1 0.2 0.35\nEndBox\nBeginBox B 0.1 0.55 0.2 0.35\nEndBox\n", "hud");
    const auto t = assets::hudPlaces(tall, 1.5f);
    check(t[0].size > 1.1f && t[0].rect[1] + t[0].rect[3] <= t[1].rect[1] + 1e-4f,
          "hud size: a side's groups keep clear");
    // A bar across the screen keeps its place, with what stands on it.
    const assets::UiWindow bar = assets::parseUiWindow(
        "[BeginUI]\nBeginBox BAR 0.025 0.03 0.95 0.1\nEndBox\nBeginText T 0.05 0.05 0.1 0.05\nEndText\n"
        "BeginBox MAP 0.05 0.7 0.1 0.2\nEndBox\n",
        "hud");
    const auto b = assets::hudPlaces(bar, 1.25f);
    check(b[0].size == 1.0f && b[1].size == 1.0f && b[2].size == 1.25f, "hud size: a bar across the screen stays");
}

void testFlow() {
    Flow f;
    f.add(
        "# the game\n"
        "[window.disclaimer]\nkind = \"Timed\"\ntime = 3.0\nnext = \"legals\"\nhide = [\"A\", \"B\"]\n"
        "[window.menu]\nkind = \"Menu\"\non.instant = \"goto arcade_championship\"\n"
        "on.quit = \"message quit_to_windows\"\n"
        "[message.quit_to_windows]\nchoices = \"yesno\"\nlines = [1608, 86]\non.yes = \"quit\"\n"
        "[window.opts_menu]\non.done = \"goto_after_exit menu\"\n",
        "base");
    f.add("[window.menu.on]\ninstant = \"goto my_arcade\"   # a mod's\n", "mod");
    const auto r = f.route("MENU", "Instant");
    check(r && r->kind == Flow::Route::Kind::Move && r->target == "my_arcade", "a later file replaces a route");
    const auto q = f.route("menu", "quit");
    check(q && q->kind == Flow::Route::Kind::Message && f.message(q->target), "a route to a message");
    const auto d = f.route("opts_menu", "done");
    check(d && d->move == Navigator::Move::SwitchAfterExit, "goto_after_exit");
    const Flow::Entry* w = f.window("Disclaimer");
    check(w && w->get("kind") == "Timed" && near(w->number("time", 0), 3.0f) && w->get("next") == "legals",
          "a window's settings");
    check(w && w->list("hide") == std::vector<std::string>{"A", "B"} && w->list("next").size() == 1 &&
              w->list("nothing").empty(),
          "a window's lists");
    check(f.window("menu") && f.window("menu")->get("kind") == "Menu", "routes alone keep a window's settings");
    const Flow::Entry* m = f.message("quit_to_windows");
    check(m && m->list("lines") == std::vector<std::string>{"1608", "86"} && f.route("quit_to_windows", "yes") &&
              f.route("quit_to_windows", "yes")->kind == Flow::Route::Kind::Quit,
          "a message's lines and actions");
    check(!f.route("menu", "nothing"), "an unlisted action has no route");
    f.add("[message.soon]\nchoices = \"ok\"\ntext = \"Not # here yet\"  # a comment\n", "quotes");
    check(f.message("soon") && f.message("soon")->get("text") == "Not # here yet", "a quoted value, # inside it");
    bool threw = false;
    try {
        f.add("[window.menu]\non.instant = \"flyaway somewhere\"\n", "bad");
    } catch (const core::ParseError&) {
        threw = true;
    }
    check(threw, "an unknown move is an error");
    threw = false;
    try {
        f.add("[window.menu]\non.instant = \"goto\"\n", "bad");
    } catch (const core::ParseError&) {
        threw = true;
    }
    check(threw, "a move without its target is an error");

    // Settings per target: the target's own, else its family's, else all's.
    f.add("[message.leave]\nlines = [1608, 86]\ntarget.linux.lines = [86]\ntarget.vita.erase = [\"quit\"]\n",
          "targets");
    const Flow::Entry* leave = f.message("leave");
    check(leave && leave->list("lines", "windows-x64") == std::vector<std::string>{"1608", "86"} &&
              leave->list("lines", "linux-arm64") == std::vector<std::string>{"86"} &&
              leave->list("erase", "vita") == std::vector<std::string>{"quit"} && leave->list("erase", "ps5").empty(),
          "settings per target, then per family, then for all");

    // Locked: the MODS screen, as the port has it, whatever a mod says.
    Flow locked;
    locked.add(
        "[window.menu]\nkind = \"Menu\"\nmenu = \"MENU\"\non.mods = \"goto mods_bg\"\non.extras = \"goto extras\"\n"
        "[window.mods]\nkind = \"Mods\"\non.done = \"goto menu\"\n",
        "port");
    locked.lock("window", "mods");
    locked.lock("window", "menu", "mods");
    locked.lock("window", "menu", {}, "kind");
    locked.add(
        "[window.menu]\nkind = \"Timed\"\nfollow = \"X\"\non.mods = \"quit\"\non.extras = \"goto mine\"\n"
        "[window.mods]\nkind = \"Menu\"\non.done = \"quit\"\n",
        "a mod", true);
    check(locked.route("menu", "mods")->target == "mods_bg" && locked.route("menu", "extras")->target == "mine",
          "locked: a mod's route to MODS ignored, its others taken");
    check(locked.window("mods")->get("kind") == "Mods" && locked.route("mods", "done")->target == "menu",
          "locked: a mod's MODS window ignored");
    check(locked.window("menu")->get("kind") == "Menu" && locked.window("menu")->get("follow") == "X",
          "locked: the menu's kind kept, its other settings the mod's");
}

void testWindowTransitions() {
    const assets::UiWindow w = assets::parseUiWindow(
        ";; Jet UI Window File\n"
        "NextStringID 1\n"
        "[BeginUI]\n"
        "\tBeginBox FRAME_BG 0.0 0.0 1.0 1.0\n"
        "\t\t Colour 255 0 0 0\n"
        "\tEndBox\n"
        "\tBeginBox BAR 0.0 0.2 1.0 0.1\n"
        "\t\t Transition SLIDE_LR 0.50 0.00\n"
        "\tEndBox\n"
        "\tBeginBox LINE 0.1 0.2 0.01 0.7\n"
        "\t\t Transition GROW_UP 0.50 0.20\n"
        "\tEndBox\n"
        "[EndUI]\n",
        "test.ui");
    WindowTransitions t(w);
    check(t.size() == 3, "one transition per element");
    check(near(t.look(0).alpha, 1.0f) && near(t.look(0).dx, 0.0f), "an element without a transition just shows");
    check(near(t.look(1).dx, -1.0f), "the bar starts off screen to the left");
    check(!t.look(2).hidden && near(t.look(2).dx, 0.0f), "the GROW_UP line is whole at once");
    check(t.running(), "running while they play");
    t.advance(0.25f);
    check(near(t.look(1).dx, -0.5f), "the bar half way in");
    t.finish();
    check(!t.running() && near(t.look(1).dx, 0.0f), "input completes them");
    t.startExit();
    check(!t.exitDone(), "going out");
    t.advance(0.5f);
    check(t.exitDone() && t.look(1).hidden && !t.look(0).hidden, "gone, the element without a transition stays");
    t.restart();
    check(near(t.look(1).dx, -1.0f), "reopening plays them again");
}

void testWindowMenus() {
    const assets::UiWindow w = assets::parseUiWindow(
        ";; Jet UI Window File\n"
        "[BeginUI]\n"
        "\tBeginMenu BACKMENU 0.1 0.2 0.7 0.6\n"
        "\t\t MenuType VERTICAL\n"
        "\t\t AddTexturedItem \"\" ui_pan5_ora -1 0.00 none -1 ADDITIVE\n"
        "\t\t AddTexturedItem \"\" ui_pan5_ora -1 0.00 none -1 ADDITIVE\n"
        "\tEndMenu\n"
        "\tBeginMenu MENU 0.1 0.2 0.7 0.6\n"
        "\t\t AddItem 0 0.00 CMSHub -1\n"
        "\t\t AddItem 1 0.00 instant 3\n"
        "\t\t SelectItem 1\n"
        "\tEndMenu\n"
        "\tBeginMenu ROW 0.1 0.9 0.7 0.1\n"
        "\t\t MenuType HORIZONTAL\n"
        "\t\t AddItem 6 0.00 RESTART -1\n"
        "\tEndMenu\n"
        "[EndUI]\n",
        "menus.ui");
    WindowMenus m(w);
    check(m.ids().size() == 3 && m.find("menu") && m.find("BackMenu"), "a menu per Menu element");
    const Menu* menu = m.find("MENU");
    check(menu->items().size() == 2 && menu->items()[1].action == "instant" && menu->items()[1].help == 3,
          "AddItem: caption, value, action, help");
    check(m.find("BACKMENU")->items()[0].action == "none", "AddTexturedItem: after its two textures");
    check(menu->selected() == 1, "SelectItem is the first selection");
    check(!m.find("ROW")->vertical() && m.find("MENU")->vertical(), "MenuType");
    Navigator n;
    m.find("MENU")->select(0);
    m.closing(n, "menu");
    WindowMenus again(w);
    again.opened(n, "menu");
    check(again.find("MENU")->selected() == 0 && again.slidingIn(), "the selection comes back; rows slide in");
    const Menu::Step s = again.step(UiCode::Down, kStep);
    check(s.moved && again.find("MENU")->selected() == 1 && again.find("BACKMENU")->selected() == 1,
          "every menu of the window takes the input");
}

void testConfigFlow() {
    // The port's own flow file parses, and the main menu's entries all lead somewhere.
    std::ifstream in(std::string(ENGSTROM_CONFIG_DIR) + "/frontend.toml");
    std::stringstream text;
    text << in.rdbuf();
    Flow f;
    bool ok = !text.str().empty();
    try {
        f.add(text.str(), "config/frontend.toml");
    } catch (const core::ParseError& e) {
        std::printf("%s\n", e.what());
        ok = false;
    }
    check(ok, "config/frontend.toml parses");
    bool all = true;
    for (const char* action : {"CMSHub", "instant", "custom", "multi", "online", "options", "extras", "quit", "back"}) {
        const auto r = f.route("menu", action);
        all = all && r && (r->kind != Flow::Route::Kind::Message || f.message(r->target));
    }
    check(all, "every main menu entry has a route, and its messages exist");
}

void testSounds() {
    std::vector<std::string> played;
    UiSounds s([&](const std::string& n) { played.push_back(n); });
    s.play("SWOOSH");
    s.step(0.02f);
    s.play("swoosh");
    s.play("SELECT");
    s.step(0.04f);
    s.play("SWOOSH");
    check(played == std::vector<std::string>({"SWOOSH", "SELECT", "SWOOSH"}),
          "a sound plays at most once in 0.05 s; others are not held back");
}

} // namespace

void testButtonFocus() {
    const assets::UiWindow w = assets::parseUiWindow(
        ";; Jet UI Window File\n"
        "[BeginUI]\n"
        "\tBeginButton A_BUT 0.1 0.1 0.2 0.05\n"
        "\t\t DownButton B_BUT\n"
        "\t\t UpButton C_BUT\n"
        "\tEndButton\n"
        "\tBeginButton B_BUT 0.1 0.2 0.2 0.05\n"
        "\t\t UpButton A_BUT\n"
        "\t\t DownButton C_BUT\n"
        "\tEndButton\n"
        "\tBeginButton C_BUT 0.1 0.3 0.2 0.05\n"
        "\t\t Highlight\n"
        "\t\t UpButton B_BUT\n"
        "\t\t DownButton A_BUT\n"
        "\tEndButton\n"
        "[EndUI]\n",
        "buttons");
    frontend::ButtonFocus f(w);
    check(f.focused() == "C_BUT" && f.buttons().size() == 3, "buttons: the file's highlighted one has the focus");
    check(f.step(UiCode::Down) && f.focused("a_but"),
          "buttons: down to the neighbour named, wrapping as the file does");
    check(!f.step(UiCode::Left) && f.focused("A_BUT"), "buttons: no neighbour that way, no move");
    f.setHidden("B_BUT", true);
    check(!f.step(UiCode::Down) && f.focused("A_BUT"), "buttons: a hidden neighbour is not moved to (nor skipped)");
    f.setNeighbour("A_BUT", UiCode::Down, "C_BUT");
    check(f.step(UiCode::Down) && f.focused("C_BUT"), "buttons: rewired by the window's code");
    f.focus("b_but");
    check(f.focused("B_BUT") && !f.step(UiCode::Select), "buttons: focus set by code; SELECT does not move it");
    f.setHidden("B_BUT", false);
    f.request("a_but");
    check(f.focused("B_BUT") && f.requested(), "buttons: a pointer's request waits for the next step");
    check(f.step(UiCode::Down) && f.focused("A_BUT") && !f.requested(),
          "buttons: the step takes the request (and says it moved), not its direction");
    f.request("A_BUT");
    check(!f.step(UiCode::Right) && f.focused("A_BUT"),
          "buttons: a request for the focused one: no move, no direction");
}

void testPointerTarget() {
    const auto none = [](const std::string&) { return std::string(); };
    const auto prompt = [](const std::string& t) { return t == "ui_back" ? std::string("BACK") : std::string(); };
    // An options page: two buttons, each with a value line (< value >)
    // under its name, then a slider (- bars +), and a menu of two rows.
    std::vector<PointerItem> items;
    const auto add = [&](PointerItem i) { items.push_back(i); };
    PointerItem b;
    b.button = true;
    b.element = "GEARS_BUT", b.x = 100, b.y = 100, b.w = 200, b.h = 20;
    add(b);
    b.element = "MAP_BUT", b.y = 160;
    add(b);
    b.element = "VOL_BUT", b.y = 220;
    add(b);
    PointerItem a;
    a.texture = "ui_arrows", a.w = 10, a.h = 12;
    a.element = "L1", a.x = 100, a.y = 126;
    add(a);
    a.element = "R1", a.x = 280;
    add(a);
    a.element = "R2", a.y = 186;  // (the right one first)
    add(a);
    a.element = "L2", a.x = 100;
    add(a);
    PointerItem m;
    m.w = 12, m.h = 12, m.y = 246;
    m.texture = "ui_opts_minus", m.element = "MINUS", m.x = 100;
    add(m);
    m.texture = "ui_opts_plus", m.element = "PLUS", m.x = 280;
    add(m);
    PointerItem r;
    r.menu = "MENU", r.element = "MENU", r.h = 20;
    r.row = 0, r.x = 400, r.y = 400, r.w = 60;
    add(r);
    r.row = 1, r.y = 420, r.w = 160;
    add(r);
    PointerItem p;
    p.texture = "ui_back", p.element = "BACKP", p.x = 600, p.y = 300, p.w = 20, p.h = 20;
    add(p);
    b.element = "DONE_BUT", b.y = 262, b.w = 60;  // (just under the slider's minus)
    add(b);

    PointerTarget t = pointerTarget(items, 285, 132, 30, none);
    check(t.arrow == 1 && t.button == "GEARS_BUT" && t.valueRow, "pointer: a right arrow steps its button's value on");
    t = pointerTarget(items, 160, 132, 30, none);
    check(t.arrow == -1 && t.button == "GEARS_BUT", "pointer: the value's left half steps back");
    t = pointerTarget(items, 230, 192, 30, none);
    check(t.arrow == 1 && t.button == "MAP_BUT", "pointer: the right half on (a pair found either way round)");
    t = pointerTarget(items, 105, 252, 30, none);
    check(t.arrow == -1 && t.slider && t.button == "VOL_BUT", "pointer: a slider's minus");
    t = pointerTarget(items, 105, 264, 30, none);
    check(t.arrow == 0 && t.button == "DONE_BUT" && !t.valueRow, "pointer: a button's own box beats a minus's padding");
    t = pointerTarget(items, 105, 248, 30, none);
    check(t.arrow == -1 && t.slider, "pointer: ... the minus itself still answers");
    t = pointerTarget(items, 150, 105, 30, none);
    check(t.arrow == 0 && t.button == "GEARS_BUT" && t.valueRow, "pointer: a button's name: the button (a value row)");
    t = pointerTarget(items, 540, 405, 30, none);
    check(t.menu == "MENU" && t.row == 0, "pointer: a short row answers across its menu's widest row");
    t = pointerTarget(items, 420, 419, 30, none);
    check(t.menu == "MENU" && t.row == 0, "pointer: between two rows, the nearer one (row 0 ends at 420)");
    t = pointerTarget(items, 420, 443, 30, none);
    check(t.row == 1, "pointer: below the last row, half a finger");
    t = pointerTarget(items, 420, 460, 30, none);
    check(t.row < 0, "pointer: ... no further");
    t = pointerTarget(items, 420, 412, 30, none);
    check(t.row == 0, "pointer: touching rows do not grow over each other (row 1 is looked at first)");
    t = pointerTarget(items, 600, 405, 30, none);
    check(t.row < 0 && t.button.empty(), "pointer: beyond the widest row, nothing");
    t = pointerTarget(items, 640, 310, 30, prompt);
    check(t.action == "BACK", "pointer: a prompt's caption beside it");
    PointerItem ud;
    ud.texture = "ui_arrow_mini", ud.element = "UPDOWN", ud.x = 600, ud.y = 500, ud.w = 32, ud.h = 24;
    items.push_back(ud);
    t = pointerTarget(items, 610, 505, 30, none);
    check(t.action == "UP", "pointer: an up/down pair's top half: UP");
    t = pointerTarget(items, 610, 520, 30, none);
    check(t.action == "DOWN", "pointer: ... its bottom half: DOWN");
    t = pointerTarget(items, 680, 520, 30, none);
    check(t.action == "UP", "pointer: ... its caption: UP");
    check(frontend::keysFor("DOWN").down && frontend::keysFor("LEFT").left, "keys for a direction's action");
    items.pop_back();
    PointerItem bar;  // VOL_BUT's bar, between its minus and plus
    bar.bar = "meter", bar.element = "VOL", bar.x = 120, bar.y = 248, bar.w = 150, bar.h = 8;
    items.push_back(bar);
    t = pointerTarget(items, 195, 250, 30, none);
    check(t.bar == "VOL" && t.button == "VOL_BUT" && std::fabs(barValue(t, 195) - 0.5f) < 1e-4f,
          "pointer: a bar's middle: half, its button taken");
    check(barValue(t, 100) == 0.0f && barValue(t, 400) == 1.0f, "pointer: a bar's value stops at its ends");
    t = pointerTarget(items, 195, 240, 30, none);
    check(t.bar == "VOL", "pointer: a thin bar answers a finger high");
    t = pointerTarget(items, 150, 264, 30, none);
    check(t.bar.empty() && t.button == "DONE_BUT", "pointer: ... not over a button's own box");
    t = pointerTarget(items, 105, 252, 30, none);
    check(t.bar.empty() && t.arrow == -1, "pointer: the minus beside it still steps");
    items.pop_back();
    PointerItem near;  // two buttons a finger's padding apart (the controls page's cells)
    near.button = true, near.element = "CELL_A", near.x = 700, near.y = 100, near.w = 80, near.h = 16;
    items.push_back(near);
    near.element = "CELL_B", near.y = 120;
    items.push_back(near);
    t = pointerTarget(items, 720, 110, 30, none);
    check(t.button == "CELL_A",
          "pointer: close buttons: the one touched on its own box (B drawn later, padded over it)");
    t = pointerTarget(items, 720, 117, 30, none);
    check(t.button == "CELL_A", "pointer: ... between them, the nearer");
    t = pointerTarget(items, 720, 140, 30, none);
    check(t.button == "CELL_B", "pointer: ... below the last, its padding");
    items.pop_back(), items.pop_back();
    PointerItem chart;
    chart.bar = "colourchart", chart.element = "CHART", chart.x = 800, chart.y = 300, chart.w = 98, chart.h = 46;
    items.push_back(chart);
    t = pointerTarget(items, 849, 323, 30, none);
    check(t.bar == "CHART" && t.barTop == 300 && t.barBottom == 346 && std::fabs(barValue(t, 849) - 0.5f) < 1e-4f,
          "pointer: a colour chart: its box, across and down");
    t = pointerTarget(items, 849, 350, 30, none);
    check(t.bar.empty(), "pointer: ... its own box only (no finger's padding)");
    items.pop_back();
    items[3].visible = false;
    t = pointerTarget(items, 160, 132, 30, none);
    check(t.arrow == 0, "pointer: a hidden arrow makes no pair (the value line no longer answers)");
    t = pointerTarget(items, 285, 132, 30, none);
    check(t.arrow == 1 && t.button == "GEARS_BUT", "pointer: ... its partner answers alone");
}

void testColourChart() {
    using frontend::ColourChart;
    check(ColourChart::cell(0, 0) == 0xffffffffu && ColourChart::cell(0, 11) == 0xffff0000u &&
              ColourChart::cell(0, 22) == 0xff000000u,
          "colour chart: white at the top, the hue in the middle, black at the bottom");
    check(ColourChart::cell(3, 11) == 0xffff6d00u, "colour chart: red to yellow, k = 3 gives 109 green");
    check(ColourChart::cell(45, 11) == 0xff808080u && ColourChart::cell(45, 0) == 0xffffffffu,
          "colour chart: the grey block");
    ColourChart p;
    p.pointAt(0.0f, 0.0f);
    check(p.column() == 0 && p.row() == 0, "colour chart: a finger at its corner: the first cell");
    p.pointAt(0.5f, 0.999f);
    check(p.column() == 24 && p.row() == 22, "colour chart: a finger's place: its cell (49 across, 23 down)");
    p.pointAt(1.0f, 1.0f);
    check(p.column() == 48 && p.row() == 22, "colour chart: the far edge: the last cell");
    ColourChart c;
    c.find(0xffbf0000u);  // the chart's own red (255 x 0.75)
    // Row 10's (255, 2, 2) is within 7 of red and comes first, row by row.
    check(c.column() == 0 && c.row() == 10, "colour chart: the first cell near the colour");
    frontend::UiKeys held;
    held.right = true;
    for (int i = 0; i < 10; ++i) c.step(held, 0.01f);
    check(c.column() >= 3 && c.column() <= 4, "colour chart: a held direction moves a cell every 0.03 s");
}

int main() {
    testColourChart();
    testButtonFocus();
    testPointerTarget();
    testInput();
    testTransitions();
    testMenu();
    testNavigator();
    testFlow();
    testUiPatch();
    testHudSize();
    testSounds();
    testWindowTransitions();
    testWindowMenus();
    testConfigFlow();
    std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
