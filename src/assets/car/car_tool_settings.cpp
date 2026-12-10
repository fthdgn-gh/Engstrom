#include "assets/car/car_tool_settings.h"

#include "assets/frontend/high_scores.h"
#include "assets/frontend/profile_save.h"
#include "core/game_files.h"
#include "core/layers.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <mutex>
#include <sstream>

namespace assets {

namespace {

constexpr const char* kFolder = "plugins/J1CustomCars/";

// A line's key and value: apart by spaces or '=', a "quoted" value without
// its quotes; comments cut.
struct KeyValue {
    std::string key, value;
};

std::optional<KeyValue> splitLine(std::string line) {
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '"') quoted = !quoted;
        if (!quoted && (line[i] == '#' || line[i] == ';')) {
            line.resize(i);
            break;
        }
    }
    line = core::trim(line);
    if (line.empty()) return std::nullopt;
    const size_t end = line.find_first_of(" \t=");
    KeyValue kv;
    kv.key = core::toLower(line.substr(0, end));
    if (end != std::string::npos) {
        std::string value = core::trim(line.substr(end));
        if (!value.empty() && value.front() == '=') value = core::trim(value.substr(1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') value = value.substr(1, value.size() - 2);
        kv.value = value;
    }
    return kv;
}

std::optional<bool> parseBool(const std::string& word) {
    const std::string w = core::toLower(word);
    if (w == "true" || w == "1" || w == "yes") return true;
    if (w == "false" || w == "0" || w == "no") return false;
    return std::nullopt;
}

// Walks a file's blocks: `begin` opens one (its id the value), `end` closes
// it; `line(id, key, value)` for each line inside returns an error or "".
template <typename Line>
void readBlocks(const std::string& text, const std::string& source, const std::string& begin, const std::string& end,
                std::vector<std::string>* problems, const std::function<void(const std::string&)>& open, Line line) {
    std::istringstream in(text);
    bool inside = false;
    int number = 0;
    const auto problem = [&](const std::string& what) {
        if (problems) problems->push_back(source + " line " + std::to_string(number) + ": " + what);
    };
    for (std::string raw; std::getline(in, raw);) {
        ++number;
        if (!raw.empty() && raw.back() == '\r') raw.pop_back();
        const auto kv = splitLine(raw);
        if (!kv) continue;
        if (kv->key == begin) {
            if (kv->value.empty() || kv->value.find_first_of(" \t") != std::string::npos) {
                problem("a block without one id");
                inside = false;
                continue;
            }
            open(kv->value);
            inside = true;
        } else if (kv->key == end) {
            inside = false;
        } else if (!inside) {
            problem("\"" + kv->key + "\" outside a block");
        } else if (const std::string what = line(kv->key, kv->value); !what.empty()) {
            problem(what);
        }
    }
}

std::string readText(const core::GameFiles& files, const std::string& name) {
    const auto data = files.readLoose(std::string(kFolder) + name);
    return data ? std::string(data->begin(), data->end()) : std::string();
}

bool isStock(const std::vector<std::string>& stock, const std::string& id) {
    const std::string lower = core::toLower(id);
    return std::any_of(stock.begin(), stock.end(), [&](const std::string& s) { return core::toLower(s) == lower; });
}

} // namespace

std::vector<ToolCar> parseToolCars(const std::string& text, const std::string& source,
                                   std::vector<std::string>* problems) {
    std::vector<ToolCar> cars;
    readBlocks(
        text, source, "[begincar]", "[endcar]", problems,
        [&](const std::string& id) {
            cars.push_back({});
            cars.back().id = id;
        },
        [&](const std::string& key, const std::string& value) -> std::string {
            ToolCar& car = cars.back();
            if (key == "name") {
                car.name = value;
            } else if (key == "drive") {
                car.drive = parseDrive(value);
                if (!car.drive) return "Drive " + value + ": not FWD, RWD, 4WD or AWD";
            } else if (key == "careerunlockraces") {
                char* rest = nullptr;
                const long races = std::strtol(value.c_str(), &rest, 10);
                if (value.empty() || *rest || races < 0) return "CareerUnlockRaces " + value + ": not a count";
                car.careerUnlockRaces = int(races);
            } else if (key == "usedbycareerai") {
                car.usedByCareerAI = parseBool(value);
                if (!car.usedByCareerAI) return "UsedByCareerAI " + value + ": not true or false";
            } else {
                return "unknown setting " + key;
            }
            return {};
        });
    return cars;
}

std::vector<ToolManufacturer> parseToolManufacturers(const std::string& text, const std::string& source,
                                                     std::vector<std::string>* problems) {
    std::vector<ToolManufacturer> makes;
    readBlocks(
        text, source, "[beginmanufacturer]", "[endmanufacturer]", problems,
        [&](const std::string& id) { makes.push_back({id, id}); },
        [&](const std::string& key, const std::string& value) -> std::string {
            if (key != "name") return "unknown setting " + key;
            makes.back().name = value;
            return {};
        });
    return makes;
}

CarToolSettings readCarToolSettings(const core::GameFiles& files) {
    CarToolSettings s;
    std::vector<std::string> problems;
    s.customCars = parseToolCars(readText(files, "custom_cars.ini"), "custom_cars.ini", &problems);
    s.defaultCars = parseToolCars(readText(files, "default_cars.ini"), "default_cars.ini", &problems);
    // The makes: the install's, then each enabled mod's (a car imported
    // from a .j1car package brings its own), the first of an id kept.
    const auto addMakes = [&](const std::string& text, const std::string& source) {
        for (ToolManufacturer& m : parseToolManufacturers(text, source, &problems)) {
            const bool known =
                std::any_of(s.manufacturers.begin(), s.manufacturers.end(),
                            [&](const ToolManufacturer& k) { return core::toLower(k.id) == core::toLower(m.id); });
            if (!known) s.manufacturers.push_back(std::move(m));
        }
    };
    if (const auto own = files.findLoose(std::string(kFolder) + "custom_manufacturers.ini")) {
        if (const auto data = core::GameFiles::readFile(*own))
            addMakes({data->begin(), data->end()}, "custom_manufacturers.ini");
    }
    for (const core::GameFiles::ModFile& f : core::GameFiles::modFiles(kFolder)) {
        if (core::toLower(f.name) != "custom_manufacturers.ini") continue;
        if (const auto data = core::GameFiles::readFile(f.path))
            addMakes({data->begin(), data->end()}, f.mod + ": custom_manufacturers.ini");
    }
    for (const std::string& p : problems) core::logWarning("J1CustomCars " + p);
    return s;
}

void applyCarToolSettings(CarDefs& defs, const CarToolSettings& settings, const std::vector<std::string>& stock) {
    const auto apply = [&](const ToolCar& t, bool custom) {
        CarDef* car = nullptr;
        for (CarDef& c : defs.cars) {
            if (core::toLower(c.id) == core::toLower(t.id)) car = &c;
        }
        if (!car) return;  // (no block in cardefs.txt: not a car)
        if (isStock(stock, t.id) == custom) return;
        car->toolListed = car->toolListed || custom;
        if (custom && t.name) car->displayName = *t.name;
        if (t.drive) car->drive = *t.drive;
        if (t.careerUnlockRaces) car->careerUnlockRaces = *t.careerUnlockRaces;
        if (custom && t.usedByCareerAI) car->usedByCareerAI = *t.usedByCareerAI;
    };
    for (const ToolCar& t : settings.customCars) apply(t, true);
    for (const ToolCar& t : settings.defaultCars) apply(t, false);
    // An added car with no name anywhere: its id (as the tool).
    for (CarDef& c : defs.cars) {
        if (c.displayName.empty() && !isStock(stock, c.id)) c.displayName = c.id;
    }
}

std::optional<CarDefs> loadCarDefs(core::GameFiles& files) {
    const auto text = readCarDefsText(files);
    if (!text) return std::nullopt;
    CarDefs defs = parseCarDefs(*text);
    // The settings files and the table read once per install and mod set
    // (every car model loads the cars).
    struct Cached {
        std::string installDir;
        unsigned generation = 0;
        CarToolSettings settings;
        std::vector<std::string> stock;
    };
    static std::mutex lock;
    static std::optional<Cached> cached;
    {
        const std::lock_guard<std::mutex> guard(lock);
        if (!cached || cached->installDir != files.installDir() || cached->generation != core::layersGeneration()) {
            cached = Cached{files.installDir(), core::layersGeneration(), readCarToolSettings(files), stockCarIds()};
        }
        applyCarToolSettings(defs, cached->settings, cached->stock);
    }
    return defs;
}

std::vector<std::string> stockCarIds() {
    const std::vector<std::string> table = readNumberedList("car-table.toml");
    std::vector<std::string> ids;
    for (size_t i = 0; i < table.size() && i < kSavedCars; ++i) {  // (0 is NONE, a block too)
        if (!table[i].empty()) ids.push_back(table[i]);
    }
    return ids;
}

void addToolCarGroups(CarGroups& groups, const CarDefs& defs, const std::vector<std::string>& stock) {
    if (groups.empty()) return;
    for (const CarDef& car : defs.cars) {
        if (car.id.empty() || isStock(stock, car.id)) continue;
        const std::string id = core::toLower(car.id);
        bool listed = false;
        const auto same = [&](const std::string& c) { return core::toLower(c) == id; };
        for (std::vector<std::string>& group : groups) {
            listed = listed || std::any_of(group.begin(), group.end(), same);
            if (!car.arcade) group.erase(std::remove_if(group.begin(), group.end(), same), group.end());
        }
        // (J1CustomCars writes its cars into arcadeunlock.txt itself: one of
        // its cars in no group was taken out of the arcade by the player.)
        if (car.arcade && !listed && !car.toolListed) groups.back().push_back(car.id);
    }
}

void applyDrive(CarDynamics& dynamics, CarDef::Drive drive) {
    if (drive == CarDef::Drive::File) return;
    for (DynamicsWheel& w : dynamics.wheels) {
        const bool rear = w.id >= 2;
        w.drive = drive == CarDef::Drive::All || (rear == (drive == CarDef::Drive::Rear)) ? 1 : 0;
    }
}

} // namespace assets
