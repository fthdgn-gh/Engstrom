#include "game/career/career_data.h"

#include "assets/car/car_dynamics.h"
#include "assets/car/car_tool_settings.h"
#include "assets/frontend/high_scores.h"
#include "core/config_file.h"
#include "core/game_files.h"
#include "core/text.h"
#include "game/race/car_looks.h"
#include "game/race/car_value.h"
#include "game/race/elimination.h"
#include "game/race/fitted_parts.h"

#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <sstream>
#include <stdexcept>

namespace game::career {

namespace {

std::string readText(core::GameFiles& files, const std::string& name) {
    auto data = files.read(name);
    if (!data) throw std::runtime_error("no " + name + " in scripts.dat");
    return std::string(data->begin(), data->end());
}

int indexIn(const std::vector<std::string>& list, const std::string& word) {
    const std::string want = core::toLower(word);
    for (size_t i = 0; i < list.size(); ++i) {
        if (core::toLower(list[i]) == want) return int(i);
    }
    return 0;
}

uint32_t argb(const float rgb[3]) {
    auto c = [](float v) { return uint32_t(std::lround(std::fmin(std::fmax(v, 0.0f), 1.0f) * 255.0f)); };
    return 0xff000000u | c(rgb[0]) << 16 | c(rgb[1]) << 8 | c(rgb[2]);
}
uint32_t argb255(const std::array<float, 3>& rgb) {
    const float f[3] = {rgb[0] / 255.0f, rgb[1] / 255.0f, rgb[2] / 255.0f};
    return argb(f);
}

template <size_t N, class T>
void readArray(const toml::table& t, const char* key, std::array<T, N>& out) {
    const toml::array* a = t[key].as_array();
    if (!a) return;
    for (size_t i = 0; i < N && i < a->size(); ++i) {
        if (auto v = (*a)[i].value<double>()) out[i] = T(*v);
    }
}

// The power of each car of the table with given parts, from its dynamics
// file: loaded once per car, then one copy per query (game::applyParts and
// game::carPower). Answers are kept by car and the parts that change the
// engine.
class PowerTable {
public:
    PowerTable(std::string installDir, std::shared_ptr<const PartsData> parts)
        : installDir_(std::move(installDir)), parts_(std::move(parts)) {}

    void setCar(int index, const std::string& id) {
        if (size_t(index) >= ids_.size()) {
            ids_.resize(size_t(index) + 1);
            dynamics_.resize(size_t(index) + 1);
            tried_.resize(size_t(index) + 1);
        }
        ids_[size_t(index)] = id;
    }

    float power(int car, const std::array<int8_t, kSlots>& slots, float chip) {
        if (car <= 0 || size_t(car) >= ids_.size()) return 0;
        using C = assets::PartCategory;
        uint32_t chipBits = 0;
        std::memcpy(&chipBits, &chip, sizeof chipBits);
        const uint64_t key = (uint64_t(car * 1000000 + (slots[size_t(C::Exhaust)] + 1) * 10000 +
                                       (slots[size_t(C::Induction)] + 1) * 100 + (slots[size_t(C::Turbo)] + 1))
                              << 32) |
                             chipBits;
        std::lock_guard<std::mutex> lock(mutex_);
        if (auto known = cache_.find(key); known != cache_.end()) return known->second;
        const assets::CarDynamics* stock = dynamics(car);
        float p = 0;
        if (stock) {
            FittedParts fitted;
            for (int c = 0; c < kSlots; ++c) fitted.slot[size_t(c)] = slots[size_t(c)];
            fitted.chip = chip;
            assets::CarDynamics d = *stock;
            physics::VehicleUpgrades upgrades;
            const assets::CarDef* def = parts_->carDefs.find(ids_[size_t(car)]);
            applyParts(fitted, parts_->catalogue, def && def->stockTurbo, d, upgrades);
            p = carPower(d, upgrades.turbo);
        }
        return cache_[key] = p;
    }

    std::vector<assets::GearboxVariant> gearboxes(int car) {
        std::lock_guard<std::mutex> lock(mutex_);
        const assets::CarDynamics* d = dynamics(car);
        return d ? d->gearboxes : std::vector<assets::GearboxVariant>{};
    }

    // 0 FWD, 1 RWD, 2 4WD by the car's cornering class (as the car screens).
    int drive(int car) {
        std::lock_guard<std::mutex> lock(mutex_);
        const assets::CarDynamics* d = dynamics(car);
        if (!d) return 0;
        const float c = carCornering(ids_[size_t(car)], *d);
        return c > 1.05f ? 2 : c < 0.975f ? 1 : 0;
    }

private:
    const assets::CarDynamics* dynamics(int car) {
        if (car <= 0 || size_t(car) >= ids_.size()) return nullptr;
        auto& slot = dynamics_[size_t(car)];
        if (!slot && !tried_[size_t(car)]) {
            tried_[size_t(car)] = true;
            if (!files_) {
                files_ = std::make_unique<core::GameFiles>(installDir_);
                files_->mount("scripts.dat");
            }
            const std::string name = "dynamic_" + core::toLower(ids_[size_t(car)]) + ".txt";
            if (auto text = files_->read(name)) {
                slot = std::make_unique<assets::CarDynamics>(
                    assets::parseCarDynamics(std::string(text->begin(), text->end()), name));
                if (const assets::CarDef* def = parts_ ? parts_->carDefs.find(ids_[size_t(car)]) : nullptr)
                    assets::applyDrive(*slot, def->drive);
            }
        }
        return slot.get();
    }

    std::string installDir_;
    std::shared_ptr<const PartsData> parts_;
    std::unique_ptr<core::GameFiles> files_;
    std::vector<std::string> ids_;
    std::vector<std::unique_ptr<assets::CarDynamics>> dynamics_;
    std::vector<bool> tried_;
    std::map<uint64_t, float> cache_;
    std::mutex mutex_;
};

RouteRef routeRef(const assets::CareerRoute& r, const std::vector<std::string>& routes) {
    // docs/formats/career.md, "cmscrews.txt": by the route's world name.
    const std::string want = core::toLower(r.world);
    for (size_t i = 1; i < routes.size(); ++i) {
        if (core::toLower(routes[i]) == want) return {int(i), r.km};
    }
    return {0, r.km};
}

} // namespace

int CareerData::carIndex(const std::string& id) const {
    const auto it = carByName.find(core::toLower(id));
    return it == carByName.end() ? 0 : it->second;
}

int CareerData::districtOf(const std::string& track) const {
    const std::string want = core::toLower(track);
    for (size_t i = 1; i < districts.size(); ++i) {
        if (core::toLower(districts[i]) == want) return int(i);
    }
    return 0;
}

int CareerData::classOf(float bhp) const {
    const int b = int(bhp);  // truncated
    for (int c = 0; c < int(classBhp.size()); ++c) {
        if (b >= classBhp[size_t(c)]) return c;
    }
    return 7;
}

void readCareerConfig(CareerData& data, const std::string& text, const std::string& source) {
    const toml::table config = core::parseConfig(text, source);
    if (const toml::array* names = config["crew-names"].as_array()) {
        for (size_t i = 0; i < data.crewNames.size() && i < names->size(); ++i)
            data.crewNames[i] = core::configText((*names)[i]);
    }
    readArray(config, "side-bet-stakes", data.sideBetStakes);
    readArray(config, "class-limits", data.classLimits);
    readArray(config, "crew-vinyls", data.crewVinyls);
    readArray(config, "class-prize-factors", data.classPrizeFactors);
    readArray(config, "class-bhp", data.classBhp);
    readArray(config, "rights-respect", data.rightsRespect);
    if (const toml::array* list = config["unlocks"].as_array()) {
        data.unlocks.clear();
        for (const toml::node& n : *list) {
            const toml::array* e = n.as_array();
            if (!e || e->size() < 3) core::configError(n, source, "an unlock is [kind, slot, level]");
            UnlockEntry u;
            const std::string kind = core::configText((*e)[0]);
            if (kind != "part" && kind != "visual" && kind != "paint")
                core::configError(n, source, "an unlock's kind is part, visual or paint");
            u.kind = kind == "visual"  ? UnlockEntry::Kind::Visual
                     : kind == "paint" ? UnlockEntry::Kind::Paint
                                       : UnlockEntry::Kind::Part;
            u.slot = (*e)[1].value_or(0);
            u.level = (*e)[2].value_or(0);
            if (u.slot < 0 || u.slot >= kSlots) core::configError(n, source, "an unlock's slot is 0..9");
            data.unlocks.push_back(u);
        }
    }
    if (const toml::array* a = config["countries"].as_array()) data.countries = core::configList(*a);
    if (const toml::array* a = config["makes"].as_array()) data.makes = core::configList(*a);
    if (const toml::array* a = config["districts"].as_array()) data.districts = core::configList(*a);
    const auto ints = [&](const char* key, std::vector<int>& out) {
        if (const toml::array* a = config[key].as_array()) {
            out.clear();
            for (const toml::node& n : *a) out.push_back(int(n.value_or(int64_t(0))));
        }
    };
    ints("host-track-costs", data.hostTrackCosts);
    ints("host-laps", data.hostLaps);
    ints("phone-prices", data.phonePrices);
    if (const toml::array* a = config["host-prize-tiers"].as_array()) {
        data.hostPrizeTiers.clear();
        for (const toml::node& n : *a) {
            std::array<int, 3> t{};
            if (const toml::array* row = n.as_array()) {
                for (size_t i = 0; i < 3 && i < row->size(); ++i) t[i] = int((*row)[i].value_or(int64_t(0)));
            }
            data.hostPrizeTiers.push_back(t);
        }
    }
    if (const toml::table* open = config["advice-open"].as_table()) {
        CareerData::AdviceOpen& a = data.adviceOpen;
        a.challengeImproved = (*open)["challenge-improved"].value_or(a.challengeImproved);
        a.prototypeMods = (*open)["prototype-mods"].value_or(a.prototypeMods);
        a.noRaceRight = (*open)["no-race-right"].value_or(a.noRaceRight);
        a.noPinkRight = (*open)["no-pink-right"].value_or(a.noPinkRight);
        a.lordzThirdAny = (*open)["lordz-third-any"].value_or(a.lordzThirdAny);
    }
    if (const toml::table* tiers = config["dealer-tiers"].as_table()) {
        for (const auto& [key, value] : *tiers)
            data.dealerTiers[core::toLower(std::string(key.str()))] = value.value_or(0);
    }
}

std::shared_ptr<const CareerData> loadCareerData(const std::string& installDir) {
    auto data = std::make_shared<CareerData>();
    core::GameFiles files(installDir);
    files.mount("scripts.dat");

    const auto crewFiles = assets::parseCareerCrews(readText(files, "cmscrews.txt"));
    data->mates = assets::parseCrewMates(readText(files, "cmscrewmates.txt"));
    const auto challenges = assets::parseCrewChallenges(readText(files, "cmscrewchallenges.txt"));
    if (auto c = files.read("cmsplayerscrewcollection.txt")) data->startingGarage = assets::parseCarCollectionList(*c);
    if (auto f = files.read("cmsflyers.txt")) {
        // Crew "<name>" starts the next crew; FontColour r g b its flyer text,
        // PlayerFontColour r g b the player's by logo.
        std::istringstream in(std::string(f->begin(), f->end()));
        int crew = -1;
        for (std::string lineText; std::getline(in, lineText);) {
            std::istringstream words(lineText.substr(0, lineText.find(';')));
            std::string key;
            if (!(words >> key)) continue;
            key = core::toLower(key);
            int r = 0, g = 0, b = 0;
            if (key == "crew") {
                ++crew;
            } else if (key == "logo") {
                std::string name;
                if ((words >> name) && crew >= 0 && crew < kCrews) data->crewLogos[size_t(crew)] = name;
            } else if ((key == "fontcolour" || key == "playerfontcolour") && (words >> r >> g >> b)) {
                const uint32_t c =
                    0xff000000u | uint32_t(r & 0xff) << 16 | uint32_t(g & 0xff) << 8 | uint32_t(b & 0xff);
                if (key == "playerfontcolour")
                    data->playerFlyerColours.push_back(c);
                else if (crew >= 0 && crew < kCrews)
                    data->flyerColours[size_t(crew)] = c;
            }
        }
    }

    const auto configText = core::GameFiles::readConfig("career.toml");
    if (!configText) throw std::runtime_error("no config/career.toml");
    readCareerConfig(*data, {configText->begin(), configText->end()}, "career.toml");
    data->options = readCareerOptions();
    const EliminationSettings eliminations = readEliminationSettings();
    data->eliminations = eliminations.career;
    data->hostEliminations = eliminations.hosting;
    data->championships = readChampionshipSettings();

    // The cars.
    auto parts = std::make_shared<PartsData>(loadPartsData(installDir));
    data->parts = parts;
    auto power = std::make_shared<PowerTable>(installDir, parts);
    const std::vector<std::string> table = assets::readNumberedList("car-table.toml");
    // The modding tools' cars and makes (docs/formats/career.md, "Added cars").
    const assets::CarToolSettings tools = assets::readCarToolSettings(files);
    data->makeNames.assign(data->makes.size(), std::string());
    for (const assets::ToolManufacturer& m : tools.manufacturers) {
        if (indexIn(data->makes, m.id) != 0 || core::toLower(m.id) == "none") continue;
        data->makes.push_back(m.id);
        data->makeNames.push_back(m.name.empty() ? m.id : m.name);
    }
    std::vector<std::string> ids(table.begin(),
                                 table.begin() + std::min<ptrdiff_t>(kCarTable, ptrdiff_t(table.size())));
    ids.resize(size_t(kCarTable));
    const auto listed = [&](const std::string& id) {
        return std::any_of(ids.begin(), ids.end(),
                           [&](const std::string& c) { return core::toLower(c) == core::toLower(id); });
    };
    for (const assets::ToolCar& t : tools.customCars) {
        if (!listed(t.id) && ids.size() < size_t(kCarTable + kToolCarSlots)) ids.push_back(t.id);
    }
    data->toolCars = int(ids.size()) - kCarTable;
    for (const assets::CarDef& def : parts->carDefs.cars) {
        if (!listed(def.id) && core::toLower(def.id) != "none") ids.push_back(def.id);
    }
    data->cars.assign(ids.size(), CareerCar{});
    for (int i = 1; i < int(ids.size()); ++i) {
        CareerCar& c = data->cars[size_t(i)];
        c.id = ids[size_t(i)];
        c.def = parts->carDefs.find(c.id);
        if (c.def) {
            c.value = c.def->value;
            c.soldUsed = c.def->soldUsed;
            c.country = indexIn(data->countries, c.def->country);
            c.make = indexIn(data->makes, c.def->manufacturer);
        }
        if (auto tier = data->dealerTiers.find(core::toLower(c.id)); tier != data->dealerTiers.end())
            c.tier = tier->second;
        if (i >= kCarTable) {
            // J1CustomCars: no CareerUnlockRaces, never at the dealer; no
            // UsedByCareerAI, never a rival's.
            c.dealer = c.def && c.def->careerUnlockRaces >= 0;
            c.rivals = c.def && c.def->usedByCareerAI;
        }
        // CareerUnlockRaces (default_cars.ini for the game's cars: the same
        // tiers): in whole threes, rounded down.
        if (c.def && c.def->careerUnlockRaces >= 0) c.tier = c.def->careerUnlockRaces / 3;
        if (c.def) {
            for (int slot = 0; slot < int(c.visualParts.size()); ++slot)
                c.visualParts[size_t(slot)] = int(assets::partList(*c.def, slot).meshes.size());
        }
        data->carByName[core::toLower(c.id)] = i;
        power->setCar(i, c.id);
        c.drive = power->drive(i);
    }
    data->power = [power](int car, const std::array<int8_t, kSlots>& slots, float chip) {
        return power->power(car, slots, chip);
    };
    data->gearboxes = [power](int car) { return power->gearboxes(car); };
    for (const assets::Paint& p : parts->carDefs.paints) data->palette.push_back(argb(p.base));
    const LookTables looks = loadLookTables(installDir);
    for (const auto& c : looks.neon) data->neonColours.push_back(argb255(c));
    for (const auto& c : looks.decal) data->decalColours.push_back(argb255(c));
    for (const auto& c : looks.wheel) data->wheelColours.push_back(argb255(c));

    // The crews: their routes resolved, their challenges' cars.
    const std::vector<std::string> routes = assets::readNumberedList("record-routes.toml");
    for (int i = 0; i < kCrews; ++i) {
        CrewData& crew = data->crews[size_t(i)];
        crew.file = crewFiles[size_t(i)];
        for (const auto& r : crew.file.circuits) crew.circuits.push_back(routeRef(r, routes));
        for (const auto& r : crew.file.p2p) crew.p2p.push_back(routeRef(r, routes));
        for (const auto& r : crew.file.cruises) crew.cruises.push_back(routeRef(r, routes));
        for (const auto& r : crew.file.sprints) crew.sprints.push_back(routeRef(r, routes));
        crew.challenges = challenges[size_t(i)];
        for (size_t k = 0; k < crew.challenges.size(); ++k)
            crew.challengeCar[k] = data->carIndex(crew.challenges[k].car);
        crew.prefCountry = indexIn(data->countries, crew.file.carPref);
        crew.prefMake = indexIn(data->makes, crew.file.carPref);
    }
    return data;
}

} // namespace game::career
