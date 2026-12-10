#include "assets/car/car_defs.h"

#include "core/game_files.h"
#include "core/text.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <sstream>

namespace assets {

namespace {

// Splits a line into words; "quoted text" counts as one word.
std::vector<std::string> words(const std::string& line) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
        if (i >= line.size()) break;
        if (line[i] == '"') {
            const size_t end = line.find('"', i + 1);
            out.push_back(line.substr(i + 1, end == std::string::npos ? std::string::npos : end - i - 1));
            i = end == std::string::npos ? line.size() : end + 1;
        } else {
            const size_t end = line.find_first_of(" \t", i);
            out.push_back(line.substr(i, end == std::string::npos ? std::string::npos : end - i));
            i = end == std::string::npos ? line.size() : end;
        }
    }
    return out;
}

void readColour(const std::vector<std::string>& w, float rgb[3], float* shine) {
    for (int i = 0; i < 3; ++i) rgb[i] = w.size() > size_t(i + 1) ? std::strtof(w[i + 1].c_str(), nullptr) / 255.0f : 0;
    if (shine && w.size() > 4) *shine = std::strtof(w[4].c_str(), nullptr);
}

} // namespace

const CarDef* CarDefs::find(const std::string& id) const {
    const std::string want = core::toLower(id);
    for (const CarDef& c : cars) {
        if (core::toLower(c.id) == want) return &c;
    }
    return nullptr;
}

std::vector<std::pair<std::string, Paint>> parseCarCollectionList(const std::vector<uint8_t>& data) {
    std::vector<std::pair<std::string, Paint>> out;
    std::istringstream text(std::string(data.begin(), data.end()));
    Paint paint;
    std::string car;
    for (std::string raw; std::getline(text, raw);) {
        std::istringstream line(core::trim(raw));
        std::vector<std::string> w;
        for (std::string word; line >> word;) w.push_back(word);
        if (w.empty() || w[0][0] == ';') continue;
        if (w[0] == "BeginCar" && w.size() > 1) {
            car = w[1];
            paint = Paint{};  // white, black metallic, white pearlescent until set
            std::fill(paint.base, paint.base + 3, 1.0f);
            std::fill(paint.pearlescent, paint.pearlescent + 3, 1.0f);
            paint.metallicShine = 0.5f;
            paint.pearlescentShine = 0.1f;
        } else if (w[0] == "BaseColour") {
            readColour(w, paint.base, nullptr);
            std::copy(paint.base, paint.base + 3, paint.pearlescent);
        } else if (w[0] == "MetallicColour") {
            readColour(w, paint.metallic, nullptr);
        } else if (w[0] == "PearlescentColour") {
            readColour(w, paint.pearlescent, nullptr);
        } else if (w[0] == "EndCar" && !car.empty()) {
            out.emplace_back(car, paint);
            car.clear();
        }
    }
    return out;
}

std::map<std::string, Paint> parseCarCollection(const std::vector<uint8_t>& data) {
    std::map<std::string, Paint> out;
    for (auto& [car, paint] : parseCarCollectionList(data)) out[core::toLower(car)] = paint;
    return out;
}

CarDefs parseCarDefs(const std::vector<uint8_t>& data) {
    CarDefs defs;
    std::istringstream text(std::string(data.begin(), data.end()));
    CarDef* car = nullptr;
    Paint* paint = nullptr;
    std::string lastComment;  // paint blocks are named by the ";;name;;" line above them

    for (std::string raw; std::getline(text, raw);) {
        const std::string line = core::trim(raw);
        if (line.empty()) continue;
        if (line[0] == ';') {
            std::string c = line;
            while (!c.empty() && c.front() == ';') c.erase(c.begin());
            while (!c.empty() && c.back() == ';') c.pop_back();
            lastComment = core::trim(c);
            continue;
        }
        const std::vector<std::string> w = words(line.substr(0, line.find(';')));
        if (w.empty()) continue;
        const std::string& key = w[0];

        if (key == "[BeginCar]") {
            defs.cars.emplace_back();
            car = &defs.cars.back();
            if (w.size() > 1) car->id = w[1];
            if (w.size() > 2) car->displayName = w[2];
        } else if (key == "[EndCar]") {
            car = nullptr;
        } else if (key == "[BeginColour]") {
            defs.paints.emplace_back();
            paint = &defs.paints.back();
            paint->name = lastComment;
        } else if (key == "[EndColour]") {
            paint = nullptr;
        } else if (key == "[DialColour]") {
            DialColour d;
            for (int i = 0; i < 3; ++i) {
                d.panel[i] = w.size() > size_t(i + 1) ? std::strtof(w[size_t(i) + 1].c_str(), nullptr) / 255.0f : 0;
                d.text[i] = w.size() > size_t(i + 4) ? std::strtof(w[size_t(i) + 4].c_str(), nullptr) / 255.0f : 0;
            }
            defs.dialColours.push_back(d);
        } else if (paint) {
            if (key == "BaseColour") readColour(w, paint->base, nullptr);
            if (key == "MetallicColour") readColour(w, paint->metallic, &paint->metallicShine);
            if (key == "PearlescentColour") readColour(w, paint->pearlescent, &paint->pearlescentShine);
        } else if (car) {
            if (key == "MANUFACTURER" && w.size() > 1) {
                car->manufacturer = w[1];
                if (w.size() > 2) car->country = w[2];
            } else if (key == "VALUE" && w.size() > 1) {
                car->value = std::atoi(w[1].c_str());
            } else if (key == "STATE" && w.size() > 1) {
                car->soldUsed = core::toUpper(w[1]) != "NEW";
            } else if (key == "STANDARD" && w.size() > 2) {
                car->standardParts[w[1]] = w[2];
            } else if (key == "STANDARDWHEELS" && w.size() > 1) {
                car->standardWheels = w[1];
            } else if (key == "STANDARDEXHAUST" && w.size() > 1) {
                car->standardExhaust = w[1];
            } else if (key == "CUSTOM" && w.size() > 2) {
                car->customParts.push_back({w[1], w[2], w.size() > 3 ? w[3] : std::string()});
            } else if (key == "ALLOW_NONE" && w.size() > 1) {
                car->allowNone.insert(w[1]);
            } else if (key == "MAXDROPHEIGHT" && w.size() > 1) {
                car->maxDropHeight = std::strtof(w[1].c_str(), nullptr);
            } else if (key == "STOCKTURBO") {
                car->stockTurbo = true;
            } else if (key == "ENGINE_SOUND" && w.size() > 1) {
                car->engineSound = w[1];
            } else if (key == "BORROW" && w.size() > 1) {
                car->borrow.push_back(w[1]);
            } else if (key == "DRIVE" && w.size() > 1) {
                if (const auto drive = parseDrive(w[1])) car->drive = *drive;
            } else if (key == "CAREERUNLOCKRACES" && w.size() > 1) {
                car->careerUnlockRaces = std::max(0, std::atoi(w[1].c_str()));
            } else if (key == "USEDBYCAREERAI" && w.size() > 1) {
                car->usedByCareerAI = core::toUpper(w[1]) == "TRUE";
            } else if (key == "ARCADE" && w.size() > 1) {
                car->arcade = core::toUpper(w[1]) != "FALSE";
            }
        }
    }
    // A car again (a mod's, after the game's): it replaces the first, in
    // the first's place.
    std::vector<CarDef> cars;
    for (CarDef& c : defs.cars) {
        auto same = std::find_if(cars.begin(), cars.end(),
                                 [&](const CarDef& o) { return core::toLower(o.id) == core::toLower(c.id); });
        if (same != cars.end() && !c.id.empty()) {
            *same = std::move(c);
        } else {
            cars.push_back(std::move(c));
        }
    }
    defs.cars = std::move(cars);
    return defs;
}

std::optional<CarDef::Drive> parseDrive(const std::string& word) {
    const std::string w = core::toUpper(word);
    if (w == "FWD") return CarDef::Drive::Front;
    if (w == "RWD") return CarDef::Drive::Rear;
    if (w == "4WD" || w == "AWD") return CarDef::Drive::All;
    return std::nullopt;
}

std::optional<std::vector<uint8_t>> readCarDefsText(core::GameFiles& files) {
    std::optional<std::vector<uint8_t>> text = files.read("cardefs.txt");
    if (!text) return text;
    for (const core::GameFiles::ModFile& f : core::GameFiles::modFiles("cardefs")) {
        const auto more = core::GameFiles::readFile(f.path);
        if (!more) continue;
        text->push_back('\n');
        text->insert(text->end(), more->begin(), more->end());
        text->push_back('\n');
    }
    return text;
}

const char* const kVisualSlotNames[kVisualSlots] = {"FBUMP",      "RBUMP",      "BONNET",  "SPOILER", "SKIRT",
                                                    "HEADLIGHTS", "REARLIGHTS", "WMIRROR", "DECAL"};

PartList partList(const CarDef& car, int slot) {
    PartList list;
    if (slot < 0 || slot >= kVisualSlots) return list;
    const std::string name = kVisualSlotNames[slot];
    const auto standard = car.standardParts.find(name);
    if (standard != car.standardParts.end()) {
        list.meshes.push_back(standard->second);
        list.firstIsStandard = core::toLower(standard->second) != "none";
    }
    for (const CarPart& p : car.customParts) {
        if (p.slot == name) list.meshes.push_back(p.mesh);
    }
    list.allowNone = car.allowNone.count(name) > 0;
    return list;
}

std::vector<std::array<float, 3>> parseNeonColours(const std::vector<uint8_t>& data) {
    return parseColourList(data, "[NeonColour]");
}

std::vector<std::array<float, 3>> parseColourList(const std::vector<uint8_t>& data, const std::string& wanted) {
    const std::string lowerWanted = core::toLower(wanted);
    std::vector<std::array<float, 3>> out;
    std::istringstream in(std::string(data.begin(), data.end()));
    for (std::string line; std::getline(in, line);) {
        line = line.substr(0, line.find(';'));
        std::istringstream words(line);
        std::string key;
        if (!(words >> key) || core::toLower(key) != lowerWanted) continue;
        std::array<float, 3> c{};
        if (words >> c[0] >> c[1] >> c[2]) out.push_back(c);
    }
    return out;
}

} // namespace assets
