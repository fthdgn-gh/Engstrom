#include "assets/frontend/ui_window.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <cstdint>
#include <cstdlib>
#include <sstream>

namespace assets {

namespace {

bool same(const std::string& a, const std::string& b) {
    return core::toLower(a) == core::toLower(b);
}

} // namespace

const UiProperty* UiElement::find(const std::string& key) const {
    for (const UiProperty& p : properties) {
        if (same(p.key, key)) return &p;
    }
    return nullptr;
}

const UiElement* UiWindow::find(const std::string& id) const {
    for (const UiElement& e : elements) {
        if (same(e.id, id)) return &e;
    }
    return nullptr;
}

UiWindow parseUiWindow(const std::string& text, const std::string& name) {
    UiWindow window;
    std::istringstream in(text);
    std::string line;
    UiElement* open = nullptr;
    int lineNumber = 0;
    const auto fail = [&](const std::string& what) {
        throw core::ParseError(name + ":" + std::to_string(lineNumber) + ": " + what);
    };
    while (std::getline(in, line)) {
        ++lineNumber;
        const std::string trimmed = core::trim(line);
        if (trimmed.empty() || trimmed.rfind(";;", 0) == 0) continue;
        std::istringstream words(trimmed);
        std::string key;
        words >> key;
        std::vector<std::string> values;
        for (std::string w; words >> w;) values.push_back(w);

        if (same(key, "NextStringID")) {
            if (!values.empty()) window.nextStringId = std::atoi(values[0].c_str());
        } else if (same(key, "[BeginUI]")) {
            continue;
        } else if (same(key, "[EndUI]") && !open) {
            break;
        } else if (key.size() > 5 && same(key.substr(0, 5), "Begin") && !open) {
            if (values.size() < 5) fail("an element without an id and a rectangle");
            UiElement e;
            e.type = key.substr(5);
            e.id = values[0];
            e.x = std::strtof(values[1].c_str(), nullptr);
            e.y = std::strtof(values[2].c_str(), nullptr);
            e.width = std::strtof(values[3].c_str(), nullptr);
            e.height = std::strtof(values[4].c_str(), nullptr);
            window.elements.push_back(e);
            open = &window.elements.back();
        } else if (key.size() > 3 && same(key.substr(0, 3), "End") && open) {
            if (!same(key.substr(3), open->type)) fail(key + " closes a " + open->type);
            open = nullptr;
        } else if (open) {
            open->properties.push_back({key, values});
        } else {
            fail("'" + key + "' outside an element");
        }
    }
    if (open) fail(open->type + " " + open->id + " not closed");
    return window;
}

std::vector<std::string> parseUiCaptions(const std::vector<uint8_t>& data) {
    std::vector<std::string> lines = core::utf16Lines(data);
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i] == "END") {
            lines.resize(i);
            break;
        }
    }
    return lines;
}

} // namespace assets
