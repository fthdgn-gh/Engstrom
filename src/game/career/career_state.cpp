#include "game/career/career_state.h"

#include "core/byte_reader.h"

namespace game::career {

int daysInMonth(int month) {
    // docs/formats/career.md, "What a career holds": no leap years.
    static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return kDays[((month % 12) + 12) % 12];
}

Date addDays(Date d, int days) {
    d.day += days;
    while (d.day >= daysInMonth(d.month)) {
        d.day -= daysInMonth(d.month);
        ++d.month;
    }
    return d;
}

std::string CarRecord::id() const {
    std::string n = core::fixedText(name.data(), name.size());
    const size_t at = n.size() >= 6 ? n.size() - 6 : std::string::npos;
    if (at != std::string::npos) {
        std::string tail = n.substr(at);
        for (char& c : tail) c = char(c >= 'a' && c <= 'z' ? c - 32 : c);
        if (tail == "_STOCK") n.resize(at);
    }
    return n;
}

} // namespace game::career
