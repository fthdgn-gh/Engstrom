#pragma once

// Named stretches of code timed where they run and summed until read: for
// finding where a frame's time goes on a slow target from its log alone
// (play's and the menus' frame lines print the busiest). A section is found
// by name once per place in the code:
//
//     static core::Section& decode = core::section("movie: decode");
//     const core::SectionTimer timer(decode);
//
// Timed on one thread at a time per section (sums are not atomic).

#include <chrono>
#include <string>
#include <vector>

namespace core {

struct Section {
    std::string name;
    double ms = 0.0;
    unsigned long count = 0;
};

// The section of the name, made on first use; it lives as long as the program.
Section& section(const std::string& name);

// The sections that took time since the last call, busiest first, then
// counted afresh.
std::vector<Section> takeSections();

class SectionTimer {
public:
    explicit SectionTimer(Section& s) : section_(s), start_(std::chrono::steady_clock::now()) {}
    ~SectionTimer() {
        section_.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_).count();
        ++section_.count;
    }
    SectionTimer(const SectionTimer&) = delete;
    SectionTimer& operator=(const SectionTimer&) = delete;

private:
    Section& section_;
    std::chrono::steady_clock::time_point start_;
};

} // namespace core
