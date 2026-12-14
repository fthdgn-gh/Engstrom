// replaycheck: runs recorded races (game::Replay, .jrp) again without
// graphics and compares them with their baselines, to see what a change to
// the physics, the AI or the race code did to the same drive.
//
//   replaycheck <juiced-folder> <replay.jrp or folder>... [--update]
//   replaycheck <juiced-folder> --autopilot <race> <out.jrp>
//
// --autopilot records a replay without anyone driving: the AI drives the
// player's car too (RaceSession::setAutopilot), from the go to a few seconds
// after every car has finished (or a generous time limit), the way the
// viewer starts a race after its track intro (4 s to the go).
//
// A replay's baseline is <name>.baseline.txt beside it: where every car was
// every 5 s, when each car completed each lap, finish times and order, and
// contact counts (so a recording that stops after a lap still compares times). --update writes it
// (after a change you mean). Otherwise the run is compared with it and the
// first drift is reported ("car 2 is 31 cm off at 45 s"). On the build and
// machine that recorded a baseline a replay matches it exactly; elsewhere
// (another compiler or CPU) small float differences grow, so expect drift
// late in a race there.
//
//   replaycheck <juiced-folder> --trace <file.trace>... [window options]
//   replaycheck <juiced-folder> --attract <1-3> [--save <folder>] [window options]
//
// The fidelity check (docs/port/fidelity.md): a drive trace's car is put in
// each sample's state, driven with the trace's controls for a short window
// and compared with the trace there; the errors are summed up by what the
// car was doing. --attract takes the attract demo's cars as traces (only a
// shakedown: what physics recorded them is open); --save writes them out.
// --self <race> <seconds> checks the check: Engstrom's own drive as a
// trace, with its velocities and without (near zero, else the check is
// wrong), and as coarse as the attract demo's keys (the error the keys'
// coarseness alone makes: the floor under --attract's numbers).
// Window options: --window <s> (0.5), --stride <s> (0.25), --csv <file>
// (every window's errors).

#include "assets/frontend/arcade_races.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/audio/car_effects.h"
#include "game/career/career_cars.h"
#include "game/career/career_data.h"
#include "game/career/career_race.h"
#include "game/race/car_looks.h"
#include "game/race/car_value.h"
#include "game/race/drive_trace.h"
#include "game/race/race_car.h"
#include "game/race/race_session.h"
#include "game/race/race_spec.h"
#include "game/race/race_track.h"
#include "game/race/replay.h"
#include "game/race/replay_file.h"
#include "game/race/show_off_zones.h"
#include "game/race/trace_windows.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

constexpr float kCheckEvery = 5.0f;     // seconds between position checkpoints
constexpr float kRunOn = 10.0f;         // seconds simulated after the input ends
constexpr float kPositionSlack = 1.0f;  // cm a car may differ by before it counts as drift
constexpr float kTimeSlack = 0.01f;     // seconds

struct CarResult {
    std::string name;
    bool finished = false;
    float finishTime = 0;
    int trackContactSteps = 0, carContactSteps = 0;
    float topSpeed = 0;                   // km/h
    std::vector<float> laps;              // race time at the end of each lap completed (s)
    float tyreWear = -1, brakeWear = -1;  // at the end (game::CarWear); -1: not in the baseline
};

struct Checkpoint {
    float time = 0;
    std::vector<std::array<float, 4>> cars;  // x, y, z (cm), distance along the race (m)
};

struct Run {
    int race = 0;
    float seconds = 0;
    std::vector<CarResult> cars;
    std::vector<int> order;
    std::vector<Checkpoint> checkpoints;
    // Show Off: the final score, the combo and the bonus zones done (-1: not Show Off).
    int score = -1, combo = 0, zonesDone = 0;
};

core::Vec3 positionOf(const physics::Vehicle& v) {
    const core::Mat4 m = v.placement();
    return {m.m[3], m.m[7], m.m[11]};
}

// An arcade race set up as the viewer sets it up (see game::arcadeEntries).
struct Race {
    game::RaceTrack track;
    std::unique_ptr<physics::CollisionMesh> ground;
    std::unique_ptr<game::RaceSession> session;
};

std::unique_ptr<Race> setUp(const std::string& installDir, const assets::ArcadeRaces& races, int number,
                            float startHold, int heat = 0) {
    const assets::ArcadeRace* race = races.find(number);
    if (!race) throw std::runtime_error("no arcade race " + std::to_string(number));
    const game::RaceSpec spec = game::raceSpec(*race);
    auto r = std::make_unique<Race>();
    r->track = game::loadRaceTrack(installDir, race->location);
    r->ground = std::make_unique<physics::CollisionMesh>(r->track.collision);
    r->session = std::make_unique<game::RaceSession>(r->track.route, r->ground.get(), race->laps);
    game::RaceSession& session = *r->session;
    session.startCountdown(startHold);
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
        session.setShowOffZones(game::loadShowOffAreas(installDir, r->track.location,
                                                       core::toLower(race->weather) == "wet",
                                                       core::toLower(race->time) == "night"));
    }
    session.setAiLevel(race->aiLevel);
    const game::PartsData parts = game::loadPartsData(installDir);
    // The cars as the game makes them: parts, and the looks' body kits (downforce).
    std::vector<game::RaceEntry> entries = game::arcadeEntries(spec, game::loadCrews(installDir), &parts.catalogue);
    game::markBodyKit(
        entries, game::arcadeLooks(spec, entries, parts.carDefs, parts.catalogue, game::loadLookTables(installDir)));
    for (const game::RaceEntry& e : entries) {
        game::addRaceEntry(session, e, game::loadRaceCar(installDir, e.car, e.parts, &parts), e.player,
                           e.car + (e.player ? "*" : ""));
    }
    session.placeOnGrid(heat);
    return r;
}

// A replay of race `number` with the AI at the player's wheel.
game::Replay recordAutopilot(const std::string& installDir, const assets::ArcadeRaces& races, int number) {
    constexpr float kHold = 4.0f;   // the go 4 s after the chase camera takes over (replay version 2+)
    constexpr float kAfter = 5.0f;  // seconds kept after the last car finishes
    const std::unique_ptr<Race> race = setUp(installDir, races, number, kHold);
    game::RaceSession& session = *race->session;
    game::Replay replay;
    replay.race = number;
    replay.startHold = kHold;
    session.setAutopilot(true);
    session.record(&replay);
    const float limit = session.raceDistance() / 100.0f / 8.0f + 60.0f;  // every lap at 8 m/s plus a minute
    float allDone = -1.0f;
    while (session.raceTime() < limit) {
        session.update(game::RaceSession::kStep, {});
        if (allDone < 0.0f) {
            bool all = true;
            for (int i = 0; i < session.carCount(); ++i) all = all && session.car(i).finished;
            if (all) allDone = session.raceTime();
        } else if (session.raceTime() >= allDone + kAfter) {
            break;
        }
    }
    return replay;
}

Run run(const std::string& installDir, const assets::ArcadeRaces& races, const game::Replay& replay) {
    const std::unique_ptr<Race> race = setUp(installDir, races, replay.race, replay.startHold, replay.heat);
    game::RaceSession& session = *race->session;
    session.play(&replay);

    Run r;
    r.race = replay.race;
    r.cars.resize(size_t(session.carCount()));
    for (int i = 0; i < session.carCount(); ++i) r.cars[size_t(i)].name = session.car(i).name;
    float nextCheck = 0.0f;
    while (!session.replayEnded(kRunOn)) {
        session.update(game::RaceSession::kStep, {});
        const float t = float(session.steps()) * game::RaceSession::kStep;
        for (int i = 0; i < session.carCount(); ++i) {
            // A lap ends at the step the car's lap count goes up.
            std::vector<float>& laps = r.cars[size_t(i)].laps;
            while (int(laps.size()) < session.car(i).lap) laps.push_back(session.raceTime());
            const physics::Vehicle& v = *session.car(i).vehicle;
            const auto contacts = v.bodyContacts();
            CarResult& c = r.cars[size_t(i)];
            if (contacts.rigid + contacts.spring > contacts.withCars) ++c.trackContactSteps;
            if (contacts.withCars > 0) ++c.carContactSteps;
            c.topSpeed = std::max(c.topSpeed, std::fabs(v.forwardSpeed()) * 3.6f);
        }
        if (t + 1e-4f >= nextCheck) {
            Checkpoint cp;
            cp.time = nextCheck;
            for (int i = 0; i < session.carCount(); ++i) {
                const core::Vec3 p = positionOf(*session.car(i).vehicle);
                cp.cars.push_back({p.x, p.y, p.z, session.car(i).race.distanceFromStart() / 100.0f});
            }
            r.checkpoints.push_back(cp);
            nextCheck += kCheckEvery;
        }
    }
    r.seconds = float(session.steps()) * game::RaceSession::kStep;
    for (int i = 0; i < session.carCount(); ++i) {
        r.cars[size_t(i)].finished = session.car(i).finished;
        r.cars[size_t(i)].finishTime = session.car(i).finishTime;
        r.cars[size_t(i)].tyreWear = session.car(i).wear.tyres();
        r.cars[size_t(i)].brakeWear = session.car(i).wear.brakes();
    }
    r.order = session.order();
    if (const game::ShowOff* so = session.showOff()) {
        r.score = int(so->score());
        r.combo = so->combo();
        for (const game::ShowOff::Zone& z : so->zones()) r.zonesDone += z.done;
    }
    return r;
}

std::string format(const Run& r) {
    std::ostringstream out;
    char buf[256];
    out << "# replaycheck baseline: race " << r.race << ", " << r.seconds << " s simulated\n";
    out << "# car: finish time (s, or dnf), track-contact steps, car-contact steps, top speed (km/h)\n";
    for (size_t i = 0; i < r.cars.size(); ++i) {
        const CarResult& c = r.cars[i];
        std::snprintf(buf, sizeof buf, "car %zu %s %s %d %d %.1f\n", i, c.name.c_str(),
                      c.finished ? std::to_string(c.finishTime).c_str() : "dnf", c.trackContactSteps, c.carContactSteps,
                      c.topSpeed);
        out << buf;
    }
    out << "# laps: per car, the race time at the end of each lap completed (s)\n";
    for (size_t i = 0; i < r.cars.size(); ++i) {
        out << "laps " << i;
        for (float t : r.cars[i].laps) {
            std::snprintf(buf, sizeof buf, " %.6f", t);
            out << buf;
        }
        out << '\n';
    }
    out << "# wear: per car, its tyres' and brakes' at the end (0..1)\n";
    for (size_t i = 0; i < r.cars.size(); ++i) {
        std::snprintf(buf, sizeof buf, "wear %zu %.6f %.6f\n", i, r.cars[i].tyreWear, r.cars[i].brakeWear);
        out << buf;
    }
    out << "order";
    for (int i : r.order) out << ' ' << i;
    if (r.score >= 0) {
        out << "\n# show off: final score, combo, bonus zones done\n";
        out << "showoff " << r.score << ' ' << r.combo << ' ' << r.zonesDone;
    }
    out << "\n# checkpoint: time (s), then per car x y z (cm) and distance (m)\n";
    for (const Checkpoint& cp : r.checkpoints) {
        std::snprintf(buf, sizeof buf, "at %.1f", cp.time);
        out << buf;
        for (const auto& c : cp.cars) {
            std::snprintf(buf, sizeof buf, "  %.1f %.1f %.1f %.2f", c[0], c[1], c[2], c[3]);
            out << buf;
        }
        out << '\n';
    }
    return out.str();
}

bool parse(const std::string& text, Run& r) {
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream l(line);
        std::string key;
        l >> key;
        if (key == "car") {
            size_t i;
            CarResult c;
            std::string finish;
            l >> i >> c.name >> finish >> c.trackContactSteps >> c.carContactSteps >> c.topSpeed;
            c.finished = finish != "dnf";
            if (c.finished) c.finishTime = std::strtof(finish.c_str(), nullptr);
            r.cars.push_back(c);
        } else if (key == "laps") {
            size_t i;
            l >> i;
            if (i < r.cars.size()) {
                for (float t; l >> t;) r.cars[i].laps.push_back(t);
            }
        } else if (key == "wear") {
            size_t i;
            l >> i;
            if (i < r.cars.size()) l >> r.cars[i].tyreWear >> r.cars[i].brakeWear;
        } else if (key == "order") {
            for (int i; l >> i;) r.order.push_back(i);
        } else if (key == "showoff") {
            l >> r.score >> r.combo >> r.zonesDone;
        } else if (key == "at") {
            Checkpoint cp;
            l >> cp.time;
            for (std::array<float, 4> c; l >> c[0] >> c[1] >> c[2] >> c[3];) cp.cars.push_back(c);
            r.checkpoints.push_back(cp);
        }
    }
    return !r.cars.empty();
}

// Prints how `now` differs from `base`; returns whether it matches.
bool compare(const Run& base, const Run& now) {
    bool same = true;
    if (base.cars.size() != now.cars.size()) {
        std::printf("  %zu cars, the baseline has %zu\n", now.cars.size(), base.cars.size());
        return false;
    }
    // The first checkpoint where any car is off, and the worst drift.
    float worst = 0, worstAt = 0;
    int worstCar = -1;
    bool reported = false;
    for (size_t k = 0; k < std::min(base.checkpoints.size(), now.checkpoints.size()); ++k) {
        for (size_t i = 0; i < now.cars.size() && i < base.checkpoints[k].cars.size(); ++i) {
            const auto &a = base.checkpoints[k].cars[i], &b = now.checkpoints[k].cars[i];
            const float d = std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) +
                                      (a[2] - b[2]) * (a[2] - b[2]));
            if (d > kPositionSlack && !reported) {
                std::printf("  first drift: car %zu (%s) %.0f cm off at %.0f s\n", i, now.cars[i].name.c_str(), d,
                            now.checkpoints[k].time);
                reported = true;
                same = false;
            }
            if (d > worst) {
                worst = d;
                worstAt = now.checkpoints[k].time;
                worstCar = int(i);
            }
        }
    }
    if (worstCar >= 0 && worst > kPositionSlack) {
        std::printf("  most drift: car %d %.1f m off at %.0f s\n", worstCar, worst / 100.0f, worstAt);
    }
    for (size_t i = 0; i < now.cars.size(); ++i) {
        const CarResult &a = base.cars[i], &b = now.cars[i];
        if (a.finished != b.finished || (a.finished && std::fabs(a.finishTime - b.finishTime) > kTimeSlack)) {
            std::printf("  car %zu (%s): finished %s, was %s\n", i, b.name.c_str(),
                        b.finished ? (std::to_string(b.finishTime) + " s").c_str() : "no",
                        a.finished ? (std::to_string(a.finishTime) + " s").c_str() : "no");
            same = false;
        }
        if (a.tyreWear >= 0.0f &&
            (std::fabs(a.tyreWear - b.tyreWear) > 1e-5f || std::fabs(a.brakeWear - b.brakeWear) > 1e-5f)) {
            std::printf("  car %zu (%s): wear tyres %.5f brakes %.5f, were %.5f %.5f\n", i, b.name.c_str(), b.tyreWear,
                        b.brakeWear, a.tyreWear, a.brakeWear);
            same = false;
        }
        if (a.trackContactSteps != b.trackContactSteps || a.carContactSteps != b.carContactSteps) {
            std::printf("  car %zu (%s): contact steps track %d car %d, were %d %d\n", i, b.name.c_str(),
                        b.trackContactSteps, b.carContactSteps, a.trackContactSteps, a.carContactSteps);
            same = false;
        }
    }
    // Laps: the first that ends at a different time, and any missing or extra.
    for (size_t i = 0; i < now.cars.size(); ++i) {
        const std::vector<float>&a = base.cars[i].laps, &b = now.cars[i].laps;
        for (size_t k = 0; k < std::min(a.size(), b.size()); ++k) {
            if (std::fabs(a[k] - b[k]) > kTimeSlack) {
                const float was = a[k] - (k ? a[k - 1] : 0.0f), is = b[k] - (k ? b[k - 1] : 0.0f);
                std::printf("  car %zu (%s): lap %zu took %.3f s, was %.3f s (%+.3f)\n", i, now.cars[i].name.c_str(),
                            k + 1, is, was, is - was);
                same = false;
                break;
            }
        }
        if (a.size() != b.size()) {
            std::printf("  car %zu (%s): %zu laps completed, was %zu\n", i, now.cars[i].name.c_str(), b.size(),
                        a.size());
            same = false;
        }
    }
    if (base.order != now.order) {
        std::printf("  the finishing order changed\n");
        same = false;
    }
    if (base.score != now.score || base.combo != now.combo || base.zonesDone != now.zonesDone) {
        std::printf("  show off: score %d, combo x%d, %d zones done; was %d, x%d, %d\n", now.score, now.combo,
                    now.zonesDone, base.score, base.combo, base.zonesDone);
        same = false;
    }
    return same;
}

// The fidelity check's windows over each trace; whether every trace ran.
bool checkTraces(const std::string& installDir, std::vector<game::DriveTrace> traces,
                 const game::WindowOptions& options, const std::string& csvPath) {
    std::ofstream csv;
    if (!csvPath.empty()) {
        csv.open(csvPath, std::ios::binary);
        csv << "trace,start,length,kind,position_cm,heading_deg,speed_ms,lateral_ms,yaw_degs,rpm\n";
    }
    const game::PartsData parts = game::loadPartsData(installDir);
    std::map<std::string, std::unique_ptr<physics::CollisionMesh>> grounds;
    std::vector<game::WindowError> all;
    bool ok = true;
    for (size_t n = 0; n < traces.size(); ++n) {
        game::DriveTrace& trace = traces[n];
        game::fillVelocities(trace);
        if (trace.race > 0 && !trace.partsGiven) {
            // The player's car as that arcade race dresses it.
            core::GameFiles scripts(installDir);
            scripts.mount("scripts.dat");
            auto text = scripts.read("arcaderaces.txt");
            if (!text) throw std::runtime_error("no arcaderaces.txt in scripts.dat");
            const assets::ArcadeRaces races =
                assets::parseArcadeRaces(std::string(text->begin(), text->end()), "arcaderaces.txt");
            const std::unique_ptr<Race> race = setUp(installDir, races, trace.race, 0.0f);
            for (int i = 0; i < race->session->carCount(); ++i) {
                if (race->session->car(i).player) trace.parts = race->session->car(i).parts;
            }
            trace.partsGiven = true;
        }
        std::unique_ptr<physics::CollisionMesh>& ground = grounds[trace.route];
        if (!ground) {
            const game::RaceTrack track = game::loadRaceTrack(installDir, trace.route);
            ground = std::make_unique<physics::CollisionMesh>(track.collision);
        }
        game::RaceCar car = game::loadRaceCar(installDir, trace.car, trace.parts, &parts);
        physics::Vehicle prototype(car.dynamics, car.upgrades, std::move(car.shapes));
        game::tuneCarForRace(prototype, trace.player, game::carCornering(trace.car, car.dynamics));
        const std::vector<game::WindowError> windows = game::compareWindows(trace, prototype, ground.get(), options);
        std::printf("%s: %s on %s, %zu samples, %.1f s, %zu windows\n", trace.source.c_str(), trace.car.c_str(),
                    trace.route.c_str(), trace.samples.size(),
                    double(trace.samples.back().time - trace.samples.front().time), windows.size());
        if (windows.empty()) ok = false;
        const auto contact = std::count_if(windows.begin(), windows.end(), [](const game::WindowError& w) {
            return w.kind == game::WindowKind::Contact;
        });
        if (!windows.empty() && contact * 2 > long(windows.size())) {
            std::printf("  warning: %ld of %zu windows touch the track: little clean driving to judge\n", long(contact),
                        windows.size());
        }
        for (const std::string& line : game::summarizeWindows(windows)) std::printf("  %s\n", line.c_str());
        for (const game::WindowError& w : windows) {
            if (csv) {
                char buf[256];
                std::snprintf(buf, sizeof buf, "%zu,%.3f,%.3f,%s,%.2f,%.3f,%.3f,%.3f,%.3f,%.1f\n", n, double(w.start),
                              double(w.length), game::windowKindName(w.kind), double(w.position), double(w.heading),
                              double(w.speed), double(w.lateral), double(w.yawRate), double(w.rpm));
                csv << buf;
            }
            all.push_back(w);
        }
    }
    if (traces.size() > 1) {
        std::printf("all traces:\n");
        for (const std::string& line : game::summarizeWindows(all)) std::printf("  %s\n", line.c_str());
    }
    return ok;
}

// The attract demo `number`'s cars as traces (docs/formats/replays.md).
std::vector<game::DriveTrace> attractTraces(const std::string& installDir, int number) {
    const std::string base = installDir + "/attracts/attract" + std::to_string(number);
    const auto hdr = core::GameFiles::readFile(base + ".hdr"), dat = core::GameFiles::readFile(base + ".dat");
    if (!hdr || !dat) throw std::runtime_error("no " + base + ".hdr/.dat");
    const game::ReplayFile file = game::readReplayFile(*hdr, *dat);
    const auto data = game::career::loadCareerData(installDir);
    if (!data) throw std::runtime_error("no career data");
    // Each car's id and parts, with its look's body kit (downforce), as the
    // demo's race dresses them.
    std::vector<game::RaceEntry> entries;
    std::vector<assets::CarLook> looks;
    for (const game::career::CarRecord& record : file.cars) {
        const int car = game::career::recordCar(record, *data);
        if (car < 0 || size_t(car) >= data->cars.size()) throw std::runtime_error("an unknown car in " + base);
        game::RaceEntry e;
        e.car = data->cars[size_t(car)].id;
        e.parts = game::career::recordParts(record, false);
        entries.push_back(e);
        looks.push_back(game::career::recordLook(record, *data));
    }
    game::markBodyKit(entries, looks);
    std::vector<std::string> cars;
    std::vector<game::FittedParts> parts;
    for (const game::RaceEntry& e : entries) {
        cars.push_back(e.car);
        parts.push_back(e.parts);
    }
    return game::replayTraces(file, cars, parts, "attract" + std::to_string(number));
}

// The harness's own check: Engstrom's car through arcade race `number` for
// `seconds` from the go, as a trace sampled every step (its exact
// velocities, or none with `noVelocity`). The autopilot drives, its pull
// towards the line turned off (it moves the car outside the physics); the
// other cars are left out of the windows, so a race the player drives alone
// suits it best. Its windows should come out near zero.
game::DriveTrace selfTrace(const std::string& installDir, int number, float seconds, bool noVelocity) {
    core::GameFiles scripts(installDir);
    scripts.mount("scripts.dat");
    auto text = scripts.read("arcaderaces.txt");
    if (!text) throw std::runtime_error("no arcaderaces.txt in scripts.dat");
    const assets::ArcadeRaces races =
        assets::parseArcadeRaces(std::string(text->begin(), text->end()), "arcaderaces.txt");
    const assets::ArcadeRace& spec = *races.find(number);
    const std::unique_ptr<Race> race = setUp(installDir, races, number, 0.0f);
    game::RaceSession& session = *race->session;
    session.setAutopilot(true);
    int player = 0;
    for (int i = 0; i < session.carCount(); ++i) {
        if (session.car(i).player) player = i;
    }
    session.car(player).ai.setLinePull(false);
    game::DriveTrace t;
    t.source = "self, race " + std::to_string(number) + (noVelocity ? ", no velocity" : "");
    t.route = spec.location;
    t.car = session.car(player).name;
    if (!t.car.empty() && t.car.back() == '*') t.car.pop_back();
    t.parts = session.car(player).parts;
    t.partsGiven = true;
    t.player = true;
    t.wet = core::toLower(spec.weather) == "wet";
    // From the go: the grid holds the cars still, outside the physics.
    while (session.raceTime() <= 0.0f) session.update(game::RaceSession::kStep, {});
    const physics::Vehicle& v = *session.car(player).vehicle;
    const int start = int(session.steps());
    while (session.raceTime() < seconds) {
        game::TraceSample s;
        s.time = float(int(session.steps()) - start) * game::RaceSession::kStep;
        const physics::Vehicle::Motion m = v.motion();
        s.centre = m.centre;
        s.orientation = m.orientation;
        s.hasVelocity = !noVelocity;
        if (s.hasVelocity) {
            s.localVelocity = m.localVelocity;
            s.localAngularVelocity = m.localAngularVelocity;
        }
        s.wheelSpin = v.wheelSpins();
        s.rpm = v.rpm();
        s.clutch = v.clutchLocked() ? 1.0f : v.clutchInUse() ? v.clutchEngage() : 0.0f;
        s.brakeMu = v.uniformBrakeMu();
        s.tyreLateralMu = v.uniformTyreLateralMu();
        const int gearBefore = v.gear();
        session.update(game::RaceSession::kStep, {});
        // The step's gear: the AI's shift comes before the step (its clutch
        // then re-slips: the sample's clutch is the one before), the
        // automatic's within it.
        s.gear = v.gear();
        if (s.gear != gearBefore && s.clutch > 0.0f) s.clutch = 0.001f;  // slipping again from nothing
        s.controls = session.car(player).controls;
        t.samples.push_back(s);
    }
    return t;
}

// A trace made as coarse as the attract demo's keys (docs/formats/replays.md,
// ".dat"): every 15th sample (0.25 s at 60 Hz), no velocities, the throttle
// in thirds and the steering in fifteenths (both rounded toward zero), the
// brake a bit (played as 0.5), the controls blended between keys.
game::DriveTrace attractQuality(game::DriveTrace t) {
    std::vector<game::TraceSample> keys;
    for (size_t k = 0; k < t.samples.size(); k += 15) {
        game::TraceSample s = t.samples[k];
        s.hasVelocity = false;
        s.clutch = -1.0f;
        s.controls.throttle = std::floor(std::clamp(s.controls.throttle, 0.0f, 1.0f) * 3.0f) / 3.0f;
        s.controls.steering = std::floor((std::clamp(s.controls.steering, -1.0f, 1.0f) + 1.0f) * 15.0f) / 15.0f - 1.0f;
        s.controls.brake = s.controls.brake > 0.0f ? 0.5f : 0.0f;
        s.controls.handbrake = 0.0f;
        keys.push_back(s);
    }
    t.samples = std::move(keys);
    t.blendControls = true;
    t.source += ", attract quality";
    return t;
}

int traceMain(const std::string& installDir, int argc, char** argv) {
    game::WindowOptions options;
    std::string csv, save;
    std::vector<game::DriveTrace> traces;
    try {
        for (int i = 2; i < argc; ++i) {
            const std::string a = argv[i];
            const bool more = i + 1 < argc;
            if (a == "--window" && more) {
                options.length = std::strtof(argv[++i], nullptr);
            } else if (a == "--stride" && more) {
                options.stride = std::strtof(argv[++i], nullptr);
            } else if (a == "--csv" && more) {
                csv = argv[++i];
            } else if (a == "--save" && more) {
                save = argv[++i];
            } else if (a == "--attract" && more) {
                for (game::DriveTrace& t : attractTraces(installDir, std::atoi(argv[++i]))) traces.push_back(t);
            } else if (a == "--self" && i + 2 < argc) {
                const int race = std::atoi(argv[++i]);
                const float seconds = std::strtof(argv[++i], nullptr);
                traces.push_back(selfTrace(installDir, race, seconds, false));
                traces.push_back(selfTrace(installDir, race, seconds, true));
                traces.push_back(attractQuality(traces.back()));
            } else if (a == "--trace") {
                // the files follow
            } else {
                std::ifstream in(a, std::ios::binary);
                if (!in) throw std::runtime_error("cannot read " + a);
                std::string error;
                auto t = game::parseDriveTrace(std::string(std::istreambuf_iterator<char>(in), {}), &error);
                if (!t) throw std::runtime_error(a + ": " + error);
                if (t->source.empty()) t->source = fs::path(a).filename().string();
                traces.push_back(std::move(*t));
            }
        }
        if (traces.empty()) throw std::runtime_error("no traces");
        if (!save.empty()) {
            fs::create_directories(save);
            for (size_t n = 0; n < traces.size(); ++n) {
                std::string name = traces[n].source;
                std::replace_if(name.begin(), name.end(), [](char c) { return !std::isalnum(uint8_t(c)); }, '_');
                const fs::path path = fs::path(save) / (name + ".trace");
                std::ofstream(path, std::ios::binary) << game::formatDriveTrace(traces[n]);
                std::printf("written: %s\n", path.string().c_str());
            }
        }
        return checkTraces(installDir, std::move(traces), options, csv) ? EXIT_SUCCESS : EXIT_FAILURE;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "replaycheck: %s\n", e.what());
        return 1;
    }
}

} // namespace

int main(int argc, char** argv) {
    core::setDiagnostics(true);  // a developer tool: the log's diagnostics too
    if (argc < 3) {
        std::fprintf(stderr,
                     "usage: replaycheck <juiced-folder> <replay.jrp or folder>... [--update]\n"
                     "       replaycheck <juiced-folder> --autopilot <race> <out.jrp>\n"
                     "       replaycheck <juiced-folder> --trace <file.trace>... [--window s] [--stride s] [--csv f]\n"
                     "       replaycheck <juiced-folder> --attract <1-3> [--save folder] [--window s] ...\n");
        return 2;
    }
    const std::string installDir = argv[1];
    if (std::string(argv[2]) == "--trace" || std::string(argv[2]) == "--attract" || std::string(argv[2]) == "--self") {
        return traceMain(installDir, argc, argv);
    }
    if (argc == 5 && std::string(argv[2]) == "--autopilot") {
        try {
            core::GameFiles scripts(installDir);
            scripts.mount("scripts.dat");
            auto text = scripts.read("arcaderaces.txt");
            if (!text) throw std::runtime_error("no arcaderaces.txt in scripts.dat");
            const assets::ArcadeRaces races =
                assets::parseArcadeRaces(std::string(text->begin(), text->end()), "arcaderaces.txt");
            const game::Replay replay = recordAutopilot(installDir, races, std::atoi(argv[3]));
            if (!replay.save(argv[4])) throw std::runtime_error(std::string("cannot write ") + argv[4]);
            std::printf("%s: race %d on autopilot, %.0f s\n", argv[4], replay.race, double(replay.seconds()));
            return 0;
        } catch (const std::exception& e) {
            std::fprintf(stderr, "replaycheck: %s\n", e.what());
            return 1;
        }
    }
    bool update = false;
    std::vector<fs::path> files;
    for (int i = 2; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--update") {
            update = true;
        } else if (fs::is_directory(a)) {
            for (const auto& e : fs::directory_iterator(a)) {
                if (e.path().extension() == ".jrp") files.push_back(e.path());
            }
        } else {
            files.push_back(a);
        }
    }
    std::sort(files.begin(), files.end());
    try {
        core::GameFiles scripts(installDir);
        scripts.mount("scripts.dat");
        auto text = scripts.read("arcaderaces.txt");
        if (!text) throw std::runtime_error("no arcaderaces.txt in scripts.dat");
        const assets::ArcadeRaces races =
            assets::parseArcadeRaces(std::string(text->begin(), text->end()), "arcaderaces.txt");

        int matched = 0, changed = 0, failed = 0;
        for (const fs::path& file : files) {
            std::string error;
            const auto replay = game::Replay::load(file.string(), &error);
            if (!replay) {
                std::printf("%s: %s\n", file.filename().string().c_str(), error.c_str());
                ++failed;
                continue;
            }
            const Run now = run(installDir, races, *replay);
            const fs::path baselinePath = fs::path(file).replace_extension(".baseline.txt");
            std::string line;
            for (int i : now.order) {
                const CarResult& c = now.cars[size_t(i)];
                line += " " + c.name + (c.finished ? " " + std::to_string(int(c.finishTime)) + "s" : " dnf");
            }
            std::printf("%s: race %d, %.0f s;%s\n", file.filename().string().c_str(), now.race, now.seconds,
                        line.c_str());
            if (update) {
                std::ofstream(baselinePath, std::ios::binary) << format(now);  // LF on every platform
                std::printf("  baseline written: %s\n", baselinePath.string().c_str());
                ++matched;
                continue;
            }
            std::ifstream in(baselinePath);
            Run base;
            if (!in || !parse(std::string(std::istreambuf_iterator<char>(in), {}), base)) {
                std::printf("  no baseline (run with --update to write %s)\n",
                            baselinePath.filename().string().c_str());
                ++failed;
                continue;
            }
            if (compare(base, now)) {
                std::printf("  matches its baseline\n");
                ++matched;
            } else {
                ++changed;
            }
        }
        std::printf("%d matched, %d changed, %d failed\n", matched, changed, failed);
        return changed || failed ? EXIT_FAILURE : EXIT_SUCCESS;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
