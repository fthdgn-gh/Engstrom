#include "career_info_screens.h"

#include "career_text.h"
#include "core/text.h"
#include "game/career/career_cars.h"
#include "game/hud/accessibility.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace engstrom {

namespace {

using game::career::kCrews;

// A district by its crew's respect, 0..255: the game's red to green, or a
// mod's colours by way of its caution's (two far apart meet in a grey).
uint32_t respectTint(int respect) {
    constexpr uint32_t kGlow = 0x33000000u;
    const game::Accessibility& a = game::accessibility();
    if (!a.colours[0] && !a.colours[1] && !a.colours[2]) {
        return kGlow | uint32_t(255 - respect) << 16 | uint32_t(respect) << 8;
    }
    const uint32_t bad = a.argb(game::Signal::Bad, 0xff0000), caution = a.argb(game::Signal::Caution, 0x808000),
                   good = a.argb(game::Signal::Good, 0x00ff00);
    const float t = float(respect) / 127.5f;
    const uint32_t from = t < 1.0f ? bad : caution, to = t < 1.0f ? caution : good;
    const float share = t < 1.0f ? t : t - 1.0f;
    uint32_t c = kGlow;
    for (int shift : {16, 8, 0}) {
        const float x = float(from >> shift & 0xff), y = float(to >> shift & 0xff);
        c |= uint32_t(std::lround(x + (y - x) * share)) << shift;
    }
    return c;
}

void showAll(scene::UiScreen& s, std::initializer_list<const char*> ids, bool on) {
    for (const char* id : ids) s.setVisible(id, on);
}

std::string number(int n) {
    return std::to_string(n);
}

// docs/formats/career.md, "The respect graph": the series' colours (cash,
// then the crews), the rights lines' blue.
constexpr uint32_t kSeriesColours[kCrews] = {0xffffffff, 0xffff3737, 0xff37ff37, 0xff9b9bff, 0xffffff37,
                                             0xffff37ff, 0xff37ffff, 0xffff9b9b, 0xff9bffff};
constexpr uint32_t kRightsBlue = 0xff00b4ff;

void argb(uint32_t c, float out[4]) {
    out[0] = float((c >> 16) & 0xff) / 255.0f;
    out[1] = float((c >> 8) & 0xff) / 255.0f;
    out[2] = float(c & 0xff) / 255.0f;
    out[3] = float(c >> 24) / 255.0f;
}

// Each crew's phone contact (the contact list: type 0, value the crew).
bool isContact(const game::career::Phone& p, int crew) {
    constexpr size_t kSize = 0x48;
    for (int n = 0; n < p.contactCount && size_t(n + 1) * kSize <= p.contactsRaw.size(); ++n) {
        int32_t type = 0, value = 0;
        std::memcpy(&type, p.contactsRaw.data() + size_t(n) * kSize, 4);
        std::memcpy(&value, p.contactsRaw.data() + size_t(n) * kSize + 0x44, 4);
        if (type == 0 && value == crew) return true;
    }
    return false;
}

} // namespace

CareerInfoScreens::~CareerInfoScreens() = default;

std::string CareerInfoScreens::line(int n) const {
    return n >= 0 && size_t(n) < strings_.size() ? strings_[size_t(n)] : std::string();
}

// --- The crew ----------------------------------------------------------------------------

void CareerInfoScreens::openCrew(play::FrontEndWindow& w) {
    if (!career_) return;
    scene::UiScreen& s = w.screen();
    const game::career::PlayerState& p = career_->state().player;
    if (!crewFocus_) crewFocus_ = std::make_unique<frontend::ButtonFocus>(s.window());
    crewFocus_->focus("1");  // every visit starts on the player
    lastFocus_ = "1";
    s.setText("CASH", careerMoney(p.money));
    // The four slots: "-" and no picture, then the crew in slot order (the
    // player first) with their pictures.
    for (int k = 1; k <= 4; ++k) {
        s.setText(number(k), "-");
        s.setVisible("CREWPIC" + number(k), false);
    }
    const auto& mates = career_->data().mates;
    for (int k = 1; k <= std::min(p.mateCount, 4); ++k) {
        const int m = p.mates[size_t(k - 1)];
        if (m < 0 || m >= game::career::kMates) continue;
        s.setText(number(k), mates[size_t(m)].shortName);
        s.setVisible("CREWPIC" + number(k), true);
        char tex[32];
        std::snprintf(tex, sizeof tex, "ui_crewmember_%02d", m);
        s.setTexture("CREWPIC" + number(k), tex);
    }
    // With no hired mate the hints cover the stats.
    showAll(s, {"MSG_BOX", "MSG_TEXT1", "MSG_TEXT2", "MSG_TEXT3"}, p.mateCount <= 1);
    for (const char* id : {"MSG_TEXT1", "MSG_TEXT2", "MSG_TEXT3"}) s.setMultiline(id, true);
    showMate(w);
}

void CareerInfoScreens::showMate(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const game::career::CareerState& st = career_->state();
    for (const std::string& id : crewFocus_->buttons()) s.setHighlighted(id, crewFocus_->focused(id));
    const int n = std::atoi(crewFocus_->focused().c_str());
    for (int k = 1; k <= 4; ++k) s.setVisible("SELECTION" + number(k), k == n);
    showAll(s, {"SKILL1METER", "SKILL2METER", "SKILL3METER", "SKILL4METER", "SKILL1", "SKILL2", "SKILL3", "SKILL4"},
            false);
    const int m = n >= 1 && n <= st.player.mateCount ? st.player.mates[size_t(n - 1)] : -1;
    if (m < 0 || m >= game::career::kMates) {
        for (const char* id : {"RACESVALUE", "WINSVALUE", "TIMEVALUE", "PER_WINSVALUE"}) s.setText(id, "-");
        return;
    }
    const game::career::MateState& mate = st.mates[size_t(m)];
    // Skill and composure: not for the player.
    if (m != 0) {
        s.setValue("SKILL1METER", mate.ability * 0.01f);
        s.setValue("SKILL3METER", mate.recover * 0.01f);
        showAll(s, {"SKILL1METER", "SKILL3METER", "SKILL1", "SKILL3"}, true);
    }
    s.setText("RACESVALUE", number(mate.races));
    s.setText("WINSVALUE", number(mate.wins));
    const float share = mate.races == 0 ? 0.0f : float(double(mate.wins) / double(mate.races) * 100.0);
    char pct[32];
    std::snprintf(pct, sizeof pct, "%.1f%%", double(share));
    s.setText("PER_WINSVALUE", pct);
    s.setText("TIMEVALUE", number(st.clock.today.month - mate.joinedMonth) + " " + line(1821));  // "Months"
}

bool CareerInfoScreens::stepCrew(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!career_ || !crewFocus_) return code == C::Back;
    if (code == C::Back) {
        sounds.play("CLICK");
        return true;
    }
    if ((code == C::Up || code == C::Down || code == C::Left || code == C::Right) && crewFocus_->step(code))
        sounds.play("SELECT");
    if (crewFocus_->focused() != lastFocus_) {
        lastFocus_ = crewFocus_->focused();
        showMate(w);
    }
    return false;
}

// --- The respect overview ----------------------------------------------------------------

void CareerInfoScreens::openOverview(play::FrontEndWindow& w) {
    if (!career_) return;
    scene::UiScreen& s = w.screen();
    const game::career::CareerState& st = career_->state();
    const game::career::CareerData& d = career_->data();
    s.setText("HELP_TEXT", line(1623));
    for (int i = 1; i < kCrews; ++i) {
        const game::career::CrewState& c = st.crews[size_t(i)];
        // The bar: respect over 1500, full from there.
        s.setValue("METER" + number(i), std::min(float(c.respect) / 1500.0f, 1.0f));
        s.setText("VAL" + number(i), core::withThousands(c.respect));
        for (int n = 0; n < 3; ++n) {
            // Won: a tick; can be raced now (not won, the crew a contact, its
            // car in the garage): blinking.
            const bool won = c.challengeWon[size_t(n)] != 0;
            bool owned = false;
            for (const game::career::CrewCar& car : career_->crewCars(0))
                owned |= car.car == d.crews[size_t(i)].challengeCar[size_t(n)];
            available_[size_t(i)][size_t(n)] = !won && isContact(st.phone, i) && owned;
            s.setTexture("CHALL" + number(i) + "-" + number(n + 1), won ? "ui_yes" : "ui_no");
        }
    }
    const float progress = career_->progress();
    s.setValue("PROGRESS", progress);
    char pct[32];
    std::snprintf(pct, sizeof pct, "%.0f%% ", double(progress) * 100.0);
    s.setText("PROGRESSVAL", pct + line(338));  // "Completed"
}

bool CareerInfoScreens::stepOverview(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds,
                                     float seconds, bool& help) {
    using C = frontend::UiCode;
    help = false;
    blink_ += seconds;
    if (blink_ > 1.0f) blink_ = 0.0f;
    if (code == C::Back) {
        sounds.play("CLICK");
        return true;
    }
    if (code == C::Select2) {
        sounds.play("CLICK");
        help = true;
        return false;
    }
    for (int i = 1; i < kCrews; ++i) {
        for (int n = 0; n < 3; ++n) {
            w.screen().setVisible("CHALL" + number(i) + "-" + number(n + 1),
                                  !(available_[size_t(i)][size_t(n)] && blink_ > 0.75f));
        }
    }
    return false;
}

void CareerInfoScreens::openHelp(play::FrontEndWindow& w) {
    if (!career_) return;
    scene::UiScreen& s = w.screen();
    // Each crew's main respect source: its largest respect factor, the
    // damage one never counted, the first of equals.
    for (int i = 1; i < kCrews; ++i) {
        s.setText("RESPECTTXT" + number(i), line(297 + mainRespectSource(i)));
        s.setMultiline("RESPECTTXT" + number(i), true);
    }
    s.setText("HELP", line(1969));
    s.setMultiline("HELP", true);
    s.setText("LEADERTXT3", "SUE YEN");
}

// --- The stats menu ----------------------------------------------------------------------

void CareerInfoScreens::openStatsMenu(play::FrontEndWindow& w) {
    if (!career_) return;
    w.screen().setText("CASH", careerMoney(career_->state().player.money));
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        for (size_t k = 0; k < menu->items().size(); ++k) {
            if (menu->items()[k].value == 1.0f) menu->setEnabled(int(k), !career_->state().garage.empty());
        }
    }
}

int CareerInfoScreens::stepStatsMenu(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (code == C::Back) {
        sounds.play("CLICK");
        return -2;
    }
    if (code != C::Select) return -1;
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    if (!item) return -1;
    sounds.play("CLICK");
    return int(item->value);  // (the game tests no row's state here)
}

// --- The respect graph -------------------------------------------------------------------

int CareerInfoScreens::cashScale() const {
    // The first of 10,000 / 100,000 / 1,000,000 above the highest cash
    // sample, else 10,000,000.
    float top = 0.0f;
    for (float v : career_->state().history.series[0]) top = std::max(top, v);
    const int m = int(top);
    return m < 10000 ? 10000 : m < 100000 ? 100000 : m < 1000000 ? 1000000 : 10000000;
}

void CareerInfoScreens::openGraph(play::FrontEndWindow& w) {
    if (!career_) return;
    scene::UiScreen& s = w.screen();
    if (!graphFocus_) graphFocus_ = std::make_unique<frontend::ButtonFocus>(s.window());
    for (int n = 1; n <= kCrews; ++n) s.setVisible("SELECTION" + number(n), false);
    s.setVisible("SELECTION" + graphFocus_->focused(), true);
    lastFocus_ = graphFocus_->focused();
    for (const std::string& id : graphFocus_->buttons()) s.setHighlighted(id, graphFocus_->focused(id));
    s.setText("CASH", careerMoney(career_->state().player.money));
    refreshTicks(w);
    drawGraph(w);
}

void CareerInfoScreens::refreshTicks(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    for (int n = 1; n <= kCrews; ++n) s.setVisible("TICK" + number(n), series_[size_t(n - 1)]);
    const int scale = cashScale();
    s.setText("CASHTOP", careerMoney(scale / 1000) + "k");
    s.setText("CASHMID", careerMoney(scale / 2000) + "k");
    showAll(s, {"CASHTOP", "CASHMID"}, series_[0]);
}

void CareerInfoScreens::drawGraph(play::FrontEndWindow& w) {
    // The plot area, in the game's 640 x 480: x 56..586, y 350 (0) .. 90 (1);
    // each end clamped to the area.
    std::vector<scene::UiScreen::Line> lines;
    const auto add = [&](float a1, float b1, float a2, float b2, uint32_t colour) {
        const auto x = [](float a) { return (56.0f + 530.0f * std::clamp(a, 0.0f, 1.0f)) / 640.0f; };
        const auto y = [](float b) { return (350.0f - 260.0f * std::clamp(b, 0.0f, 1.0f)) / 480.0f; };
        scene::UiScreen::Line l;
        l.x1 = x(a1), l.y1 = y(b1), l.x2 = x(a2), l.y2 = y(b2);
        argb(colour, l.colour);
        lines.push_back(l);
    };
    add(0, 0, 1, 0, 0xffffffff);
    add(1, 0, 1, 1, 0xffffffff);
    add(1, 1, 0, 1, 0xffffffff);
    add(0, 1, 0, 0, 0xffffffff);
    // The rights' lines (respect 100, 300, 600, 1000) with any crew shown.
    const bool crews = std::any_of(series_.begin() + 1, series_.end(), [](bool on) { return on; });
    if (crews) {
        for (float b : {1.0f / 15.0f, 0.2f, 0.4f, 2.0f / 3.0f}) add(0, b, 1, b, kRightsBlue);
    }
    for (const char* id : {"RESPTXT1", "RESPTXT2", "RESPTXT3", "RESPTXT4"}) w.screen().setVisible(id, crews);
    // Each series shown, oldest sample at the left: cash over its scale,
    // respect over 1500; 49 segments 0.02 wide.
    const game::career::History& h = career_->state().history;
    const float scale = float(cashScale());
    for (int sIndex = 0; sIndex < kCrews; ++sIndex) {
        if (!series_[size_t(sIndex)]) continue;
        const auto value = [&](int j) {
            const float v = h.series[size_t(sIndex)][size_t((h.next + j) % game::career::kHistorySamples)];
            return sIndex == 0 ? v / scale : v * (1.0f / 1500.0f);
        };
        float x = 0.0f;
        for (int j = 0; j + 1 < game::career::kHistorySamples; ++j) {
            add(x, value(j), x + 0.02f, value(j + 1), kSeriesColours[sIndex]);
            x += 0.02f;
        }
    }
    w.screen().setLines(std::move(lines));
    if (game::accessibility().markLines) markLines(w.screen());
}

void CareerInfoScreens::markLines(scene::UiScreen& s) {
    // Each shown line's picture right of the plot, at the line's newest
    // value (its button's: the crew's leader, "$" for the cash), in a frame of
    // the line's colour; pictures that would overlap are moved apart.
    constexpr float kLeft = 0.921f, kWidth = 0.045f, kHeight = 0.06f, kFrame = 0.004f;
    constexpr float kTop = 90.0f / 480.0f, kBottom = 350.0f / 480.0f;
    const game::career::History& h = career_->state().history;
    struct Mark {
        int series;
        float y;
    };
    std::vector<Mark> marks;
    for (int n = 0; n < kCrews; ++n) {
        for (const char* part : {"MARKFRAME", "MARK"}) s.setVisible(part + number(n + 1), false);
        if (!series_[size_t(n)]) continue;
        const float v =
            h.series[size_t(n)][size_t((h.next + game::career::kHistorySamples - 1) % game::career::kHistorySamples)];
        const float share = std::clamp(n == 0 ? v / float(cashScale()) : v / 1500.0f, 0.0f, 1.0f);
        marks.push_back({n, kBottom - share * (kBottom - kTop) - kHeight / 2});
    }
    std::stable_sort(marks.begin(), marks.end(), [](const Mark& a, const Mark& b) { return a.y < b.y; });
    float next = kTop - kHeight / 2;
    for (Mark& m : marks) m.y = std::max(m.y, next), next = m.y + kHeight;
    float last = kBottom + kHeight / 2;
    for (auto m = marks.rbegin(); m != marks.rend(); ++m) m->y = std::min(m->y, last - kHeight), last = m->y;
    for (const Mark& m : marks) {
        const std::string id = number(m.series + 1);
        if (!s.has("MARK" + id)) addMark(s, id);
        s.setRect("MARKFRAME" + id, kLeft, m.y, kWidth, kHeight);
        s.setRect("MARK" + id, kLeft + kFrame, m.y + kFrame * 4 / 3, kWidth - 2 * kFrame, kHeight - kFrame * 8 / 3);
        for (const char* part : {"MARKFRAME", "MARK"}) s.setVisible(part + id, true);
    }
}

void CareerInfoScreens::addMark(scene::UiScreen& s, const std::string& button) {
    float c[4];
    argb(kSeriesColours[std::atoi(button.c_str()) - 1], c);
    assets::UiElement e;
    e.type = "Box";
    e.id = "MARKFRAME" + button;
    s.addElement(e);
    s.setColour(e.id, c);
    // The picture on the series' button; the cash's button is a text.
    const assets::UiElement* of = s.window().find(button);
    const assets::UiProperty* texture = of ? of->find("Texture") : nullptr;
    const assets::UiProperty* font = of ? of->find("Font") : nullptr;
    e.id = "MARK" + button;
    if (texture) {
        e.properties.push_back({"Colour", {"255", "255", "255", "255"}});
        e.properties.push_back(*texture);
        s.addElement(e);
    } else {
        e.type = "Text";
        e.properties.push_back({"Colour", {"255", "0", "0", "0"}});
        e.properties.push_back({"Font", {font ? font->values[0] : "concielian12", "255", "255", "255", "255"}});
        s.addElement(e);
        s.setText(e.id, "$");
    }
}

bool CareerInfoScreens::stepGraph(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!career_ || !graphFocus_) return code == C::Back;
    scene::UiScreen& s = w.screen();
    if (code == C::Back) {
        sounds.play("CLICK");
        s.setLines({});
        return true;
    }
    if ((code == C::Left || code == C::Right) && graphFocus_->step(code)) sounds.play("SELECT");
    if (graphFocus_->focused() != lastFocus_) {
        lastFocus_ = graphFocus_->focused();
        for (int n = 1; n <= kCrews; ++n) s.setVisible("SELECTION" + number(n), false);
        s.setVisible("SELECTION" + lastFocus_, true);
        for (const std::string& id : graphFocus_->buttons()) s.setHighlighted(id, graphFocus_->focused(id));
    }
    if (code == C::Select) {
        // The focused series on or off.
        sounds.play("CLICK");
        const int n = std::atoi(graphFocus_->focused().c_str()) - 1;
        if (n >= 0 && n < kCrews) series_[size_t(n)] = !series_[size_t(n)];
        refreshTicks(w);
        drawGraph(w);
    }
    return false;
}

// --- The car collection's stats ----------------------------------------------------------

void CareerInfoScreens::openCars(play::FrontEndWindow& w) {
    if (!career_) return;
    scene::UiScreen& s = w.screen();
    game::career::CareerState& st = career_->state();
    const game::career::CareerData& d = career_->data();
    // The filters, the first chosen.
    if (frontend::Menu* menu = w.menus().find("FILTERMENU")) {
        std::vector<frontend::MenuItem> items;
        std::vector<std::string> captions;
        for (int f = 0; f < 10; ++f) {
            frontend::MenuItem item;
            item.caption = line(1834 + f);
            item.value = float(f);
            items.push_back(item);
            captions.push_back(item.caption);
        }
        menu->setItems(items);
        menu->select(0);
        s.setMenuItems("FILTERMENU", captions);
    }
    s.setText("SPENTVALUE", careerMoney(st.player.carSpending));
    s.setText("WINNINGVALUE", careerMoney(st.player.carWinnings));
    // The collection's sell value, kept (the game's advice reads it).
    int total = 0;
    for (const game::career::CarRecord& r : st.garage)
        total += game::career::sellValue(r, d, game::career::repairCost(r, d, game::career::bodyDamage(r)));
    st.player.garageSellValue = total;
    st.player.collectionCheck = std::max(st.player.collectionCheck, total);
    s.setText("VALUEVALUE", careerMoney(total));
    s.setText("CARSVALUE", number(int(st.garage.size())));
    keep_ = -1;
    filter_ = 0;
    sortCars();
    fillCars(w);
}

void CareerInfoScreens::sortCars() {
    // Descending by the filter's key; equal keys keep garage order.
    const auto& garage = career_->state().garage;
    const game::career::CareerData& d = career_->data();
    if (garage.empty()) return;
    order_.resize(garage.size());
    for (size_t k = 0; k < order_.size(); ++k) order_[k] = int(k);
    const auto key = [&](int g) -> double {
        const game::career::CarRecord& r = garage[size_t(g)];
        switch (filter_) {
            case 0:
                return r.bhp;
            case 1:
                return game::career::sellValue(r, d, game::career::repairCost(r, d, game::career::bodyDamage(r)));
            case 2:
                return r.invested;
            case 3:
                return r.won;
            case 4:
                return double(r.won) - double(r.invested);
            case 5:
                return r.raceCounts[7];
            case 6:
                return r.raceCounts[2];
            case 7:
                return r.raceCounts[0];
            case 8:
                return r.raceCounts[4];
            default:
                return r.raceCounts[5];
        }
    };
    std::stable_sort(order_.begin(), order_.end(), [&](int a, int b) { return key(a) > key(b); });
}

void CareerInfoScreens::fillCars(play::FrontEndWindow& w) {
    scene::UiScreen& s = w.screen();
    const auto& garage = career_->state().garage;
    const game::career::CareerData& d = career_->data();
    frontend::Menu* cars = w.menus().find("CARMENU");
    frontend::Menu* data = w.menus().find("DATAMENU");
    if (!cars || !data) return;
    if (garage.empty()) {
        cars->setItems({});
        data->setItems({});
        s.setMenuItems("CARMENU", {});
        s.setMenuItems("DATAMENU", {});
        return;
    }
    if (keep_ < 0) {
        keep_ = order_.empty() ? 0 : order_[0];
    } else if (const frontend::MenuItem* item = cars->selectedItem()) {
        keep_ = int(item->value);
    }
    s.setText("DATATITLE", line(1834 + filter_));
    std::vector<frontend::MenuItem> carItems, dataItems;
    std::vector<std::string> carText, dataText;
    int selected = 0;
    for (size_t k = 0; k < order_.size(); ++k) {
        const int g = order_[k];
        const game::career::CarRecord& r = garage[size_t(g)];
        const game::career::CareerCar& info = d.cars[size_t(game::career::recordCar(r, d))];
        const int bhp = int(r.bhp);
        frontend::MenuItem car;
        car.caption = (info.def ? info.def->displayName : info.id) + " (" + number(bhp) + ")";
        car.value = float(g);
        std::string value;
        const auto counted = [&](int races, int wins) {
            return core::withThousands(races) + " (" + core::withThousands(wins) + ")";
        };
        switch (filter_) {
            case 0:
                value = number(std::clamp(d.classOf(r.bhp), 0, 7) + 1) + " (" + number(bhp) + " " + line(484) + ")";
                break;
            case 1:
                value = careerMoney(
                    game::career::sellValue(r, d, game::career::repairCost(r, d, game::career::bodyDamage(r))));
                break;
            case 2:
                value = careerMoney(int(r.invested));
                break;
            case 3:
                value = careerMoney(int(r.won));
                break;
            case 4:
                value = careerMoney(int(r.won) - int(r.invested));
                break;
            case 5:
                value = counted(r.raceCounts[7], r.raceCounts[6]);
                break;
            case 6:
                value = counted(r.raceCounts[2], r.raceCounts[3]);
                break;
            case 7:
                value = counted(r.raceCounts[0], r.raceCounts[1]);
                break;
            case 8:
                value = core::withThousands(r.raceCounts[4]);
                break;
            default:
                value = core::withThousands(r.raceCounts[5]);
                break;
        }
        frontend::MenuItem datum;
        datum.caption = value;
        datum.value = float(g);
        if (g == keep_) selected = int(k);
        carItems.push_back(car);
        dataItems.push_back(datum);
        carText.push_back(car.caption);
        dataText.push_back(value);
    }
    cars->setItems(carItems);
    data->setItems(dataItems);
    cars->select(selected);
    data->select(selected);
    s.setMenuItems("CARMENU", carText);
    s.setMenuItems("DATAMENU", dataText);
}

CareerInfoScreens::CarsChoice CareerInfoScreens::stepCars(play::FrontEndWindow& w, frontend::UiCode code,
                                                          frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!career_) return CarsChoice::Back;
    if (code == C::Back) {
        sounds.play("CLICK");
        return CarsChoice::Back;
    }
    if (code == C::Select) {
        // SORT: by the filter shown, the highlighted car kept.
        sounds.play("CLICK");
        sortCars();
        fillCars(w);
        return CarsChoice::None;
    }
    if (code == C::Select2) {
        // MOD CAR: the highlighted car in the workshop.
        const frontend::Menu* data = w.menus().find("DATAMENU");
        const frontend::MenuItem* item = data ? data->selectedItem() : nullptr;
        if (!item) return CarsChoice::None;
        sounds.play("CLICK");
        modCar_ = int(item->value);
        return CarsChoice::ModCar;
    }
    // A new filter changes the data column only (SORT reorders).
    const frontend::Menu* filters = w.menus().find("FILTERMENU");
    const frontend::MenuItem* sel = filters ? filters->selectedItem() : nullptr;
    if (sel && int(sel->value) != filter_) {
        filter_ = int(sel->value);
        fillCars(w);
    }
    return CarsChoice::None;
}

int CareerInfoScreens::mainRespectSource(int crew) const {
    // The largest respect factor (damage never counted; the first of equals).
    const auto& f = career_->data().crews[size_t(crew)].file.respectFactor;
    int best = 0;
    float top = 0.0f;
    for (int k = 0; k < int(f.size()); ++k) {
        if (k == 3) continue;
        if (f[size_t(k)] > top) {
            top = f[size_t(k)];
            best = k;
        }
    }
    return best;
}

// --- The city map ------------------------------------------------------------------------

void CareerInfoScreens::openMap(play::FrontEndWindow& w) {
    if (!career_) return;
    scene::UiScreen& s = w.screen();
    // OVERVIEW and the eight crews; every visit starts on OVERVIEW.
    if (frontend::Menu* menu = w.menus().find("MENU")) {
        std::vector<frontend::MenuItem> items;
        std::vector<std::string> captions;
        for (int v = 0; v < kCrews; ++v) {
            frontend::MenuItem item;
            item.caption = v == 0 ? line(532) : line(117 + v);
            item.value = float(v);
            items.push_back(item);
            captions.push_back(item.caption);
        }
        menu->setItems(items);
        menu->select(0);
        s.setMenuItems("MENU", captions);
    }
    showPanel(w, false);
    for (const char* id : {"SEL_BUT", "SEL_TEXT"}) s.setVisible(id, false);
    if (!map_) map_ = std::make_unique<play::CityMapView>(device_, gameDir_, widescreen_);
    // Each district tinted by its crew's respect: red at 0, green from 1000.
    for (int k = 0; k < kCrews; ++k) {
        const int a = int(float(std::min(career_->state().crews[size_t(k)].respect, 1000)) * 255.0f * 0.001f);
        map_->setTint(k, respectTint(a));
    }
    mapView_ = -1;
    s.setView("MAP3D", [this](gfx::Device& dev, const scene::UiScreen::ViewRect& r) {
        if (map_) map_->draw(dev, r);  // (releaseViews() may have let it go)
    });
}

void CareerInfoScreens::showPanel(play::FrontEndWindow& w, bool on) {
    panel_ = on;
    for (const assets::UiElement& e : w.screen().window().elements) {
        if (e.id.find("DATA") != std::string::npos) w.screen().setVisible(e.id, on);
    }
}

void CareerInfoScreens::fillPanel(play::FrontEndWindow& w) {
    // The shown crew's information (written whether the panel is open or
    // not).
    if (mapView_ <= 0) return;
    scene::UiScreen& s = w.screen();
    const int i = mapView_;
    const game::career::CareerData& d = career_->data();
    const game::career::CrewData& cd = d.crews[size_t(i)];
    const game::career::CrewState& c = career_->state().crews[size_t(i)];
    s.setTexture("DATA_LOGO", career_->crewLogo(i));
    const int district = cd.file.circuits.empty() ? 0 : d.districtOf(cd.file.circuits[0].track);
    s.setText("DATA_LOCATION_VAL", line(575 + district));
    s.setText("DATA_LEADER_VAL", cd.file.members.empty() ? std::string() : cd.file.members[0].name);
    s.setText("DATA_RESPECT_VAL", core::withThousands(c.respect));
    s.setValue("DATA_RESPECT_METER", std::min(float(c.respect) / 1500.0f, 1.0f));
    s.setText("DATA_BIO_VAL1", line(724 + i));
    s.setText("DATA_BIO_VAL2", line(732 + i));
    s.setText("DATA_BIO_VAL3", line(740 + i));
    for (const char* id : {"DATA_BIO_VAL1", "DATA_BIO_VAL2", "DATA_BIO_VAL3"}) s.setMultiline(id, true);
    s.setText("DATA_RESPECTS_VAL", line(297 + mainRespectSource(i)));
    for (int n = 0; n < 3; ++n)
        s.setTexture("DATA_CHALL" + number(n + 1), c.challengeWon[size_t(n)] ? "ui_yes" : "ui_no");
}

bool CareerInfoScreens::stepMap(play::FrontEndWindow& w, frontend::UiCode code, frontend::UiSounds& sounds) {
    using C = frontend::UiCode;
    if (!career_) return code == C::Back;
    scene::UiScreen& s = w.screen();
    if (code == C::Back && !panel_) {
        sounds.play("CLICK");
        return true;
    }
    // DETAILS opens the crew's panel, BACK closes it.
    if (mapView_ > 0 && ((code == C::Select && !panel_) || (code == C::Back && panel_))) {
        sounds.play("CLICK");
        showPanel(w, !panel_);
        for (const char* id : {"SEL_BUT", "SEL_TEXT"}) s.setVisible(id, !panel_);
    }
    const frontend::Menu* menu = w.menus().find("MENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const int v = item ? int(item->value) : 0;
    if (v != mapView_ && map_) {
        mapView_ = v;
        narrationClock_ = 0;
        narration_ = "stop";
        map_->show(v);
        fillPanel(w);
        if (v == 0) {
            showPanel(w, false);
            for (const char* id : {"SEL_BUT", "SEL_TEXT"}) s.setVisible(id, false);
        } else if (!panel_) {
            for (const char* id : {"SEL_BUT", "SEL_TEXT"}) s.setVisible(id, true);
        }
    }
    return false;
}

void CareerInfoScreens::animateMap(float seconds) {
    if (map_) map_->step(seconds);
    // The view's narration, 4 s after it was chosen.
    static const char* const kNarration[9] = {"narrAC",  "narrSR", "narrCH",  "narrDT", "narrANC",
                                              "narrAWS", "narrSB", "narrEAI", "narrWA"};
    if (mapView_ >= 0 && narrationClock_ < 4.0f && narrationClock_ + seconds >= 4.0f)
        narration_ = kNarration[std::clamp(mapView_, 0, 8)];
    narrationClock_ += seconds;
}

std::string CareerInfoScreens::takeNarration() {
    std::string n;
    n.swap(narration_);
    return n;
}

void CareerInfoScreens::releaseViews() {
    map_.reset();
}

} // namespace engstrom
