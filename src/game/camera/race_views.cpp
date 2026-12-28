#include "game/camera/race_views.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <algorithm>
#include <exception>

namespace game {

namespace {

constexpr float kWidestLens = 1.8f;   // the game's own widest (nitro)
constexpr float kFarthest = 2000.0f;  // cm from the car

std::vector<RaceView>::iterator findView(std::vector<RaceView>& cycle, const std::string& id) {
    return std::find_if(cycle.begin(), cycle.end(), [&](const RaceView& v) { return v.id == id; });
}

float number(const toml::node& node, const std::string& source, const std::string& key, float least, float most) {
    const auto v = node.value<double>();
    if (!v || !(*v >= double(least) && *v <= double(most))) {
        core::configError(node, source, key + ": out of range");
    }
    return float(*v);
}

core::Vec3 place(const toml::node& node, const std::string& source, const std::string& key) {
    const toml::array* list = node.as_array();
    if (!list || list->size() != 3) core::configError(node, source, key + ": expected [right, up, ahead] in cm");
    const auto at = [&](size_t i) { return number(*list->get(i), source, key, -kFarthest, kFarthest); };
    return {at(0), at(1), at(2)};
}

void addView(RaceViews& views, const std::string& id, const toml::node& node, const std::string& source) {
    const toml::table* table = node.as_table();
    if (!table) core::configError(node, source, "view." + id + ": expected a table");
    RaceView view;
    view.id = id;
    std::string after;
    bool placed = false, splitPlaced = false, backPlaced = false;
    for (const auto& [name, value] : *table) {
        const std::string key = core::toLower(std::string(name.str()));
        if (key == "on-car" || key == "shows-car") {
            const auto on = value.value<bool>();
            if (!on) core::configError(value, source, key + ": expected true or false");
            (key == "on-car" ? view.onCar : view.showsCar) = *on;
        } else if (key == "place") {
            view.place = place(value, source, key);
            placed = true;
        } else if (key == "split-place") {
            view.splitPlace = place(value, source, key);
            splitPlaced = true;
        } else if (key == "back") {
            view.back = place(value, source, key);
            backPlaced = true;
        } else if (key == "cars") {
            const toml::table* cars = value.as_table();
            if (!cars) core::configError(value, source, "cars: expected a table of places");
            for (const auto& [car, at] : *cars) {
                const std::string id = core::toLower(std::string(car.str()));
                view.carPlaces[id] = place(at, source, id);
            }
        } else if (key == "tilt") {
            view.tilt = number(value, source, key, -1, 1);
        } else if (key == "after") {
            after = core::toLower(value.value<std::string>().value_or(""));
            if (after.empty()) core::configError(value, source, "after: expected a view's name");
        } else {
            core::configError(value, source, "unknown key " + key);
        }
    }
    if (!placed) core::configError(node, source, "view." + id + ": no place");
    if (!view.onCar && view.place.z >= -100.0f) {
        core::configError(node, source, "view." + id + ": a trailing view's place is at least 100 cm behind");
    }
    if (!view.onCar && !view.carPlaces.empty()) {
        core::configError(node, source, "view." + id + ": only a view on the car has places for cars");
    }
    if (!splitPlaced) view.splitPlace = view.place;
    if (!backPlaced) view.back = view.place;
    // One of its name goes; it stands after the view it names, else last.
    if (const auto old = findView(views.cycle, id); old != views.cycle.end()) views.cycle.erase(old);
    auto at = findView(views.cycle, after);
    if (at != views.cycle.end()) ++at;
    views.cycle.insert(at, view);
}

} // namespace

core::Vec3 RaceView::placeOn(std::string_view car) const {
    const auto own = carPlaces.find(car);
    return own != carPlaces.end() ? own->second : place;
}

RaceViews RaceViews::standard() {
    // docs/formats/cameras.md, "Chase camera" (modes 0, 1) and "In-car view" (6).
    RaceViews views;
    RaceView near, far, inCar;
    near.id = "near";
    near.place = {0, 180, -530};
    near.splitPlace = {0, 170, -700};
    far.id = "far";
    far.place = {0, 210, -630};
    far.splitPlace = {0, 200, -830};
    inCar.id = "in-car";
    inCar.onCar = true;
    inCar.place = {0, 90, 90};
    inCar.back = {0, 90, -85};
    inCar.showsCar = false;
    views.cycle = {near, far, inCar};
    return views;
}

float RaceViews::withFieldOfView(float lensScale) const {
    if (fieldOfView == 1.0f) return lensScale;
    return std::min(lensScale + fieldOfView - 1.0f, std::max(lensScale, kWidestLens));
}

void addRaceViews(RaceViews& views, const std::string& text, const std::string& source) {
    for (const auto& [name, node] : core::parseConfig(text, source)) {
        const std::string key = core::toLower(std::string(name.str()));
        if (key == "field-of-view") {
            views.fieldOfView = number(node, source, key, 0.7f, 1.4f);
        } else if (key == "view") {
            const toml::table* table = node.as_table();
            if (!table) core::configError(node, source, "view: expected tables [view.<name>]");
            for (const auto& [id, view] : *table) {
                const std::string lower = core::toLower(std::string(id.str()));
                // The race's start, its finish and the replay go to these.
                if (lower == "near" || lower == "far" || lower == "in-car") {
                    core::configError(view, source, "view." + lower + " is the game's own");
                }
                addView(views, lower, view, source);
            }
        } else {
            core::configError(node, source, "unknown key " + key);
        }
    }
}

RaceViews readRaceViews() {
    RaceViews views = RaceViews::standard();
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers("cameras.toml")) {
        RaceViews changed = views;
        try {
            addRaceViews(changed, layer.text, layer.source);
            views = changed;
        } catch (const std::exception& e) {
            core::logWarning(std::string("cameras: ") + e.what());
        }
    }
    return views;
}

} // namespace game
