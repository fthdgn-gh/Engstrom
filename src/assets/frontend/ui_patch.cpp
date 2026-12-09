#include "assets/frontend/ui_patch.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/layers.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <vector>

namespace assets {

namespace {

std::vector<std::string> words(const std::string& line) {
    std::istringstream in(line);
    std::vector<std::string> out;
    for (std::string w; in >> w;) out.push_back(w);
    return out;
}

bool isFont(const std::string& key) {
    const std::string k = core::toLower(key);
    return k == "font" || k == "highfont";
}

// `key` set to `lines` (each a property's words) in `e`.
void setProperty(UiElement& e, const std::string& key, const std::vector<std::string>& lines) {
    std::vector<UiProperty> made;
    for (const std::string& line : lines) {
        UiProperty p;
        p.key = key;
        p.values = words(line);
        // A font's colour alone: its name as the element had it.
        if (isFont(key) && !p.values.empty() && std::isdigit(static_cast<unsigned char>(p.values[0][0]))) {
            const UiProperty* was = e.find(key);
            if (!was || was->values.empty()) continue;  // no font to colour
            p.values.insert(p.values.begin(), was->values[0]);
        }
        made.push_back(std::move(p));
    }
    // In place of the key's first line, the others gone.
    std::vector<UiProperty> out;
    bool placed = false;
    for (UiProperty& p : e.properties) {
        if (core::toLower(p.key) != core::toLower(key)) {
            out.push_back(std::move(p));
        } else if (!placed) {
            out.insert(out.end(), made.begin(), made.end());
            placed = true;
        }
    }
    if (!placed) out.insert(out.end(), made.begin(), made.end());
    e.properties = std::move(out);
}

void applyTable(UiWindow& window, const toml::table& elements) {
    for (const auto& [id, node] : elements) {
        const toml::table* props = node.as_table();
        if (!props) continue;
        const std::string want = core::toLower(std::string(id.str()));
        for (UiElement& e : window.elements) {
            if (core::toLower(e.id) != want) continue;
            for (const auto& [key, value] : *props) {
                setProperty(
                    e, std::string(key.str()),
                    value.is_array() ? core::configList(value) : std::vector<std::string>{core::configText(value)});
            }
        }
    }
}

// [recolour]: each colour (ARGB, as the files write it) swapped for
// another wherever an element has it: Colour, VertexColour, Font, HighFont.
void recolour(UiWindow& window, const toml::table& swaps) {
    std::vector<std::pair<std::vector<std::string>, std::vector<std::string>>> pairs;
    for (const auto& [from, to] : swaps) {
        std::vector<std::string> a = words(std::string(from.str())), b = words(core::configText(to));
        if (a.size() == 4 && b.size() == 4) pairs.emplace_back(std::move(a), std::move(b));
    }
    if (pairs.empty()) return;
    for (UiElement& e : window.elements) {
        for (UiProperty& p : e.properties) {
            const std::string k = core::toLower(p.key);
            const size_t at = k == "colour" ? 0 : (k == "vertexcolour" || isFont(k)) ? 1 : std::string::npos;
            if (at == std::string::npos || p.values.size() < at + 4) continue;
            for (const auto& [a, b] : pairs) {
                if (!std::equal(a.begin(), a.end(), p.values.begin() + std::ptrdiff_t(at))) continue;
                std::copy(b.begin(), b.end(), p.values.begin() + std::ptrdiff_t(at));
                break;
            }
        }
    }
}

void apply(UiWindow& window, const std::string& name, const toml::table& file) {
    if (const toml::table* swaps = file["recolour"].as_table()) recolour(window, *swaps);
    for (const std::string& which : {std::string("*"), core::toLower(name)}) {
        for (const auto& [windowName, node] : file) {
            if (core::toLower(std::string(windowName.str())) != which) continue;
            if (const toml::table* elements = node.as_table()) applyTable(window, *elements);
        }
    }
}

} // namespace

void patchUiWindow(UiWindow& window, const std::string& name, const std::string& text, const std::string& source) {
    apply(window, name, core::parseConfig(text, source));
}

void patchUiWindow(UiWindow& window, const std::string& name) {
    // The layers' files, parsed once each time the mods change.
    static std::vector<toml::table> files;
    static unsigned readIn = ~0u;
    if (readIn != core::layersGeneration()) {
        files.clear();
        for (const core::GameFiles::ConfigText& f : core::GameFiles::readConfigLayers("ui.toml")) {
            try {
                files.push_back(core::parseConfig(f.text, f.source));
            } catch (const std::exception& e) {
                core::logWarning(e.what());
            }
        }
        readIn = core::layersGeneration();
    }
    for (const toml::table& file : files) apply(window, name, file);
}

} // namespace assets
