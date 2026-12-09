#include "play/mods_screen.h"

#include "assets/frontend/languages.h"
#include "core/layers.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>

namespace play {

namespace {

constexpr size_t kDone = 552;  // english.txt: DONE
// opts_songlist's caption lines.
constexpr int kHeaderLine = 0;  // INCLUDED:
constexpr int kBandLine = 1;    // AUDITION TRACK (beside the PGDN prompt)
constexpr int kTitleLine = 2;   // SONG TITLE

constexpr uint32_t kProblemColour = 0xeb4034;  // the error tick's red
constexpr uint32_t kNewColour = 0xffc832;
constexpr uint32_t kNoteColour = 0xb4b4b4;  // the empty folder's note
constexpr uint32_t kOptionColour = 0xa0d2ff;

const char* const kTicks[] = {"on", "off", "mixed", "error", "move"};  // mods.png's cells, left to right
constexpr int kTickCell = 64;

std::string tickTexture(frontend::ModList::Tick t) {
    switch (t) {
        case frontend::ModList::Tick::On:
            return "engstrom_mod_on";
        case frontend::ModList::Tick::Off:
            return "engstrom_mod_off";
        case frontend::ModList::Tick::Mixed:
            return "engstrom_mod_mixed";
        case frontend::ModList::Tick::Error:
            return "engstrom_mod_error";
        default:
            return {};
    }
}

std::string withName(const std::string& text, const std::string& name) {
    std::string out = text;
    if (const size_t at = out.find("%s"); at != std::string::npos) out.replace(at, 2, name);
    return out;
}

// A problem in the player's language.
std::string problemText(const core::ModProblem& p) {
    switch (p.kind) {
        case core::ModProblem::Kind::Manifest:
            return assets::portText("mods.manifest");
        case core::ModProblem::Kind::Needs:
            return withName(assets::portText("mods.needs"), p.detail);
        case core::ModProblem::Kind::Conflicts:
            return withName(assets::portText("mods.conflicts"), p.detail);
        case core::ModProblem::Kind::Version:
            return withName(assets::portText("mods.version"), p.detail);
        default:
            return {};
    }
}

} // namespace

ModsScreen::ModsScreen(std::string modsDir, const std::vector<std::string>& strings)
    : modsDir_(std::move(modsDir)), strings_(strings) {}

std::string ModsScreen::picture(const std::string& texture, const std::string& portDir) {
    const std::string prefix = "engstrom_mod_";
    if (texture.compare(0, prefix.size(), prefix) != 0) return {};
    const std::string name = texture.substr(prefix.size());
    for (size_t i = 0; i < std::size(kTicks); ++i) {
        if (name != kTicks[i]) continue;
        return portDir + "data/ui/mods.png@" + std::to_string(int(i) * kTickCell) + ",0," + std::to_string(kTickCell) +
               "," + std::to_string(kTickCell);
    }
    return {};
}

void ModsScreen::open(FrontEndWindow& w) {
    // The folder read now, once: the tree, the order, what is loaded.
    std::string error;
    const auto file = core::readLoadOrder(modsDir_, &error);
    if (!error.empty()) core::logWarning("mods: " + error);
    std::vector<std::string> loaded;
    for (const core::Mod& m : core::layers().mods) loaded.push_back(core::modKey(m));
    list_ = std::make_unique<frontend::ModList>(core::scanMods(modsDir_), file, std::move(loaded));
    view_ = View::Tree;
    grabbed_ = -1;
    w.screen().setTexture("GREENLIGHT", "engstrom_mod_on");
    show(w, 0);
}

int ModsScreen::rowOf(const std::string& path) const {
    const std::string key = core::toLower(path);
    for (size_t i = 0; i < rows_.size(); ++i) {
        if ((rows_[i].kind == frontend::ModList::Row::Kind::Mod ||
             rows_[i].kind == frontend::ModList::Row::Kind::Pack) &&
            core::toLower(rows_[i].path) == key)
            return int(i);
    }
    return -1;
}

int ModsScreen::selectedRow(FrontEndWindow& w) const {
    const frontend::Menu* menu = w.menus().find("SONGMENU");
    return menu ? menu->selected() : 0;
}

void ModsScreen::show(FrontEndWindow& w, int select) {
    using Row = frontend::ModList::Row;
    scene::UiScreen& s = w.screen();
    const bool order = view_ == View::Order;
    s.setCaption(kTitleLine, assets::portText(order ? "mods.order" : "mods.title"));
    s.setCaption(kHeaderLine, assets::portText(order ? "mods.first" : "mods.installed"));
    s.setCaption(kBandLine, assets::portText(order ? "mods.packs" : "mods.order"));

    rows_ = order ? list_->orderRows() : list_->treeRows();
    orderIndex_.clear();
    std::vector<frontend::MenuItem> items;
    std::vector<std::string> captions, ticks;
    std::vector<uint32_t> colours;
    std::vector<int> depths;
    int place = 0;
    for (size_t i = 0; i < rows_.size(); ++i) {
        const Row& r = rows_[i];
        frontend::MenuItem item;
        item.value = float(i);
        std::string caption;
        depths.push_back(order ? 0 : r.depth);
        uint32_t colour = 0;
        std::string tick;
        if (r.kind == Row::Kind::Option) {
            // "PALETTE   < NEON >"
            item.action = "option";
            caption += r.name + "   < " + r.choice + " >";
            colour = kOptionColour;
            orderIndex_.push_back(-1);
        } else if (r.kind == Row::Kind::Problem) {
            item.action = "problem";
            item.enabled = false;
            caption += problemText(r.problem);
            colour = kProblemColour;
            orderIndex_.push_back(-1);
        } else {
            item.action = "mod";
            if (order) {
                caption += std::to_string(place + 1) + "  ";
                orderIndex_.push_back(place);
                tick = place == grabbed_ ? "engstrom_mod_move" : tickTexture(r.tick);
                ++place;
            } else {
                if (r.pack) caption += r.expanded ? "- " : "+ ";
                orderIndex_.push_back(-1);
                tick = tickTexture(r.tick);
            }
            caption += r.name;
            if (r.isNew) {
                caption += "  " + assets::portText("mods.new");
                colour = kNewColour;
            }
        }
        items.push_back(item);
        captions.push_back(caption);
        ticks.push_back(tick);
        colours.push_back(colour);
    }
    if (list_->empty()) {
        // No mods: where to put them.
        for (const std::string& note : {assets::portText("mods.none"), modsDir_}) {
            frontend::MenuItem item;
            item.action = "note";
            item.enabled = false;
            items.push_back(item);
            captions.push_back(note);
            ticks.emplace_back();
            colours.push_back(kNoteColour);
            depths.push_back(0);
        }
    }
    frontend::MenuItem done;
    done.action = "done";
    items.push_back(done);
    captions.push_back(kDone < strings_.size() ? strings_[kDone] : "DONE");
    ticks.emplace_back();
    colours.push_back(0);
    depths.push_back(0);

    // The selection: the row asked for (-1: the mod carried), else the next
    // one that can be.
    if (select < 0) {
        select = 0;
        for (size_t i = 0; i < orderIndex_.size(); ++i) {
            if (orderIndex_[i] == grabbed_) select = int(i);
        }
    }
    select = std::clamp(select, 0, int(items.size()) - 1);
    while (select < int(items.size()) - 1 && !items[size_t(select)].enabled) ++select;
    if (frontend::Menu* menu = w.menus().find("SONGMENU")) {
        menu->setItems(items);
        menu->select(select);
    }
    if (frontend::Menu* tickMenu = w.menus().find("TICKMENU")) {
        tickMenu->setItems(std::vector<frontend::MenuItem>(items.size()));
        tickMenu->select(select);
    }
    s.setMenuItems("SONGMENU", captions);
    s.setMenuItemTextColours("SONGMENU", colours);
    s.setMenuItemDepths("SONGMENU", depths);
    s.setMenuItems("TICKMENU", std::vector<std::string>(items.size()));
    s.setMenuItemTextures("TICKMENU", ticks);
}

ModsScreen::Result ModsScreen::step(FrontEndWindow& w, frontend::UiCode code, bool moved, frontend::UiSounds& sounds) {
    using frontend::UiCode;
    if (!list_) return Result::Back;
    const frontend::Menu* menu = w.menus().find("SONGMENU");
    const frontend::MenuItem* item = menu ? menu->selectedItem() : nullptr;
    const int row = selectedRow(w);
    const bool onMod = item && item->action == "mod" && size_t(row) < rows_.size();
    const bool onOption = item && item->action == "option" && size_t(row) < rows_.size();

    // An option: SELECT and RIGHT its next choice, LEFT the one before.
    if (onOption && (code == UiCode::Select || code == UiCode::Left || code == UiCode::Right)) {
        const frontend::ModList::Row& r = rows_[size_t(row)];
        if (list_->choose(r.path, r.option, code == UiCode::Left ? -1 : 1)) {
            sounds.play("CLICK");
            show(w, row);
        }
        return Result::None;
    }

    // A mod carried in the load order follows the selection.
    if (view_ == View::Order && grabbed_ >= 0 && moved) {
        int to = onMod ? orderIndex_[size_t(row)] : int(list_->order().size()) - 1;
        if (to < 0) to = grabbed_;
        // (Not past a mod it is inside, nor past one inside it.)
        if (const int placed = list_->move(size_t(grabbed_), size_t(to)); placed >= 0) grabbed_ = placed;
        show(w, -1);
        return Result::None;
    }

    switch (code) {
        case UiCode::Select:
            sounds.play("CLICK");
            if (!item || item->action == "done") {
                grabbed_ = -1;
                return Result::Done;
            }
            if (!onMod) break;
            if (view_ == View::Tree) {
                list_->toggle(rows_[size_t(row)].path);
                const std::string path = rows_[size_t(row)].path;
                show(w, std::max(0, rowOf(path)));
            } else {
                grabbed_ = grabbed_ >= 0 ? -1 : orderIndex_[size_t(row)];
                show(w, row);  // the carried mod's tick: arrows
            }
            break;
        case UiCode::Left:
        case UiCode::Right:
            if (view_ == View::Tree && onMod && list_->expand(rows_[size_t(row)].path, code == UiCode::Right)) {
                sounds.play("CLICK");
                const std::string path = rows_[size_t(row)].path;
                show(w, std::max(0, rowOf(path)));
            }
            break;
        case UiCode::Select2:
            // The load order, or the packs again.
            sounds.play("CLICK");
            view_ = view_ == View::Tree ? View::Order : View::Tree;
            grabbed_ = -1;
            show(w, 0);
            break;
        case UiCode::Back:
            sounds.play("CLICK");
            if (grabbed_ >= 0) {
                grabbed_ = -1;
                show(w, row);
                break;
            }
            if (view_ == View::Order) {
                view_ = View::Tree;
                show(w, 0);
                break;
            }
            return Result::Back;
        default:
            break;
    }
    return Result::None;
}

bool ModsScreen::save() const {
    if (!list_ || !list_->unsaved()) return true;
    return core::writeLoadOrder(modsDir_, list_->order());
}

} // namespace play
