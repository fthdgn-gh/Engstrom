#include "core/sections.h"

#include <algorithm>
#include <deque>
#include <mutex>

namespace core {

namespace {

// A deque: sections handed out stay where they are as more are made.
std::deque<Section>& all() {
    static std::deque<Section> sections;
    return sections;
}

std::mutex& lock() {
    static std::mutex m;
    return m;
}

} // namespace

Section& section(const std::string& name) {
    const std::lock_guard<std::mutex> guard(lock());
    for (Section& s : all())
        if (s.name == name) return s;
    all().push_back({name, 0.0, 0});
    return all().back();
}

std::vector<Section> takeSections() {
    const std::lock_guard<std::mutex> guard(lock());
    std::vector<Section> out;
    for (Section& s : all()) {
        if (s.count == 0) continue;
        out.push_back(s);
        s.ms = 0.0;
        s.count = 0;
    }
    std::sort(out.begin(), out.end(), [](const Section& a, const Section& b) { return a.ms > b.ms; });
    return out;
}

} // namespace core
