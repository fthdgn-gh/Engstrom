// assetcheck: parses every texture, mesh, model and material, and every
// track's definition, textures, materials and geometry layers, in a Juiced
// install with the C++ readers and reports how many succeed.
//
//   assetcheck <game-folder> <names-file>
//
// <names-file> is the community path list (FileNames.list,
// see README); archives store only name hashes. The expected counts are in
// docs/formats/ and match the Python readers in tools/.

#include "city_check.h"

#include "assets/audio/audio_bank.h"
#include "assets/car/boh_model.h"
#include "assets/car/car_dynamics.h"
#include "assets/car/collision_shape.h"
#include "assets/frontend/arcade_races.h"
#include "assets/frontend/ui_window.h"
#include "assets/graphics/d8f_font.h"
#include "assets/graphics/d8m_mesh.h"
#include "assets/graphics/dds_texture.h"
#include "assets/graphics/ddt_texture.h"
#include "assets/graphics/pmd_material.h"
#include "assets/track/intro_camera.h"
#include "assets/track/track_collision.h"
#include "assets/track/track_files.h"
#include "core/byte_reader.h"
#include "core/dat_archive.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"
#include "game/race/race_track.h"
#include "physics/vehicle.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

// Drops a car onto flat ground and checks it comes to rest on its four
// tyres, upright: a smoke test of the dynamics with physics::Vehicle.
void settleOnFlatGround(const assets::CarDynamics& car, const std::string& name) {
    static const physics::CollisionMesh ground = [] {
        assets::TrackCollision c;
        c.surfaces.resize(1);
        c.vertices = {{-100000, 0, -100000}, {100000, 0, -100000}, {100000, 0, 100000}, {-100000, 0, 100000}};
        assets::CollisionTriangle a, b;
        a.vertices = {0, 2, 1};
        b.vertices = {0, 3, 2};
        a.normal = b.normal = {0, 1, 0};
        c.triangles = {a, b};
        return physics::CollisionMesh(c, 50000.0f);
    }();
    physics::Vehicle v(car);
    v.place({0, 5, 0}, 0.0f);
    for (int i = 0; i < 180; ++i) v.step(1.0f / 60.0f, {}, &ground);
    const core::Vec3 velocity = v.velocity();
    const core::Mat4 m = v.placement();
    bool touching = true;
    for (int i = 0; i < v.wheelCount(); ++i) touching = touching && v.wheelInfo(i).contact;
    if (!std::isfinite(m.m[7]) || core::dot(velocity, velocity) > 0.01f || m.m[5] < 0.99f || !touching) {
        throw core::ParseError(name + ": the car does not come to rest on its wheels");
    }
}

struct Tally {
    int ok = 0;
    int failed = 0;
    std::string firstError;
};

std::vector<std::string> archivesIn(const fs::path& root) {
    std::vector<std::string> out;
    for (const auto& entry : fs::recursive_directory_iterator(root)) {
        if (!entry.is_regular_file() || core::toLower(entry.path().extension().string()) != ".dat") continue;
        const std::string rel = fs::relative(entry.path(), root).generic_string();
        if (rel.rfind("audio/", 0) == 0 || rel == "replay.dat" || rel == "steering.dat") continue;
        if (rel.rfind("attracts/", 0) == 0) continue;
        out.push_back(rel);
    }
    return out;
}

} // namespace

int main(int argc, char** argv) {
    core::setDiagnostics(true);  // a developer tool: the log's diagnostics too
    if (argc != 3) {
        std::fprintf(stderr, "usage: assetcheck <game-folder> <names-file>\n");
        return 2;
    }
    const fs::path root = argv[1];

    std::vector<std::string> names;
    std::ifstream list(argv[2]);
    for (std::string line; std::getline(list, line);) {
        line = core::trim(line);
        if (!line.empty()) names.push_back(line);
    }
    std::printf("%zu known paths\n", names.size());

    std::map<std::string, Tally> tallies;  // by extension
    for (const std::string& rel : archivesIn(root)) {
        core::DatArchive archive((root / rel).string());
        for (const std::string& name : names) {
            const std::string ext = core::toLower(fs::path(name).extension().string());
            const bool dynamics = ext == ".txt" && core::toLower(name).rfind("dynamic_", 0) == 0;
            const bool arcade = core::toLower(name) == "arcaderaces.txt";
            const bool captions = ext == ".eng" || ext == ".fre" || ext == ".ger" || ext == ".ita" || ext == ".spa";
            if (!arcade && ext != ".ddt" && ext != ".d8m" && ext != ".boh" && ext != ".pmd" && ext != ".tdf" &&
                ext != ".d8w" && ext != ".dds" && ext != ".cld" && ext != ".ocd" && ext != ".d8f" && ext != ".ui" &&
                ext != ".cam" && !captions && !dynamics) {
                continue;
            }
            auto data = archive.read(name);
            if (!data || data->empty()) continue;
            // In track archives, .d8m files are route material tables, not meshes.
            const bool trackMaterials = ext == ".d8m" && rel.rfind("tracks/", 0) == 0;
            Tally& t = tallies[trackMaterials ? ".d8m (track materials)"
                               : dynamics     ? "dynamic_*.txt"
                               : arcade       ? "arcaderaces.txt"
                               : captions     ? "captions (.eng, .fre, ...)"
                                              : ext];
            try {
                if (arcade) {
                    const auto r = assets::parseArcadeRaces(std::string(data->begin(), data->end()), name);
                    for (const auto& race : r.races) {
                        if (!race.player() || race.location.empty()) {
                            throw core::ParseError(name + ": race " + std::to_string(race.number) +
                                                   " without a player car or a location");
                        }
                    }
                } else if (dynamics) {
                    const auto d = assets::parseCarDynamics(std::string(data->begin(), data->end()), name);
                    if (d.isCar && (d.wheels.size() != 4 || d.contacts.size() < 4)) {
                        throw core::ParseError(name + ": a car without four wheels and tyre contacts");
                    }
                    if (d.isCar) settleOnFlatGround(d, name);
                } else if (trackMaterials) {
                    assets::parseTrackMaterials(*data, name);
                } else if (ext == ".cld") {
                    const auto c = assets::parseTrackCollision(*data, name);
                    if (c.triangles.empty()) throw core::ParseError(name + ": no triangles");
                    if (c.index.nodes.empty()) throw core::ParseError(name + ": no quadtree");
                } else if (ext == ".d8f") {
                    const auto font = assets::parseD8f(*data, name);
                    if (font.glyphs.empty() || font.pages.empty()) throw core::ParseError(name + ": no glyphs");
                } else if (ext == ".cam") {
                    const auto cam = assets::parseIntroCamera(*data, name);
                    if (cam.shots.empty()) throw core::ParseError(name + ": no shots");
                } else if (ext == ".ui") {
                    assets::parseUiWindow(std::string(data->begin(), data->end()), name);  // five are empty
                } else if (captions) {
                    assets::parseUiCaptions(*data);
                } else if (ext == ".ocd") {
                    const auto shape = assets::parseCollisionShape(*data, name);
                    if (shape.empty()) throw core::ParseError(name + ": no triangles");
                } else if (ext == ".tdf") {
                    assets::parseTdf(*data, name);
                } else if (ext == ".d8w") {
                    assets::parseTrackTextures(*data, name);
                } else if (ext == ".dds") {
                    const auto tex = assets::parseDds(*data, name);
                    if (tex.faces.empty()) throw core::ParseError(name + ": unsupported DDS format");
                } else if (ext == ".ddt") {
                    const auto tex = assets::parseDdt(*data, name);
                    if (tex.format == assets::DdtFormat::Unsupported)
                        throw core::ParseError(name + ": unsupported format");
                } else if (ext == ".d8m") {
                    assets::parseD8m(*data, name);
                } else if (ext == ".boh") {
                    assets::parseBoh(*data, name);
                } else {
                    assets::parsePmd(*data);
                }
                ++t.ok;
            } catch (const std::exception& e) {
                if (t.failed++ == 0) t.firstError = rel + ": " + e.what();
            }
        }
    }

    // Geometry layers: the loose .d8g files the tracks' .tdf files name.
    core::GameFiles files(root.string());
    for (const auto& entry : fs::directory_iterator(root / "tracks")) {
        if (core::toLower(entry.path().extension().string()) != ".dat") continue;
        const std::string track = entry.path().stem().string();
        core::DatArchive archive(entry.path().string());
        auto tdf = archive.read(core::toLower(track) + ".tdf");
        if (!tdf) continue;
        std::map<std::string, bool> layers;  // lower-case layer names
        for (const auto& route : assets::parseTdf(*tdf, track).routes) {
            for (const auto& f : route.files) {
                const std::string name = core::toLower(f.name);
                if (name.size() > 4 && name.substr(name.size() - 4) == ".lyr")
                    layers[name.substr(0, name.size() - 4)] = true;
            }
        }
        for (const auto& [layer, seen] : layers) {
            Tally& t = tallies[".d8g"];
            const std::string rel = "tracks/" + track + "/" + track + "_" + layer + ".d8g";
            try {
                auto data = files.readLoose(rel);
                if (!data) throw core::ParseError(rel + ": missing");
                assets::parseD8g(*data, rel);
                ++t.ok;
            } catch (const std::exception& e) {
                if (t.failed++ == 0) t.firstError = e.what();
            }
        }
    }

    // Node hierarchies: every loose .dlh. Two files have node blocks not
    // decoded yet; they are counted separately, not as failures.
    for (const auto& entry : fs::recursive_directory_iterator(root / "tracks")) {
        if (core::toLower(entry.path().extension().string()) != ".dlh") continue;
        Tally& t = tallies[".dlh"];
        std::ifstream file(entry.path(), std::ios::binary);
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        try {
            assets::parseDlh(data, entry.path().filename().string());
            ++t.ok;
        } catch (const std::exception& e) {
            if (std::string(e.what()).find("not decoded yet") != std::string::npos) {
                ++tallies[".dlh (undecoded blocks)"].ok;
            } else if (t.failed++ == 0) {
                t.firstError = e.what();
            }
        }
    }

    // Audio banks: every audio/**/<bank>.dat (streamed when a .dsb is next to it).
    for (const auto& entry : fs::recursive_directory_iterator(root / "audio")) {
        if (core::toLower(entry.path().extension().string()) != ".dat") continue;
        fs::path dsb = entry.path();
        dsb.replace_extension(".dsb");
        const bool streamed = fs::exists(dsb);
        Tally& t = tallies[streamed ? "audio banks (streamed)" : "audio banks (sampled)"];
        std::ifstream file(entry.path(), std::ios::binary);
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        try {
            const assets::AudioBank bank = assets::parseAudioBank(data, streamed, entry.path().string());
            if (bank.samples.empty() && bank.streams.empty()) throw core::ParseError(entry.path().string() + ": empty");
            ++t.ok;
            tallies["  samples"].ok += int(bank.samples.size());
            tallies["  stream entries"].ok += int(bank.streams.size());
        } catch (const std::exception& e) {
            if (t.failed++ == 0) t.firstError = e.what();
        }
    }

    // Free roam (docs/port/free-roam.md): each track's routes joined from its
    // cruise route, and no way out through the walls.
    for (const std::string& track : core::GameFiles(root.string()).listArchives("tracks", ".tdf")) {
        Tally& t = tallies["joined districts"];
        try {
            const std::vector<std::string> worlds = game::trackRoutes(root.string(), track);
            size_t cruise = 0;
            while (cruise < worlds.size() && core::toLower(worlds[cruise]).find("cruise") == std::string::npos)
                ++cruise;
            assets::District::Reach reach;
            const assets::District d = game::loadDistrict(root.string(), track, cruise, &reach);
            std::printf("%-22s %7.0f m2 open, %7.0f reached, %5.0f outside\n", track.c_str(), d.openArea(), reach.area,
                        reach.outside);
            if (reach.outside > 0)
                throw std::runtime_error(track + " has a gap in its walls at " + std::to_string(int(reach.gapX)) +
                                         ", " + std::to_string(int(reach.gapZ)));
            ++t.ok;
        } catch (const std::exception& e) {
            std::printf("  %s\n", e.what());
            if (t.failed++ == 0) t.firstError = e.what();
        }
    }

    // And the whole city as one.
    try {
        checkCity(root.string());
        ++tallies["the whole city"].ok;
    } catch (const std::exception& e) {
        ++tallies["the whole city"].failed;
        tallies["the whole city"].firstError = e.what();
    }

    for (const auto& [ext, t] : tallies) {
        std::printf("%-22s %6d ok %5d failed%s%s\n", ext.c_str(), t.ok, t.failed, t.failed ? "  e.g. " : "",
                    t.firstError.c_str());
    }
    return 0;
}
