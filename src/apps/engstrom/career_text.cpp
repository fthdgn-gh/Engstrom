#include "career_text.h"

#include "assets/frontend/languages.h"

#include <algorithm>
#include <cstdlib>

namespace engstrom {

namespace {

std::string lineOf(const std::vector<std::string>& strings, int n) {
    return n >= 0 && size_t(n) < strings.size() ? strings[size_t(n)] : std::string();
}

} // namespace

int careerClassLow(int carClass) {
    static const int kLow[8] = {800, 700, 600, 500, 400, 300, 200, 0};
    return kLow[std::clamp(carClass, 0, 7)];
}

int careerClassHigh(int carClass) {
    static const int kHigh[8] = {1200, 799, 699, 599, 499, 399, 299, 199};
    return kHigh[std::clamp(carClass, 0, 7)];
}

std::string careerMoney(int value) {
    // docs/formats/career.md, "The screens": thousands by ',' ('.' in French
    // and Italian), the dollar first (last in French).
    const std::string out = careerThousands(value);
    return assets::language().dollarLast ? out + " $" : "$" + out;
}

std::string careerThousands(int value) {
    const std::string& separator = assets::language().thousands;
    const std::string digits = std::to_string(std::abs(value));
    std::string out;
    for (size_t i = 0; i < digits.size(); ++i) {
        if (i > 0 && (digits.size() - i) % 3 == 0) out += separator;
        out += digits[i];
    }
    if (value < 0) out = "-" + out;
    return out;
}

std::string careerDate(const game::career::Date& date, const std::vector<std::string>& strings) {
    const std::string& lang = assets::language().id;
    const int day = date.day + 1;
    std::string out = std::to_string(day);
    if (lang == "italian") {
        if (day == 1) out += lineOf(strings, 40);
    } else if (lang == "french") {
        if (day == 1) out += "er";
    } else if (lang == "spanish") {
        out += " de ";
    } else if (assets::language().plainDates) {
        // (A mod's language without ordinals.)
    } else {
        // Lines 37..40: st, nd, rd, th; 11..14 th.
        const int ones = day % 10;
        out += lineOf(strings, day >= 11 && day <= 14 ? 40 : ones >= 1 && ones <= 3 ? 36 + ones : 40);
    }
    return out + " " + lineOf(strings, 128 + ((date.month % 12) + 12) % 12);
}

const char* careerLeaderTexture(int crew) {
    static const char* const kLeaders[game::career::kCrews] = {
        "ui_crewmember_00", "ui_leader_tk",     "ui_leader_biggi", "ui_leader_shystie", "ui_leader_maria",
        "ui_leader_jack",   "ui_leader_melody", "ui_leader_poppa", "ui_leader_carlos"};
    return crew >= 0 && crew < game::career::kCrews ? kLeaders[crew] : kLeaders[0];
}

} // namespace engstrom
