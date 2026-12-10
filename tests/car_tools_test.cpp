// Tests for the modding tools' cars (docs/port/modding.md, "Cars from the
// modding tools"): J1CustomCars' settings files, OpenJuice's cardefs keys,
// the custom race's groups, DRIVE, and the physics reader passing over
// what the original passes over. The fixtures are written here.

#include "assets/car/car_defs.h"
#include "assets/car/car_dynamics.h"
#include "assets/car/car_tool_settings.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

std::vector<uint8_t> bytes(const std::string& s) {
    return {s.begin(), s.end()};
}

} // namespace

int main() {
    // custom_cars.ini: keys in any case, '=' or spaces, comments, problems.
    std::vector<std::string> problems;
    const auto cars = assets::parseToolCars(
        "# added cars\n"
        "[BeginCar] arrow\n"
        "Name \"Arrow GT\"  ; its name\n"
        "drive = rwd\n"
        "CareerUnlockRaces 6\n"
        "UsedByCareerAI true\n"
        "Colour red\n"
        "[EndCar]\n"
        "[BeginCar] bolt\n"
        "Drive 5WD\n"
        "[EndCar]\n"
        "Drive FWD\n",
        "custom_cars.ini", &problems);
    check(cars.size() == 2 && cars[0].id == "arrow" && cars[0].name == "Arrow GT" &&
              cars[0].drive == assets::CarDef::Drive::Rear && cars[0].careerUnlockRaces == 6 &&
              cars[0].usedByCareerAI == true && !cars[1].drive,
          "custom_cars.ini: the settings read");
    check(problems.size() == 3 && problems[0] == "custom_cars.ini line 7: unknown setting colour" &&
              problems[1].find("line 10") != std::string::npos &&
              problems[2].find("outside a block") != std::string::npos,
          "custom_cars.ini: problems by line, the lines left out");
    const auto makes = assets::parseToolManufacturers(
        "[BeginManufacturer] arrowco\nName = \"Arrow Cars\"\n"
        "[EndManufacturer]\n",
        "custom_manufacturers.ini");
    check(makes.size() == 1 && makes[0].id == "arrowco" && makes[0].name == "Arrow Cars", "manufacturers read");

    // cardefs.txt with a stock car and two added ones, one OpenJuice's.
    assets::CarDefs defs =
        assets::parseCarDefs(bytes("[BeginCar] viper \"VIPER\"\n[EndCar]\n"
                                   "[BeginCar] arrow \"ARROW\"\nMANUFACTURER ARROWCO USA\n[EndCar]\n"
                                   "[BeginCar] dart \"Dart\"\nDRIVE 4wd\nCAREERUNLOCKRACES 3\n"
                                   "USEDBYCAREERAI TRUE\nARCADE FALSE\n[EndCar]\n"
                                   "[BeginCar] comet\n[EndCar]\n"));
    const assets::CarDef* dart = defs.find("dart");
    check(dart && dart->drive == assets::CarDef::Drive::All && dart->careerUnlockRaces == 3 && dart->usedByCareerAI &&
              !dart->arcade,
          "cardefs: OpenJuice's keys");
    assets::CarToolSettings settings;
    settings.customCars = cars;
    settings.customCars.push_back({});
    settings.customCars.back().id = "VIPER";  // a stock car in custom_cars.ini: ignored
    settings.customCars.back().name = "Not a Viper";
    settings.defaultCars.push_back({});
    settings.defaultCars.back().id = "viper";
    settings.defaultCars.back().drive = assets::CarDef::Drive::All;
    settings.defaultCars.back().name = "Ignored too";
    const std::vector<std::string> stock = {"none", "viper"};
    assets::applyCarToolSettings(defs, settings, stock);
    const assets::CarDef* viper = defs.find("viper");
    const assets::CarDef* arrow = defs.find("arrow");
    check(viper && viper->displayName == "VIPER" && viper->drive == assets::CarDef::Drive::All,
          "settings: default_cars.ini drives a stock car, names stay the game's");
    check(arrow && arrow->displayName == "Arrow GT" && arrow->drive == assets::CarDef::Drive::Rear &&
              arrow->careerUnlockRaces == 6 && arrow->usedByCareerAI,
          "settings: custom_cars.ini names and sets an added car");
    check(defs.find("comet") && defs.find("comet")->displayName == "comet",
          "settings: an added car without a name: its id");

    // Custom race's groups: added cars in no group join ALL; ARCADE FALSE leaves.
    assets::CarGroups groups = {{"viper", "dart"}, {"viper", "arrow", "dart"}};
    assets::addToolCarGroups(groups, defs, stock);
    check(groups[0] == std::vector<std::string>{"viper"} &&
              groups[1] == std::vector<std::string>{"viper", "arrow", "comet"},
          "groups: comet joins the last, dart leaves every group, arrow stays where listed");
    assets::CarGroups unticked = {{"viper"}, {"viper"}};
    assets::addToolCarGroups(unticked, defs, stock);
    check(unticked[1] == std::vector<std::string>{"viper", "comet"},
          "groups: a custom_cars.ini car left out of arcadeunlock.txt stays out (unticked in the tool)");

    // DRIVE over the physics file's wheels.
    const std::string physics =
        "[BeginCar]\nName arrow\n"
        "[BeginWheel]\nWheelId 0\nDrive 1\n[EndWheel]\n"
        "[BeginWheel]\nWheelId 1\nDrive 1\n[EndWheel]\n"
        "[BeginWheel]\nWheelId 2\nDrive 0\n[EndWheel]\n"
        "[BeginWheel]\nWheelId 3\nDrive 0\n[EndWheel]\n"
        "ForwardGearRatios 3.5 2.1 1.4 1.0\n"
        "ShiftTime 0.13\n"
        "[EndCar]\n\n"
        "[BeginGearbox]\nName \"7-speed\"\nPrice 15000\n"
        "ForwardGearRatios 3.6 2.2 1.5 1.1 0.9 0.7 0.6\n[EndGearbox]\n";
    assets::CarDynamics d;
    bool read = true;
    try {
        d = assets::parseCarDynamics(physics, "dynamic_arrow.txt");
    } catch (const std::exception&) {
        read = false;
    }
    check(read && d.name == "arrow" && d.forwardGearRatios.size() == 4 && d.wheels.size() == 4,
          "physics: nothing after [EndCar] read into the car");
    check(read && d.shift.seconds > 0.129f && d.shift.seconds < 0.131f, "physics: the car's ShiftTime");
    check(read && d.gearboxes.size() == 1 && d.gearboxes[0].name == "7-speed" && d.gearboxes[0].price == 15000 &&
              d.gearboxes[0].forwardGearRatios.size() == 7 && !d.gearboxes[0].finalDrive,
          "physics: a [BeginGearbox] variant after [EndCar]");
    {
        assets::CarDynamics fitted = d;
        fitted.gearboxes[0].finalDrive = 3.9f;
        assets::fitGearbox(fitted, 1);
        check(fitted.forwardGearRatios.size() == 7 && fitted.wheels[3].finalDrive == 3.9f &&
                  fitted.shift.seconds == d.shift.seconds,
              "physics: a variant fitted (its gears, the final drive; the car's shift time kept)");
        assets::CarDynamics none = d;
        assets::fitGearbox(none, 2);
        check(none.forwardGearRatios.size() == 4, "physics: a variant the car has not leaves it");
        const std::string many =
            "[BeginCar]\nForwardGearRatios 1 2 3 4 5 6 7 8 9 10\nUnknownKey 4\n[EndCar]\n"
            "[BeginGearbox]\n[EndGearbox]\n[BeginGearbox]\n[EndGearbox]\n"
            "[BeginGearbox]\n[EndGearbox]\n[BeginGearbox]\n[EndGearbox]\n";
        const assets::CarDynamics m = assets::parseCarDynamics(many, "many");
        check(m.forwardGearRatios.size() == 8 && m.gearboxes.size() == 3 && m.gearboxes[1].name == "Gearbox 2",
              "physics: at most 8 gears and 3 variants; unnamed ones numbered");
    }
    assets::applyDrive(d, assets::CarDef::Drive::Rear);
    check(d.wheels[0].drive == 0 && d.wheels[1].drive == 0 && d.wheels[2].drive == 1 && d.wheels[3].drive == 1,
          "drive: RWD drives the rear wheels only");
    assets::applyDrive(d, assets::CarDef::Drive::File);
    check(d.wheels[2].drive == 1 && d.wheels[0].drive == 0, "drive: none given leaves the wheels");

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
