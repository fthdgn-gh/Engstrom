#include "core/text.h"

#include <cstdint>

namespace core {

std::string trim(const std::string& s) {
    const char* space = " \t\r\n";
    const size_t first = s.find_first_not_of(space);
    if (first == std::string::npos) return {};
    return s.substr(first, s.find_last_not_of(space) - first + 1);
}

std::string withThousands(int value) {
    std::string digits = std::to_string(value < 0 ? -(long long)value : (long long)value);
    for (int i = int(digits.size()) - 3; i > 0; i -= 3) digits.insert(size_t(i), ",");
    return value < 0 ? "-" + digits : digits;
}

std::string toLower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    }
    return s;
}

std::string toUpper(std::string s) {
    for (char& c : s) {
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    }
    return s;
}

std::string latin1ToUtf8(const std::string& s, bool upper) {
    std::string out;
    out.reserve(s.size());
    for (const char ch : s) {
        unsigned c = static_cast<unsigned char>(ch);
        if (upper && c >= 'a' && c <= 'z') c -= 'a' - 'A';
        if (upper && c >= 0xe0 && c <= 0xfe && c != 0xf7) c -= 0x20;  // à..þ to À..Þ (not ÷)
        if (c < 0x80) {
            out += char(c);
        } else {
            out += char(0xc0 | (c >> 6));
            out += char(0x80 | (c & 0x3f));
        }
    }
    return out;
}

void forEachKeyValue(const std::string& text,
                     const std::function<void(const std::string&, const std::string&)>& onPair) {
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        const std::string line = text.substr(start, end - start);
        const size_t eq = line.find('=');
        if (eq != std::string::npos) onPair(trim(line.substr(0, eq)), trim(line.substr(eq + 1)));
        start = end + 1;
    }
}

namespace {

void appendUtf8(std::string& out, uint32_t c) {
    if (c < 0x80) {
        out += char(c);
    } else if (c < 0x800) {
        out += char(0xc0 | (c >> 6));
        out += char(0x80 | (c & 0x3f));
    } else if (c < 0x10000) {
        out += char(0xe0 | (c >> 12));
        out += char(0x80 | ((c >> 6) & 0x3f));
        out += char(0x80 | (c & 0x3f));
    } else {
        out += char(0xf0 | (c >> 18));
        out += char(0x80 | ((c >> 12) & 0x3f));
        out += char(0x80 | ((c >> 6) & 0x3f));
        out += char(0x80 | (c & 0x3f));
    }
}

} // namespace

std::vector<std::string> utf16Lines(const std::vector<uint8_t>& data) {
    std::vector<std::string> lines;
    std::string current;
    size_t i = 0;
    if (data.size() >= 2 && data[0] == 0xff && data[1] == 0xfe) i = 2;  // byte order mark
    for (; i + 1 < data.size(); i += 2) {
        uint32_t c = uint32_t(data[i]) | (uint32_t(data[i + 1]) << 8);
        if (c >= 0xd800 && c < 0xdc00 && i + 3 < data.size()) {  // a surrogate pair
            const uint32_t low = uint32_t(data[i + 2]) | (uint32_t(data[i + 3]) << 8);
            c = 0x10000 + ((c - 0xd800) << 10) + (low - 0xdc00);
            i += 2;
        }
        if (c == '\r') continue;
        if (c == '\n') {
            lines.push_back(current);
            current.clear();
            continue;
        }
        appendUtf8(current, c);
    }
    if (!current.empty()) lines.push_back(current);
    return lines;
}

std::vector<uint32_t> utf8ToCodes(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i++]);
        int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        uint32_t code = extra == 3 ? c & 0x07u : extra == 2 ? c & 0x0fu : extra == 1 ? c & 0x1fu : c;
        for (; extra > 0 && i < s.size(); --extra, ++i) code = (code << 6) | (static_cast<unsigned char>(s[i]) & 0x3fu);
        out.push_back(code);
    }
    return out;
}

} // namespace core
