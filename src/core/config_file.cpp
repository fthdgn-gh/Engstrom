#define TOML_IMPLEMENTATION
#include "core/config_file.h"

#include "core/byte_reader.h"

#include <sstream>

namespace core {

namespace {

std::string where(const std::string& source, const toml::source_region& region) {
    return region.begin.line ? source + " line " + std::to_string(region.begin.line) : source;
}

} // namespace

toml::table parseConfig(const std::string& text, const std::string& source) {
    try {
        return toml::parse(text, source);
    } catch (const toml::parse_error& e) {
        throw ParseError(where(source, e.source()) + ": " + std::string(e.description()));
    }
}

void configError(const toml::node& node, const std::string& source, const std::string& why) {
    throw ParseError(where(source, node.source()) + ": " + why);
}

std::string configText(const toml::node& node) {
    if (const auto* s = node.as_string()) return s->get();
    if (const auto* i = node.as_integer()) return std::to_string(i->get());
    if (const auto* b = node.as_boolean()) return b->get() ? "true" : "false";
    if (const auto* f = node.as_floating_point()) {
        std::ostringstream out;
        out << f->get();
        return out.str();
    }
    return {};
}

std::vector<std::string> configList(const toml::node& node) {
    std::vector<std::string> out;
    if (const auto* array = node.as_array()) {
        for (const auto& item : *array) out.push_back(configText(item));
    } else {
        out.push_back(configText(node));
    }
    return out;
}

} // namespace core
