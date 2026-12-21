// challengecheck: drives the Challenge Series (config/challenge-series.toml)
// without graphics, the player's car on autopilot (game::AiDriver), and
// prints what the AI manages beside each target: what the targets are set
// from (docs/port/challenge-series.md).
//
//   challengecheck <juiced-folder> [--file <challenges.toml>] [--part <i>/<n>]
//
// --file reads another file in the same format; --part drives every n-th
// challenge from the i-th (from 1), to run several side by side.

#include "assets/frontend/challenge_series.h"
#include "core/text.h"
#include "game/race/car_looks.h"
#include "game/race/car_value.h"
#include "game/race/race_car.h"
#include "game/race/race_session.h"
#include "game/race/race_spec.h"
#include "game/race/race_track.h"
#include "game/race/show_off_zones.h"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using Challenge = game::RaceSession::Challenge;

struct Run {
    bool finished = false;
    float time = 0;         // s, the lap (the run on a point-to-point route)
    float length = 0;       // m
    float holdSpeed = 0;    // mph: the highest Speed target this run would pass
    float finishSpeed = 0;  // mph over the line
    float topSpeed = 0;     // mph
};

Run drive(const std::string& installDir, const game::RaceSpec& spec, const game::PartsData& parts,
          const std::vector<assets::Crew>& crews, const game::LookTables& looks, Challenge challenge, float target,
          float nitroFrom = -1.0f) {
    const game::RaceTrack track = game::loadRaceTrack(installDir, spec.location);
    const physics::CollisionMesh ground(track.collision);
    game::RaceSession session(track.route, &ground, 1);
    session.setSprint(spec.type == "Sprint");
    session.setWet(core::toLower(spec.weather) == "wet");
    session.setChallenge(challenge, target);
    std::vector<game::RaceEntry> entries = game::arcadeEntries(spec, crews, &parts.catalogue);
    game::markBodyKit(entries, game::arcadeLooks(spec, entries, parts.carDefs, parts.catalogue, looks));
    const game::RaceEntry& e = entries.at(0);
    game::addRaceEntry(session, e, game::loadRaceCar(installDir, e.car, e.parts, &parts), true, e.car);
    session.placeOnGrid();
    session.setAutopilot(true);
    session.setAutopilotNitroFrom(nitroFrom);

    Run run;
    run.length = session.raceDistance() / 100.0f;
    const float limit = run.length / 8.0f + 60.0f;  // 8 m/s and a minute
    const game::RaceSession::Car& car = session.car(0);
    std::vector<float> speeds;  // mph, each step of the race
    while (!car.finished && session.raceTime() < limit) {
        session.update(game::RaceSession::kStep, {});
        if (session.phase() == game::RaceSession::Phase::Countdown) continue;
        speeds.push_back(car.vehicle->forwardSpeed() * game::RaceSession::kSpeedToMph);
    }
    run.finished = car.finished && !session.challengeFailed();
    if (speeds.empty()) return run;
    run.time = car.race.bestLap() > 0.0f ? car.race.bestLap() : car.race.raceTime();
    run.finishSpeed = speeds.back();
    run.topSpeed = *std::max_element(speeds.begin(), speeds.end());
    // The Speed rule on what was driven: over the target within 10 s, never
    // below it from then on.
    const auto holds = [&](float mph) {
        size_t i = 0;
        while (i < speeds.size() && speeds[i] <= mph) ++i;
        if (float(i) * game::RaceSession::kStep > 10.0f) return false;
        return std::all_of(speeds.begin() + std::ptrdiff_t(i), speeds.end(), [&](float s) { return s >= mph; });
    };
    for (float mph = 1.0f; mph < run.topSpeed; mph += 0.5f) {
        if (holds(mph)) run.holdSpeed = mph;
    }
    return run;
}

// Show Off: the AI drives, it does no stunts, so its score measures nothing.
// What makes a target hard is the points it asks of the driver: the target
// over the car's multiplier.
bool showOff(const std::string& id, const std::string& installDir, const game::RaceSpec& spec,
             const game::PartsData& parts, const std::vector<assets::Crew>& crews, const game::LookTables& looks) {
    const game::RaceTrack track = game::loadRaceTrack(installDir, spec.location);
    const physics::CollisionMesh ground(track.collision);
    game::RaceSession session(track.route, &ground, 9999);
    const bool wet = core::toLower(spec.weather) == "wet";
    session.setWet(wet);
    std::vector<game::RaceEntry> entries = game::arcadeEntries(spec, crews, &parts.catalogue);
    const float multiplier = game::ShowOff::carMultiplier(game::arcadePlayerValue(spec, entries, parts, installDir));
    session.setShowOff(3.0f, multiplier);
    session.setShowOffZones(
        game::loadShowOffAreas(installDir, track.location, wet, core::toLower(spec.time) == "night"));
    game::markBodyKit(entries, game::arcadeLooks(spec, entries, parts.carDefs, parts.catalogue, looks));
    const game::RaceEntry& e = entries.at(0);
    game::addRaceEntry(session, e, game::loadRaceCar(installDir, e.car, e.parts, &parts), true, e.car);
    session.placeOnGrid();
    session.setAutopilot(true);
    while (!session.car(0).finished && session.raceTime() < 200.0f) session.update(0.25f, {});
    const bool done = session.car(0).finished;
    std::printf("%-18s ShowOff     %-20s %-11s target %6.0f: %s multiplier %.3f, asks %6.0f, %d zones, AI %.0f\n",
                id.c_str(), spec.location.c_str(), e.car.c_str(), spec.challenge, done ? "done" : "DNF ", multiplier,
                spec.challenge / multiplier, int(session.showOff()->zones().size()), session.showOff()->score());
    return done;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: challengecheck <juiced-folder> [--file <challenges.toml>] [--part <i>/<n>]\n");
        return 2;
    }
    const std::string installDir = argv[1];
    try {
        assets::ChallengeList list;
        size_t part = 1, parts = 1;
        std::string file;
        for (int i = 2; i + 1 < argc; i += 2) {
            const std::string option = argv[i], value = argv[i + 1];
            if (option == "--file") file = value;
            if (option == "--part" && std::sscanf(value.c_str(), "%zu/%zu", &part, &parts) != 2) parts = 0;
        }
        if (part < 1 || parts < part) throw std::runtime_error("--part: expected <i>/<n>");
        if (file.empty()) {
            list = assets::loadChallenges();
        } else {
            std::ifstream in(file, std::ios::binary);
            if (!in) throw std::runtime_error("cannot read " + file);
            std::stringstream text;
            text << in.rdbuf();
            assets::addChallenges(list, text.str(), file);
        }
        if (list.series.empty()) throw std::runtime_error("no challenges");

        const game::PartsData data = game::loadPartsData(installDir);
        const std::vector<assets::Crew> crews = game::loadCrews(installDir);
        const game::LookTables looks = game::loadLookTables(installDir);
        int failed = 0;
        for (size_t i = part - 1; i < list.races.races.size(); i += parts) {
            const assets::ArcadeRace& race = list.races.races[i];
            const std::string id = list.id(i);
            try {
                const game::RaceSpec spec = game::raceSpec(race);
                if (spec.type == "ShowOff") {
                    failed += !showOff(id, installDir, spec, data, crews, looks);
                    std::fflush(stdout);
                    continue;
                }
                const Run run = drive(installDir, spec, data, crews, looks, Challenge::None, 0);
                // Driven again to the first knock that dents the car.
                const Run clean = drive(installDir, spec, data, crews, looks, Challenge::PerfectLap, 1e6f);
                const bool sprint = spec.finishSpeed > 0.0f;
                // The most a driver can make of a sprint: the nitrous kept for
                // the end, from wherever it pays most.
                float best = run.finishSpeed;
                for (float from = 50.0f; sprint && from < run.length; from += 25.0f) {
                    const Run late = drive(installDir, spec, data, crews, looks, Challenge::None, 0, from);
                    if (late.finished) best = std::max(best, late.finishSpeed);
                }
                const std::string type = sprint ? "SpeedSprint" : spec.type;
                std::printf(
                    "%-18s %-11s %-20s %-11s mods %d %-9s %s target %6.1f: %s %6.2f s, %5.0f m, hold %5.1f, finish "
                    "%5.1f, top %5.1f, best %5.1f mph, %s\n",
                    id.c_str(), type.c_str(), race.location.c_str(), race.player()->car.c_str(),
                    race.player()->modLevel, race.time.c_str(), race.weather.c_str(),
                    sprint ? spec.finishSpeed : spec.challenge, run.finished ? "done" : "DNF ", run.time, run.length,
                    run.holdSpeed, run.finishSpeed, run.topSpeed, best, clean.finished ? "clean" : "knocked");
                failed += !run.finished;
            } catch (const std::exception& e) {
                std::printf("%-18s error: %s\n", id.c_str(), e.what());
                ++failed;
            }
            std::fflush(stdout);
        }
        return failed ? 1 : 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
