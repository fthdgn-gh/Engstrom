#include "frontend/flow.h"

#include "core/config_file.h"
#include "core/text.h"

#include <cstdlib>
#include <sstream>

namespace frontend {

namespace {

// "<move> [<target>]": what an action does.
Flow::Route parseRoute(const toml::node& node, const std::string& source) {
    const auto* text = node.as_string();
    if (!text) core::configError(node, source, "expected \"<move> [<target>]\"");
    std::istringstream words(text->get());
    std::string move, target, more;
    words >> move >> target >> more;
    move = core::toLower(move);
    const bool needsTarget = move != "close" && move != "quit";
    if (needsTarget && target.empty()) core::configError(node, source, "the move '" + move + "' needs a target");
    if (!more.empty() || (!needsTarget && !target.empty())) core::configError(node, source, "too many words");
    Flow::Route r;
    r.target = target;
    if (move == "goto") {
        r.move = Navigator::Move::SwitchTo;
    } else if (move == "reopen") {
        r.move = Navigator::Move::Reopen;
    } else if (move == "goto_after_exit") {
        r.move = Navigator::Move::SwitchAfterExit;
    } else if (move == "open") {
        r.move = Navigator::Move::Open;
    } else if (move == "close") {
        r.move = Navigator::Move::Close;
    } else if (move == "replace") {
        r.move = Navigator::Move::Replace;
    } else if (move == "overlay") {
        r.move = Navigator::Move::Overlay;
    } else if (move == "message") {
        r.kind = Flow::Route::Kind::Message;
    } else if (move == "quit") {
        r.kind = Flow::Route::Kind::Quit;
    } else {
        core::configError(node, source, "unknown move '" + move + "'");
    }
    return r;
}

} // namespace

std::string Flow::Entry::get(const std::string& key, const std::string& fallback) const {
    const auto it = settings.find(core::toLower(key));
    return it == settings.end() ? fallback : it->second;
}

float Flow::Entry::number(const std::string& key, float fallback) const {
    const std::string v = get(key);
    if (v.empty()) return fallback;
    char* end = nullptr;
    const float f = std::strtof(v.c_str(), &end);
    return end != v.c_str() ? f : fallback;
}

std::vector<std::string> Flow::Entry::list(const std::string& key) const {
    const auto it = lists.find(core::toLower(key));
    if (it != lists.end()) return it->second;
    const std::string v = get(key);
    return v.empty() ? std::vector<std::string>{} : std::vector<std::string>{v};
}

std::vector<std::string> Flow::Entry::list(const std::string& key, const std::string& target) const {
    const std::string lower = core::toLower(target);
    const std::string family = lower.substr(0, lower.find('-'));
    for (const std::string& k : {key + "." + lower, key + "." + family}) {
        if (lists.count(k) || settings.count(k)) return list(k);
    }
    return list(key);
}

void Flow::lock(const std::string& kind, const std::string& name, const std::string& action,
                const std::string& setting) {
    const std::string n = core::toLower(name);
    if (!setting.empty()) {
        locked_.insert("setting:" + n + ":" + core::toLower(setting));
    } else if (!action.empty()) {
        locked_.insert("route:" + n + ":" + core::toLower(action));
    } else {
        locked_.insert(core::toLower(kind) + ":" + n);
    }
}

void Flow::add(const std::string& text, const std::string& source, bool fromMod) {
    const toml::table file = core::parseConfig(text, source);
    for (const auto& [group, node] : file) {
        const bool isWindow = group.str() == "window";
        if (!isWindow && group.str() != "message") {
            core::configError(node, source,
                              "expected [window.<name>] or [message.<name>], not " + std::string(group.str()));
        }
        const auto* entries = node.as_table();
        if (!entries) core::configError(node, source, "expected [" + std::string(group.str()) + ".<name>]");
        for (const auto& [name, value] : *entries) {
            const auto* table = value.as_table();
            if (!table) core::configError(value, source, "expected a table of settings");
            const std::string id = core::toLower(std::string(name.str()));
            if (fromMod && locked_.count(std::string(isWindow ? "window:" : "message:") + id)) continue;
            Entry e;
            e.name = std::string(name.str());
            for (const auto& [key, setting] : *table) {
                const std::string k = core::toLower(std::string(key.str()));
                if (k == "on") {
                    const auto* actions = setting.as_table();
                    if (!actions) core::configError(setting, source, "expected on.<action> = \"<move> [<target>]\"");
                    for (const auto& [action, route] : *actions) {
                        const std::string a = core::toLower(std::string(action.str()));
                        if (fromMod && locked_.count("route:" + id + ":" + a)) continue;
                        routes_[id][a] = parseRoute(route, source);
                    }
                } else if (setting.is_array()) {
                    e.lists[k] = core::configList(setting);
                } else if (k == "target" && setting.is_table()) {
                    // Settings for a target or a family (Entry::list(key,
                    // target)): target.<name>.<key> = ..., kept as <key>.<name>.
                    for (const auto& [target, settings] : *setting.as_table()) {
                        const auto* own = settings.as_table();
                        if (!own) core::configError(settings, source, "expected target.<name>.<key> = ...");
                        for (const auto& [ownKey, value] : *own) {
                            const std::string tk = core::toLower(std::string(ownKey.str())) + "." +
                                                   core::toLower(std::string(target.str()));
                            if (value.is_array()) {
                                e.lists[tk] = core::configList(value);
                            } else if (value.is_table()) {
                                core::configError(value, source, "unexpected table " + tk);
                            } else {
                                e.settings[tk] = core::configText(value);
                            }
                        }
                    }
                } else if (setting.is_table()) {
                    core::configError(setting, source, "unexpected table " + k);
                } else {
                    e.settings[k] = core::configText(setting);
                }
            }
            if (e.settings.empty() && e.lists.empty()) continue;
            if (fromMod && isWindow) {
                // Locked settings stay the port's.
                const auto before = windows_.find(id);
                for (const std::string& lock : locked_) {
                    const std::string prefix = "setting:" + id + ":";
                    if (lock.compare(0, prefix.size(), prefix) != 0) continue;
                    const std::string key = lock.substr(prefix.size());
                    e.settings.erase(key);
                    if (before != windows_.end()) {
                        if (auto kept = before->second.settings.find(key); kept != before->second.settings.end())
                            e.settings[key] = kept->second;
                    }
                }
            }
            (isWindow ? windows_ : messages_)[id] = e;
        }
    }
}

std::optional<Flow::Route> Flow::route(const std::string& window, const std::string& action) const {
    const auto wi = routes_.find(core::toLower(window));
    if (wi == routes_.end()) return std::nullopt;
    const auto ai = wi->second.find(core::toLower(action));
    if (ai == wi->second.end()) return std::nullopt;
    return ai->second;
}

const Flow::Entry* Flow::window(const std::string& name) const {
    const auto it = windows_.find(core::toLower(name));
    return it == windows_.end() ? nullptr : &it->second;
}

const Flow::Entry* Flow::message(const std::string& name) const {
    const auto it = messages_.find(core::toLower(name));
    return it == messages_.end() ? nullptr : &it->second;
}

std::vector<std::string> Flow::windows() const {
    std::vector<std::string> out;
    for (const auto& [name, entry] : windows_) out.push_back(name);
    return out;
}

} // namespace frontend
