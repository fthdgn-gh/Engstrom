#include "frontend/mod_list.h"

#include "core/text.h"

#include <algorithm>

namespace frontend {

ModList::ModList(std::vector<core::ModNode> tree, const std::optional<std::vector<core::LoadOrderEntry>>& file,
                 std::vector<std::string> loaded)
    : tree_(std::move(tree)), file_(file), loaded_(std::move(loaded)), order_(core::loadOrder(tree_, file)) {
    for (std::string& k : loaded_) k = core::toLower(k);
    resolve();
}

void ModList::resolve() {
    resolved_ = core::resolveMods(tree_, core::enabledPaths(order_));
    core::chooseOptions(resolved_, order_);
}

core::LoadOrderEntry* ModList::entry(const std::string& path) {
    const std::string key = core::toLower(path);
    for (core::LoadOrderEntry& e : order_) {
        if (core::toLower(e.path) == key) return &e;
    }
    return nullptr;
}

const core::LoadOrderEntry* ModList::entry(const std::string& path) const {
    return const_cast<ModList*>(this)->entry(path);
}

void ModList::modsInside(const core::ModNode& node, std::vector<const core::ModNode*>& out) {
    for (const core::ModNode& child : node.children) {
        if (child.isMod) out.push_back(&child);
        modsInside(child, out);
    }
}

ModList::Tick ModList::tick(const core::ModNode& node) const {
    if (node.isMod) {
        const core::LoadOrderEntry* e = entry(node.path);
        if (!e || !e->enabled) return Tick::Off;
        return resolved_.problem(node.path) ? Tick::Error : Tick::On;
    }
    // A pack: its mods' ticks together.
    std::vector<const core::ModNode*> mods;
    modsInside(node, mods);
    size_t on = 0;
    for (const core::ModNode* m : mods) {
        const Tick t = tick(*m);
        if (t == Tick::Error) return Tick::Error;
        if (t == Tick::On) ++on;
    }
    return on == 0 ? Tick::Off : on == mods.size() ? Tick::On : Tick::Mixed;
}

void ModList::addProblem(const std::string& path, int depth, std::vector<Row>& out) const {
    const core::ModNode* node = core::findModNode(tree_, path);
    const core::ModProblem* problem = resolved_.problem(path);
    // A manifest that cannot be read shows, on or off; another problem
    // only while the mod is on.
    if (!problem && node && node->manifest.kind != core::ModProblem::Kind::None) problem = &node->manifest;
    if (!problem) return;
    Row r;
    r.kind = Row::Kind::Problem;
    r.path = node ? node->path : path;
    r.depth = depth + 1;
    r.problem = *problem;
    out.push_back(r);
}

void ModList::addOptions(const core::ModNode& node, int depth, std::vector<Row>& out) const {
    const core::LoadOrderEntry* e = entry(node.path);
    if (!e || !e->enabled) return;
    for (const core::ModOption& o : node.mod.options) {
        Row r;
        r.kind = Row::Kind::Option;
        r.path = node.path;
        r.depth = depth + 1;
        r.option = o.id;
        r.name = o.name;
        r.choice = o.choices[size_t(core::chosen(node.mod, e->choices, o.id))].name;
        out.push_back(r);
    }
}

void ModList::addRows(const std::vector<core::ModNode>& nodes, int depth, std::vector<Row>& out) const {
    for (const core::ModNode& node : nodes) {
        Row r;
        r.kind = node.isMod ? Row::Kind::Mod : Row::Kind::Pack;
        r.path = node.path;
        r.name = node.name;
        r.depth = depth;
        r.pack = !node.children.empty();
        r.expanded = r.pack && !closed_.count(core::toLower(node.path));
        if (const core::LoadOrderEntry* e = node.isMod ? entry(node.path) : nullptr) r.isNew = e->isNew;
        r.tick = tick(node);
        out.push_back(r);
        if (node.isMod) {
            addProblem(node.path, depth, out);
            addOptions(node, depth, out);
        }
        if (r.expanded) addRows(node.children, depth + 1, out);
    }
}

std::vector<ModList::Row> ModList::treeRows() const {
    std::vector<Row> out;
    addRows(tree_, 0, out);
    return out;
}

std::string ModList::fullName(const core::ModNode& node) const {
    // The packs it is in, outermost first: "Engstrom eXtended / Menu Colors".
    std::string out;
    for (size_t slash = node.path.find('/'); slash != std::string::npos; slash = node.path.find('/', slash + 1)) {
        if (const core::ModNode* pack = core::findModNode(tree_, node.path.substr(0, slash))) out += pack->name + " / ";
    }
    return out + node.name;
}

std::vector<ModList::Row> ModList::orderRows() const {
    std::vector<Row> out;
    for (const core::LoadOrderEntry& e : order_) {
        const core::ModNode* node = core::findModNode(tree_, e.path);
        if (!node || !node->children.empty()) continue;  // one holding mods goes with them
        Row r;
        r.path = node->path;
        r.name = fullName(*node);
        r.isNew = e.isNew;
        r.tick = tick(*node);
        out.push_back(r);
        addProblem(node->path, 0, out);
    }
    return out;
}

void ModList::toggle(const std::string& path) {
    const core::ModNode* node = core::findModNode(tree_, path);
    if (!node) return;
    if (node->isMod) {
        // It, and every mod inside it the same (but an experimental one is
        // only switched on by itself).
        core::LoadOrderEntry* e = entry(node->path);
        if (!e) return;
        const bool on = !e->enabled;
        e->enabled = on;
        std::vector<const core::ModNode*> mods;
        modsInside(*node, mods);
        for (const core::ModNode* m : mods) {
            if (core::LoadOrderEntry* inner = entry(m->path))
                inner->enabled = on && (inner->enabled || !m->mod.experimental);
        }
    } else {
        // Every mod inside: on, or off when all are (the experimental ones
        // aside: only switched on by themselves).
        std::vector<const core::ModNode*> mods;
        modsInside(*node, mods);
        const bool allOn = std::all_of(mods.begin(), mods.end(), [&](const core::ModNode* m) {
            const core::LoadOrderEntry* e = entry(m->path);
            return m->mod.experimental || (e && e->enabled);
        });
        for (const core::ModNode* m : mods) {
            if (core::LoadOrderEntry* e = entry(m->path)) e->enabled = !allOn && (e->enabled || !m->mod.experimental);
        }
    }
    resolve();
}

bool ModList::choose(const std::string& path, const std::string& option, int step) {
    const core::ModNode* node = core::findModNode(tree_, path);
    core::LoadOrderEntry* e = node && node->isMod ? entry(node->path) : nullptr;
    if (!e) return false;
    for (const core::ModOption& o : node->mod.options) {
        if (o.id != option) continue;
        const int n = int(o.choices.size());
        const int at = ((core::chosen(node->mod, e->choices, o.id) + step) % n + n) % n;
        e->choices[o.id] = o.choices[size_t(at)].id;
        resolve();
        return true;
    }
    return false;
}

bool ModList::expand(const std::string& path, bool open) {
    const core::ModNode* node = core::findModNode(tree_, path);
    if (!node || node->children.empty()) return false;
    const std::string key = core::toLower(node->path);
    if (open) return closed_.erase(key) > 0;
    return closed_.insert(key).second;
}

bool ModList::holdsMods(const std::string& path) const {
    const core::ModNode* node = core::findModNode(tree_, path);
    return node && !node->children.empty();
}

size_t ModList::listed() const {
    return size_t(
        std::count_if(order_.begin(), order_.end(), [&](const core::LoadOrderEntry& e) { return !holdsMods(e.path); }));
}

int ModList::move(size_t from, size_t to) {
    // The listed mods moved; the others put back before theirs.
    std::vector<core::LoadOrderEntry> listed, packs;
    for (const core::LoadOrderEntry& e : order_) (holdsMods(e.path) ? packs : listed).push_back(e);
    if (from >= listed.size() || to >= listed.size() || from == to) return -1;
    core::LoadOrderEntry moving = listed[from];
    listed.erase(listed.begin() + std::ptrdiff_t(from));
    listed.insert(listed.begin() + std::ptrdiff_t(to), moving);
    listed.insert(listed.end(), packs.begin(), packs.end());
    order_ = core::packsFirst(listed);
    resolve();
    return int(to);
}

bool ModList::changed() const {
    if (resolved_.loaded.size() != loaded_.size()) return true;
    for (size_t i = 0; i < loaded_.size(); ++i) {
        if (core::modKey(resolved_.loaded[i]) != loaded_[i]) return true;
    }
    return false;
}

bool ModList::unsaved() const {
    if (!file_) return !order_.empty();
    if (file_->size() != order_.size()) return true;
    for (size_t i = 0; i < order_.size(); ++i) {
        const core::LoadOrderEntry& a = order_[i];
        const core::LoadOrderEntry& b = (*file_)[i];
        if (a.isNew || core::toLower(a.path) != core::toLower(b.path) || a.enabled != b.enabled ||
            a.choices != b.choices)
            return true;
    }
    return false;
}

} // namespace frontend
