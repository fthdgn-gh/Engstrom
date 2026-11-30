#include "assets/car/performance_parts.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <cstdlib>
#include <sstream>

namespace assets {

const char* const kPartFiles[kPartCategories] = {"gearboxes.txt", "suspensions.txt", "exhausts.txt", "wheels.txt",
                                                 "nitros.txt",    "turbos.txt",      "brakes.txt",   "tyres.txt",
                                                 "ice.txt",       "induction.txt"};

const PerformancePart* PartCatalogue::find(PartCategory c, int index) const {
    const auto& list = of(c);
    if (index < 0 || list.empty()) return nullptr;
    return size_t(index) < list.size() ? &list[size_t(index)] : &list[0];
}

namespace {

int categoryOf(const std::string& type) {
    static const char* const names[kPartCategories] = {"SUSPENSION", "EXHAUST", "NITRO", "TURBO",     "WHEEL",
                                                       "BRAKE",      "TYRE",    "ICE",   "INDUCTION", "GEARBOX"};
    const std::string t = core::toUpper(type);
    for (int i = 0; i < kPartCategories; ++i) {
        if (t == names[i]) return i;
    }
    return -1;
}

} // namespace

void addParts(PartCatalogue& catalogue, const std::string& text, const std::string& name, const std::string& source) {
    std::istringstream in(text);
    int category = -1;
    PerformancePart part;
    int number = 0;
    const auto fail = [&](const std::string& what) {
        throw core::ParseError(name + " line " + std::to_string(number) + ": " + what);
    };
    for (std::string raw; std::getline(in, raw);) {
        ++number;
        const std::string line = core::trim(raw.substr(0, raw.find(';')));
        if (line.empty()) continue;
        std::istringstream words(line);
        std::string key;
        words >> key;
        const std::string k = core::toUpper(key);
        if (k == "[BEGINMOD]") {
            std::string type;
            words >> type;
            category = categoryOf(type);
            if (category < 0) fail("unknown part type " + type);
            part = PerformancePart{};
            part.source = source;
        } else if (k == "[ENDMOD]") {
            if (category < 0) fail("[EndMod] without [BeginMod]");
            catalogue.parts[size_t(category)].push_back(part);
            category = -1;
        } else if (category < 0) {
            continue;  // outside a block
        } else if (k == "LEVEL") {
            // The level: anything but these is Competition.
            std::string v;
            words >> v;
            v = core::toLower(v);
            part.level = v == "street" ? 0 : v == "sports" ? 1 : v == "prototype" ? 3 : 2;
        } else if (k == "SUPPLIER") {
            words >> part.supplier;
        } else if (k == "SHAPE") {
            words >> part.shape;
        } else if (k == "COST") {
            words >> part.cost;
        } else if (k == "PHYSICS") {
            for (float& r : part.rating) words >> r;
        } else if (k == "DATAVAL") {
            words >> part.value;
        } else if (k == "TEXT") {
            std::string rest;
            std::getline(words, rest);
            rest = core::trim(rest);
            if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"') rest = rest.substr(1, rest.size() - 2);
            part.text = rest;
        } else if (k == "UIONTEX") {
            words >> part.uiTexture;
        }
        // UIOFFTEX: not read by the shops.
    }
    if (category >= 0) fail("a part without [EndMod]");
}

} // namespace assets
