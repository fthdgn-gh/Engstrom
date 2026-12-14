#include "extras_screens.h"

#include "assets/frontend/high_scores.h"
#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/hud/race_hud.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <optional>

namespace engstrom {

namespace {

// english.txt lines (docs/formats/front-end.md, "Extras").
constexpr size_t kDistricts = 576, kDistrictCount = 9, kCars = 211;
// The route captions of a district's twelve routes, in the route table's
// order: Route 1..4, Route 1..4 (R), Showoff, Sprint, Point-to-point and
// its reverse.
constexpr size_t kRouteCaptions[12] = {586, 587, 588, 589, 590, 591, 592, 593, 599, 600, 601, 1972};
constexpr int kRoutesPerDistrict = 12;
// The credits' pages: english.txt lines first..last.
constexpr size_t kPages[4][2] = {{780, 873}, {874, 1099}, {1100, 1310}, {1311, 1484}};

} // namespace

ExtrasScreens::ExtrasScreens(const std::vector<std::string>& strings, std::function<std::string()> recordsPath)
    : strings_(strings), recordsPath_(std::move(recordsPath)) {}

std::string ExtrasScreens::line(size_t n) const {
    return n < strings_.size() ? strings_[n] : std::string();
}

// --- HI-SCORES -------------------------------------------------------------------

void ExtrasScreens::openHiScores(play::FrontEndWindow& w) {
    // The districts at the bottom, from the first each time it opens.
    std::vector<std::string> captions;
    std::vector<frontend::MenuItem> items;
    for (size_t d = 0; d < kDistrictCount; ++d) {
        captions.push_back(line(kDistricts + d));
        frontend::MenuItem item;
        item.caption = captions.back();
        item.value = float(d);
        item.action = "district";
        items.push_back(item);
    }
    w.screen().setMenuItems("M_TRACK", captions);
    if (frontend::Menu* m = w.menus().find("M_TRACK")) {
        m->setItems(items);
        m->select(0);
    }
    district_ = -1;
    showDistrict(w);
}

void ExtrasScreens::showDistrict(play::FrontEndWindow& w) {
    const frontend::Menu* track = w.menus().find("M_TRACK");
    const int d = track ? std::max(track->selected(), 0) : 0;
    if (d == district_) return;
    district_ = d;
    // The district's twelve routes in the route table's order, recorded or
    // not: the route, the holder, the time (or Show Off's score), the car.
    std::vector<assets::LapRecord> records;
    const std::string path = recordsPath_ ? recordsPath_() : std::string();
    if (!path.empty()) {
        if (auto data = core::GameFiles::readFile(path)) {
            try {
                records = assets::parseHighScores(*data);
            } catch (const std::exception& e) {
                core::logWarning(std::string("hi-scores: ") + e.what());
            }
        }
    }
    std::vector<int> cars;  // the entries' car ids
    if (auto data = path.empty() ? std::nullopt : core::GameFiles::readFile(path)) {
        for (size_t i = 0; 8 + 40 * i + 40 <= data->size(); ++i) {
            int32_t id = 0;
            std::memcpy(&id, data->data() + 8 + 40 * i + 0x24, 4);
            cars.push_back(id);
        }
    }
    std::vector<std::string> columns[4];
    for (int k = 0; k < kRoutesPerDistrict; ++k) {
        const size_t slot = size_t(d * kRoutesPerDistrict + k + 1);
        const bool showOff = k == 8;
        const assets::LapRecord r = slot < records.size() ? records[slot] : assets::LapRecord{};
        columns[0].push_back(line(kRouteCaptions[k]));
        columns[1].push_back(slot < records.size() ? r.holder : "-");
        std::string value;
        if (showOff) {
            value = core::withThousands(slot < records.size() ? int(std::trunc(r.time)) : 0);
        } else {
            value = r.time >= 300.0f || r.time <= 0.0f ? "--:--:--" : game::formatRaceTime(r.time);
        }
        columns[2].push_back(value);
        const int car = slot < cars.size() ? cars[slot] : 0;
        columns[3].push_back(car > 0 ? line(kCars + size_t(car)) : "-");
    }
    const char* ids[4] = {"M_COL1", "M_COL2", "M_COL3", "M_COL4"};
    for (int c = 0; c < 4; ++c) {
        frontend::Menu* m = w.menus().find(ids[c]);
        const int keep = m ? m->selected() : 0;
        std::vector<frontend::MenuItem> items;
        for (const std::string& caption : columns[c]) {
            frontend::MenuItem item;
            item.caption = caption;
            item.action = "row";
            items.push_back(item);
        }
        w.screen().setMenuItems(ids[c], columns[c]);
        if (c == 1) w.screen().setMenuFit(ids[c], true);  // the holders' names cut to the column
        if (m) {
            m->setItems(items);
            m->select(std::max(keep, 0));  // the row kept as the district changes
        }
    }
}

ExtrasScreens::Choice ExtrasScreens::stepHiScores(play::FrontEndWindow& w, frontend::UiCode code) {
    showDistrict(w);
    return code == frontend::UiCode::Back ? Choice::Back : Choice::None;
}

// --- CREDITS ---------------------------------------------------------------------

void ExtrasScreens::openCredits(play::FrontEndWindow& w) {
    page_ = 0;
    w.screen().setMultiline("CREDITS", true);
    showCredits(w);
}

void ExtrasScreens::showCredits(play::FrontEndWindow& w) {
    // The page's lines, each with a line feed (an empty line only the feed);
    // the last page's lines only where the page before has one at the same
    // place (as the game's code has it).
    std::string text;
    const size_t first = kPages[page_][0], last = kPages[page_][1];
    for (size_t i = first; i <= last; ++i) {
        const bool gated = page_ == 3 && line(kPages[2][0] + (i - first)).empty();
        if (!gated) text += line(i);
        text += "\n";
    }
    w.screen().setText("CREDITS", text);
    w.screen().restartScroll("CREDITS");
}

ExtrasScreens::Choice ExtrasScreens::stepCredits(play::FrontEndWindow& w, frontend::UiCode code,
                                                 frontend::UiSounds& sounds) {
    if (code == frontend::UiCode::Back) return Choice::Back;
    if (code != frontend::UiCode::Select) return Choice::None;
    // MORE: the next page, round the end.
    sounds.play("CLICK");
    page_ = (page_ + 1) % 4;
    showCredits(w);
    return Choice::None;
}

// --- CHEATS ----------------------------------------------------------------------

std::string ExtrasScreens::cheatText(const std::string& language) const {
    auto it = cheatText_.find(language);
    if (it == cheatText_.end()) it = cheatText_.find("english");
    return it == cheatText_.end() ? std::string() : it->second;
}

void ExtrasScreens::openCheats(play::FrontEndWindow& w) {
    focus_ = std::make_unique<frontend::ButtonFocus>(w.screen().window());
    focus_->focus("L1");
    std::fill(letters_, letters_ + 4, 'A');
    showLetters(w);
}

void ExtrasScreens::showLetters(play::FrontEndWindow& w) {
    // Each letter on its button; the focused one's arrows above and below.
    for (int i = 0; i < 4; ++i) {
        const std::string n = std::to_string(i + 1);
        const bool on = focus_ && focus_->focused("L" + n);
        w.screen().setText("L" + n, std::string(1, letters_[i]));
        w.screen().setHighlighted("L" + n, on);
        w.screen().setVisible("TOPARROW" + n, on);
        w.screen().setVisible("BOTTOMARROW" + n, on);
    }
}

bool ExtrasScreens::pointCheats(play::FrontEndWindow& w, float x, float y, float reach, bool activate,
                                frontend::UiSounds& sounds) {
    if (!focus_) return false;
    for (const scene::UiScreen::Drawn& d : w.screen().drawn()) {
        if (!d.button || d.element.size() != 2 || d.element[0] != 'L' || d.element[1] < '1' || d.element[1] > '4')
            continue;
        const float wide = std::max(d.w, reach), cx = d.x + d.w * 0.5f;
        if (std::fabs(x - cx) >= wide * 0.5f || y < d.y - 2.0f * d.h || y >= d.y + 3.0f * d.h) continue;
        if (!focus_->focused(d.element)) {
            focus_->focus(d.element);
            sounds.play("SELECT");
            showLetters(w);
        }
        // (The letter itself only focused; its arrows' places step it.)
        if (activate && (y < d.y || y >= d.y + d.h)) pointed_ = y < d.y ? frontend::UiCode::Up : frontend::UiCode::Down;
        return true;
    }
    return false;
}

ExtrasScreens::Choice ExtrasScreens::stepCheats(play::FrontEndWindow& w, frontend::UiCode code,
                                                frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!focus_) return Choice::None;
    if (code == C::None) code = pointed_;
    pointed_ = C::None;
    if (code == C::Back) return Choice::Back;
    if (code == C::Left || code == C::Right) {
        if (focus_->step(code)) sounds.play("SELECT");
    }
    // UP / DOWN: the focused letter through A..Z and '.', round.
    if (code == C::Up || code == C::Down) {
        for (int i = 0; i < 4; ++i) {
            if (!focus_->focused("L" + std::to_string(i + 1))) continue;
            char& l = letters_[i];
            if (code == C::Up) {
                l = l == 'Z' ? '.' : l == '.' ? 'A' : char(l + 1);
            } else {
                l = l == 'A' ? '.' : l == '.' ? 'Z' : char(l - 1);
            }
            sounds.play("SELECT");
        }
    }
    showLetters(w);
    if (code != C::Select) return Choice::None;
    sounds.play("CLICK");
    const std::string entered(letters_, 4);
    if (auto data = core::GameFiles::readConfig("cheats.toml")) {
        try {
            const toml::table config = core::parseConfig({data->begin(), data->end()}, "cheats.toml");
            if (const toml::array* list = config["cheat"].as_array()) {
                for (const toml::node& n : *list) {
                    const toml::table* t = n.as_table();
                    if (!t || !t->get("code") || core::configText(*t->get("code")) != entered) continue;
                    cheatEffect_ = t->get("effect") ? core::configText(*t->get("effect")) : std::string();
                    cheatMessage_ = t->get("message") ? int(t->get("message")->value_or<int64_t>(0)) : 0;
                    cheatText_.clear();
                    if (const toml::table* text = t->get_as<toml::table>("text")) {
                        for (const auto& [language, value] : *text)
                            cheatText_[std::string(language.str())] = core::configText(value);
                    }
                    sounds.play("WARNING");
                    return Choice::Applied;
                }
            }
        } catch (const std::exception& e) {
            core::logWarning(std::string("cheats: ") + e.what());
        }
    }
    return Choice::Invalid;
}

} // namespace engstrom
