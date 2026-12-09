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
constexpr uint32_t kCatalogColour = 0xdcdcdc;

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

ModsScreen::ModsScreen(std::string modsDir, std::string portDir, const std::vector<std::string>& strings)
    : modsDir_(std::move(modsDir)), portDir_(std::move(portDir)), strings_(strings) {}

void ModsScreen::Rows::add(const frontend::MenuItem& item, std::string caption, std::string tick, uint32_t colour,
                           int depth) {
    items.push_back(item);
    captions.push_back(std::move(caption));
    ticks.push_back(std::move(tick));
    colours.push_back(colour);
    depths.push_back(depth);
}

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
    scan();
    view_ = View::Tree;
    grabbed_ = -1;
    downloads_.reset();
    w.screen().setTexture("GREENLIGHT", "engstrom_mod_on");
    show(w, 0);
}

void ModsScreen::scan() {
    // The folder read now, once: the tree, the order, what is loaded.
    std::string error;
    const auto file = core::readLoadOrder(modsDir_, &error);
    if (!error.empty()) core::logWarning("mods: " + error);
    std::vector<std::string> loaded;
    for (const core::Mod& m : core::layers().mods) loaded.push_back(core::modKey(m));
    list_ = std::make_unique<frontend::ModList>(core::scanMods(modsDir_), file, std::move(loaded));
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
    if (view_ == View::Get) return showGet(w, select);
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
    Rows all{std::move(items), std::move(captions), std::move(ticks), std::move(colours), std::move(depths)};
    if (!order) {
        // GET MODS: the catalogs.
        frontend::MenuItem get;
        get.action = "get";
        all.add(get, assets::portText("mods.get"), {}, kOptionColour, 0);
    }
    frontend::MenuItem done;
    done.action = "done";
    all.add(done, kDone < strings_.size() ? strings_[kDone] : "DONE", {}, 0, 0);

    // The selection: the row asked for (-1: the mod carried).
    if (select < 0) {
        select = 0;
        for (size_t i = 0; i < orderIndex_.size(); ++i) {
            if (orderIndex_[i] == grabbed_) select = int(i);
        }
    }
    present(w, all, select);
}

void ModsScreen::present(FrontEndWindow& w, const Rows& rows, int select) {
    scene::UiScreen& s = w.screen();
    // The row asked for, else the next one that can be.
    select = std::clamp(select, 0, int(rows.items.size()) - 1);
    while (select < int(rows.items.size()) - 1 && !rows.items[size_t(select)].enabled) ++select;
    if (frontend::Menu* menu = w.menus().find("SONGMENU")) {
        menu->setItems(rows.items);
        menu->select(select);
    }
    if (frontend::Menu* tickMenu = w.menus().find("TICKMENU")) {
        tickMenu->setItems(std::vector<frontend::MenuItem>(rows.items.size()));
        tickMenu->select(select);
    }
    s.setMenuItems("SONGMENU", rows.captions);
    s.setMenuItemTextColours("SONGMENU", rows.colours);
    s.setMenuItemDepths("SONGMENU", rows.depths);
    s.setMenuItems("TICKMENU", std::vector<std::string>(rows.items.size()));
    s.setMenuItemTextures("TICKMENU", rows.ticks);
}

void ModsScreen::showGet(FrontEndWindow& w, int select) {
    using Offer = net::Offer;
    using State = ModDownloads::State;
    scene::UiScreen& s = w.screen();
    s.setCaption(kTitleLine, assets::portText("mods.get"));
    s.setCaption(kHeaderLine, assets::portText("mods.available"));
    s.setCaption(kBandLine, assets::portText("mods.refresh"));
    seen_ = downloads_->generation();
    Rows rows;
    getRows_.clear();
    const auto note = [&](const std::string& text, uint32_t colour, int depth) {
        frontend::MenuItem item;
        item.action = "note";
        item.enabled = false;
        rows.add(item, text, {}, colour, depth);
        getRows_.push_back({});
    };
    const std::vector<ModDownloads::Source> sources = downloads_->sources();
    for (size_t si = 0; si < sources.size(); ++si) {
        const ModDownloads::Source& src = sources[si];
        note(src.name + (src.loading ? "   " + assets::portText("mods.loading") : std::string()), kCatalogColour, 0);
        if (!src.error.empty()) note(withName(assets::portText("mods.unreachable"), src.error), kProblemColour, 1);
        for (size_t ei = 0; ei < src.entries.size(); ++ei) {
            const ModDownloads::Entry& e = src.entries[ei];
            const int row = int(rows.items.size());
            std::string status, tick;
            uint32_t colour = 0;
            switch (e.offer) {
                case Offer::Install:
                    status = assets::portText("mods.install");
                    tick = "engstrom_mod_off";
                    break;
                case Offer::Update:
                    status = withName(assets::portText("mods.update"), e.mod.version);
                    tick = "engstrom_mod_mixed";
                    colour = kNewColour;
                    break;
                case Offer::UpToDate:
                    status = assets::portText(confirm_ == row ? "mods.remove" : "mods.uptodate");
                    tick = "engstrom_mod_on";
                    if (confirm_ == row) colour = kProblemColour;
                    break;
                case Offer::ByHand:
                    status = assets::portText("mods.byhand");
                    break;
                case Offer::NeedsNewer:
                    status = withName(assets::portText("mods.version"), e.mod.engstrom);
                    tick = "engstrom_mod_error";
                    break;
            }
            if (e.state == State::Queued) status = "...";
            if (e.state == State::Working)
                status = withName(assets::portText("mods.getting"), std::to_string(e.percent) + "%");
            frontend::MenuItem item;
            item.action = "getmod";
            rows.add(item, e.mod.name + "  " + e.mod.version + "   " + status, tick,
                     e.state == State::Working ? kOptionColour : colour, 1);
            getRows_.push_back({int(si), int(ei)});
            if (e.state == State::Failed)
                note(withName(assets::portText("mods.get_failed"), e.error), kProblemColour, 2);
        }
    }
    if (leaving_) note(assets::portText("mods.stopping"), kNoteColour, 0);
    present(w, rows, select);
}

ModsScreen::Result ModsScreen::stepGet(FrontEndWindow& w, frontend::UiCode code, bool moved,
                                       frontend::UiSounds& sounds) {
    using frontend::UiCode;
    const int row = selectedRow(w);
    if (moved && confirm_ >= 0 && confirm_ != row) {
        confirm_ = -1;
        showGet(w, row);
    }
    // BACK while a job runs: stopped first, then back to the tree.
    if (leaving_ && !downloads_->busy()) {
        leaving_ = false;
        view_ = View::Tree;
        if (downloads_->changed()) scan();
        show(w, 0);
        return Result::None;
    }
    if (downloads_->generation() != seen_) showGet(w, row);
    switch (code) {
        case UiCode::Select: {
            if (size_t(row) >= getRows_.size() || getRows_[size_t(row)].entry < 0 || leaving_) break;
            const GetRow g = getRows_[size_t(row)];
            const auto sources = downloads_->sources();
            if (size_t(g.source) >= sources.size() || size_t(g.entry) >= sources[size_t(g.source)].entries.size())
                break;
            const net::Offer offer = sources[size_t(g.source)].entries[size_t(g.entry)].offer;
            if (offer == net::Offer::ByHand || offer == net::Offer::NeedsNewer) break;
            sounds.play("CLICK");
            // Removing asks once more.
            if (offer == net::Offer::UpToDate && confirm_ != row) {
                confirm_ = row;
                showGet(w, row);
                break;
            }
            confirm_ = -1;
            downloads_->act(size_t(g.source), size_t(g.entry));
            showGet(w, row);
            break;
        }
        case UiCode::Select2:
            if (downloads_->busy() || leaving_) break;
            sounds.play("CLICK");
            confirm_ = -1;
            downloads_->refresh();
            showGet(w, 0);
            break;
        case UiCode::Back:
            sounds.play("CLICK");
            confirm_ = -1;
            if (downloads_->busy()) {
                downloads_->stop();
                leaving_ = true;
                showGet(w, row);
                break;
            }
            view_ = View::Tree;
            if (downloads_->changed()) scan();
            show(w, 0);
            break;
        default:
            break;
    }
    return Result::None;
}

ModsScreen::Result ModsScreen::step(FrontEndWindow& w, frontend::UiCode code, bool moved, frontend::UiSounds& sounds) {
    using frontend::UiCode;
    if (!list_) return Result::Back;
    if (view_ == View::Get) return stepGet(w, code, moved, sounds);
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
        int to = onMod ? orderIndex_[size_t(row)] : int(list_->listed()) - 1;
        if (to < 0) to = grabbed_;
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
            if (item->action == "get") {
                // The catalogs, read on a thread of their own.
                view_ = View::Get;
                confirm_ = -1;
                leaving_ = false;
                if (!downloads_) {
                    downloads_ = std::make_unique<ModDownloads>(portDir_, modsDir_.substr(0, modsDir_.size() - 4));
                    downloads_->refresh();
                }
                showGet(w, 0);
                break;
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
