#pragma once

// A track route loaded from the user's install and turned into draw calls:
// .tdf (which layers a route loads) -> .d8g layers -> route materials (.d8m)
// -> textures (.d8w directory into the .d8t pool) and baked shadow maps
// (.d8w shadow sets -> .shd directory into the _shadowMaps.txb pool).
// Formats: docs/formats/track.md.

#include "assets/effects/light_flare.h"
#include "assets/track/atmosphere.h"
#include "assets/track/byte_map.h"
#include "assets/track/city_layout.h"
#include "assets/track/district.h"
#include "assets/track/route_spline.h"
#include "assets/track/track_files.h"
#include "core/game_files.h"
#include "core/math.h"
#include "gfx/device.h"
#include "scene/environment.h"
#include "scene/frustum.h"
#include "scene/model.h"
#include "scene/track/arrow_boards.h"
#include "scene/track/roadside_pieces.h"
#include "scene/track/shadow_atlas.h"
#include "scene/track/spline_movers.h"
#include "scene/track/sun.h"
#include "scene/track/track_batches.h"
#include "scene/track/tree_wind.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

namespace scene {

class TrackModel : public Model {
public:
    // Loads route `route` of tracks/<track>.dat (e.g. "Campbell Hills").
    // `timeOfDay` picks the shadow maps ("morn", "noon", "eve" or "night";
    // "night" is also the night state), `wet` the rain state; together they
    // select the route's files (docs/formats/track.md, "Weather and time").
    // With a `district` (of this track, from this route: free roam), the
    // other routes' barriers and roadside stand too, all but what would
    // stand in the way (docs/port/free-roam.md); it is read while loading only.
    // With a `city` as well, it stands among the other districts: without
    // what is painted round it (CityLayout::isBackdrop).
    // Throws on a missing track or route.
    TrackModel(gfx::Device& device, const std::string& installDir, const std::string& track, size_t route,
               const std::string& timeOfDay = "noon", bool wet = false, const std::string& atmosphere = {},
               const assets::District* district = nullptr, const assets::CityLayout* city = nullptr);
    ~TrackModel() override;

    TrackModel(const TrackModel&) = delete;
    TrackModel& operator=(const TrackModel&) = delete;

    void draw(gfx::Device& device) const override;
    // The two halves of it.
    void drawSky(gfx::Device& device) const { drawSkyDome(device, camera_); }
    void drawObjects(gfx::Device& device) const;
    // Bounds of the drivable area: scenery objects larger than 100 m
    // (mountains, sky) are drawn but left out, so framing shows the streets.
    core::Vec3 boundsMin() const override { return boundsMin_; }
    core::Vec3 boundsMax() const override { return boundsMax_; }
    // The sky colour, lights and fog of the route's atmosphere (.atm).
    // Also notes the camera, for the distance culling.
    void setupFrame(gfx::FrameParams& frame) const override;

    // Drawn at `place` of another track's world (the city's districts round
    // the start's), without a sky or sun of its own; setView then takes the
    // frame that the other one set up.
    void setPlace(const core::Mat4& place);
    void setView(const gfx::FrameParams& frame) const;
    // Takes on another track's lamps, flares, effects and zones, from where
    // it is placed (what stands still).
    void addPlacedFrom(const TrackModel& other, const core::Mat4& place);

    // The puddles' mirror, drawn into
    // its own frame with the main view's camera: the sky dome flipped, and
    // with `drawTrack` (the game's REFLECTION option not 0) the objects with
    // a third distance pair (buildings, barriers, trees, in wet states only)
    // reflected about the plane y = `h` (the ground under the camera),
    // opaque ones first, then the transparent in reverse. The frame must be
    // FrameParams::mirrored, its far plane reflectionDistance().
    void drawMirrored(gfx::Device& device, float h, bool drawTrack = true) const;
    // The mirror's far plane (cm): the farthest third pair, limited by each
    // layer's size; 0 when nothing is reflected (dry).
    float reflectionDistance() const { return reflectionDistance_; }
    // The moving cloud shadows' texture and projection for this frame.
    void setCloudShadows(gfx::FrameParams& frame) const;
    // Draw each object only within its first distance pair from the camera,
    // as the game's main view does (docs/formats/track.md). Off by default:
    // the viewer's whole-route view looks from kilometres away.
    void setDistanceCulling(bool on) { culling_ = on; }
    // The TRACK DETAIL option's scale on the distance pairs (squared
    // distances): 0.66 + 1.5 x the slider (docs/formats/track.md, "`.d8g`").
    void setDetailScale(float scale) { detailScale_ = scale; }
    // The renderer's detail (1; split screen 0.5, docs/formats/split-screen.md):
    // the main view's distances times the LOD factor 2 / (detail + 1).
    void setRendererDetail(float detail) { lodFactor_ = 2.0f / (detail + 1.0f); }
    float detailScale() const { return detailScale_; }
    float lodFactor() const { return lodFactor_; }
    // Whether tracks made from now on merge their objects that share all
    // their drawing state (TrackBatches; on by default): off to compare.
    static void setMerging(bool on);
    // Scrolling water and signs, animated signs (docs/formats/track.md).
    void update(double seconds) override;

    const assets::TrackDefinition& definition() const { return definition_; }

    // The route's starting grid and racing lines (<track>_<world>.spl).
    const assets::RouteSpline& route() const { return route_; }
    // The route's world, as the .tdf spells it without ".wld" (e.g.
    // "campbell_R1"): names the route's files and its map model.
    const std::string& world() const { return world_; }
    const std::string& track() const { return track_; }

    // Reads one of the route's files from the track archive by extension
    // (".cld" collision, ...); nullopt if missing.
    std::optional<std::vector<uint8_t>> readRouteFile(const std::string& extension);

    // What the game draws into a car's environment map at `centre`: objects
    // within their second distance range (about 200 m), and the sky; only
    // those that may show in `face`. Building glass in it reflects the
    // near-black testenv cube, not the static environment.
    void drawEnvironment(gfx::Device& device, const core::Vec3& centre, const CubeFace& face) const;

    // The static environment the buildings' glass reflects by day
    // (docs/formats/effects.md, "Building glass"): a cube rendered once, at
    // race load, from the route's env_camera node, as drawEnvironment draws
    // the cars' (the sky, the track around it), with `more` drawn into each
    // face too (the flares' reflections).
    void renderStaticEnvironment(const std::function<void(gfx::Device&, const core::Vec3& centre)>& more);

private:
    struct Material {
        gfx::TextureId texture = 0;
        gfx::Sampler sampler;
        gfx::BlendMode blend = gfx::BlendMode::Opaque;
        gfx::Shading shading = gfx::Shading::Textured;
        gfx::WrittenAlpha alpha = gfx::WrittenAlpha::Zero;
        gfx::TextureId environment = 0;  // BuildingOpaque: the static environment (wet routes)
        float roadShine = 0;             // TarmacNight: NightRoadShininess
        bool doubleSided = false;
        bool hidden = false;  // not drawn (programs not implemented yet)
        bool fog = true;      // false for "Disable Fog" materials and the sky
        float tint[4] = {1, 1, 1, 1};
        float depthBias = 0.0f;
        // Textured: the program's lighting and its parameters (gfx::DrawCall's).
        gfx::Lighting lighting = gfx::Lighting::Standard;
        float lightParams[4] = {0, 0, 0, 0};
        float highlight = 0.0f;
        float fade[2] = {0, 0};
        bool shadowed = true;              // takes the instance's shadow map (Textured)
        bool shadowedAtNight = false;      // Standard Alpha Test: with a shadow map, lit by it alone at night
        gfx::TextureId secondTexture = 0;  // BuildingNight: the night-light map
        gfx::TextureId detailTexture = 0;  // Tarmac: the road noise
        // Texture animation, from the program's properties.
        float uvTile[2] = {1, 1};     // repeats of the texture
        float uvScroll[2] = {0, 0};   // texture widths per second
        int cells[2] = {0, 0};        // cell grid of an animated texture (0: none)
        float cellsPerSecond = 0.0f;  // 0: a fixed cell
        int cell = 0;                 // fixed cell, 0-based
        std::vector<int> playlist;    // cells in play order (0-based); empty: all in order
        bool wrapCells = false;       // a cell past the sheet wraps (else the last is kept)
        bool sea = false;             // Shading::Sea: uvScroll is layer 1's, these layer 2's
        float seaScroll[2] = {0, 0};
        float seaTile[2] = {1, 1};
        float secondUvScale[2] = {1, 1};
        std::optional<TreeWind> wind;               // Tree-Standard, Tree-Sprite: its sway and light
        bool sprite = false;                        // Tree-Sprite: faces the camera
        std::optional<gfx::DrawCall::Crowd> crowd;  // Crowd Sprite (Anim): its sheet and frame rates
        gfx::DrawCall::Water water;                 // Water: its opacities and the noise's tiling
    };

    struct Layer {
        std::string name;
        bool drawn = false;        // visible in the main view in this state
        bool reflected = false;    // in the puddles' mirror in this state (`mask2`: the wet ones)
        size_t firstInstance = 0;  // index of its first instance in the route's shadow tables
        std::vector<assets::LayerObject> objects;
        bool routesOwn = false;  // free roam: some routes' only, so without what stands in the way
    };

    void loadAtmosphere(const assets::AtmosphereFile& atm);
    // A tree's per-object weights and light factors (Tree-Standard).
    static void setUpTree(gfx::DrawCall& call, const Material& m);

public:
    // The atmosphere file the track was loaded with (empty if none): its
    // weather keys drive game::Weather.
    const std::string& atmosphereText() const { return atmosphereText_; }

    // The puddle map (<track>_<n>.pqh, the four times of day's alike; loaded
    // wet only): how much puddle lies under a point, read by the wheel spray
    // and the wet-road sound. Null when dry or missing.
    const assets::ByteMap* puddles() const { return puddles_ ? &*puddles_ : nullptr; }
    // The light map of the time of day (<track>_<n>.sqh, n: morn 0, noon 1,
    // eve 2, night 3): how much light reaches a point of the ground, read
    // by the Xbox game's ground rush. Null when missing.
    const assets::ByteMap* lightMap() const { return lightMap_ ? &*lightMap_ : nullptr; }

    // Effects placed on the track: the .dlh files' effect references
    // ("effect_steam" -> effect "steam" of effectsdefs), in world space.
    // Those under moving parents (the aircraft on their splines) are placed
    // where the file puts them.
    struct PlacedEffect {
        std::string effect;
        core::Mat4 transform;  // moved each frame if `moving` (TrackModel::animate)
        bool moving = false;   // on a moving object (an aircraft's engine sound)
    };
    const std::vector<PlacedEffect>& placedEffects() const { return placedEffects_; }
    // Light flares: every node with a LIGHTFLARE key (the lamps), in world
    // space (scene::LightFlares draws them).
    struct PlacedFlare {
        assets::LightFlareDesc desc;
        core::Mat4 transform;  // moved each frame if `moving`
        bool moving = false;   // on a moving object (an aircraft's lights)
    };
    const std::vector<PlacedFlare>& lightFlares() const { return lightFlares_; }
    // The lamps: every light node's world position (cm), in load order (the
    // night shadows' game::LampGrid).
    const std::vector<core::Vec3>& lamps() const { return lamps_; }
    // Marker nodes (crowds, cruise moves, tunnel and reverb zones), in
    // world space (game::TrackZones reads the zones).
    struct PlacedMarker {
        std::string name;
        assets::DlhMarker shape;
        core::Mat4 transform;
        std::string properties;  // its KEY = value text (CRUISE_MOVE...)
        int parent = -1;         // the nearest marker above it (markers()), -1 none: a Show Off zone's crowds
    };
    const std::vector<PlacedMarker>& markers() const { return markers_; }
    // Moves the objects that travel along the track's splines (blimps,
    // planes, trains: scene::SplineMover) on by `seconds`.
    void animate(float seconds);
    // The colour of the falling rain (RGB, 0..255) under this atmosphere
    // (the colour the game gives its effects): 0.6 x (ambient + first light x the light's height), or
    // 0.9 x ambient at night.
    const uint8_t* rainColour() const { return rainColour_; }
    // The effect manager's two colours (0..255, unclamped): lit as
    // rainColour, shade 0.6 x ambient (0.3 x at night).
    const float* effectLit() const { return effectLit_; }
    const float* effectShade() const { return effectShade_; }
    // The track's lights and fog (null without an atmosphere file).
    const gfx::Atmosphere* atmosphere() const { return hasAtmosphere_ ? &atmosphere_ : nullptr; }

private:
    std::string atmosphereText_;
    std::vector<PlacedEffect> placedEffects_;
    std::vector<core::Vec3> lamps_;
    std::vector<PlacedFlare> lightFlares_;
    std::vector<PlacedMarker> markers_;
    // The moving objects: per spline its mover, the spline's placement and,
    // per rider, its draw calls relative to the rider (their model matrix
    // and bounding centre in the rider's frame).
    struct MovingDraw {
        size_t index = 0;  // into drawCalls_
        core::Mat4 model;
        core::Vec3 centre;
        int spinner = -1;  // the spinning node it turns with (spinners_), or -1
    };
    struct MovingNode {  // a flare or placed effect on a rider: its index, its transform in the rider's frame
        size_t index = 0;
        core::Mat4 local;
        int spinner = -1;
    };
    struct Rider {
        std::vector<MovingDraw> draws;
        std::vector<MovingNode> flares, effects;
    };
    struct Moving {
        SplineMover mover;
        core::Mat4 spline;
        std::vector<Rider> riders;
    };
    std::vector<Moving> moving_;
    CrtRandom random_;  // the game's rand() at load (riders' speeds and starts)
    void addMover(const assets::DlhFile& file, const assets::DlhPlacement& p, const std::string& timeOfDay);
    void placeRiders(Moving& m);
    bool wet_ = false;
    // A texture of effects.dat (roadnoise_DXT1.dds, cloudcast.dds...),
    // loaded on first use; 0 if missing.
    gfx::TextureId effectsTexture(const std::string& name);
    std::map<std::string, gfx::TextureId> effectsTextures_;
    double time_ = 0;                  // update()'s clock: the cloud shadows move with it
    gfx::TextureId cloudShadows_ = 0;  // cloudcast.dds
    // effects.dat's roadnoise_DXT1.dds (Material_Tarmac's roadNoiseTex),
    // loaded on first use; 0 if missing.
    gfx::TextureId roadNoise() { return effectsTexture("roadnoise_DXT1.dds"); }
    float reflectionDistance_ = 0;  // see reflectionDistance()
    std::optional<assets::ByteMap> puddles_, lightMap_;
    mutable gfx::TextureId frameEnvironment_ = 0;  // the frame's cube (setupFrame)
    gfx::TextureId staticEnvironment_ = 0;         // renderStaticEnvironment's cube (BuildingOpaque by day)
    gfx::TextureId testEnvironment_ = 0;           // testenv.dds: what glass reflects inside environment renders
    // Where the static environment is seen from: the route's env_camera
    // node, else the game's default, 100 m over the origin.
    core::Vec3 environmentCamera_{0.0f, 10000.0f, 0.0f};
    float nightRoadShine_ = 0;  // the atmosphere's NightRoadShininess
    float skyHeight_ = -50.0f;  // SkyHeightManual: the dome's drop below the eye (-50 without an atmosphere)
    uint8_t rainColour_[3] = {128, 128, 128};
    float effectLit_[3] = {128, 128, 128}, effectShade_[3] = {77, 77, 77};
    void addLayer(const Layer& layer, const std::vector<int32_t>& shadowMaps);
    // A route's layers: its .tdf's, read (`cache`: those read before, by file name).
    using LayerFiles = std::map<std::string, std::vector<assets::LayerObject>>;
    std::vector<Layer> readLayers(const std::string& track, const assets::TrackRoute& route, uint32_t state,
                                  size_t& instanceCount, LayerFiles* cache = nullptr);
    // Free roam (while loading): the district, and the triangles drawn so
    // far, as the routes repeat each other's barriers.
    const assets::District* district_ = nullptr;
    const assets::CityLayout* city_ = nullptr;
    bool leaveOut(const std::string& layer) const { return city_ && city_->isBackdrop(layer); }
    std::set<std::array<int, 9>> placed_;
    // A track whose routes are added: this one, or the one joined to it, whose
    // materials, textures and shadow maps follow this one's.
    struct RouteSource {
        std::string track;
        assets::TrackDefinition definition;
        uint32_t materials = 0;  // added to its numbers of them
        uint32_t textures = 0;   // to their places in the pool
        int32_t shadows = 0;
    };
    // `have`: the layers there already, by file name.
    void addOtherRoutes(const RouteSource& from, uint32_t state, const std::string& shadowSet,
                        std::set<std::string>& have);
    void addJoinedTrack(const std::string& track, uint32_t state, const std::string& shadowSet,
                        std::set<std::string>& have);
    void addMaterials(const RouteSource& from, const assets::TrackMaterials& materials,
                      std::vector<assets::TrackTexture> textures);
    void addArrowMaterials(const RouteSource& from);
    // config/race-rails.toml's.
    void addRailMaterials(const RouteSource& from);
    // What a layer of some routes' own is drawn without: the boxes of what
    // stands in the way (a billboard, a truck: all of a thing goes, whatever
    // objects draw it), and the boards of arrows.
    struct LeftOut {
        std::vector<RoadsidePiece> inTheWay;
        ArrowBoards arrows;
    };
    LeftOut leftOut(const Layer& layer) const;
    std::set<uint32_t> railMaterials_;   // config/race-rails.toml's, of this track
    std::set<uint32_t> arrowMaterials_;  // config/arrow-boards.toml's, of this track
    // An instance's indices without what stands in the way or is drawn already.
    std::vector<uint16_t> clearOfTheRoad(const std::vector<gfx::Vertex>& vertices, const std::vector<uint16_t>& indices,
                                         bool lines, const core::Mat4& model, uint32_t material, const LeftOut* leftOut,
                                         bool ground);
    // Draws the mesh nodes of a .dlh file (the sky) for the time of day.
    void addNodes(const std::string& fileName, const std::string& timeOfDay);
    // `spinner`: the innermost spinning node above it (spinners_), or -1.
    void addPlacement(const assets::DlhFile& file, const assets::DlhPlacement& p, const std::string& timeOfDay,
                      int spinner = -1);
    int markerParent_ = -1;  // while adding: the marker the nodes below hang from
    // Spinning and nodding nodes (ROTX/Y/Z_MIN/MAX, NOD_ANG: propellers,
    // rotors, searchlights, oil pumps, cranes, the sky's cloud layers;
    // docs/formats/track.md, "Spinning and nodding nodes"): each frame the
    // node's placement becomes base x RotX x RotY x RotZ, its subtree with it.
    struct SpinDraw {  // a draw call (or flare) it turns: its world model at load
        size_t index = 0;
        core::Mat4 rest;
        core::Vec3 centre;
    };
    struct Spinner {
        int flags = 0;                      // 1 x, 2 y, 4 z, 8 nod
        float rate[3] = {}, phase[3] = {};  // rad/s, rad
        float nod = 0;                      // 200 x NOD_ANG: a swing of sin(phase) x nod x 0.02 rad
        core::Mat4 pivot{}, fromPivot{};    // the node's world placement at load, and its inverse
        int parent = -1;                    // a spinning node above it
        core::Mat4 frame{};                 // this frame: load world -> turned world (with its parents')
        // On a moving object's rider: the rider's frame at load, and the
        // turn in it (placeRiders applies it).
        core::Mat4 toRider{}, fromRider{}, inRider{};
        bool onRider = false;
        std::vector<SpinDraw> draws, flares;  // its own, when not on a rider
    };
    std::vector<Spinner> spinners_;
    int addSpinner(const assets::DlhNode& node, const core::Mat4& world, int parent);
    void spin(float seconds);
    void addDrawCalls(const assets::D8mMesh& mesh, const core::Mat4& transform);
    const Material& material(uint32_t remapIndex);
    gfx::TextureId texture(int32_t index, gfx::Sampler& sampler);
    gfx::TextureId shadowMap(int32_t index);

    gfx::Device& device_;
    core::GameFiles files_;
    std::string track_;  // name as given, e.g. "Campbell Hills"
    std::string world_;
    std::string folder_;  // loose files: tracks/<track>/
    assets::TrackDefinition definition_;
    std::vector<assets::TrackTexture> textureDirectory_;
    std::vector<uint8_t> texturePool_;                   // the .d8t file
    std::vector<assets::TrackTexture> shadowDirectory_;  // the chosen time of day's .shd
    std::vector<uint8_t> shadowPool_;                    // the _shadowMaps.txb file
    assets::TrackMaterials trackMaterials_;
    // A draw call and what selects it for the main view and the environment pass.
    struct TrackDraw {
        gfx::DrawCall call;
        core::Vec3 centre;  // world bounding sphere
        float radius = 0.0f;
        float environmentFarSq = 0.0f;        // second distance pair's far^2; < 0: always (the sky); 0: not in it
        const Material* animation = nullptr;  // set if its material animates
        bool mainView = true;                 // false: environment map only (the *_reflect layers)
        float nearSq = 0.0f, farSq = -1.0f;   // the first distance pair: the main view's; far < 0: always
        const Material* tree = nullptr;       // set if it sways (Tree-Standard with a wind)
        float mirrorNearSq = 0.0f, mirrorFarSq = 0.0f;  // the third pair: the puddles' mirror; far 0: not in it
        float viewRadius = 0.0f;                        // `radius` scaled as the instance is: what the view culls by
        const Material* material = nullptr;             // a layer object's (what merging groups by), else none
        int32_t shadow = -1;                            // its shadow map's index (call.secondTexture), else -1
    };
    // Layer objects' meshes small enough to merge, as made (until the
    // batches are built), and the batches.
    std::unordered_map<gfx::MeshId, TrackBatches::Source> mergeSources_;
    TrackBatches batches_{device_};
    ShadowAtlas atlas_{device_};  // the merged objects' shadow maps
    void mergeDraws();
    std::vector<TrackDraw> drawCalls_;
    assets::RouteSpline route_;
    std::string routeBase_;  // archive name of the route's files without extension
    std::vector<gfx::MeshId> meshes_;
    std::map<int32_t, Material> materials_;  // by remap index
    std::map<int32_t, std::pair<gfx::TextureId, gfx::Sampler>> textures_;
    std::map<int32_t, gfx::TextureId> shadowMaps_;
    bool night_ = false;

public:
    // The route is drawn at night (lights on; the neon at full strength).
    bool night() const { return night_; }

private:
    void submit(gfx::Device& device, const gfx::DrawCall& call) const;
    bool elsewhere_ = false;  // setPlace
    core::Mat4 place_ = core::Mat4::identity(), fromWorld_ = core::Mat4::identity();
    bool culling_ = false;
    float detailScale_ = 1.0f;
    float lodFactor_ = 1.0f;
    mutable core::Vec3 camera_;  // from setupFrame
    mutable Frustum frustum_;    // ... and its view's sides
    bool hasAtmosphere_ = false;
    gfx::Atmosphere atmosphere_;
    float skyColour_[3] = {};
    float fogFront_[3] = {}, fogBack_[3] = {};
    float skyAngle_ = 0;  // radians (SkyAngle)
    void buildSkyDome(const assets::AtmosphereFile& atm);
    // The dome round `centre`, kSkyScale x its built size.
    void drawSkyDome(gfx::Device& device, const core::Vec3& centre) const;
    void drawSkyDome(gfx::Device& device, const core::Mat4& model) const;

public:
    // The sun's flare (scene::Sun), drawn after the scene; its reflection
    // goes into drawEnvironment.
    void drawSun(gfx::Device& device) const;

private:
    std::unique_ptr<Sun> sun_;  // none without a SunFlare
    mutable core::Vec3 cameraRight_, cameraUp_;
    gfx::MeshId skyDome_ = 0;
    uint32_t skyDomeIndices_ = 0;
    static constexpr float kSkyScale = 100.0f;    // the dome's 5000 x this: 5 km
    static constexpr float kSkyRadius = 5000.0f;  // as built
    core::Vec3 boundsMin_{1e30f, 1e30f, 1e30f};
    core::Vec3 boundsMax_{-1e30f, -1e30f, -1e30f};
};

// Track names (tracks/<name>.dat) in the install, sorted.
std::vector<std::string> listTracks(const std::string& installDir);

} // namespace scene
