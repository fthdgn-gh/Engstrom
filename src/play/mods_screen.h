#pragma once

// The MODS screen (main menu; docs/port/modding.md, "The MODS screen"), in
// the SOUNDTRACKS page's window (opts_songlist): the installed mods as a
// tree, a tick each (frontend::ModList), packs opened and closed with LEFT
// and RIGHT, a problem in red under a mod that will not load, NEW beside
// one installed since the last visit, a mod's options under it (SELECT,
// LEFT and RIGHT change the choice); SELECT2 (PGDN) switches to the load
// order, where SELECT picks a mod up, UP and DOWN carry it, SELECT puts it
// down. DONE keeps the changes (load-order.toml written; the game read
// again when other mods would load), BACK drops them. GET MODS (a row of
// the tree) lists the catalogs' mods to install, update or remove
// (play::ModDownloads); SELECT2 reads them again, BACK returns to the tree,
// which then shows what was installed.
//
// The mods folder is read when the screen opens, never while it is up.

#include "frontend/mod_list.h"
#include "frontend/ui_input.h"
#include "frontend/ui_sounds.h"
#include "play/front_end_window.h"
#include "play/mod_downloads.h"

#include <memory>
#include <string>
#include <vector>

namespace play {

class ModsScreen {
public:
    // `modsDir`: the user folder's mods/; `portDir`: the port's folder (the
    // catalogs, the certificates); `strings`: the game's lines (DONE).
    ModsScreen(std::string modsDir, std::string portDir, const std::vector<std::string>& strings);

    void open(FrontEndWindow& w);
    enum class Result { None, Done, Back };
    // One step; `code` after the window's menus have moved (`moved`).
    Result step(FrontEndWindow& w, frontend::UiCode code, bool moved, frontend::UiSounds& sounds);

    // After DONE: whether the game is to be read again, and the order kept.
    bool changed() const { return list_ && list_->changed(); }
    // Writes load-order.toml when it differs; false when it cannot be.
    bool save() const;

    // The file a tick texture of this screen's ("engstrom_mod_on"...) is
    // cut from, for scene::UiScreen ("<port>data/ui/mods.png@x,y,w,h");
    // empty for any other texture.
    static std::string picture(const std::string& texture, const std::string& portDir);

private:
    enum class View { Tree, Order, Get };
    void show(FrontEndWindow& w, int select);
    void showGet(FrontEndWindow& w, int select);
    Result stepGet(FrontEndWindow& w, frontend::UiCode code, bool moved, frontend::UiSounds& sounds);
    void scan();
    struct Rows {
        std::vector<frontend::MenuItem> items;
        std::vector<std::string> captions, ticks;
        std::vector<uint32_t> colours;
        std::vector<int> depths;
        void add(const frontend::MenuItem& item, std::string caption, std::string tick, uint32_t colour, int depth);
    };
    void present(FrontEndWindow& w, const Rows& rows, int select);
    int selectedRow(FrontEndWindow& w) const;
    int rowOf(const std::string& path) const;

    std::string modsDir_, portDir_;
    std::unique_ptr<ModDownloads> downloads_;
    struct GetRow {
        int source = -1, entry = -1;  // a catalog's mod, or -1
    };
    std::vector<GetRow> getRows_;  // (Get) each row's mod
    int confirm_ = -1;             // (Get) the row asking to remove its mod
    unsigned seen_ = ~0u;          // (Get) ModDownloads::generation drawn
    bool leaving_ = false;         // (Get) BACK pressed while busy: stopping
    std::vector<std::string> strings_;
    std::unique_ptr<frontend::ModList> list_;
    View view_ = View::Tree;
    std::vector<frontend::ModList::Row> rows_;  // as listed now
    std::vector<int> orderIndex_;               // (Order) each row's place in the load order, -1 none
    int grabbed_ = -1;                          // (Order) the mod picked up, its place
};

} // namespace play
