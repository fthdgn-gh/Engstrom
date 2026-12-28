#include "game/race/race_spec.h"

#include <algorithm>

namespace game {

const RaceSpecCar* RaceSpec::player() const {
    for (const RaceSpecCar& c : cars) {
        if (c.driver == 0) return &c;
    }
    return nullptr;
}

RaceSpec raceSpec(const assets::ArcadeRace& race) {
    RaceSpec s;
    s.number = race.number;
    s.type = race.type;
    s.location = race.location;
    s.laps = race.laps;
    for (const assets::ArcadeRaceCar& c : race.cars) {
        RaceSpecCar car;
        car.driver = c.driver;
        car.car = c.car;
        car.modLevel = c.modLevel;
        car.member = c.member;
        s.cars.push_back(car);
    }
    s.time = race.time;
    s.weather = race.weather;
    s.challenge = race.challenge;
    s.finishSpeed = race.finishSpeed;
    s.aiLevel = race.aiLevel;
    s.crewLooks = race.crewLooks;
    s.extremeNitro = race.extremeNitro;
    s.elimination = race.elimination;
    s.eliminationSeconds = race.eliminationSeconds;
    s.hasPaint = race.hasPaint;
    s.paint = race.paint;
    s.decal = race.decal;
    s.wheel = race.wheel;
    std::copy(race.decalColour, race.decalColour + 3, s.decalColour);
    std::copy(race.wheelColour, race.wheelColour + 3, s.wheelColour);
    std::copy(race.neonColour, race.neonColour + 3, s.neonColour);
    return s;
}

} // namespace game
