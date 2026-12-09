#include "core/version.h"

#include <cstdlib>
#include <vector>

namespace core {

namespace {

std::vector<long> parts(const std::string& v) {
    std::vector<long> out;
    size_t from = 0;
    while (from <= v.size()) {
        const size_t dot = v.find('.', from);
        const std::string part = v.substr(from, dot == std::string::npos ? std::string::npos : dot - from);
        out.push_back(std::strtol(part.c_str(), nullptr, 10));
        if (dot == std::string::npos) break;
        from = dot + 1;
    }
    return out;
}

} // namespace

const std::string& engstromVersion() {
    static const std::string version = ENGSTROM_VERSION;
    return version;
}

int compareVersions(const std::string& a, const std::string& b) {
    const std::vector<long> x = parts(a), y = parts(b);
    for (size_t i = 0; i < x.size() || i < y.size(); ++i) {
        const long p = i < x.size() ? x[i] : 0, q = i < y.size() ? y[i] : 0;
        if (p != q) return p < q ? -1 : 1;
    }
    return 0;
}

} // namespace core
