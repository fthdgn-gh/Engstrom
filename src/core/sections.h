#pragma once

// Named stretches of code timed where they run and summed until read: for
// finding where a frame's time goes on a slow target from its log alone
// (play's and the menus' frame lines print the busiest). A section is found
// by name once per place in the code:
//
//     static core::Section& decode = core::section("movie: decode");
//     const core::SectionTimer timer(decode);
//
// Any thread may time a section (the sums are atomic). Timed only while the
// log's diagnostics are on (core/log.h; never in a release).

#include "core/log.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace core {

struct Section {
    explicit Section(std::string n) : name(std::move(n)) {}
    std::string name;
    std::atomic<uint64_t> micros{0};
    std::atomic<uint32_t> count{0};
};

// A section's time since the last takeSections().
struct SectionTime {
    std::string name;
    double ms = 0.0;
    uint32_t count = 0;
};

// The section of the name, made on first use; it lives as long as the program.
Section& section(const std::string& name);

// The sections that took time since the last call, busiest first, then
// counted afresh.
std::vector<SectionTime> takeSections();

class SectionTimer {
public:
    explicit SectionTimer(Section& s) : section_(diagnosticsOn() ? &s : nullptr) {
        if (section_) start_ = std::chrono::steady_clock::now();
    }
    ~SectionTimer() {
        if (!section_) return;
        const auto spent = std::chrono::steady_clock::now() - start_;
        section_->micros += uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(spent).count());
        ++section_->count;
    }
    SectionTimer(const SectionTimer&) = delete;
    SectionTimer& operator=(const SectionTimer&) = delete;

private:
    Section* section_;  // none: not timed
    std::chrono::steady_clock::time_point start_;
};

} // namespace core
