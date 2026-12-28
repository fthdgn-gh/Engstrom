// racecheck: runs arcade races without graphics, every car (the player's
// too) driven by the AI (game::AiDriver), and reports who finishes and when. A
// check that races work end to end on the real tracks. A Show Off race needs
// the player's car (its clock runs for that car), so there the player's car
// is added as the player's and driven on autopilot.
//
//   racecheck <juiced-folder> [--trace <car>] [--rivals <file>] [--file <file>] [race numbers...]   (default: all)
//
// --file runs a mod's arcade-series.toml (docs/port/arcade-series.md) in
// place of the game's races, numbered from 1 in the file's order.
// --trace prints one car's state (grid order, 0 = pole) every half second.
// --rivals adds the player's car as the player's, on autopilot, in every race
// and drives the others by that rivals.toml (docs/port/rivals.md; an empty
// file: as the game's, against a player).

#include "assets/car/car_dynamics.h"
#include "assets/frontend/arcade_races.h"
#include "assets/frontend/challenge_series.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/race/car_looks.h"
#include "game/race/car_value.h"
#include "game/race/race_car.h"
#include "game/race/race_session.h"
#include "game/race/race_spec.h"
#include "game/race/race_track.h"
#include "game/race/rivals.h"
#include "game/race/show_off_zones.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <fstream>
#include <iterator>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    core::setDiagnostics(true);  // a developer tool: the log's diagnostics too
    if (argc < 2) {
        std::fprintf(stderr, "usage: racecheck <juiced-folder> [race numbers...]\n");
        return 2;
    }
    const std::string installDir = argv[1];
    try {
        core::GameFiles scripts(installDir);
        scripts.mount("scripts.dat");
        auto text = scripts.read("arcaderaces.txt");
        if (!text) throw std::runtime_error("no arcaderaces.txt in scripts.dat");
        assets::ArcadeRaces races =
            assets::parseArcadeRaces(std::string(text->begin(), text->end()), "arcaderaces.txt");
        const std::vector<assets::Crew> crews = game::loadCrews(installDir);

        std::vector<int> numbers;
        int trace = -1;
        std::optional<game::RivalTuning> rivals;
        std::optional<assets::ChallengeList> series;  // --file's
        const auto readText = [](const std::string& path) {
            std::ifstream file(path, std::ios::binary);
            if (!file) throw std::runtime_error("cannot read " + path);
            return std::string((std::istreambuf_iterator<char>(file)), {});
        };
        for (int i = 2; i < argc; ++i) {
            if (std::string(argv[i]) == "--trace" && i + 1 < argc) {
                trace = std::atoi(argv[++i]);
            } else if (std::string(argv[i]) == "--rivals" && i + 1 < argc) {
                const std::string path = argv[++i];
                rivals.emplace();
                game::addRivalTuning(*rivals, readText(path), path);
            } else if (std::string(argv[i]) == "--file" && i + 1 < argc) {
                const std::string path = argv[++i];
                series.emplace();
                assets::addArcadeSeries(*series, readText(path), path);
                races = series->races;
            } else {
                numbers.push_back(std::atoi(argv[i]));
            }
        }
        if (numbers.empty()) {
            for (size_t i = 0; i < races.races.size(); ++i)
                numbers.push_back(series ? int(i) + 1 : races.races[i].number);
        }

        int complete = 0, failed = 0;
        for (int number : numbers) {
            const bool listed = number >= 1 && size_t(number) <= races.races.size();
            const assets::ArcadeRace* race = !series  ? races.find(number)
                                             : listed ? &races.races[size_t(number) - 1]
                                                      : nullptr;
            if (!race) {
                std::printf("race %d: not in the file\n", number);
                ++failed;
                continue;
            }
            try {
                const game::RaceSpec spec = game::raceSpec(*race);
                const game::RaceTrack track = game::loadRaceTrack(installDir, race->location);
                const physics::CollisionMesh ground(track.collision);
                game::RaceSession session(track.route, &ground, race->laps);
                session.setSprint(race->type == "Sprint");
                session.setWet(core::toLower(race->weather) == "wet");
                session.setExtremeNitro(race->extremeNitro);
                session.setChallenge(game::RaceSession::challengeOf(race->type), race->challenge);
                if (race->type == "ShowOff") {  // three minutes, the car's multiplier (game-modes.md, "Show Off")
                    const game::PartsData data = game::loadPartsData(installDir);
                    const std::vector<game::RaceEntry> dressed =
                        game::arcadeEntries(spec, game::loadCrews(installDir), &data.catalogue);
                    const int value = game::arcadePlayerValue(spec, dressed, data, installDir);
                    session.setShowOff(3.0f, game::ShowOff::carMultiplier(value));
                    session.setShowOffZones(game::loadShowOffAreas(installDir, track.location,
                                                                   core::toLower(race->weather) == "wet",
                                                                   core::toLower(race->time) == "night"));
                }
                session.setElimination(race->elimination, race->eliminationSeconds);
                session.setAiLevel(race->aiLevel);
                const game::PartsData parts = game::loadPartsData(installDir);
                const bool showOff = race->type == "ShowOff";
                const bool withPlayer = showOff || rivals;
                if (rivals) session.setRivals(*rivals);
                // The cars as the game makes them: parts, and the looks' body kits (downforce).
                std::vector<game::RaceEntry> entries = game::arcadeEntries(spec, crews, &parts.catalogue);
                game::markBodyKit(entries, game::arcadeLooks(spec, entries, parts.carDefs, parts.catalogue,
                                                             game::loadLookTables(installDir)));
                for (const game::RaceEntry& e : entries) {
                    game::addRaceEntry(session, e, game::loadRaceCar(installDir, e.car, e.parts, &parts),
                                       withPlayer && e.player, e.car + (e.player ? "*" : ""));
                }
                session.placeOnGrid();
                if (withPlayer) session.setAutopilot(true);
                // Generous time: every lap at 8 m/s plus a minute.
                const float limit = session.raceDistance() / 100.0f / 8.0f + 60.0f;
                int finishers = 0;
                float nextTrace = 0.0f;
                // How much the drivers weave: steering direction flips (sampled
                // every 0.25 s) and the mean steer angle, while racing.
                std::vector<float> lastSteer(size_t(session.carCount()), 0.0f);
                long flips = 0, samples = 0;
                double steerSum = 0;
                while (session.raceTime() < limit) {
                    session.update(0.25f, {});
                    if (session.phase() == game::RaceSession::Phase::Racing) {
                        for (int i = 0; i < session.carCount(); ++i) {
                            if (session.car(i).finished) continue;
                            const float steer = session.car(i).vehicle->wheelInfo(0).steer;
                            if (steer * lastSteer[size_t(i)] < 0.0f) ++flips;
                            lastSteer[size_t(i)] = steer;
                            steerSum += std::fabs(steer);
                            ++samples;
                        }
                    }
                    if (trace >= 0 && trace < session.carCount() && session.raceTime() >= nextTrace) {
                        nextTrace = session.raceTime() + 0.5f;
                        const auto& c = session.car(trace);
                        const physics::Vehicle& v = *c.vehicle;
                        const core::Mat4 m = v.placement();
                        const auto contacts = v.bodyContacts();
                        int wheels = 0;
                        for (int w = 0; w < v.wheelCount(); ++w) wheels += v.wheelInfo(w).contact;
                        std::printf(
                            "  %6.1fs %s: %7.1f m, %6.1f m/s, gear %d, at (%.0f, %.0f, %.0f), up %.2f, "
                            "nose (%.2f, %.2f), %d wheels, %d rigid / %d spring / %d with cars\n",
                            session.raceTime(), c.name.c_str(), c.race.distanceFromStart() / 100.0f, v.forwardSpeed(),
                            v.gear() - 1, m.m[3], m.m[7], m.m[11], m.m[5], m.m[2], m.m[10], wheels, contacts.rigid,
                            contacts.spring, contacts.withCars);
                    }
                    finishers = 0;
                    for (int i = 0; i < session.carCount(); ++i) finishers += session.car(i).finished;
                    if (finishers == session.carCount()) break;
                }
                std::string results;
                for (int i : session.order()) {
                    const auto& c = session.car(i);
                    char buf[64];
                    if (c.finished) {
                        std::snprintf(buf, sizeof buf, " %s %.1fs%s", c.name.c_str(), c.finishTime,
                                      c.out ? " out" : "");
                    } else {
                        std::snprintf(buf, sizeof buf, " %s dnf", c.name.c_str());
                    }
                    results += buf;
                }
                if (samples > 0) {
                    std::printf("  steering: %.0f flips a minute per car, mean %.1f degrees\n",
                                double(flips) / (double(samples) * 0.25 / 60.0), steerSum / double(samples) * 57.29578);
                }
                std::printf("race %2d %-9s %-22s %d laps %5.0f m: %d/%d finished;%s\n", number, race->type.c_str(),
                            race->location.c_str(), session.laps(), session.raceDistance() / 100.0f, finishers,
                            session.carCount(), results.c_str());
                if (const game::ShowOff* so = session.showOff()) {
                    int done = 0;
                    for (const game::ShowOff::Zone& z : so->zones()) done += z.done;
                    std::printf("  show off: score %d, combo x%d, %d/%d bonus zones done\n", int(so->score()),
                                so->combo(), done, int(so->zones().size()));
                }
                // Where the cars that did not finish ended up.
                for (int i = 0; i < session.carCount(); ++i) {
                    const auto& c = session.car(i);
                    if (c.finished) continue;
                    const physics::Vehicle& v = *c.vehicle;
                    const core::Mat4 m = v.placement();
                    const auto contacts = v.bodyContacts();
                    std::printf(
                        "  %s: at %.0f of %.0f m, %.1f m/s, up %.2f, %d rigid / %d spring contacts, "
                        "at (%.0f, %.0f, %.0f)\n",
                        c.name.c_str(), c.race.distanceFromStart() / 100.0f, session.raceDistance() / 100.0f,
                        v.forwardSpeed(), m.m[5], contacts.rigid, contacts.spring, m.m[3], m.m[7], m.m[11]);
                }
                std::fflush(stdout);
                if (finishers == session.carCount()) {
                    ++complete;
                } else {
                    ++failed;
                }
            } catch (const std::exception& e) {
                std::printf("race %2d: error: %s\n", number, e.what());
                ++failed;
            }
        }
        std::printf("%d race(s) with every car finishing, %d not\n", complete, failed);
        return failed ? EXIT_FAILURE : EXIT_SUCCESS;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
