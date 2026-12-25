#include "scene/track/track_model.h"

#include "assets/graphics/dds_texture.h"
#include "assets/graphics/ddt_texture.h"
#include "assets/track/atmosphere.h"
#include "assets/track/intro_camera.h"
#include "core/log.h"
#include "core/storage.h"
#include "core/text.h"
#include "scene/environment.h"
#include "scene/gpu_upload.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iterator>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <tuple>

namespace scene {

namespace {

// The static environment's faces, in pixels.
constexpr uint32_t kStaticEnvironmentSide = 128;

// Material program ids used by tracks (docs/formats/material-programs.md).
namespace program {
constexpr uint32_t ConstantColour = 0x02;
constexpr uint32_t StandardOpaque = 0x03;
constexpr uint32_t Tarmac = 0x0b;
constexpr uint32_t StandardAlphaBlend = 0x04;
constexpr uint32_t StandardAlphaTest = 0x05;
constexpr uint32_t SpecularOpaque = 0x06;
constexpr uint32_t UnlitOpaque = 0x0e;
constexpr uint32_t UnlitABlend = 0x0f;
constexpr uint32_t UnlitSignScroll = 0x12;
constexpr uint32_t UnlitSignAnim = 0x13;
constexpr uint32_t ShinyOpaque = 0x18;
constexpr uint32_t Chrome = 0x1a;
constexpr uint32_t UnlitATest = 0x1d;
constexpr uint32_t TreeStandard = 0x1e;
constexpr uint32_t TreeSprite = 0x1f;
constexpr uint32_t StandardFadeOut = 0x20;
constexpr uint32_t AnimAlphaAdd = 0x21;
constexpr uint32_t CrowdSprite = 0x23;
constexpr uint32_t AmbientLit = 0x26;
constexpr uint32_t ShinyUnlitOpaque = 0x27;
constexpr uint32_t ShinyUnlitATest = 0x28;
constexpr uint32_t Sky = 0x29;
constexpr uint32_t BuildingOpaque = 0x2a;
constexpr uint32_t Sea = 0x30;
constexpr uint32_t Water = 0x2e;
constexpr uint32_t CrowdSpriteAnim = 0x2f;
} // namespace program

// Property values are stored as 4 bytes: bool as 0/1, number and fraction
// as float, colour as D3DCOLOR (B, G, R, A).
bool boolProperty(const assets::TrackMaterial& m, size_t slot, bool fallback = false) {
    if (slot >= m.properties.size() || m.properties[slot].size() != 4) return fallback;
    uint32_t v;
    std::memcpy(&v, m.properties[slot].data(), 4);
    return v != 0;
}

float floatProperty(const assets::TrackMaterial& m, size_t slot, float fallback = 0.0f) {
    if (slot >= m.properties.size() || m.properties[slot].size() != 4) return fallback;
    float v;
    std::memcpy(&v, m.properties[slot].data(), 4);
    return v;
}

void colourProperty(const assets::TrackMaterial& m, size_t slot, float out[4]) {
    if (slot >= m.properties.size() || m.properties[slot].size() != 4) return;
    const uint8_t* c = m.properties[slot].data();
    out[0] = c[2] / 255.0f;
    out[1] = c[1] / 255.0f;
    out[2] = c[0] / 255.0f;
    out[3] = c[3] / 255.0f;
}

// Objects larger than this (cm) are scenery: left out of the framing bounds.
constexpr float kMaxFramedRadius = 10000.0f;

// Merging (TrackBatches): objects of at most this many vertices; larger
// ones are few draws already.
constexpr size_t kMergeVertices = 2048;
bool g_merging = true;

// A pooled texture: the directory holds the .ddt header, the pool the level
// data. Returns 0 if it is out of range or unreadable.
std::optional<assets::DdtTexture> parsePooled(const assets::TrackTexture& t, const std::vector<uint8_t>& pool,
                                              const std::string& label) {
    if (size_t(t.offset) + t.size > pool.size()) return std::nullopt;
    std::vector<uint8_t> ddt(t.header.begin(), t.header.end());
    ddt.insert(ddt.end(), pool.begin() + t.offset, pool.begin() + t.offset + t.size);
    try {
        return assets::parseDdt(ddt, label);
    } catch (const std::exception& e) {
        core::logWarning(e.what());
        return std::nullopt;
    }
}

gfx::TextureId uploadPooled(gfx::Device& device, const assets::TrackTexture& t, const std::vector<uint8_t>& pool,
                            const std::string& label, gfx::Sampler* sampler) {
    const std::optional<assets::DdtTexture> parsed = parsePooled(t, pool, label);
    if (!parsed) return 0;
    if (sampler) *sampler = samplerFor(*parsed);
    return uploadTexture(device, *parsed);
}

// Anim Alpha-Add's playlist (docs/formats/material-programs.md, "Anim
// Alpha-Add"): 1-based cells; `a-b` plays a..b (up or down), `a*k` plays a
// k times; any other character ends an item, and an item starting at 0 adds
// nothing. (A range with no end, `a-`, is taken as `a`: no shipped list
// has one.)
void parsePlaylist(const std::string& text, std::vector<int>& out) {
    long first = 0, second = 0;
    char op = 0;
    bool any = false;
    auto finish = [&] {
        if (any && first > 0) {
            if (op == '-' && second > 0) {
                for (long c = first;; c += second >= first ? 1 : -1) {
                    out.push_back(int(c - 1));
                    if (c == second) break;
                }
            } else if (op == '*') {
                for (long k = 0; k < second; ++k) out.push_back(int(first - 1));
            } else {
                out.push_back(int(first - 1));
            }
        }
        first = second = 0;
        op = 0;
        any = false;
    };
    for (const char ch : text) {
        if (ch >= '0' && ch <= '9') {
            long& n = op ? second : first;
            n = std::min(n * 10 + (ch - '0'), 1000000L);
            any = true;
        } else if ((ch == '-' || ch == '*') && any && !op) {
            op = ch;
        } else {
            finish();
        }
    }
    finish();
}

// Unlit Sign Anim and Anim Alpha-Add: X-Cells, Y-Cells, FPS, Playlist (the
// cells to show, 1-based, separated by spaces; Anim Alpha-Add's with its own
// syntax).
template <typename Material>
void cellAnimation(const assets::TrackMaterial& m, Material& out, bool playlistSyntax = false) {
    out.cells[0] = int(floatProperty(m, 0, 1.0f));
    out.cells[1] = int(floatProperty(m, 1, 1.0f));
    out.cellsPerSecond = floatProperty(m, 2, 0.0f);
    if (m.properties.size() > 3) {
        const std::vector<uint8_t>& text = m.properties[3];
        const std::string list(text.begin(), std::find(text.begin(), text.end(), uint8_t(0)));
        if (playlistSyntax) {
            parsePlaylist(list, out.playlist);
        } else {
            std::istringstream in(list);
            for (int cell; in >> cell;) {
                if (cell > 0) out.playlist.push_back(cell - 1);
            }
        }
    }
}

template <typename Material>
bool animates(const Material& m) {
    return m.sea || m.uvTile[0] != 1.0f || m.uvTile[1] != 1.0f || m.uvScroll[0] != 0.0f || m.uvScroll[1] != 0.0f ||
           m.cells[0] > 0 || (m.crowd && m.crowd->animated);
}

// Room around an object's bounding sphere before the view culls it: trees
// sway and their sprites reach out past it.
constexpr float kCullMargin = 200.0f;  // cm

// The longest of a placement's axes: how much it scales a radius.
float largestScale(const core::Mat4& m) {
    float largest = 0.0f;
    for (int col = 0; col < 3; ++col) {
        const float x = m.m[col], y = m.m[4 + col], z = m.m[8 + col];
        largest = std::max(largest, std::sqrt(x * x + y * y + z * z));
    }
    return largest;
}

// How many of the track's routes have the layer.
size_t routesWith(const assets::TrackDefinition& track, const std::string& layer) {
    const std::string file = core::toLower(layer) + ".lyr";
    return size_t(std::count_if(track.routes.begin(), track.routes.end(), [&](const assets::TrackRoute& r) {
        return std::any_of(r.files.begin(), r.files.end(),
                           [&](const assets::TrackFileEntry& e) { return core::toLower(e.name) == file; });
    }));
}

bool isLate(gfx::BlendMode m) {
    return m == gfx::BlendMode::AlphaBlend || m == gfx::BlendMode::Additive || m == gfx::BlendMode::AddOne;
}

} // namespace

namespace {
constexpr float kSmallest = 0.006f;              // an object's radius by its distance: ~4 pixels of 720
constexpr float kElsewhereReflected = 20000.0f;  // cm: how far another district shows in a reflection
} // namespace

std::vector<std::string> listTracks(const std::string& installDir) {
    return core::GameFiles(installDir).listArchives("tracks", ".tdf");
}

TrackModel::TrackModel(gfx::Device& device, const std::string& installDir, const std::string& track, size_t route,
                       const std::string& timeOfDay, bool wet, const std::string& atmosphere,
                       const assets::District* district, const assets::CityLayout* city)
    : district_(district),
      city_(city),
      device_(device),
      files_(installDir),
      track_(track),
      folder_("tracks/" + track + "/") {
    files_.mount("tracks/" + track + ".dat");
    const std::string lower = core::toLower(track);
    auto tdf = files_.read(lower + ".tdf");
    if (!tdf) throw std::runtime_error("tracks/" + track + ".dat has no " + lower + ".tdf");
    definition_ = assets::parseTdf(*tdf, lower + ".tdf");
    if (route >= definition_.routes.size()) {
        throw std::runtime_error(track + " has " + std::to_string(definition_.routes.size()) + " routes, not " +
                                 std::to_string(route + 1));
    }
    const assets::TrackRoute& r = definition_.routes[route];
    world_ = r.world.substr(0, r.world.rfind('.'));

    // Route files are named after the world: <track>_<world without .wld>.
    const std::string world = core::toLower(r.world);
    const std::string base = lower + "_" + world.substr(0, world.rfind('.'));
    routeBase_ = base;
    auto d8w = files_.read(base + ".d8w");
    auto d8m = files_.read(base + ".d8m");
    if (!d8w || !d8m) throw std::runtime_error(track + ": route files missing for " + r.world);
    textureDirectory_ = assets::parseTrackTextures(*d8w, base + ".d8w");
    trackMaterials_ = assets::parseTrackMaterials(*d8m, base + ".d8m");
    if (auto pool = files_.readLoose(folder_ + lower + ".d8t")) {
        texturePool_ = std::move(*pool);
    } else {
        core::logWarning(track + ": texture pool " + lower + ".d8t not found; drawing untextured");
    }

    // The weather/time state as the game encodes it: 1 dry day, 2 wet day,
    // 4 dry night, 8 wet night.
    const bool night = timeOfDay == "night";
    night_ = night;
    const uint32_t state = wet ? (night ? 8u : 2u) : (night ? 4u : 1u);
    wet_ = wet;
    // The static environment BuildingOpaque reflects by day, on every
    // route: a cube rendered once the race is set up (renderStaticEnvironment);
    // made now, as the materials take it. Its size as the cars' (OPEN: the
    // game's own is not traced).
    staticEnvironment_ = device.createRenderCube(kStaticEnvironmentSide);
    testEnvironment_ = loadEnvironmentMap(device, installDir, "testenv");
    {
        static const char* const kTimes[] = {"morn", "noon", "eve", "night"};
        const auto time = std::find(std::begin(kTimes), std::end(kTimes), timeOfDay);
        const std::string name = core::toLower(track) + "_" +
                                 std::to_string(time == std::end(kTimes) ? 1 : time - std::begin(kTimes)) + ".sqh";
        if (auto data = files_.read(name)) {
            try {
                lightMap_.emplace(*data, name);
            } catch (const std::exception& e) {
                core::logWarning(e.what());
            }
        }
    }
    if (wet) {
        const std::string name = core::toLower(track) + "_0.pqh";
        if (auto data = files_.read(name)) {
            try {
                puddles_.emplace(*data, name);
            } catch (const std::exception& e) {
                core::logWarning(e.what());
            }
        }
    }

    // Atmosphere: <track>_<time>_<dry|wet>.atm. Its ShadowSet (0-3) overrides
    // the time of day's shadow maps; overcast (wet) skies use set 3.
    static const char* const kShadowSets[] = {"shad_morn", "shad_noon", "shad_eve", "shad_night"};
    std::string shadowSet = "shad_" + timeOfDay;
    // The weather preset may name another file (a mod's: <track>_<time>_<name>.atm).
    const std::string atmName =
        lower + "_" + timeOfDay + "_" + (atmosphere.empty() ? std::string(wet ? "wet" : "dry") : atmosphere) + ".atm";
    if (auto text = files_.read(atmName)) {
        atmosphereText_.assign(text->begin(), text->end());
        const assets::AtmosphereFile atm(atmosphereText_);
        loadAtmosphere(atm);
        const int set = int(atm.number("ShadowSet", -1.0f));
        if (set >= 0 && set < 4) shadowSet = kShadowSets[set];
    } else {
        core::logWarning(track + ": no atmosphere " + atmName);
    }

    // Read every layer the route lists, also those this state skips: the
    // shadow tables count instances through all of them.
    size_t instanceCount = 0;
    std::vector<Layer> layers = readLayers(track_, r, state, instanceCount);

    // Shadow maps for the time of day: the route's table, the track's .shd
    // directory and the _shadowMaps.txb pool. Without them, nothing is shadowed.
    std::vector<int32_t> shadows;
    try {
        for (assets::ShadowSet& set : assets::parseShadowSets(*d8w, instanceCount, base + ".d8w")) {
            if (core::toLower(set.name) == shadowSet) shadows = std::move(set.shadowMaps);
        }
        auto shd = files_.read(lower + "_" + shadowSet + ".shd");
        auto pool = files_.readLoose(folder_ + lower + "_shadowMaps.txb");
        if (shd && pool) {
            shadowDirectory_ = assets::parseTrackTextures(*shd, lower + "_" + shadowSet + ".shd");
            shadowPool_ = std::move(*pool);
        }
    } catch (const std::exception& ex) {
        core::logWarning(ex.what());
    }
    if (shadows.empty() || shadowDirectory_.empty()) core::logWarning(track + ": no shadow maps " + shadowSet);

    RouteSource home;
    if (district_) {
        const size_t routes = definition_.routes.size();
        for (Layer& layer : layers) layer.routesOwn = routesWith(definition_, layer.name) < routes;
        home.track = track_;
        home.definition = definition_;
        addArrowMaterials(home);
        addRailMaterials(home);
    }
    for (const Layer& layer : layers) {
        if (layer.drawn && !leaveOut(layer.name)) addLayer(layer, shadows);
    }
    if (district_) {
        std::set<std::string> have;
        for (const assets::TrackFileEntry& e : r.files) have.insert(core::toLower(e.name));
        addOtherRoutes(home, state, shadowSet, have);
        if (const std::string other = assets::joinedTrack(track_); !other.empty())
            addJoinedTrack(other, state, shadowSet, have);
        placed_.clear();
    }
    reflectionDistance_ = std::sqrt(reflectionDistance_);  // added up squared

    // Node hierarchies (.dlh) load under the same test.
    for (const assets::TrackFileEntry& e : r.files) {
        const std::string name = core::toLower(e.name);
        if (name.size() < 4 || name.substr(name.size() - 4) != ".dlh" || (e.conditions & state) != 0) continue;
        addNodes(track_ + "_" + e.name, timeOfDay);
    }

    // Opaque draws first, blended ones last; the moving objects' draw-call
    // indices follow the new order.
    std::vector<size_t> order(drawCalls_.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [this](size_t a, size_t b) {
        return !isLate(drawCalls_[a].call.blend) && isLate(drawCalls_[b].call.blend);
    });
    std::vector<TrackDraw> sorted;
    sorted.reserve(drawCalls_.size());
    std::vector<size_t> moved(drawCalls_.size());
    for (size_t k = 0; k < order.size(); ++k) {
        moved[order[k]] = k;
        sorted.push_back(std::move(drawCalls_[order[k]]));
    }
    drawCalls_ = std::move(sorted);
    for (Moving& m : moving_) {
        for (Rider& rider : m.riders) {
            for (MovingDraw& d : rider.draws) d.index = moved[d.index];
        }
    }
    for (Spinner& sp : spinners_) {
        for (SpinDraw& d : sp.draws) d.index = moved[d.index];
    }
    mergeDraws();

    if (auto spl = files_.read(base + ".spl")) {
        route_ = assets::parseRouteSpline(std::string(spl->begin(), spl->end()));
    } else {
        core::logWarning(track + ": no route spline " + base + ".spl");
    }
    core::logDiagnostic("track " + track + " route " + r.world + ": " + std::to_string(drawCalls_.size()) +
                        " draw calls, " + std::to_string(meshes_.size()) + " meshes, " +
                        std::to_string(textures_.size()) + " textures, " + std::to_string(placedEffects_.size()) +
                        " placed effects, " + std::to_string(lightFlares_.size()) + " light flares, " +
                        std::to_string(moving_.size()) + " moving paths, " + std::to_string(spinners_.size()) +
                        " spinning nodes");
}

std::vector<TrackModel::Layer> TrackModel::readLayers(const std::string& track, const assets::TrackRoute& route,
                                                      uint32_t state, size_t& instanceCount, LayerFiles* cache) {
    std::vector<Layer> layers;
    instanceCount = 0;
    for (const assets::TrackFileEntry& e : route.files) {
        const std::string name = core::toLower(e.name);
        if (name.size() < 4 || name.substr(name.size() - 4) != ".lyr") continue;  // .dlh: lights, not yet
        Layer layer;
        layer.name = e.name.substr(0, e.name.size() - 4);
        // The game loads every layer but keeps an object's main-view
        // distance range only when the state is not in `conditions`
        // (docs/formats/track.md, "`.d8g`: geometry layers").
        layer.drawn = (e.conditions & state) == 0;
        // The third pair stays only when the state is in `mask2`: the wet
        // states, for the puddles.
        layer.reflected = (e.mask2 & state) != 0;
        layer.firstInstance = instanceCount;
        const std::string fileName = track + "_" + layer.name + ".d8g";
        const std::string key = core::toLower(fileName);
        if (cache && cache->count(key)) {
            layer.objects = (*cache)[key];
        } else if (auto data = files_.readLoose("tracks/" + track + "/" + fileName)) {
            try {
                layer.objects = assets::parseD8g(*data, fileName);
            } catch (const std::exception& ex) {
                core::logWarning(ex.what());
            }
        } else {
            core::logWarning("layer not found: " + fileName);
        }
        if (cache) (*cache)[key] = layer.objects;
        for (const assets::LayerObject& o : layer.objects) instanceCount += o.instances.size();
        layers.push_back(std::move(layer));
    }
    return layers;
}

TrackModel::~TrackModel() {
    for (gfx::MeshId mesh : meshes_) device_.destroyMesh(mesh);
    for (auto& [index, tex] : textures_) {
        if (tex.first) device_.destroyTexture(tex.first);
    }
    for (auto& [index, tex] : shadowMaps_) {
        if (tex) device_.destroyTexture(tex);
    }
    for (auto& [name, tex] : effectsTextures_) {
        if (tex) device_.destroyTexture(tex);
    }
    if (staticEnvironment_) device_.destroyTexture(staticEnvironment_);
    if (testEnvironment_) device_.destroyTexture(testEnvironment_);
}

gfx::TextureId TrackModel::effectsTexture(const std::string& name) {
    auto it = effectsTextures_.find(name);
    if (it != effectsTextures_.end()) return it->second;
    gfx::TextureId& id = effectsTextures_[name];
    try {
        files_.mount("effects.dat");
        auto data = files_.read(name);
        if (!data) {
            core::logWarning("effects.dat has no " + name);
            return 0;
        }
        id = uploadDds(device_, *data, name);
    } catch (const std::exception& e) {
        core::logWarning(e.what());
    }
    return id;
}

std::optional<std::vector<uint8_t>> TrackModel::readRouteFile(const std::string& extension) {
    return files_.read(routeBase_ + extension);
}

void TrackModel::drawSkyDome(gfx::Device& device, const core::Vec3& centre) const {
    // Round the eye, lowered by SkyHeightManual (the mirror's flipped dome
    // sits 50 above the eye instead).
    core::Mat4 m = core::Mat4::translation({centre.x, centre.y - skyHeight_, centre.z});
    m.m[0] = m.m[5] = m.m[10] = kSkyScale;
    drawSkyDome(device, m);
}

void TrackModel::drawSkyDome(gfx::Device& device, const core::Mat4& model) const {
    if (!skyDome_) return;
    gfx::DrawCall sky;
    sky.mesh = skyDome_;
    sky.indexCount = skyDomeIndices_;
    sky.shading = gfx::Shading::Prelit;
    sky.blend = gfx::BlendMode::Sky;  // opaque, no depth writes; its alpha is SkyLuminosity
    sky.fog = false;
    sky.doubleSided = true;
    sky.model = model;
    device.draw(sky);
}

void TrackModel::draw(gfx::Device& device) const {
    // The sky dome first, round the camera: vertex colours, no fog, no
    // depth writes (Material_Sky). Its size in the game (the shader's scale)
    // is not decoded; any size inside the far plane looks the same.
    if (!elsewhere_) drawSky(device);
    drawObjects(device);
}

void TrackModel::drawObjects(gfx::Device& device) const {
    const auto shown = [&](const TrackDraw& d) {
        if (!d.mainView || !frustum_.mayShow(d.centre, d.viewRadius)) return false;
        // Among the city's other districts, not what is a few pixels at most.
        if (city_ && culling_) {
            const core::Vec3 v = d.centre - camera_;
            if (d.viewRadius * d.viewRadius < core::dot(v, v) * kSmallest * kSmallest) return false;
        }
        if (culling_ && d.farSq >= 0.0f) {
            // To the bounding sphere's centre, as the game measures (times
            // the LOD factor: setRendererDetail), the pair scaled by TRACK
            // DETAIL.
            const core::Vec3 v = (d.centre - camera_) * lodFactor_;
            const float sq = core::dot(v, v);
            if (sq < d.nearSq * detailScale_ || sq > d.farSq * detailScale_) return false;
        }
        return true;
    };
    const auto draw = [&](const gfx::DrawCall& call) {
        if ((call.shading == gfx::Shading::Chrome || call.shading == gfx::Shading::Sea) && !call.environment &&
            !frameEnvironment_) {
            // Track Chrome and the sea reflect the frame's cube (the cars'),
            // else, as the game with no live one, the static environment.
            gfx::DrawCall chrome = call;
            chrome.environment = staticEnvironment_;
            submit(device, chrome);
            return;
        }
        submit(device, call);
    };
    batches_.beginPass();
    for (size_t i = 0; i < drawCalls_.size(); ++i) {
        if (const int b = batches_.batchOf(i); b >= 0) {
            batches_.draw(b, [&](size_t k) { return shown(drawCalls_[k]); }, draw);
        } else if (shown(drawCalls_[i])) {
            draw(drawCalls_[i].call);
        }
    }
}

void TrackModel::submit(gfx::Device& device, const gfx::DrawCall& call) const {
    if (!elsewhere_) {
        device.draw(call);
        return;
    }
    gfx::DrawCall placed = call;
    placed.model = place_ * call.model;
    device.draw(placed);
}

void TrackModel::setPlace(const core::Mat4& place) {
    place_ = place;
    fromWorld_ = core::affineInverse(place);
    elsewhere_ = true;
}

void TrackModel::addPlacedFrom(const TrackModel& other, const core::Mat4& place) {
    for (const core::Vec3& lamp : other.lamps_) lamps_.push_back(place.transformPoint(lamp));
    for (PlacedFlare flare : other.lightFlares_) {
        if (flare.moving) continue;
        flare.transform = place * flare.transform;
        lightFlares_.push_back(std::move(flare));
    }
    for (PlacedEffect effect : other.placedEffects_) {
        if (effect.moving) continue;
        effect.transform = place * effect.transform;
        placedEffects_.push_back(std::move(effect));
    }
    const int before = int(markers_.size());
    for (PlacedMarker marker : other.markers_) {
        marker.transform = place * marker.transform;
        if (marker.parent >= 0) marker.parent += before;
        markers_.push_back(std::move(marker));
    }
}

void TrackModel::setView(const gfx::FrameParams& frame) const {
    camera_ = fromWorld_.transformPoint(frame.cameraPosition);
    frameEnvironment_ = frame.environmentMap;
    const float aspect = frame.fovX > 0.0f ? std::tan(frame.fovX * 0.5f) / std::tan(frame.fovY * 0.5f)
                                           : std::max(2.5f, device_.frameAspect());
    frustum_ = Frustum(core::Mat4::perspective(frame.fovY, aspect, frame.zNear, frame.zFar) * frame.view * place_);
}

void TrackModel::drawEnvironment(gfx::Device& device, const core::Vec3& at, const CubeFace& face) const {
    const core::Vec3 centre = fromWorld_.transformPoint(at);
    if (!elsewhere_)
        drawSkyDome(device, centre);  // reflected too (GUESS: the game's environment pass draws its sky object)
    // Building glass in an environment reflects testenv (the game sets it
    // as the glass's environment for these renders).
    const auto drawn = [&](const gfx::DrawCall& call) {
        if (!staticEnvironment_ || call.environment != staticEnvironment_) {
            submit(device, call);
            return;
        }
        gfx::DrawCall glass = call;
        glass.environment = testEnvironment_;
        submit(device, glass);
    };
    const auto shown = [&](const TrackDraw& d) {
        if (elsewhere_) {
            if (!d.mainView) return false;  // its sky's
            const core::Vec3 v = d.centre - centre;
            const float reach = kElsewhereReflected + d.viewRadius;
            if (core::dot(v, v) > reach * reach) return false;
        }
        if (d.environmentFarSq < 0.0f) return true;
        // No second pair (far 0): not in the environment at all. (Measured to
        // the sphere's surface, a car inside a long object's sphere, as the
        // overhead wires', is at 0, which a far of 0 would let through.)
        if (d.environmentFarSq == 0.0f) return false;
        const core::Vec3 v = d.centre - centre;
        const float distance = std::max(0.0f, std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z) - d.radius);
        return distance * distance <= d.environmentFarSq * detailScale_ && face.resolves(distance, d.viewRadius) &&
               face.mayShow(elsewhere_ ? place_.transformPoint(d.centre) - at : v, d.viewRadius);
    };
    batches_.beginPass();
    for (size_t i = 0; i < drawCalls_.size(); ++i) {
        if (const int b = batches_.batchOf(i); b >= 0) {
            batches_.draw(b, [&](size_t k) { return shown(drawCalls_[k]); }, drawn);
        } else if (shown(drawCalls_[i])) {
            drawn(drawCalls_[i].call);
        }
    }
    // The sun's reflection (docs/formats/effects.md, "The sun").
    if (sun_ && !elsewhere_) sun_->drawReflection(device, centre);
}

void TrackModel::renderStaticEnvironment(const std::function<void(gfx::Device&, const core::Vec3&)>& more) {
    if (!staticEnvironment_) return;
    // As the game renders it: all six faces, near 1 cm, far 100 km.
    gfx::FrameParams frame;
    frame.zNear = 1.0f;
    frame.zFar = 1.0e7f;
    setupFrame(frame);
    const core::Vec3 centre = environmentCamera_;
    char note[128];
    std::snprintf(note, sizeof note, "track: the buildings' environment from %.0f, %.0f, %.0f m", centre.x / 100.0f,
                  centre.y / 100.0f, centre.z / 100.0f);
    core::logDiagnostic(note);
    scene::renderEnvironment(device_, staticEnvironment_, kStaticEnvironmentSide, centre, frame,
                             [&](gfx::Device& d, const CubeFace& face) {
                                 drawEnvironment(d, centre, face);
                                 if (more) more(d, centre);
                             });
}

namespace {

// Whether what is drawn is mostly ground: flat, and seen from far off.
bool isGround(const std::vector<gfx::Vertex>& vertices, const std::vector<uint16_t>& indices) {
    float flat = 0, all = 0;
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        const auto at = [&](size_t k) {
            const float* p = vertices[indices[i + k]].position;
            return core::Vec3{p[0], p[1], p[2]};
        };
        const core::Vec3 n = core::cross(at(1) - at(0), at(2) - at(0));
        const float area = std::sqrt(core::dot(n, n));
        all += area;
        if (std::fabs(n.y) > 0.7f * area) flat += area;
    }
    return all > 0 && flat > 0.6f * all;
}

} // namespace

void TrackModel::addLayer(const Layer& layer, const std::vector<int32_t>& shadowMaps) {
    size_t skipped = 0;
    size_t instance = layer.firstInstance;
    // Free roam: a race's spectators and their rails stand across the roads
    // it closes. (Those in the Speedway's stands are in all its routes.)
    if (district_ && layer.routesOwn && core::toLower(layer.name).find("crowd") != std::string::npos) return;
    std::optional<LeftOut> without;
    if (district_ && layer.routesOwn) without = leftOut(layer);
    // The puddles' far plane (squared until the route is loaded): the
    // layer's farthest third pair, but no farther than sqrt(5000) x its
    // largest radius.
    if (layer.reflected) {
        float far = 0.0f, radius = 0.0f;
        for (const assets::LayerObject& o : layer.objects) {
            far = std::max(far, o.ranges[5]);
            radius = std::max(radius, o.sphere[4]);
        }
        reflectionDistance_ = std::max(reflectionDistance_, std::min(far, 5000.0f * radius * radius));
    }
    for (const assets::LayerObject& o : layer.objects) {
        const size_t firstInstance = instance;
        instance += o.instances.size();
        if (o.instances.empty()) continue;
        if (city_ && layer.routesOwn && railMaterials_.count(o.material)) continue;  // it has barriers of its own
        const Material& m = material(o.material);
        if (m.hidden) {
            ++skipped;
            continue;
        }
        // Unindexed objects (section kind 3) are all Constant Colour wires:
        // line strips, drawn here as line lists.
        std::vector<uint16_t> indices;
        if (o.indexed) {
            indices = assets::triangleList(o.indices.data(), uint32_t(o.indices.size()), o.primitive);
        } else {
            for (uint32_t v = 0; v + 1 < o.vertexCount; ++v)
                indices.insert(indices.end(), {uint16_t(v), uint16_t(v + 1)});
        }
        if (indices.empty()) continue;
        std::vector<gfx::Vertex> vertices = convertVertices(o.elements, o.stride, o.vertexCount, o.vertices.data());
        // Seen from the city, a district's ground does not end with the view a
        // race has of it.
        const bool ground = district_ && o.indexed && isGround(vertices, indices);
        const bool endless = city_ && ground && o.ranges[0] <= 0.0f;
        const auto makeMesh = [&](std::vector<gfx::Vertex> v, std::vector<uint16_t> i) {
            const gfx::MeshId id = device_.createMesh(v, i);
            meshes_.push_back(id);
            if (g_merging && v.size() <= kMergeVertices) mergeSources_[id] = {std::move(v), std::move(i)};
            return id;
        };
        uint32_t indexCount = uint32_t(indices.size());
        gfx::MeshId mesh = district_ ? 0 : makeMesh(std::move(vertices), std::move(indices));

        for (size_t i = 0; i < o.instances.size(); ++i) {
            const auto& placement = o.instances[i];
            if (city_ && o.ranges[1] > 0.0f) {
                const core::Vec3 middle =
                    core::Mat4::fromArray(placement.data()).transformPoint({o.sphere[0], o.sphere[1], o.sphere[2]});
                if (city_->isBackdrop(*district_, middle.x, middle.z, city_->isGround(layer.name) ? o.sphere[4] : 0.0f))
                    continue;
            }
            if (district_) {  // a mesh for each instance: each loses other parts
                std::vector<uint16_t> kept =
                    clearOfTheRoad(vertices, indices, !o.indexed, core::Mat4::fromArray(placement.data()), o.material,
                                   without ? &*without : nullptr, ground);
                if (kept.empty()) continue;
                indexCount = uint32_t(kept.size());
                mesh = makeMesh(vertices, std::move(kept));
            }
            int32_t shadow = -1;
            gfx::DrawCall call;
            call.mesh = mesh;
            call.indexCount = indexCount;
            call.lines = !o.indexed;
            call.texture = m.texture;
            if (m.secondTexture) {
                call.secondTexture = m.secondTexture;
                call.secondSampler = gfx::Sampler{};  // tiled: wrap
                std::memcpy(call.secondUvScale, m.secondUvScale, sizeof call.secondUvScale);
            }
            call.detailTexture = m.detailTexture;
            call.water = m.water;
            if ((m.shading == gfx::Shading::Textured || m.shading == gfx::Shading::Tarmac ||
                 m.shading == gfx::Shading::TarmacNight || m.shading == gfx::Shading::Sea) &&
                m.shadowed && firstInstance + i < shadowMaps.size()) {
                shadow = shadowMaps[firstInstance + i];
                call.secondTexture = shadowMap(shadow);
                if (!call.secondTexture) shadow = -1;
            }
            call.lighting = m.lighting;
            if (m.shadowedAtNight && night_ && call.secondTexture) call.lighting = gfx::Lighting::ShadowOnly;
            std::memcpy(call.lightParams, m.lightParams, sizeof call.lightParams);
            call.highlight = m.highlight;
            std::memcpy(call.fade, m.fade, sizeof call.fade);
            if (m.sea) {
                // The effect by the instance: with a shadow map sea2b by day
                // (its alpha its blue), the shadowed night effect at night;
                // without, SeaNoShadow (alpha 0).
                call.sea.look = !call.secondTexture ? 1 : night_ ? 2 : 0;
                call.alpha = call.sea.look == 0 ? gfx::WrittenAlpha::Shaded : gfx::WrittenAlpha::Zero;
                std::copy(m.seaTile, m.seaTile + 2, call.sea.tile);
            }
            call.sampler = m.sampler;
            call.blend = m.blend;
            call.shading = m.shading;
            call.alpha = m.alpha;
            call.environment = m.environment;
            call.roadShine = m.roadShine;
            call.doubleSided = m.doubleSided;
            call.model = core::Mat4::fromArray(placement.data());
            setUpTree(call, m);
            std::memcpy(call.tint, m.tint, sizeof call.tint);
            call.depthBias = m.depthBias;
            call.fog = m.fog;
            const float radius = o.sphere[4];
            const core::Vec3 c = call.model.transformPoint({o.sphere[0], o.sphere[1], o.sphere[2]});
            // An object with no first (main view) distance pair is reflection
            // geometry: drawn only into the environment map. Only the *_reflect
            // layers have such objects (sky_reflect on every track, and
            // DAC_Tun_reflect, which lies on Downtown's tunnel walls and
            // z-fought with them).
            const bool mainView = o.ranges[1] > 0.0f;
            drawCalls_.push_back({call, c, radius, o.ranges[3], animates(m) ? &m : nullptr, mainView, o.ranges[0],
                                  endless ? -1.0f : o.ranges[1], m.wind && m.wind->moves() ? &m : nullptr,
                                  layer.reflected ? o.ranges[4] : 0.0f, layer.reflected ? o.ranges[5] : 0.0f,
                                  radius * largestScale(call.model) + kCullMargin, &m, shadow});

            if (!mainView || radius > kMaxFramedRadius) continue;
            boundsMin_ = {std::min(boundsMin_.x, c.x - radius), std::min(boundsMin_.y, c.y - radius),
                          std::min(boundsMin_.z, c.z - radius)};
            boundsMax_ = {std::max(boundsMax_.x, c.x + radius), std::max(boundsMax_.y, c.y + radius),
                          std::max(boundsMax_.z, c.z + radius)};
        }
    }
    if (skipped) core::logDiagnostic(layer.name + ": " + std::to_string(skipped) + " objects with unused materials");
}

void TrackModel::addOtherRoutes(const RouteSource& from, uint32_t state, const std::string& shadowSet,
                                std::set<std::string>& have) {
    const std::string lower = core::toLower(from.track);
    LayerFiles cache;
    for (const assets::TrackRoute& r : from.definition.routes) {
        if (assets::isReverseRoute(r.world)) continue;
        const std::string base = lower + "_" + core::toLower(r.world.substr(0, r.world.rfind('.')));
        auto d8w = files_.read(base + ".d8w");
        auto d8m = files_.read(base + ".d8m");
        if (!d8w || !d8m) continue;
        size_t instanceCount = 0;
        std::vector<Layer> layers = readLayers(from.track, r, state, instanceCount, &cache);
        std::vector<int32_t> shadows;
        try {
            addMaterials(from, assets::parseTrackMaterials(*d8m, base + ".d8m"),
                         assets::parseTrackTextures(*d8w, base + ".d8w"));
            for (assets::ShadowSet& set : assets::parseShadowSets(*d8w, instanceCount, base + ".d8w")) {
                if (core::toLower(set.name) == shadowSet) shadows = std::move(set.shadowMaps);
            }
        } catch (const std::exception& ex) {
            core::logWarning(ex.what());
        }
        for (int32_t& map : shadows) {
            if (map >= 0) map += from.shadows;
        }
        for (Layer& layer : layers) {
            const std::string name = core::toLower(layer.name);
            if (!have.insert(name + ".lyr").second || !layer.drawn) continue;
            // The races' own: their crowds and the marks of their tyres.
            if (leaveOut(name)) continue;
            if (name.find("crowd") != std::string::npos || name.find("skid") != std::string::npos) continue;
            layer.routesOwn = routesWith(from.definition, layer.name) < from.definition.routes.size();
            for (assets::LayerObject& o : layer.objects) o.material += from.materials;
            addLayer(layer, shadows);
        }
    }
}

void TrackModel::addJoinedTrack(const std::string& track, uint32_t state, const std::string& shadowSet,
                                std::set<std::string>& have) {
    const std::string lower = core::toLower(track), folder = "tracks/" + track + "/";
    files_.mount("tracks/" + track + ".dat");
    auto tdf = files_.read(lower + ".tdf");
    auto pool = files_.readLoose(folder + lower + ".d8t");
    if (!tdf || !pool) {
        core::logWarning(track_ + ": not joined, files missing for " + track);
        return;
    }
    RouteSource from;
    from.track = track;
    from.definition = assets::parseTdf(*tdf, lower + ".tdf");
    from.materials = uint32_t(trackMaterials_.remap.size());
    from.textures = uint32_t(texturePool_.size());
    from.shadows = int32_t(shadowDirectory_.size());
    texturePool_.insert(texturePool_.end(), pool->begin(), pool->end());
    auto shd = files_.read(lower + "_" + shadowSet + ".shd");
    auto shadowPool = files_.readLoose(folder + lower + "_shadowMaps.txb");
    if (shd && shadowPool) {
        for (assets::TrackTexture t : assets::parseTrackTextures(*shd, lower + "_" + shadowSet + ".shd")) {
            t.offset += uint32_t(shadowPool_.size());
            shadowDirectory_.push_back(t);
        }
        shadowPool_.insert(shadowPool_.end(), shadowPool->begin(), shadowPool->end());
    }
    addArrowMaterials(from);
    addRailMaterials(from);
    addOtherRoutes(from, state, shadowSet, have);
}

namespace {

// The material numbers a config file has for a track.
std::vector<uint32_t> materialNumbers(const std::string& file, const std::string& track) {
    const auto all = assets::readByTrack(file);
    const auto it = all.find(core::toLower(track));
    std::vector<uint32_t> numbers;
    if (it == all.end()) return numbers;
    std::istringstream in(it->second);
    for (uint32_t n; in >> n;) numbers.push_back(n);
    return numbers;
}

} // namespace

void TrackModel::addArrowMaterials(const RouteSource& from) {
    for (const uint32_t n : materialNumbers("arrow-boards.toml", from.track))
        arrowMaterials_.insert(from.materials + n);
}

void TrackModel::addRailMaterials(const RouteSource& from) {
    for (const uint32_t n : materialNumbers("race-rails.toml", from.track)) railMaterials_.insert(from.materials + n);
}

void TrackModel::addMaterials(const RouteSource& from, const assets::TrackMaterials& materials,
                              std::vector<assets::TrackTexture> textures) {
    // A track numbers its materials the same in every route; a route's table
    // only lacks those it does not use.
    for (assets::TrackTexture& t : textures) t.offset += from.textures;
    std::map<uint32_t, int32_t> known;  // by the place in the pool
    for (size_t i = 0; i < textureDirectory_.size(); ++i) known.emplace(textureDirectory_[i].offset, int32_t(i));
    const size_t count = from.materials + materials.remap.size();
    if (trackMaterials_.remap.size() < count) trackMaterials_.remap.resize(count, -1);
    for (size_t i = 0; i < materials.remap.size(); ++i) {
        const int32_t index = materials.remap[i];
        int32_t& to = trackMaterials_.remap[from.materials + i];
        if (to >= 0 || index < 0 || size_t(index) >= materials.materials.size()) continue;
        assets::TrackMaterial m = materials.materials[size_t(index)];
        for (int32_t& t : m.textures) {
            if (t < 0 || size_t(t) >= textures.size()) continue;
            const auto [it, isNew] = known.emplace(textures[size_t(t)].offset, int32_t(textureDirectory_.size()));
            if (isNew) textureDirectory_.push_back(textures[size_t(t)]);
            t = it->second;
        }
        to = int32_t(trackMaterials_.materials.size());
        trackMaterials_.materials.push_back(std::move(m));
        materials_.erase(int32_t(from.materials + i));  // (asked for before, it was hidden)
    }
}

TrackModel::LeftOut TrackModel::leftOut(const Layer& layer) const {
    LeftOut found;
    std::vector<ArrowBoards::Thing> things;
    for (const assets::LayerObject& o : layer.objects) {
        if (!o.indexed || o.instances.empty()) continue;
        const std::vector<uint16_t> indices =
            assets::triangleList(o.indices.data(), uint32_t(o.indices.size()), o.primitive);
        const std::vector<gfx::Vertex> vertices =
            convertVertices(o.elements, o.stride, o.vertexCount, o.vertices.data());
        if (isGround(vertices, indices)) continue;  // the road itself
        for (const auto& placement : o.instances) {
            for (RoadsidePiece& piece :
                 roadsidePieces(vertices, indices, 3, core::Mat4::fromArray(placement.data()), *district_)) {
                if (piece.isLong()) continue;
                things.push_back({o.material, piece.min, piece.max});
                if (piece.inTheWay) found.inTheWay.push_back(std::move(piece));
            }
        }
    }
    found.arrows = ArrowBoards(things, arrowMaterials_);
    if (found.arrows.count())
        core::logDiagnostic(layer.name + ": " + std::to_string(found.arrows.count()) + " arrow boards left out");
    return found;
}

std::vector<uint16_t> TrackModel::clearOfTheRoad(const std::vector<gfx::Vertex>& vertices,
                                                 const std::vector<uint16_t>& indices, bool lines,
                                                 const core::Mat4& model, uint32_t material, const LeftOut* leftOut,
                                                 bool ground) {
    std::vector<uint16_t> kept;
    const size_t corners = lines ? 2 : 3;
    for (const RoadsidePiece& piece : roadsidePieces(vertices, indices, corners, model, *district_)) {
        // (Some roads are in some routes' layers only: Downtown's in the park.)
        if (leftOut && !ground && !piece.isLong() &&
            (piece.inTheWay || leftOut->arrows.holds(material, piece.min, piece.max) ||
             std::any_of(leftOut->inTheWay.begin(), leftOut->inTheWay.end(),
                         [&](const RoadsidePiece& other) { return other.holds(piece); })))
            continue;
        // The city's streets lead through every layer.
        if (piece.inTheStreet && !piece.isLong()) continue;
        for (const RoadsidePiece::Face& face : piece.faces) {
            if (face.inTheStreet) continue;
            // A long one (a guard rail) loses only the part in the way.
            if (leftOut && !ground && face.inTheWay) continue;
            const bool isNew = placed_.insert(face.corners).second;
            if (leftOut && !isNew) continue;
            const auto first = indices.begin() + std::ptrdiff_t(face.first);
            kept.insert(kept.end(), first, first + std::ptrdiff_t(corners));
        }
    }
    return kept;
}

void TrackModel::setMerging(bool on) {
    g_merging = on;
}

void TrackModel::mergeDraws() {
    // The groups: a layer object's material and what its instance sets of
    // its own (its shadow map, the lighting and sea look that follow from
    // it). Not merged: draws whose order counts (blended ones, and the
    // sky's: opaque but writing no depth, as the backdrops and the sky
    // shells they stand in front of), animated ones, trees, sprites and
    // crowds (the vertex shader uses their own origin), decals (depth bias:
    // their order against the surface counts).
    struct Key {
        const Material* material;
        gfx::TextureId secondTexture;
        int lighting, seaLook, alpha;
        bool lines;
        bool operator<(const Key& o) const {
            return std::tie(material, secondTexture, lighting, seaLook, alpha, lines) <
                   std::tie(o.material, o.secondTexture, o.lighting, o.seaLook, o.alpha, o.lines);
        }
    };
    const auto keyOf = [](const TrackDraw& d, gfx::TextureId second) {
        const gfx::DrawCall& c = d.call;
        return Key{d.material, second, int(c.lighting), c.sea.look, int(c.alpha), c.lines};
    };
    std::vector<size_t> eligible;
    for (size_t i = 0; i < drawCalls_.size(); ++i) {
        const TrackDraw& d = drawCalls_[i];
        const gfx::DrawCall& c = d.call;
        if (!d.material || isLate(c.blend) || c.blend == gfx::BlendMode::Sky || d.animation || d.tree ||
            c.tree.sprite || c.shading == gfx::Shading::Tree || c.shading == gfx::Shading::Crowd ||
            c.depthBias != 0.0f || !mergeSources_.count(c.mesh))
            continue;
        eligible.push_back(i);
    }
    // Shadow maps into the atlas: those of objects that would share a group
    // but for their maps. (Not the sea's: its lookup is offset by its ripples,
    // past a map's gutter.)
    const auto atlased = [&](const TrackDraw& d) { return d.shadow >= 0 && d.call.shading != gfx::Shading::Sea; };
    {
        std::map<Key, size_t> sizes;
        for (size_t i : eligible) {
            if (atlased(drawCalls_[i])) ++sizes[keyOf(drawCalls_[i], 0)];
        }
        std::map<int32_t, assets::DdtTexture> maps;
        for (size_t i : eligible) {
            const TrackDraw& d = drawCalls_[i];
            if (!atlased(d) || sizes[keyOf(d, 0)] < 2 || maps.count(d.shadow) ||
                size_t(d.shadow) >= shadowDirectory_.size())
                continue;
            if (auto t = parsePooled(shadowDirectory_[size_t(d.shadow)], shadowPool_, "shadow map"))
                maps.emplace(d.shadow, std::move(*t));
        }
        atlas_.build(maps);
    }
    std::map<Key, size_t> groups;
    std::vector<gfx::DrawCall> calls;
    std::vector<TrackBatches::Member> members;
    for (size_t i : eligible) {
        const TrackDraw& d = drawCalls_[i];
        const ShadowAtlas::Place* place = atlased(d) ? atlas_.find(d.shadow) : nullptr;
        const gfx::TextureId second = place ? atlas_.page(place->page) : d.call.secondTexture;
        const auto [group, added] = groups.try_emplace(keyOf(d, second), calls.size());
        if (added) {
            calls.push_back(d.call);
            calls.back().secondTexture = second;
        }
        TrackBatches::Member m{i, group->second, d.centre, d.call.model, &mergeSources_.at(d.call.mesh)};
        if (place) {
            std::copy(place->scale, place->scale + 2, m.uv2Scale);
            std::copy(place->offset, place->offset + 2, m.uv2Offset);
        }
        members.push_back(m);
    }
    batches_.build(std::move(members), calls, drawCalls_.size());
    // The meshes and shadow maps only merged draws used are not needed any
    // more.
    const auto inAtlas = [&](size_t i) {
        return batches_.batchOf(i) >= 0 && atlased(drawCalls_[i]) && atlas_.find(drawCalls_[i].shadow);
    };
    std::unordered_map<gfx::MeshId, size_t> unmerged;
    std::unordered_map<gfx::TextureId, size_t> keptMaps;  // drawn from on their own (or a sea batch's)
    for (size_t i = 0; i < drawCalls_.size(); ++i) {
        if (!inAtlas(i)) ++keptMaps[drawCalls_[i].call.secondTexture];
        if (batches_.batchOf(i) < 0) ++unmerged[drawCalls_[i].call.mesh];
    }
    size_t freed = 0, freedMaps = 0;
    for (gfx::MeshId& mesh : meshes_) {
        if (!mergeSources_.count(mesh) || unmerged.count(mesh)) continue;
        device_.destroyMesh(mesh);
        mesh = 0;
        ++freed;
    }
    meshes_.erase(std::remove(meshes_.begin(), meshes_.end(), gfx::MeshId(0)), meshes_.end());
    mergeSources_.clear();
    for (auto it = shadowMaps_.begin(); it != shadowMaps_.end();) {
        if (it->second && atlas_.find(it->first) && !keptMaps.count(it->second)) {
            device_.destroyTexture(it->second);
            it = shadowMaps_.erase(it);
            ++freedMaps;
        } else {
            ++it;
        }
    }
    for (size_t i = 0; i < drawCalls_.size(); ++i) {
        if (inAtlas(i)) drawCalls_[i].call.secondTexture = 0;
        if (batches_.batchOf(i) >= 0) drawCalls_[i].call.mesh = 0;  // drawn through its batch only
    }
    if (batches_.count()) {
        core::logDiagnostic(
            "track: " + std::to_string(batches_.merged()) + " draws merged into " + std::to_string(batches_.count()) +
            " (" + std::to_string(batches_.vertices()) + " vertices; " + std::to_string(freed) + " meshes freed); " +
            std::to_string(atlas_.maps()) + " shadow maps in " + std::to_string(atlas_.pages()) + " pages (" +
            std::to_string(atlas_.bytes() / 1024) + " KiB; " + std::to_string(freedMaps) + " maps freed)");
    }
}

void TrackModel::setUpTree(gfx::DrawCall& call, const Material& m) {
    if (m.crowd) call.crowd = *m.crowd;
    if (!m.wind) return;
    // The object's weights (C_VSC_RANDOM) pick its light; the sway follows
    // in update().
    const std::array<float, 4> w = treeWeights(call.model.transformPoint({0, 0, 0}));
    std::copy(w.begin(), w.end(), call.tree.weights);
    call.tree.sprite = m.sprite;
    m.wind->light(call.tree.weights, call.tree.diffuse, call.tree.ambient);
}

void TrackModel::setCloudShadows(gfx::FrameParams& frame) const {
    // cCloudProject, as the game sets it: two axes at right angles to the sun's
    // direction L (LightDirection1): X = normalize((L x (1,0,0)) x L), Y =
    // normalize(L x X); u = world . X s + t 0.015, v = world . Y s. In a
    // race (the renderer drawn with mode 1, GUESS) s = 1/20000 and t is the
    // clock: a 200 m texture drifting 3 m/s. Mode 0 (s = 1/300000, t x 2.25)
    // and 2 (no drift) are the other screens'.
    constexpr float kScale = 5.0e-5f;  // 0x3851b717
    constexpr float kDrift = 0.015f;
    const core::Vec3 l = atmosphere_.lights[0].direction;
    const core::Vec3 a = core::cross(l, {1, 0, 0});
    const core::Vec3 x = core::normalize(core::cross(a, l));
    const core::Vec3 y = core::normalize(core::cross(l, x));
    frame.cloudTexture = cloudShadows_;
    frame.cloudU[0] = x.x * kScale, frame.cloudU[1] = x.y * kScale, frame.cloudU[2] = x.z * kScale;
    frame.cloudU[3] = float(time_) * kDrift;
    frame.cloudV[0] = y.x * kScale, frame.cloudV[1] = y.y * kScale, frame.cloudV[2] = y.z * kScale;
    frame.cloudV[3] = 0.0f;
}

void TrackModel::update(double seconds) {
    time_ = seconds;
    for (TrackDraw& d : drawCalls_) {
        if (d.tree) d.tree->wind->sway(seconds, d.call.tree.sway);
    }
    for (TrackDraw& d : drawCalls_) {
        const Material* m = d.animation;
        if (!m) continue;
        gfx::DrawCall& call = d.call;
        if (m->crowd) {
            call.crowd.time = float(seconds);  // the cheering crowds' clock
            continue;
        }
        if (m->sea) {
            // Layer 1 at uv + frac(t x scroll 1), layer 2 at uv x tile +
            // frac(t x scroll 2) (as an offset from layer 1's uv); frac
            // truncates (x - trunc x). sea2b runs on t / 32 alone.
            call.uvScale[0] = call.uvScale[1] = 1.0f;
            call.sea.time = float(seconds / 32.0);
            for (size_t axis = 0; axis < 2; ++axis) {
                const float first = call.sea.look == 0 ? 0.0f : float(std::fmod(seconds * m->uvScroll[axis], 1.0));
                const float second = float(std::fmod(seconds * m->seaScroll[axis], 1.0));
                call.uvOffset[axis] = first;
                call.sea.offset[axis] = second - first * call.sea.tile[axis];
            }
            continue;
        }
        call.uvScale[0] = m->uvTile[0];
        call.uvScale[1] = m->uvTile[1];
        call.uvOffset[0] = float(std::fmod(seconds * m->uvScroll[0], 1.0));
        call.uvOffset[1] = float(std::fmod(seconds * m->uvScroll[1], 1.0));
        if (m->cells[0] > 0 && m->cells[1] > 0) {
            const int count = m->cells[0] * m->cells[1];
            int cell = m->cell;
            if (m->cellsPerSecond > 0.0f) {
                const long step = long(seconds * m->cellsPerSecond);
                cell = m->playlist.empty() ? int(step % count) : m->playlist[size_t(step % long(m->playlist.size()))];
            }
            // Anim Alpha-Add takes the cell modulo the sheet; the others
            // stay on its last.
            cell = m->wrapCells ? cell % count : std::clamp(cell, 0, count - 1);
            call.uvScale[0] = 1.0f / float(m->cells[0]);
            call.uvScale[1] = 1.0f / float(m->cells[1]);
            call.uvOffset[0] = float(cell % m->cells[0]) * call.uvScale[0];
            call.uvOffset[1] = float(cell / m->cells[0]) * call.uvScale[1];
        }
    }
}

void TrackModel::loadAtmosphere(const assets::AtmosphereFile& atm) {
    hasAtmosphere_ = true;
    gfx::Atmosphere& a = atmosphere_;
    // The game uploads light colours as value / 511, which the shaders
    // double: 255 is full intensity; the ambient likewise (c25, seen
    // at run time).
    constexpr float kLightScale = 255.0f / 511.0f;
    atm.colour("AmbientColour", a.ambient);
    for (float& c : a.ambient) c *= kLightScale;
    for (int i = 0; i < 3; ++i) {
        const std::string n = std::to_string(i + 1);
        atm.colour("LightColour" + n, a.lights[i].colour);
        for (float& c : a.lights[i].colour) c *= kLightScale;
        // "elevation azimuth" in degrees, turned into the direction the light
        // travels as the game does:
        // (cos e * sin a, -sin e, cos e * cos a).
        float elevation = 90.0f, azimuth = 0.0f;
        atm.angles("LightDirection" + n, elevation, azimuth);
        const float e = elevation * 0.017452778f, z = azimuth * 0.017452778f;
        a.lights[i].direction = {std::cos(e) * std::sin(z), -std::sin(e), std::cos(e) * std::cos(z)};
    }
    // What the track's shaders get (seen at run time; docs/formats/track.md,
    // "`.atm`: atmosphere"): the three colours sorted by r + g + b, brightest
    // first, written to c26, c27, c28; then c27 is overwritten by light 1's
    // direction and c29, c31 take directions 2 and 3. So light 1's direction
    // carries the brightest colour, light 2's the dimmest, the middle one is
    // lost, and light 3 has none (nothing writes c30). With the files' dark
    // third lights that darkens surfaces facing light 2 by day; at night
    // (light 1 -100, light 3 +70) it lights from above where the files'
    // order would darken.
    for (int i = 0; i < 2; ++i) std::copy(a.lights[i].colour, a.lights[i].colour + 3, a.unsortedColour[i]);
    {
        std::array<std::array<float, 3>, 3> c{};
        for (int i = 0; i < 3; ++i) std::copy(a.lights[i].colour, a.lights[i].colour + 3, c[size_t(i)].begin());
        auto sum = [](const std::array<float, 3>& v) { return v[0] + v[1] + v[2]; };
        std::stable_sort(c.begin(), c.end(), [&](const auto& x, const auto& y) { return sum(x) > sum(y); });
        std::copy(c[0].begin(), c[0].end(), a.lights[0].colour);
        std::copy(c[2].begin(), c[2].end(), a.lights[1].colour);
        std::fill(a.lights[2].colour, a.lights[2].colour + 3, 0.0f);
    }
    // The rain's colour, the colour the game gives its effects, from the
    // atmosphere's values in 0..255. The game rounds it to a byte
    // without clamping; clamped here.
    {
        float ambient[3], light[3];
        atm.colour("AmbientColour", ambient);
        atm.colour("LightColour1", light);
        const float height = -a.lights[0].direction.y;
        const bool night = atm.has("Night");
        for (int c = 0; c < 3; ++c) {
            // The effects' colour from (ambient, sun x height) by day and
            // (ambient / 2, ambient) at night: lit = 0.6 (a + b), shade = 0.6 a.
            const float v = night ? 0.6f * 1.5f * ambient[c] : 0.6f * (ambient[c] + light[c] * height);
            rainColour_[c] = uint8_t(std::clamp(std::lround(v * 255.0f), 0L, 255L));
            effectLit_[c] = v * 255.0f;
            effectShade_[c] = (night ? 0.3f : 0.6f) * ambient[c] * 255.0f;
        }
    }
    atm.colour("FogColourFront", a.fogColour);
    // Fog: exponential, 0.5 / FogFar per cm of view depth (the game's
    // FOGDENSITY); FogNear, FogMin and FogMax play no part. None when FogFar
    // is unset (FLT_MAX in the game).
    const float fogFar = atm.number("FogFar");
    a.fogDensity = fogFar > 0.0f && fogFar < 1.0e30f ? 0.5f / fogFar : 0.0f;
    // The sea's tint: ZenithColour / 511.
    atm.colour("ZenithColour", a.zenith);
    for (float& c : a.zenith) c *= kLightScale;
    // The sky behind the clouds: the clear colour where nothing else is
    // drawn (below the dome's rim), and the dome itself (buildSkyDome).
    if (atm.has("SkyColourFront")) {
        atm.colour("SkyColourFront", skyColour_);
    } else {
        atm.colour("ZenithColour", skyColour_);
    }
    // The fog's colour towards the sun and away from it,
    // blended by the camera's heading (setupFrame); the sky's turn.
    atm.colour("FogColourFront", fogFront_);
    if (atm.has("FogColourBack")) {
        atm.colour("FogColourBack", fogBack_);
    } else {
        std::memcpy(fogBack_, fogFront_, sizeof fogBack_);
    }
    skyAngle_ = atm.number("SkyAngle") * 0.017453292f;
    cloudShadows_ = effectsTexture("cloudcast.dds");
    skyHeight_ = atm.number("SkyHeightManual", 500.0f);        // the default; 150 in some files
    nightRoadShine_ = atm.number("NightRoadShininess", 0.0f);  // night files only (0.04-0.15)
    buildSkyDome(atm);
    sun_ = std::make_unique<Sun>(device_, files_, atm, atmosphere_.lights[0].direction);
}

void TrackModel::drawSun(gfx::Device& device) const {
    if (sun_) sun_->drawFlare(device, camera_, cameraRight_, cameraUp_);
}

void TrackModel::buildSkyDome(const assets::AtmosphereFile& atm) {
    // The sky dome, as the game builds it: 9 rings from the horizon
    // (100 below the eye) to the top, 33 points round each, radius 5000;
    // round the dome the colours go from the front (towards SkyAngle + pi)
    // to the back and front again, t = 1 - |2a - 1|; up it they go from the
    // horizon colour to the sky colour at e = 1/2 and the zenith at e = 1,
    // e = 1 - (1 - i/8)^SkyHeightFactor on ring i. Without SkyColourFront the
    // sky colours are halfway between the horizon's and the zenith

    float hf[3], hb[3], sf[3], sb[3], zenith[3];
    atm.colour("HorizonColourFront", hf);
    atm.colour("HorizonColourBack", hb);
    atm.colour("ZenithColour", zenith);
    atm.colour("SkyColourFront", sf);
    atm.colour("SkyColourBack", sb);
    for (int c = 0; c < 3; ++c) {
        if (!atm.has("SkyColourFront")) sf[c] = 0.5f * (hf[c] + zenith[c]);
        if (!atm.has("SkyColourBack")) sb[c] = 0.5f * (hb[c] + zenith[c]);
    }
    const float height = atm.number("SkyHeightFactor", 4.0f);  // the game's default
    // The vertices' alpha: SkyLuminosity x 255 (default 0.25),
    // which the Sky program writes to the target (the puddles brighten the
    // mirrored sky by 1 + 4 x it).
    const uint8_t luminosity = uint8_t(std::clamp(std::lround(atm.number("SkyLuminosity", 0.25f) * 255.0f), 0L, 255L));
    constexpr float kRadius = kSkyRadius, kDrop = 100.0f;
    constexpr int kRings = 8, kSteps = 32;

    const auto colourAt = [&](float a, float e, uint8_t out[4]) {
        const float t = 1.0f - std::fabs(2.0f * a - 1.0f);
        for (int c = 0; c < 3; ++c) {
            const float horizon = hf[c] + (hb[c] - hf[c]) * t;
            const float sky = sf[c] + (sb[c] - sf[c]) * t;
            const float v =
                e >= 0.5f ? sky + (zenith[c] - sky) * (2.0f * (e - 0.5f)) : horizon + (sky - horizon) * (2.0f * e);
            out[c] = uint8_t(std::clamp(std::lround(v * 255.0f), 0L, 255L));
        }
        out[3] = luminosity;
    };
    std::vector<gfx::Vertex> vertices;
    std::vector<uint16_t> indices;
    for (int ring = 0; ring < kRings; ++ring) {
        for (int j = 0; j <= kSteps; ++j) {
            const float a = float(j) / float(kSteps);
            const float turn = a * 6.2831853f + skyAngle_ + 3.14159265f;
            for (int r : {ring, ring + 1}) {
                const float f = float(r) / float(kRings);
                const float up = 1.5707963f * f;
                const float e = 1.0f - f >= 1.0f ? 0.0f : (1.0f - f == 0.0f ? 1.0f : 1.0f - std::pow(1.0f - f, height));
                gfx::Vertex v{};
                const float across = kRadius * std::cos(up);
                v.position[0] = across * std::sin(turn);
                v.position[1] = kRadius * std::sin(up) - kDrop;
                v.position[2] = across * std::cos(turn);
                v.normal[1] = 1;
                colourAt(a, e, v.colour);
                vertices.push_back(v);
            }
            if (j > 0) {
                const uint16_t n = uint16_t(vertices.size());
                indices.insert(indices.end(), {uint16_t(n - 4), uint16_t(n - 3), uint16_t(n - 2), uint16_t(n - 2),
                                               uint16_t(n - 3), uint16_t(n - 1)});
            }
        }
    }
    skyDome_ = device_.createMesh(vertices, indices);
    meshes_.push_back(skyDome_);
    skyDomeIndices_ = uint32_t(indices.size());
}

void TrackModel::setupFrame(gfx::FrameParams& frame) const {
    camera_ = frame.cameraPosition;
    frameEnvironment_ = frame.environmentMap;
    // The view's sides, to skip what is behind or beside the camera. Without
    // an explicit horizontal angle, the window's (last frame's), at least a
    // wide one.
    const float aspect = frame.fovX > 0.0f ? std::tan(frame.fovX * 0.5f) / std::tan(frame.fovY * 0.5f)
                                           : std::max(2.5f, device_.frameAspect());
    frustum_ = Frustum(core::Mat4::perspective(frame.fovY, aspect, frame.zNear, frame.zFar) * frame.view);
    cameraRight_ = {frame.view.m[0], frame.view.m[1], frame.view.m[2]};
    cameraUp_ = {frame.view.m[4], frame.view.m[5], frame.view.m[6]};
    // The puddles' ripple: the game moves it per Apply call (t += 0.0005,
    // the phase += 0.0348889), taken here as 60 a second.
    frame.water.time = float(std::fmod(time_ * 60.0 * 0.0005, 1.0));
    frame.water.phase = float(std::fmod(time_ * 60.0 * 0.0348889, 6.283185307));
    if (!hasAtmosphere_) return;
    frame.hasAtmosphere = true;
    frame.atmosphere = atmosphere_;
    setCloudShadows(frame);
    for (int i = 0; i < 3; ++i) frame.clearColour[i] = skyColour_[i];
    // The fog's colour by the camera's heading: t =
    // |wrap(heading + SkyAngle)| / pi, front at 0, back at 1.
    const float heading = std::atan2(frame.view.m[8], frame.view.m[10]);
    const float t = std::fabs(std::remainder(heading + skyAngle_, 6.2831853f)) / 3.14159265f;
    for (int i = 0; i < 3; ++i) frame.atmosphere.fogColour[i] = fogFront_[i] + (fogBack_[i] - fogFront_[i]) * t;
}

void TrackModel::drawMirrored(gfx::Device& device, float h, bool drawTrack) const {
    // In the puddles' mirror an object shows when the camera
    // is within its third pair of its mirrored centre (to the centre, not
    // the surface). The game flips each instance's local y axis instead of
    // reflecting it: the same for upright instances, wrong for tilted ones.
    core::Mat4 mirror = core::Mat4::identity();
    mirror.m[5] = -1.0f;
    mirror.m[7] = 2.0f * h;
    const auto shown = [&](const TrackDraw& d) {
        if (d.mirrorFarSq <= 0.0f) return false;
        const core::Vec3 mirrored = {d.centre.x, 2.0f * h - d.centre.y, d.centre.z};
        const core::Vec3 v = mirrored - camera_;
        const float sq = core::dot(v, v);
        return sq > d.mirrorNearSq * detailScale_ && sq <= d.mirrorFarSq * detailScale_ &&
               frustum_.mayShow(mirrored, d.viewRadius);
    };
    const auto draw = [&](const gfx::DrawCall& c) {
        gfx::DrawCall call = c;
        call.model = mirror * call.model;
        device.draw(call);
    };
    // The sky: the dome flipped about a
    // point 50 cm above the eye, whatever `h` (for a sky at infinity, the
    // same thing). The game draws it after the opaque objects; with no
    // depth writes and sized to sit behind them all (inside the far
    // plane), first is the same picture.
    const float scale = 0.5f * reflectionDistance_ / kSkyRadius;
    core::Mat4 sky = core::Mat4::translation(camera_ + core::Vec3{0, 50, 0});
    sky.m[0] = sky.m[10] = scale;
    sky.m[5] = -scale;
    drawSkyDome(device, sky);
    if (!drawTrack) return;
    batches_.beginPass();
    for (size_t i = 0; i < drawCalls_.size(); ++i) {
        const TrackDraw& d = drawCalls_[i];
        if (isLate(d.call.blend)) continue;
        if (const int b = batches_.batchOf(i); b >= 0) {
            batches_.draw(b, [&](size_t k) { return shown(drawCalls_[k]); }, draw);
        } else if (shown(d)) {
            draw(d.call);
        }
    }
    for (auto it = drawCalls_.rbegin(); it != drawCalls_.rend(); ++it) {
        if (isLate(it->call.blend) && shown(*it)) draw(it->call);
    }
}

void TrackModel::addNodes(const std::string& fileName, const std::string& timeOfDay) {
    auto data = files_.readLoose(folder_ + fileName);
    if (!data) {
        core::logWarning("not found: " + fileName);
        return;
    }
    try {
        const assets::DlhFile file = assets::parseDlh(*data, fileName);
        for (const assets::DlhPlacement& root : file.roots) {
            // Every root spline but the racing line's carries moving objects
            // (docs/formats/track.md, "Moving objects").
            const assets::DlhNode& node = file.nodes[root.node];
            if (node.type == assets::DlhNode::Spline && core::toLower(node.name.substr(0, 13)) != "centre_spline") {
                addMover(file, root, timeOfDay);
            } else {
                addPlacement(file, root, timeOfDay);
            }
        }
    } catch (const std::exception& e) {
        // A malformed file: logged, the rest of the track still loads.
        core::logInfo(std::string("skipped: ") + e.what());
    }
}

void TrackModel::addMover(const assets::DlhFile& file, const assets::DlhPlacement& p, const std::string& timeOfDay) {
    const assets::DlhNode& node = file.nodes[p.node];
    SplineMover::Settings settings;
    core::forEachKeyValue(node.properties, [&](const std::string& k, const std::string& v) {
        const std::string key = core::toLower(k);
        if (key == "speed_min") settings.speedMin = std::strtof(v.c_str(), nullptr);
        if (key == "speed_max") settings.speedMax = std::strtof(v.c_str(), nullptr);
        if (key == "even_spacing") settings.evenSpacing = true;  // present: on, whatever its value
    });
    // Each direct child is a rider; its subtree's draw calls follow it.
    std::vector<std::string> names;
    std::vector<Rider> riders;
    for (const assets::DlhPlacement& child : p.children) {
        names.push_back(file.nodes[child.node].name);
        const size_t first = drawCalls_.size();
        const size_t flares = lightFlares_.size(), effects = placedEffects_.size(), markers = markers_.size();
        const size_t spinners = spinners_.size();
        addPlacement(file, child, timeOfDay);
        // Its meshes, lights and sounds ride with it (the markers on the
        // camera splines are the trackside cameras': not used).
        markers_.resize(markers);
        const core::Mat4 toRider = core::affineInverse(core::Mat4::fromArray(child.matrix.data()));
        // Its spinning parts (propellers, rotors) turn in the rider's frame.
        std::map<size_t, int> spunDraws, spunFlares;
        for (size_t k = spinners; k < spinners_.size(); ++k) {
            Spinner& sp = spinners_[k];
            sp.onRider = true;
            sp.toRider = toRider;
            sp.fromRider = core::affineInverse(toRider);
            for (const SpinDraw& d : sp.draws) spunDraws[d.index] = int(k);
            for (const SpinDraw& f : sp.flares) spunFlares[f.index] = int(k);
            sp.draws.clear();
            sp.flares.clear();
        }
        Rider rider;
        for (size_t i = first; i < drawCalls_.size(); ++i) {
            const auto spun = spunDraws.find(i);
            rider.draws.push_back({i, toRider * drawCalls_[i].call.model, toRider.transformPoint(drawCalls_[i].centre),
                                   spun == spunDraws.end() ? -1 : spun->second});
        }
        for (size_t i = flares; i < lightFlares_.size(); ++i) {
            lightFlares_[i].moving = true;
            const auto spun = spunFlares.find(i);
            rider.flares.push_back(
                {i, toRider * lightFlares_[i].transform, spun == spunFlares.end() ? -1 : spun->second});
        }
        for (size_t i = effects; i < placedEffects_.size(); ++i) {
            placedEffects_[i].moving = true;
            rider.effects.push_back({i, toRider * placedEffects_[i].transform});
        }
        riders.push_back(std::move(rider));
    }
    moving_.push_back({SplineMover(SplinePath(node.knots, node.closed), settings, names, random_),
                       core::Mat4::fromArray(p.matrix.data()), std::move(riders)});
    placeRiders(moving_.back());
}

void TrackModel::placeRiders(Moving& m) {
    for (size_t r = 0; r < m.riders.size() && r < m.mover.riderCount(); ++r) {
        const core::Mat4 rider = m.spline * m.mover.placement(r);
        for (const MovingDraw& d : m.riders[r].draws) {
            TrackDraw& draw = drawCalls_[d.index];
            const core::Mat4 at = d.spinner >= 0 ? rider * spinners_[size_t(d.spinner)].inRider : rider;
            draw.call.model = at * d.model;
            draw.centre = at.transformPoint(d.centre);
        }
        for (const MovingNode& f : m.riders[r].flares) {
            const core::Mat4 at = f.spinner >= 0 ? rider * spinners_[size_t(f.spinner)].inRider : rider;
            lightFlares_[f.index].transform = at * f.local;
        }
        for (const MovingNode& e : m.riders[r].effects) placedEffects_[e.index].transform = rider * e.local;
    }
}

void TrackModel::animate(float seconds) {
    // The game turns them on every other frame by one frame's time: at half
    // their rates (docs/formats/track.md, "Spinning and nodding nodes").
    spin(0.5f * seconds);
    for (Moving& m : moving_) {
        m.mover.update(seconds);
        placeRiders(m);
    }
}

void TrackModel::addPlacement(const assets::DlhFile& file, const assets::DlhPlacement& p, const std::string& timeOfDay,
                              int spinner) {
    // A placement's matrix is its world placement, whatever its parent's
    // (the game keeps inverse(parent) x matrix as the local one).
    const core::Mat4 transform = core::Mat4::fromArray(p.matrix.data());
    const assets::DlhNode& node = file.nodes[p.node];
    if (node.type == assets::DlhNode::Light) lamps_.push_back({transform.m[3], transform.m[7], transform.m[11]});
    if (node.type == assets::DlhNode::EffectRef) {
        const std::string lower = core::toLower(node.name);
        if (lower.rfind("effect_", 0) == 0) placedEffects_.push_back({node.name.substr(7), transform});
    }
    // The static environment's viewpoint (the game takes the node named
    // env_camera..., its world position).
    if (core::toLower(node.name).rfind("env_camera", 0) == 0) {
        environmentCamera_ = {transform.m[3], transform.m[7], transform.m[11]};
    }
    const int parentMarker = markerParent_;
    if (node.type == assets::DlhNode::Marker) {
        markers_.push_back({node.name, node.marker, transform, node.properties, parentMarker});
        markerParent_ = int(markers_.size()) - 1;
    }
    // Sky nodes carry TIME_OF_DAY (MORN, NOON, EVE, NIGHT); nodes without one always show.
    bool shown = true;
    if (node.mesh) {
        std::string when;
        core::forEachKeyValue(node.properties, [&](const std::string& k, const std::string& v) {
            if (core::toLower(k) == "time_of_day") when = core::toLower(v);
        });
        shown = when.empty() || when == timeOfDay;
        // A shown mesh node becomes a game object: it may spin.
        if (shown) spinner = addSpinner(node, transform, spinner);
    }
    // Any node whose text has a LIGHTFLARE key gets a flare.
    if (auto flare = assets::parseLightFlare(node.properties, wet_)) {
        if (spinner >= 0) spinners_[size_t(spinner)].flares.push_back({lightFlares_.size(), transform, {}});
        lightFlares_.push_back({*flare, transform});
    }
    if (node.mesh && shown) {
        const size_t first = drawCalls_.size();
        addDrawCalls(*node.mesh, transform);
        for (size_t i = first; spinner >= 0 && i < drawCalls_.size(); ++i) {
            spinners_[size_t(spinner)].draws.push_back({i, drawCalls_[i].call.model, drawCalls_[i].centre});
        }
    }
    for (const assets::DlhPlacement& child : p.children) addPlacement(file, child, timeOfDay, spinner);
    markerParent_ = parentMarker;
}

int TrackModel::addSpinner(const assets::DlhNode& node, const core::Mat4& world, int parent) {
    // docs/formats/track.md, "Spinning and nodding nodes": x10 each; MIN alone is the rate,
    // with MAX a rand() between them (MAX alone: between 0 and it).
    float min[3] = {}, max[3] = {}, nod = 0;
    bool hasMin[3] = {}, hasMax[3] = {}, hasNod = false;
    core::forEachKeyValue(node.properties, [&](const std::string& k, const std::string& v) {
        const std::string key = core::toLower(k);
        const float value = std::strtof(v.c_str(), nullptr);
        for (int a = 0; a < 3; ++a) {
            const std::string axis = std::string("rot") + char('x' + a);
            if (key == axis + "_min") {
                hasMin[a] = true;
                min[a] = value;
            }
            if (key == axis + "_max") {
                hasMax[a] = true;
                max[a] = value;
            }
        }
        if (key == "nod_ang") {
            hasNod = true;
            nod = value;
        }
    });
    Spinner sp;
    for (int a = 0; a < 3; ++a) {
        if (hasMin[a]) {
            sp.rate[a] = 10.0f * min[a];
            sp.flags |= 1 << a;
        }
        if (hasMax[a]) {
            const float r = float(random_.next()) / 32767.0f;
            sp.rate[a] += (10.0f * max[a] - sp.rate[a]) * r;
            sp.flags |= 1 << a;
        }
    }
    if (hasNod) {
        sp.nod = 200.0f * nod;
        sp.flags |= 8;
    }
    if ((sp.flags & 7) == 0) return parent;  // no axis: nothing turns
    sp.pivot = world;
    sp.fromPivot = core::affineInverse(world);
    sp.parent = parent;
    spinners_.push_back(std::move(sp));
    return int(spinners_.size() - 1);
}

void TrackModel::spin(float seconds) {
    constexpr float kPi = 3.14159265f;
    const auto wrapPi = [](float a) {
        while (a > kPi) a -= 2.0f * kPi;
        while (a < -kPi) a += 2.0f * kPi;
        return a;
    };
    for (Spinner& s : spinners_) {  // parents come before their children
        // Each frame: base x RotX x RotY x RotZ, the
        // standard right-handed rotations; with NOD_ANG a swing.
        core::Mat4 m = core::Mat4::identity();
        for (int a = 0; a < 3; ++a) {
            if (!(s.flags & (1 << a))) continue;
            s.phase[a] = wrapPi(s.phase[a] + seconds * s.rate[a]);
            const float angle = (s.flags & 8) ? wrapPi(std::sin(s.phase[a]) * s.nod * 0.02f) : s.phase[a];
            const float c = std::cos(angle), n = std::sin(angle);
            core::Mat4 r = core::Mat4::identity();
            if (a == 0) r = {{1, 0, 0, 0, 0, c, -n, 0, 0, n, c, 0, 0, 0, 0, 1}};
            if (a == 1) r = {{c, 0, n, 0, 0, 1, 0, 0, -n, 0, c, 0, 0, 0, 0, 1}};
            if (a == 2) r = {{c, -n, 0, 0, n, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
            m = m * r;
        }
        const core::Mat4 turn = s.pivot * m * s.fromPivot;
        s.frame = s.parent >= 0 ? spinners_[size_t(s.parent)].frame * turn : turn;
        if (s.onRider) s.inRider = s.toRider * s.frame * s.fromRider;
        for (const SpinDraw& d : s.draws) {
            TrackDraw& draw = drawCalls_[d.index];
            draw.call.model = s.frame * d.rest;
            draw.centre = s.frame.transformPoint(d.centre);
        }
        for (const SpinDraw& f : s.flares) lightFlares_[f.index].transform = s.frame * f.rest;
    }
}

void TrackModel::addDrawCalls(const assets::D8mMesh& mesh, const core::Mat4& transform) {
    for (const assets::D8mGroup& g : mesh.groups) {
        const Material& m = material(g.materialIndex);
        if (m.hidden) continue;
        const std::vector<uint16_t> indices = assets::triangleList(mesh, g);
        if (indices.empty()) continue;
        const std::vector<gfx::Vertex> vertices =
            convertVertices(g.elements, g.stride, g.vertexCount, g.vertices.data());
        const gfx::MeshId id = device_.createMesh(vertices, indices);
        meshes_.push_back(id);
        // Node meshes carry no bounding sphere: one round their vertices, for
        // the view's culling (the blimp, a cloud layer: their origin is not
        // where they are drawn).
        core::Vec3 lo{1e30f, 1e30f, 1e30f}, hi{-1e30f, -1e30f, -1e30f};
        for (const gfx::Vertex& v : vertices) {
            lo = {std::min(lo.x, v.position[0]), std::min(lo.y, v.position[1]), std::min(lo.z, v.position[2])};
            hi = {std::max(hi.x, v.position[0]), std::max(hi.y, v.position[1]), std::max(hi.z, v.position[2])};
        }
        const core::Vec3 middle = (lo + hi) * 0.5f;
        float reach = 0.0f;
        for (const gfx::Vertex& v : vertices) {
            const core::Vec3 d = core::Vec3{v.position[0], v.position[1], v.position[2]} - middle;
            reach = std::max(reach, core::dot(d, d));
        }
        gfx::DrawCall call;
        call.mesh = id;
        call.indexCount = uint32_t(indices.size());
        call.texture = m.texture;
        call.detailTexture = m.detailTexture;
        if (m.secondTexture) {
            call.secondTexture = m.secondTexture;
            call.secondSampler = gfx::Sampler{};
            std::memcpy(call.secondUvScale, m.secondUvScale, sizeof call.secondUvScale);
        }
        call.sampler = m.sampler;
        call.blend = m.blend;
        call.shading = m.shading;
        call.alpha = m.alpha;
        call.environment = m.environment;
        call.roadShine = m.roadShine;
        call.doubleSided = m.doubleSided;
        call.model = transform;
        setUpTree(call, m);
        std::memcpy(call.tint, m.tint, sizeof call.tint);
        call.depthBias = m.depthBias;
        call.fog = m.fog;
        call.lighting = m.lighting;
        std::memcpy(call.lightParams, m.lightParams, sizeof call.lightParams);
        call.highlight = m.highlight;
        std::memcpy(call.fade, m.fade, sizeof call.fade);
        std::copy(m.seaTile, m.seaTile + 2, call.sea.tile);  // (no shadow map: SeaNoShadow)
        // Node meshes (the sky) always go into the environment map.
        drawCalls_.push_back({call, transform.transformPoint(middle), 0.0f, -1.0f, animates(m) ? &m : nullptr, true,
                              0.0f, -1.0f, m.wind && m.wind->moves() ? &m : nullptr, 0.0f, 0.0f,
                              std::sqrt(reach) * largestScale(transform) + kCullMargin});
    }
}

const TrackModel::Material& TrackModel::material(uint32_t remapIndex) {
    auto it = materials_.find(int32_t(remapIndex));
    if (it != materials_.end()) return it->second;

    Material out;
    const int32_t index = remapIndex < trackMaterials_.remap.size() ? trackMaterials_.remap[remapIndex] : -1;
    if (index < 0 || size_t(index) >= trackMaterials_.materials.size()) {
        out.hidden = true;
        return materials_[int32_t(remapIndex)] = out;
    }
    const assets::TrackMaterial& m = trackMaterials_.materials[size_t(index)];
    if (!m.textures.empty()) out.texture = texture(m.textures[0], out.sampler);

    // Blending and the few properties the viewer can show, per program
    // (property slots: docs/formats/material-programs.md). Lit programs are
    // lit from their normals by the atmosphere's lights, times the shadow
    // map where they have one; their vertex colour is not lighting (Standard
    // Opaque's shaders do not read it). Not implemented: the programs' own
    // effects (fresnel, reflections, animation, wind).
    using gfx::BlendMode;
    using gfx::Shading;
    switch (m.program) {
        case program::Sea:
            // Material_SeaShadow / SeaNoShadow (Shading::Sea), the look by
            // the instance (addLayer). U-/V-Scroll1 move the first layer,
            // U-/V-Scroll2 the second, tiled by U-/V-Tile (0: 1); sea2b
            // ignores them all and reads the noise.
            out.shading = Shading::Sea;
            out.sea = true;
            out.uvScroll[0] = floatProperty(m, 0);
            out.uvScroll[1] = floatProperty(m, 1);
            out.seaScroll[0] = floatProperty(m, 2);
            out.seaScroll[1] = floatProperty(m, 3);
            for (size_t axis = 0; axis < 2; ++axis) {
                const float tile = floatProperty(m, 4 + axis, 1.0f);
                out.seaTile[axis] = tile == 0.0f ? 1.0f : tile;
            }
            out.detailTexture = effectsTexture("noise2_64_DXT3.dds");
            break;
        case program::BuildingOpaque:
            // Both effects read effects.dat's noise (Sinus, detailSinus):
            // by day it ripples the reflection and varies the colour, at
            // night it dims and brightens the building in patches.
            out.detailTexture = effectsTexture("noise2_64_DXT3.dds");
            // At night the windows light up: the Night-Light texture shows
            // where the building texture's alpha is 0, tiled by Light-Tile-X/Y.
            if (night_ && m.textures.size() > 1) {
                out.shading = Shading::BuildingNight;
                gfx::Sampler unused;
                out.secondTexture = texture(m.textures[1], unused);
                // The map is tiled uv / Light-Tile (the program stores the
                // reciprocal); a Light-Tile of 0 counts as 1.
                for (size_t axis = 0; axis < 2; ++axis) {
                    const float tile = floatProperty(m, 2 + axis, 1.0f);
                    out.secondUvScale[axis] = tile == 0.0f ? 1.0f : 1.0f / tile;
                }
            }
            break;
        case program::ConstantColour:
            colourProperty(m, 0, out.tint);
            out.shading = Shading::Unlit;
            break;
        case program::Tarmac:
            // Material_Tarmac (road3); at night Material_TarmacNight (the
            // class picks the effect), its camber function a
            // procedural texture shipped in effects.dat. Their properties
            // (Shininess, Specular Colour, Specular Highlight, Mask Alpha
            // PS2) are not read by the PC shaders.
            if (night_) {
                // Unfogged: its pixel shader ignores the fog its vertex
                // shader works out.
                out.fog = false;
                out.shading = Shading::TarmacNight;
                out.detailTexture = effectsTexture("proc_material_tarmacnight_camber_function.dds");
                out.roadShine = nightRoadShine_;
            } else {
                out.shading = Shading::Tarmac;
                out.detailTexture = roadNoise();
            }
            break;
        case program::StandardOpaque:
            out.doubleSided = boolProperty(m, 0);
            out.depthBias = floatProperty(m, 1);
            break;
        case program::UnlitOpaque:
            out.doubleSided = boolProperty(m, 0);
            out.shading = Shading::Unlit;
            break;
        case program::StandardAlphaBlend:
            out.blend = BlendMode::AlphaBlend;
            out.fog = !boolProperty(m, 1);  // "Disable Fog"
            out.depthBias = floatProperty(m, 2);
            break;
        case program::StandardAlphaTest:
            // Material_StdATestShadow / NoShadow: the vertex lights clamped,
            // then the ambient; at night an instance with a shadow map takes
            // the night effect (probably Material_StdATestShadowNight: its
            // name is not read in the game's code), the texture x the map.
            out.blend = BlendMode::AlphaTest;
            out.doubleSided = !boolProperty(m, 0);  // "Single-sided"
            out.depthBias = floatProperty(m, 1);
            out.lighting = gfx::Lighting::Clamped;
            out.shadowedAtNight = true;
            break;
        case program::SpecularOpaque: {
            // Material_SpecOpaque: the vertex light plus light 1's Blinn
            // highlight (exponent Shininess) in Specular Colour x light 1's
            // colour, clamped and doubled, plus the highlight x Specular
            // Highlight / 255. No shadow map.
            out.doubleSided = boolProperty(m, 3);
            out.depthBias = floatProperty(m, 4);
            out.lighting = gfx::Lighting::Specular;
            out.shadowed = false;
            float colour[4] = {0, 0, 0, 1};
            colourProperty(m, 1, colour);
            for (size_t c = 0; c < 3; ++c) out.lightParams[c] = colour[c] * atmosphere_.unsortedColour[0][c];
            out.lightParams[3] = floatProperty(m, 0);
            out.highlight = floatProperty(m, 2) / 255.0f;
            break;
        }
        case program::ShinyOpaque:
            // Material_ShinyOpaque: the static environment by a fresnel
            // between Side and Front Fresnel where the texture's alpha is
            // below 1, over the clamped vertex light. No shadow map; its
            // Z-Bias is never read by the program.
            out.lighting = gfx::Lighting::Shiny;
            out.shadowed = false;
            out.lightParams[0] = floatProperty(m, 1);  // Front Fresnel
            out.lightParams[1] = floatProperty(m, 0);  // Side Fresnel
            break;
        case program::Chrome:
            // Material_Chrome, as the cars' (gfx::Shading::Chrome), reflecting
            // the frame's cube; its Z-Bias is never read.
            colourProperty(m, 0, out.tint);
            out.shading = Shading::Chrome;
            break;
        case program::StandardFadeOut:
            // Material_StdFadeOut: alpha blended, its alpha the texture's x
            // a fade from Fade Start to Fade End of view depth; lit as
            // Standard Alpha Test. No shadow map.
            out.blend = BlendMode::AlphaBlend;
            out.doubleSided = boolProperty(m, 0);
            out.lighting = gfx::Lighting::Clamped;
            out.shadowed = false;
            out.fade[0] = floatProperty(m, 1);
            out.fade[1] = floatProperty(m, 2);
            break;
        case program::Water:
            // Material_Water (docs/formats/effects.md, "`Water` (the wet races'
            // puddles)"): the texture's alpha masks the puddle, the Noise
            // texture's blue breaks it up (tiled by U-/V-Tile), and the
            // frame's mirror shows through it, rippled by effects.dat's
            // noise2_64_DXT3 (gfx::Shading::Water).
            out.blend = BlendMode::AlphaBlend;
            out.shading = Shading::Water;
            out.doubleSided = true;
            // Fogged: below shader model 3 the device's table fog fogs
            // every draw (docs/formats/track.md, "`.atm`: atmosphere").
            out.water.frontOpacity = floatProperty(m, 0);
            out.water.sideOpacity = floatProperty(m, 1);
            out.water.tile[0] = floatProperty(m, 2, 1.0f);
            out.water.tile[1] = floatProperty(m, 3, 1.0f);
            if (m.textures.size() > 1) {
                gfx::Sampler unused;
                out.secondTexture = texture(m.textures[1], unused);
            }
            out.detailTexture = effectsTexture("noise2_64_DXT3.dds");
            break;
        case program::UnlitABlend:
            out.blend = BlendMode::AlphaBlend;
            out.shading = Shading::Unlit;
            out.fog = !boolProperty(m, 0);  // "Disable Fog"
            break;
        case program::AnimAlphaAdd:
            // Material_AnimAlphaAdd: the texture added as it is (ONE, ONE),
            // both sides, unfogged; the frame is the playlist's entry (or the
            // count) at time x FPS, its cell modulo X-Cells x Y-Cells.
            out.blend = BlendMode::AddOne;
            out.shading = Shading::Unlit;
            out.doubleSided = true;
            out.fog = false;
            cellAnimation(m, out, true);
            out.wrapCells = true;
            if (out.cellsPerSecond == 0.0f && !out.playlist.empty()) out.cell = out.playlist[0];
            break;
        case program::TreeStandard:
        case program::TreeSprite: {
            // Swaying, lit by its own factors (scene::TreeWind); Tree-Sprite
            // faces the camera.
            out.blend = BlendMode::AlphaTest;
            out.doubleSided = true;
            out.shading = Shading::Tree;
            TreeWind::Properties p{};
            float c[4] = {1, 1, 1, 1};
            float* colours[4] = {p.diffuseMin, p.diffuseMax, p.ambientMin, p.ambientMax};
            for (size_t slot = 0; slot < 4; ++slot) {
                c[0] = c[1] = c[2] = 128.0f / 255.0f;
                colourProperty(m, slot, c);
                std::copy(c, c + 3, colours[slot]);
            }
            p.minXZ = floatProperty(m, 4);
            p.maxXZ = floatProperty(m, 5);
            p.minY = floatProperty(m, 6);
            p.maxY = floatProperty(m, 7);
            p.minSpeed = floatProperty(m, 8);
            p.maxSpeed = floatProperty(m, 9);
            out.wind = TreeWind::make(p, uint32_t(index) + 1u);
            out.sprite = m.program == program::TreeSprite;
            break;
        }
        case program::CrowdSprite:
        case program::CrowdSpriteAnim: {
            // A sheet of spectators (Crowd Sprite, Crowd Sprite Anim programs): X-Cells,
            // Y-Cells, Part (which colour channel of each spectator holds its
            // cell), the anim program's Min-FPS and Max-FPS, then the
            // Ambient-Multiplier (0: 1), carried in the tint.
            gfx::DrawCall::Crowd c;
            c.cells[0] = std::max(1, int(std::lround(floatProperty(m, 0, 1.0f))));
            c.cells[1] = std::max(1, int(std::lround(floatProperty(m, 1, 1.0f))));
            c.part = std::clamp(int(std::lround(floatProperty(m, 2, 0.0f))), 0, 2);
            c.animated = m.program == program::CrowdSpriteAnim;
            if (c.animated) {
                c.minFps = floatProperty(m, 3);
                c.maxFps = floatProperty(m, 4);
            }
            const float multiplier = floatProperty(m, c.animated ? 5 : 3);
            out.tint[0] = multiplier == 0.0f ? 1.0f : multiplier;
            out.crowd = c;
            out.blend = BlendMode::AlphaTest;
            out.doubleSided = true;
            out.shading = Shading::Crowd;
            break;
        }
        case program::AmbientLit: {
            // Material_AmbientLit: 2 x texture x saturate(the ambient x
            // Ambient 4x Mult / 64); alpha-tested, both sides, no lights.
            out.blend = BlendMode::AlphaTest;
            out.doubleSided = true;
            out.lighting = gfx::Lighting::Ambient;
            out.shadowed = false;
            float mult[4] = {0, 0, 0, 0};
            colourProperty(m, 0, mult);
            for (size_t c = 0; c < 3; ++c) out.lightParams[c] = mult[c] * 255.0f / 64.0f;
            break;
        }
        case program::UnlitATest:
        case program::ShinyUnlitATest:
            out.blend = BlendMode::AlphaTest;
            out.doubleSided = true;
            out.shading = Shading::Unlit;
            break;
        case program::UnlitSignScroll:
            out.uvScroll[0] = floatProperty(m, 0);
            out.uvScroll[1] = floatProperty(m, 1);
            out.shading = Shading::Unlit;
            break;
        case program::UnlitSignAnim:
            cellAnimation(m, out);
            out.shading = Shading::Unlit;
            break;
        case program::ShinyUnlitOpaque:
            // Material_ShinyUnlitOpaque: the texture x the static environment
            // along the reflected view; no lights, no shadow map, no depth
            // writes.
            out.blend = BlendMode::Sky;
            out.lighting = gfx::Lighting::Reflected;
            out.shadowed = false;
            break;
        case program::Sky:
            // Vertex = position + colour: the sky's colour is in its vertices.
            out.doubleSided = true;
            out.shading = Shading::Prelit;
            out.fog = false;
            break;
        default:
            break;
    }
    // What it writes to the target's alpha (fx states: docs/formats/
    // effects.md): most opaque programs 0 (rgb x BLENDFACTOR 0x00FFFFFF,
    // alpha x 0, or alpha from the empty TEMP register); these their own.
    switch (m.program) {
        case program::ConstantColour:  // TFACTOR's alpha
        case program::Chrome:          // stage 1's alpha (GUESS: as shaded)
        case program::Tarmac:          // 2 x texture alpha x lit blue (x 4 at night)
        case program::Sky:             // the vertex alpha
            out.alpha = gfx::WrittenAlpha::Shaded;
            break;
        case program::ShinyOpaque:
        case program::ShinyUnlitOpaque:
            out.alpha = gfx::WrittenAlpha::Zero;
            out.environment = staticEnvironment_;
            break;
        case program::BuildingOpaque:
            if (out.shading == Shading::BuildingNight) {
                out.alpha = gfx::WrittenAlpha::Shaded;  // the lit windows
            } else {
                out.alpha = gfx::WrittenAlpha::Building;
                out.environment = staticEnvironment_;
            }
            break;
        default:
            out.alpha = gfx::WrittenAlpha::Zero;
            break;
    }
    return materials_[int32_t(remapIndex)] = out;
}

gfx::TextureId TrackModel::texture(int32_t index, gfx::Sampler& sampler) {
    auto it = textures_.find(index);
    if (it != textures_.end()) {
        sampler = it->second.second;
        return it->second.first;
    }
    gfx::TextureId id = 0;
    if (index >= 0 && size_t(index) < textureDirectory_.size()) {
        id = uploadPooled(device_, textureDirectory_[size_t(index)], texturePool_,
                          track_ + " texture " + std::to_string(index), &sampler);
    }
    textures_[index] = {id, sampler};
    return id;
}

gfx::TextureId TrackModel::shadowMap(int32_t index) {
    auto it = shadowMaps_.find(index);
    if (it != shadowMaps_.end()) return it->second;
    gfx::TextureId id = 0;
    if (index >= 0 && size_t(index) < shadowDirectory_.size()) {
        id = uploadPooled(device_, shadowDirectory_[size_t(index)], shadowPool_,
                          track_ + " shadow map " + std::to_string(index), nullptr);
    }
    return shadowMaps_[index] = id;
}

} // namespace scene
