#include "assets/frontend/arcade_races.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <cstdlib>
#include <sstream>

namespace assets {

const ArcadeRaceCar* ArcadeRace::player() const {
    for (const ArcadeRaceCar& c : cars) {
        if (c.driver == 0) return &c;
    }
    return nullptr;
}

const ArcadeRace* ArcadeRaces::find(int number) const {
    for (const ArcadeRace& r : races) {
        if (r.number == number) return &r;
    }
    return nullptr;
}

ArcadeRaces parseArcadeRaces(const std::string& text, const std::string& name) {
    ArcadeRaces out;
    enum class Block { None, Race, Unlock } block = Block::None;
    ArcadeRace race;
    ArcadeUnlock unlock;

    std::istringstream lines(text);
    int lineNumber = 0;
    std::string key;
    std::vector<std::string> values;
    auto fail = [&](const std::string& what) {
        throw core::ParseError(name + ":" + std::to_string(lineNumber) + ": " + what + " (" + key + ")");
    };
    auto number = [&](size_t i) {
        if (i >= values.size()) fail("missing value");
        char* end = nullptr;
        const float v = std::strtof(values[i].c_str(), &end);
        if (end == values[i].c_str() || *end) fail("not a number: " + values[i]);
        return v;
    };
    auto word = [&](size_t i) -> const std::string& {
        if (i >= values.size()) fail("missing value");
        return values[i];
    };
    auto colour = [&](size_t i, float* rgb) {
        for (size_t c = 0; c < 3; ++c) rgb[c] = number(i + c) / 255.0f;
    };

    for (std::string raw; std::getline(lines, raw);) {
        ++lineNumber;
        raw = raw.substr(0, raw.find(';'));
        std::istringstream words(raw);
        key.clear();
        values.clear();
        if (!(words >> key)) continue;
        for (std::string w; words >> w;) values.push_back(w);

        if (key == "[Race]") {
            if (block != Block::None) fail("a block inside a block");
            block = Block::Race;
            race = ArcadeRace{};
            race.number = int(number(0));
        } else if (key == "[EndRace]") {
            if (block != Block::Race) fail("end of a race that was not begun");
            out.races.push_back(race);
            block = Block::None;
        } else if (key == "[UnlockTracks]") {
            if (block != Block::None) fail("a block inside a block");
            block = Block::Unlock;
            unlock = ArcadeUnlock{};
            unlock.level = int(number(0));
        } else if (key == "[EndUnlock]") {
            if (block != Block::Unlock) fail("end of an unlock that was not begun");
            out.unlocks.push_back(unlock);
            block = Block::None;
        } else if (block == Block::Unlock && key == "Track") {
            unlock.tracks.push_back(word(0));
        } else if (block == Block::Unlock && key == "BonusTrack") {
            unlock.bonusTracks.push_back(word(0));
        } else if (block != Block::Race) {
            fail("a key outside a block");
        } else if (key == "ExtremeNitro") {
            race.extremeNitro = true;
        } else if (key == "Type") {
            race.type = word(0);
        } else if (key == "Location") {
            race.location = word(0);
        } else if (key == "NumLaps") {
            race.laps = int(number(0));
        } else if (key == "Car") {
            ArcadeRaceCar car;
            car.driver = core::toLower(word(0)) == "player" ? 0 : int(number(0));
            car.car = core::toLower(word(1));
            car.modLevel = int(number(2));
            race.cars.push_back(car);
        } else if (key == "Time") {
            race.time = word(0);
        } else if (key == "Weather") {
            race.weather = word(0);
        } else if (key == "Challenge") {
            race.challenge = number(0);
        } else if (key == "DevChallenge") {
            race.devChallenge = values.empty() ? 0.0f : number(0);  // always empty in the shipped file
            race.developer = true;
        } else if (key == "AILevel") {
            race.aiLevel = number(0);
        } else if (key == "CarColour") {
            // Base rgb, metallic rgb and shine, pearlescent rgb and shine.
            race.hasPaint = true;
            race.paint.name = "arcade race " + std::to_string(race.number);
            colour(0, race.paint.base);
            colour(3, race.paint.metallic);
            race.paint.metallicShine = number(6);
            colour(7, race.paint.pearlescent);
            race.paint.pearlescentShine = values.size() > 10 ? number(10) : 0.0f;  // 2 races leave it out
        } else if (key == "CarDecal") {
            race.decal = int(number(0));
            colour(1, race.decalColour);
        } else if (key == "CarWheel") {
            race.wheel = int(number(0));
            colour(1, race.wheelColour);
        } else if (key == "CarNeon") {
            colour(0, race.neonColour);
        } else {
            fail("unknown key");
        }
    }
    if (block != Block::None) fail("unterminated block");
    return out;
}

} // namespace assets
