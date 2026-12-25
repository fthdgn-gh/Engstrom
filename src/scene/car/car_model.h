#pragma once

// A car loaded from the user's install and turned into draw calls:
// cardefs.txt (stock parts) -> .boh hierarchy -> .d8m meshes -> .pmd
// materials -> .ddt textures. Formats: docs/formats/.

#include "assets/car/boh_model.h"
#include "assets/car/car_defs.h"
#include "assets/car/car_look.h"
#include "core/game_files.h"
#include "core/math.h"
#include "gfx/device.h"
#include "scene/model.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace scene {

class CarModel : public Model {
public:
    // Loads cars/<car>.dat (e.g. "350z") with its stock parts, using the
    // shared mesh, material and texture archives. `paint` overrides the body
    // colour stored in the car's materials. `look` dresses it as a car record
    // does (its parts, rims, paint...; docs/formats/car-defs.md "Visual
    // parts"); it replaces `paint`. `menuCopy`: from the menus' copy of the
    // car, cars/<car>_ui.dat (the race list's turntable). `own`: that
    // archive read ahead (readAhead), else it is read now. `previous`: the
    // same car's model this one replaces (a look changed): its textures,
    // meshes and car definitions are taken over, not read and uploaded
    // again; it keeps the rest and is to be dropped after. Throws on a
    // missing car or model.
    CarModel(gfx::Device& device, const std::string& installDir, const std::string& car,
             const assets::Paint* paint = nullptr, const assets::CarLook* look = nullptr, bool menuCopy = false,
             std::shared_ptr<const core::ArchiveContents> own = nullptr, CarModel* previous = nullptr);

    // The car's own archive, read on any thread before the model is made:
    // most of a load's time on a console's card (a menu car, ~5 MB
    // inflated).
    static std::shared_ptr<const core::ArchiveContents> readAhead(const std::string& installDir, const std::string& car,
                                                                  bool menuCopy);
    ~CarModel() override;

    CarModel(const CarModel&) = delete;
    CarModel& operator=(const CarModel&) = delete;

    void draw(gfx::Device& device) const override;
    // Draws it again as `mirror` (applied after its placement) reflects it,
    // e.g. a flip in a floor: the reflection under the turntable's car.
    void drawReflection(gfx::Device& device, const core::Mat4& mirror) const;
    // Draws it see-through (play::GhostCar), after the opaque scene: its solid
    // parts in `colour` with glassy edges. `tint`: a texture of the colour with
    // alpha 0; `opacity` 0..1.
    void drawGhost(gfx::Device& device, gfx::TextureId tint, const float colour[3], float opacity) const;
    // Its shadow casters (the meshes' groups flagged for it: a low-detail
    // hull and the spoilers), constant white, as placed: the projected
    // shadow's silhouette (scene::ProjectedShadow).
    void drawSilhouette(gfx::Device& device) const;
    bool hasCasters() const { return !casterCalls_.empty(); }

    // Dents (docs/formats/damage.md, "Dents"). The game deforms the body's
    // meshes (the chassis, bumpers, bonnet and skirts by their vertices'
    // weights, the sponsor decal and vinyl fully): `cellOf` bins a point of
    // the car (cm) to the damage's cell, as game::dentCell; made once.
    void enableDents(const std::function<int(core::Vec3)>& cellOf);
    // A cell's dent: its vertices pushed along `direction` (the car's frame),
    // up to `amount` x their weight, the damage byte raised for `total`.
    void dent(int cell, core::Vec3 direction, float amount, float total);
    // The dents so far onto the GPU (after a frame's dent calls).
    void flushDents();
    // Back to undented (a restart repairs the car).
    void repairDents();
    // Bounds as placed (see setPlacement).
    core::Vec3 boundsMin() const override { return placedMin_; }
    core::Vec3 boundsMax() const override { return placedMax_; }
    // Bounds in the car's own space (the game's GetBounds: the shadow's box).
    core::Vec3 modelBoundsMin() const { return boundsMin_; }
    core::Vec3 modelBoundsMax() const { return boundsMax_; }

    // Places the car in the world; by default it stands at the origin.
    void setPlacement(const core::Mat4& placement);
    const core::Mat4& placement() const { return placement_; }

    // The detail levels as the game's mesh draw picks them (docs/formats/track.md,
    // "TRACK DETAIL"): each group shows where its lodMinSq <= scale x dist^2 <
    // lodMaxSq, dist from `eye` to its node. `scale`: the slider's mesh factor
    // times the camera's LOD factor (detailScale). Until it is set (the menus'
    // close views) the most detailed level shows.
    void setDetailView(const core::Vec3& eye, float scale) {
        detailEye_ = eye;
        detailScale_ = scale;
        detailView_ = true;
    }
    // The mesh factor of the TRACK DETAIL scale `s` (0.66 + 1.5 x the slider)
    // times the camera's LOD factor: (1 - 0.9 x clamp((s - 0.5) x 2/3, 0, 1)) x lodFactor.
    static float detailScale(float s, float lodFactor);

    // The car's light level by day (docs/formats/effects.md, "The car's light
    // level"; 1 at night): its parts' directional lights x it, the lamps'
    // meshes (brake, reverse, headlights) and the sponsor decal left at 1.
    void setLightLevel(float level) { lightLevel_ = level; }

    // The body's colour (0-1): the paint's base, or the car's own body
    // colour; white for a car without a body material.
    const float* bodyColour() const { return bodyColour_; }

    // How it is dressed, if a look was given (its neon is drawn by the race).
    const assets::CarLook* look() const { return look_ ? &*look_ : nullptr; }

    // The car's definition from cardefs.txt, or nullptr if it has none.
    const assets::CarDef* definition() const { return definition_; }

    // Poses wheel `slot` (0 front left, 1 front right, 2 rear left, 3 rear
    // right, as the physics' wheel ids): `lift` cm above its .boh node (the
    // suspension, physics::Vehicle::WheelInfo::lift), steer angle and
    // rolling angle (radians). Wheels start at their .boh nodes.
    void setWheelPose(int slot, float lift, float steer, float roll);
    // Turns loose part `part` (0 FBUMP, 1 RBUMP, 2 BONNET, 3 SSKIRT_L,
    // 4 SSKIRT_R: game::DamageShape's order), whatever is fitted there, about
    // its node's origin: `angles` radians about the node's X, then Y, then Z
    // (game::PartWobble; docs/formats/damage.md, "Loose parts").
    void setLoosePart(int part, core::Vec3 angles);

    // The car's lights, each a lit mesh the .boh carries over the unlit
    // lights, and for brake and headlights two flare nodes:
    //   Brake       <car>_BRKLIGHT, <car>_RBRKLIGHTON_L/_R (car_flare_brk)
    //   Reverse     <car>_REVLIGHT
    //   Headlights  <car>_LIGHTSON (head- and tail-lights), <car>_HLIGHTON_L/_R (car_flare01)
    // The game hides them when it loads a car and
    // switches them by its own rule (docs/formats/boh-model.md "Lights"); the
    // caller applies it. All off at first.
    enum class Light { Brake, Reverse, Headlights };
    void setLights(bool brake, bool reverse, bool headlights);
    bool lightOn(Light light) const { return lightsOn_[int(light)]; }

    // A light's flare node: its LIGHTFLARE_* keys and its matrix in the car's
    // space (car_flare01's tilted 5 degrees about its X axis, as the game
    // does). scene::LightFlares draws them.
    struct FlareNode {
        std::map<std::string, std::string> keys;
        core::Mat4 local;
        Light light = Light::Brake;
    };
    const std::vector<FlareNode>& flareNodes() const { return flareNodes_; }

    // A wheel's node position in the car's space (cm), as modelled (slot as
    // setWheelPose's).
    core::Vec3 wheelRest(int slot) const { return wheels_[slot].rest; }
    // The exhaust nodes (EXHAUST_S, then EXHAUST_O on twin-exhaust cars) in
    // the car's space; nullopt where the car has none.
    const std::optional<core::Mat4>& exhaust(int i) const { return exhausts_[i]; }
    // The nitro flame mesh (exhaust_flame) at exhaust `i`: draw calls not
    // drawn by the model, in the car's space at the exhaust node; the caller
    // scales them and draws them while the nitro fires.
    const std::vector<gfx::DrawCall>& exhaustFlame(int i) const { return exhaustFlames_[i]; }

private:
    struct Material {
        gfx::TextureId texture = 0;
        gfx::Sampler sampler;
        gfx::BlendMode blend = gfx::BlendMode::Opaque;
        gfx::Shading shading = gfx::Shading::Textured;
        bool doubleSided = false;
        float tint[4] = {1, 1, 1, 1};
        float depthBias = 0.0f;
        gfx::DrawCall::Glass glass;
        gfx::DrawCall::Paint paint;
        gfx::TextureId scratch = 0;  // paint and glass: the Scratch texture (DrawCall::detailTexture)
        gfx::TextureId flakes = 0;   // paint: the flake noise (DrawCall::secondTexture)
    };

    void addNode(const assets::BohNode& node, const core::Mat4& parent);
    void addAttachment(const std::string& slot, const core::Mat4& transform);
    void addFlareNode(const assets::BohNode& node, const core::Mat4& transform);

    // Where a mesh name is looked up first: the car's archive
    // (mesh\<name>.d8m) or the shared part meshes (<name>.d8m, carmesh.dat).
    enum class MeshSource { CarFirst, SharedFirst };

    // `required`: warn if the mesh is missing. Stock parts are optional: many
    // cars have the part built into the body mesh instead. `mirrorX`: the
    // mesh is mirrored left to right in its own space.
    void addMesh(const std::string& meshName, const core::Mat4& transform, bool required = true,
                 MeshSource source = MeshSource::CarFirst, bool mirrorX = false);

    struct WheelPart {
        size_t firstMesh = 0, endMesh = 0;  // its meshes in meshes_
        std::vector<size_t> calls;          // its draw calls
        core::Mat4 rotation;                // the node's, with the right side's turn
        core::Vec3 rest;                    // the node's position, model space (cm)
        bool right = false;
    };
    WheelPart wheels_[4];  // front left, front right, rear left, rear right
    struct LoosePart {
        size_t firstMesh = 0, endMesh = 0;  // its node's meshes (its subtree) in meshes_
        core::Mat4 node, toNode;            // the node's transform in the car's space, and back
        std::vector<size_t> calls;          // their draw calls
        std::vector<core::Mat4> rest;       // and those calls' own transforms
    };
    LoosePart looseParts_[5];
    const Material& material(const std::string& name);
    gfx::TextureId texture(const std::string& baseName, gfx::Sampler& sampler);
    // The paint's flake noise (effects.dat's noise2_DXT1.dds, the paint
    // effect's perturbSampler): read once, its first level only.
    gfx::TextureId flakeNoise();

    gfx::Device& device_;
    core::GameFiles files_;
    std::string car_;
    assets::CarDefs carDefs_;
    const assets::CarDef* definition_ = nullptr;
    const assets::Paint* paint_ = nullptr;
    std::optional<assets::CarLook> look_;
    // While adding a part node's mesh: its <id>_PRIMER material becomes the
    // body's, as the game swaps it.
    bool partMesh_ = false;
    std::vector<std::string> primers_;  // <id>_primer, its BORROW cars' _primer and _body, lower case
    std::string paintedAs(const std::string& material) const;
    std::string decalMaterial_;  // the fitted vinyl's material (DECAL_<NAME>), lower case
    std::string rim_;            // a custom rim's mesh, lower case ("" stock)
    // A visual slot's mesh by the look (or the stock part), "" for none.
    std::string partMesh(int slot) const;
    float bodyColour_[3] = {1, 1, 1};
    bool hasBodyColour_ = false;
    std::vector<gfx::DrawCall> drawCalls_;
    std::vector<gfx::DrawCall> casterCalls_;  // drawSilhouette's
    // The meshes the dents move: a CPU copy of each, as made and as dented.
    enum class DentRole { None, Weighted, Unweighted };
    DentRole dentRole_ = DentRole::None;  // of the meshes being added
    struct DentMesh {
        gfx::MeshId mesh = 0;
        bool weighted = true;
        core::Vec3 offset;  // the node's translation (binned with the vertices, no rotation)
        std::vector<gfx::Vertex> made, vertices;
        std::vector<uint16_t> indices;
        std::vector<std::vector<uint32_t>> byCell;  // 256 cells: their vertices
        bool dirty = false;
    };
    std::vector<DentMesh> dentMeshes_;
    std::vector<gfx::MeshId> lightMeshes_[3];  // brake, reverse, headlights: their meshes ...
    std::vector<size_t> lightCalls_[3];        // ... and draw calls
    bool lightsOn_[3] = {false, false, false};
    std::vector<FlareNode> flareNodes_;
    std::optional<core::Mat4> exhausts_[2];
    std::vector<gfx::DrawCall> exhaustFlames_[2];
    void addExhaustFlames();
    std::vector<bool> hidden_;  // per draw call
    // Per draw call: its group's level-of-detail range (squared cm); `ranged`
    // false: always drawn.
    struct LodRange {
        bool ranged = false;
        float minSq = 0.0f, maxSq = 0.0f;
    };
    std::vector<LodRange> lods_;
    bool shownAt(size_t call, const core::Mat4& model) const;
    float lightLevel_ = 1.0f;
    std::vector<bool> lamp_;                    // per draw call: on a full-light node
    std::vector<gfx::MeshId> fullLightMeshes_;  // the lamps' and the sponsor decal's meshes
    bool detailView_ = false;
    core::Vec3 detailEye_;
    float detailScale_ = 1.0f;
    std::vector<gfx::MeshId> meshes_;
    std::map<std::string, Material> materials_;
    std::map<std::string, std::pair<gfx::TextureId, gfx::Sampler>> textures_;
    // The meshes made from mesh files, by file, group and how they were
    // made: what a model replacing this one may take over (each once).
    std::multimap<std::string, gfx::MeshId> fileMeshes_;
    // What the model before this one had and this one does not use (a part
    // just swapped out), kept for one more change: swapping back is cheap.
    std::multimap<std::string, gfx::MeshId> spareMeshes_;
    std::map<std::string, std::pair<gfx::TextureId, gfx::Sampler>> spareTextures_;
    CarModel* previous_ = nullptr;  // while building: the model being replaced
    // A mesh of `previous_`'s made the same way (`key`), now this model's; 0 none.
    gfx::MeshId takeMesh(const std::string& key);
    core::Vec3 boundsMin_{1e30f, 1e30f, 1e30f};  // model space
    core::Vec3 boundsMax_{-1e30f, -1e30f, -1e30f};
    core::Mat4 placement_ = core::Mat4::identity();
    core::Vec3 placedMin_, placedMax_;
};

// The paint palette from cardefs.txt (empty if it cannot be read).
std::vector<assets::Paint> loadPaints(const std::string& installDir);

} // namespace scene
