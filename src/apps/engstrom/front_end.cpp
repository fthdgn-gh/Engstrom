#include "front_end.h"

#include "assets/frontend/movie_info.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "video/decoder.h"

#include <cstdlib>
#include <sstream>

namespace engstrom {

namespace {

// The message box's parts by its kind of choice (docs/formats/front-end.md,
// "Message boxes"): a YES/NO question, or a note to continue from.
const char* const kYesNoHidden[] = {"MSG_CANCEL", "MSG_CONTINUE", "MSG_CONTINUE_ICON", "PROGRESS_BAR", "ANIM"};
const char* const kOkHidden[] = {"MSG_CANCEL", "MSG_MENU",        "MSG_MENU_BACK", "PROGRESS_BAR", "SEL_BUT",
                                 "SEL_TEXT",   "MSG_BOTTOMPANEL", "MSG_ANILINE3",  "ANIM"};

// The length of the movie a window shows (its Movie element), from the
// movie's header; 0 when there is none.
float movieLength(const std::string& installDir, const assets::UiWindow& window) {
    for (const assets::UiElement& e : window.elements) {
        if (core::toLower(e.type) != "movie") continue;
        const assets::UiProperty* m = e.find("Movie");
        if (!m || m->values.empty()) continue;
        core::GameFiles files(installDir);
        if (auto data = files.readLoose("movies/" + m->values[0] + ".bik")) {
            if (auto info = assets::readMovieInfo(*data)) return float(info->seconds());
        }
    }
    return 0.0f;
}

} // namespace

FrontEnd::FrontEnd(gfx::Device& device, const play::ScreenSettings& settings, frontend::Flow flow,
                   std::vector<std::string> strings, const std::string& first)
    : device_(device),
      settings_(settings),
      flow_(std::move(flow)),
      strings_(std::move(strings)),
      audio_(settings.gameDir),
      movies_(device, settings.gameDir),
      arcade_(settings.gameDir, strings_),
      sounds_([this](const std::string& name) { audio_.play(name); }) {
    navigator_.onOpen = [this](const std::string& name) { opened(name); };
    navigator_.onClose = [this](const std::string& name) { closed(name); };
    navigator_.request(frontend::Navigator::Move::SwitchTo, first);
}

play::FrontEndWindow& FrontEnd::window(const std::string& name) {
    auto& w = windows_[core::toLower(name)];
    if (!w) w = std::make_unique<play::FrontEndWindow>(device_, settings_, name);
    return *w;
}

void FrontEnd::opened(const std::string& name) {
    play::FrontEndWindow& w = window(name);
    w.opened(navigator_);
    Screen s;
    if (const frontend::Flow::Entry* e = flow_.window(name)) {
        if (core::toLower(e->get("kind")) == "movie")
            s.movieLength = movieLength(settings_.gameDir, w.screen().window());
        // A bar list that follows its text list (the main menu's BACKMENU).
        if (!e->get("follow").empty()) w.menus().follow(e->get("follow"), e->get("menu", "MENU"));
        // A movie the window's code names (`movie <element>:<name>`), and the
        // elements its code hides.
        const std::string movie = e->get("movie");
        if (const size_t colon = movie.find(':'); colon != std::string::npos) {
            w.setMovie(movie.substr(0, colon), movie.substr(colon + 1));
        }
        std::stringstream hidden(e->get("hide"));
        for (std::string id; std::getline(hidden, id, ',');) w.screen().setVisible(id, false);
        // A window shown over it (the loading screen's spinner).
        if (!e->get("overlay").empty()) navigator_.request(frontend::Navigator::Move::Overlay, e->get("overlay"));
        // The arcade lists fill themselves from the races and the progress.
        const std::string kind = core::toLower(e->get("kind"));
        if (kind == "arcadeseries") arcade_.openSeries(w);
        if (kind == "arcaderaces") arcade_.openRaces(w);
        if (kind == "arcadeloading") arcade_.openLoading(w);
        if (kind == "arcaderesults") arcade_.openResults(w);
        // The texts the window's code makes Multiline.
        std::stringstream ids(e->get("multiline"));
        for (std::string id; std::getline(ids, id, ',');) w.screen().setMultiline(id, true);
    }
    screens_[core::toLower(name)] = s;
    core::logInfo("front end: " + name + " (" + std::to_string(clock_) + " s)");
}

void FrontEnd::closed(const std::string& name) {
    window(name).closing(navigator_);
    screens_.erase(core::toLower(name));
    if (const frontend::Flow::Entry* e = flow_.window(name)) {
        if (core::toLower(e->get("music")) == "after") audio_.startMusic();
    }
}

std::string FrontEnd::text(const frontend::Flow::Entry& message) const {
    // `lines`: english.txt lines, comma separated, one under another; or a
    // `text` of the port's own.
    std::string out = message.get("text");
    std::stringstream lines(message.get("lines"));
    for (std::string n; std::getline(lines, n, ',');) {
        const int line = std::atoi(n.c_str());
        if (line < 0 || size_t(line) >= strings_.size()) continue;
        if (!out.empty()) out += "\n";
        out += strings_[size_t(line)];
    }
    return out;
}

void FrontEnd::showMessage(const std::string& name) {
    const frontend::Flow::Entry* m = flow_.message(name);
    if (!m) {
        core::logWarning("front end: no message " + name);
        return;
    }
    const bool yesNo = core::toLower(m->get("choices", "ok")) == "yesno";
    messageWindow_ = std::make_unique<play::FrontEndWindow>(device_, settings_, "msgbox");
    scene::UiScreen& box = messageWindow_->screen();
    const auto hide = [&](const char* const* first, const char* const* last) {
        for (const char* const* id = first; id != last; ++id) box.setVisible(*id, false);
    };
    if (yesNo) {
        hide(std::begin(kYesNoHidden), std::end(kYesNoHidden));
    } else {
        hide(std::begin(kOkHidden), std::end(kOkHidden));
    }
    // The whole text in MSG_DATA, Multiline; the title empty; the brackets
    // (MSG_MENU_BACK's items) on the selected answer.
    box.setText("MSG_DATA", text(*m));
    box.setMultiline("MSG_DATA", true);
    box.setText("TITLE", "");
    messageWindow_->menus().follow("MSG_MENU_BACK", "MSG_MENU");
    messageWindow_->opened(navigator_);
    // A question starts on NO.
    frontend::Menu* menu = messageWindow_->menus().find("MSG_MENU");
    frontend::Menu* back = messageWindow_->menus().find("MSG_MENU_BACK");
    if (menu) menu->select(menu->find("no"));
    if (menu && back) back->follow(menu->selected());
    messageName_ = name;
    navigator_.showMessage(
        {text(*m), yesNo ? frontend::Navigator::Message::Choices::YesNo : frontend::Navigator::Message::Choices::Ok,
         true, name});
}

void FrontEnd::stepMessage(frontend::UiCode code, float seconds) {
    // The box takes input once its transitions are over; back does nothing.
    if (messageWindow_->transitions().running()) code = frontend::UiCode::None;
    const frontend::Menu::Step moved = messageWindow_->step(code, seconds);
    if (moved.moved) sounds_.play("SELECT");
    if (code != frontend::UiCode::Select) return;
    sounds_.play("CLICK");
    std::string answer = "ok";
    if (navigator_.message()->choices == frontend::Navigator::Message::Choices::YesNo) {
        const frontend::Menu* menu = messageWindow_->menus().find("MSG_MENU");
        const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
        answer = item && core::toLower(item->action) == "yes" ? "yes" : "no";
    }
    const std::string name = messageName_;
    navigator_.closeMessage();
    messageWindow_.reset();
    messageName_.clear();
    if (auto route = flow_.route(name, answer)) follow(*route);
}

void FrontEnd::follow(const frontend::Flow::Route& route) {
    switch (route.kind) {
        case frontend::Flow::Route::Kind::Move:
            navigator_.request(route.move, route.target);
            break;
        case frontend::Flow::Route::Kind::Message:
            showMessage(route.target);
            break;
        case frontend::Flow::Route::Kind::Quit:
            quit_ = true;
            break;
    }
}

void FrontEnd::step(frontend::UiCode code, bool anyPressed, bool anyHeld, float seconds) {
    clock_ += seconds;
    sounds_.step(seconds);
    const std::string top = navigator_.top();
    navigator_.step([&] { return top.empty() || window(top).transitions().exitDone(); });
    if (navigator_.frozen()) return;
    if (navigator_.message()) {
        stepMessage(code, seconds);
        if (navigator_.message() && navigator_.message()->modal) return;
        code = frontend::UiCode::None;  // the box took it
    }
    const std::string name = navigator_.top();
    if (name.empty()) return;
    play::FrontEndWindow& w = window(name);
    const frontend::Menu::Step m = w.step(code, seconds);
    if (m.moved) sounds_.play("SELECT");
    for (int i = 0; i < m.swooshes; ++i) sounds_.play("SWOOSH");
    stepScreen(name, code, anyPressed, anyHeld, seconds);
}

void FrontEnd::stepScreen(const std::string& name, frontend::UiCode code, bool anyPressed, bool anyHeld,
                          float seconds) {
    const frontend::Flow::Entry* e = flow_.window(name);
    if (!e) return;
    Screen& s = screens_[core::toLower(name)];
    s.time += seconds;
    const std::string kind = core::toLower(e->get("kind"));
    const std::string next = e->get("next");
    const auto go = [&](const std::string& to) {
        if (!to.empty()) navigator_.request(frontend::Navigator::Move::SwitchTo, to);
    };
    if (kind == "pass") {
        go(next);
    } else if (kind == "timed") {
        if (s.time >= e->number("time", 0.0f)) go(next);
    } else if (kind == "movie") {
        // Its end, or a key: any key held ("key"), or a fresh press
        // ("fresh"), after `skip_delay` seconds.
        const std::string skip = core::toLower(e->get("skip"));
        if (s.skipAt < 0.0f && ((skip == "key" && anyHeld) || (skip == "fresh" && anyPressed))) s.skipAt = s.time;
        const bool skipped = s.skipAt >= 0.0f && s.time - s.skipAt >= e->number("skip_delay", 0.0f);
        // Its end: the movie played to its end, or (no movie support) its length.
        // (Its own movie: the one before it may still be on the player.)
        const std::string own = window(name).movie();
        const bool playing = !own.empty() && core::toLower(movies_.name()) == core::toLower(own);
        const bool ended = playing ? movies_.finished() : !video::available() && s.time >= s.movieLength;
        if (skipped || ended) go(next);
    } else if (kind == "pressstart") {
        if (anyPressed) {
            sounds_.play("CLICK");
            go(next);
        }
    } else if (kind == "arcadeseries" || kind == "arcaderaces") {
        play::FrontEndWindow& w = window(name);
        const ArcadeScreens::Choice c =
            kind == "arcadeseries" ? arcade_.stepSeries(w, code) : arcade_.stepRaces(w, code);
        if (c == ArcadeScreens::Choice::Locked) sounds_.play("NO");
        if (c != ArcadeScreens::Choice::Back && c != ArcadeScreens::Choice::Enter) return;
        sounds_.play("CLICK");
        if (auto route = flow_.route(name, c == ArcadeScreens::Choice::Back ? "back" : "select")) follow(*route);
    } else if (kind == "arcadeloading") {
        // Once it has been on screen the app loads the race.
        if (s.time > 0.1f) raceWanted_ = true;
    } else if (kind == "arcaderesults") {
        if (code != frontend::UiCode::Select && code != frontend::UiCode::Back) return;
        sounds_.play("CLICK");
        // A series just completed goes back to the series list.
        if (auto route = flow_.route(name, arcade_.news().seriesComplete ? "complete" : "ok")) follow(*route);
    } else if (kind == "menu") {
        if (code != frontend::UiCode::Select && code != frontend::UiCode::Back) return;
        std::string action = "back";
        if (code == frontend::UiCode::Select) {
            const frontend::Menu* menu = window(name).menus().find(e->get("menu", "MENU"));
            const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
            if (!item) return;
            action = item->action;
        }
        sounds_.play("CLICK");
        if (auto route = flow_.route(name, action)) follow(*route);
    }
}

void FrontEnd::raceEnded(const std::vector<game::ArcadeProgress::Result>& results) {
    raceWanted_ = false;
    const game::ArcadeProgress::News news = arcade_.finishRace(results);
    const std::string top = navigator_.top();
    if (auto route = flow_.route(top, news.any() ? "news" : "done")) follow(*route);
}

void FrontEnd::draw(gfx::Device& device, float width, float height, float seconds, float frameSeconds) {
    movies_.advance(frameSeconds);
    const bool boxOpen = messageWindow_ != nullptr;
    for (const std::string& name : navigator_.stack()) {
        play::FrontEndWindow& w = window(name);
        w.screen().setFramesOnly(boxOpen);
        w.draw(device, movies_, width, height, seconds, frameSeconds);
    }
    if (!navigator_.overlay().empty()) {
        window(navigator_.overlay()).draw(device, movies_, width, height, seconds, frameSeconds);
    }
    if (messageWindow_) messageWindow_->draw(device, movies_, width, height, seconds, frameSeconds);
}

} // namespace engstrom
