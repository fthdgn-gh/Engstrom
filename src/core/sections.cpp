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
    return all().emplace_back(name);
}

std::vector<SectionTime> takeSections() {
    const std::lock_guard<std::mutex> guard(lock());
    std::vector<SectionTime> out;
    for (Section& s : all()) {
        const uint32_t count = s.count.exchange(0);
        const uint64_t micros = s.micros.exchange(0);
        if (count) out.push_back({s.name, double(micros) / 1000.0, count});
    }
    std::sort(out.begin(), out.end(), [](const SectionTime& a, const SectionTime& b) { return a.ms > b.ms; });
    return out;
}

} // namespace core
