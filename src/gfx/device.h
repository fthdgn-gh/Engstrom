#pragma once

// Graphics interface. Game and scene code draw only through gfx::Device;
// each backend (gfx/sdl_gpu now, an OpenGL ES 2 / vitaGL backend later)
// implements it. Deliberately small: anything here must be possible on an
// OpenGL ES 2-class GPU. See docs/port/architecture.md.

#include "core/math.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace platform {
class Window;
}

namespace gfx {

// One vertex layout for everything the device draws. The scene layer
// converts each .d8m vertex declaration into it, so backends never deal with
// the game's eight layouts.
struct Vertex {
    float position[3];
    float normal[3];
    uint8_t colour[4];  // R, G, B, A
    float uv[2];
    float uv2[2];  // second UV set: addresses a shadow map (DrawCall::secondTexture)
};
static_assert(sizeof(Vertex) == 44, "Vertex must stay tightly packed");

enum class TextureFormat {
    RGBA8,  // 4 bytes per pixel: R, G, B, A
    BC1,    // DXT1
    BC3,    // DXT5
    BC2,    // DXT3
};

enum class Filter { Nearest, Linear };
enum class AddressMode { Wrap, Clamp };

struct Sampler {
    Filter minFilter = Filter::Linear;
    Filter magFilter = Filter::Linear;
    Filter mipFilter = Filter::Linear;
    AddressMode addressU = AddressMode::Wrap;
    AddressMode addressV = AddressMode::Wrap;
    float lodBias = 0.0f;
};

struct TextureLevel {
    uint32_t width = 0;
    uint32_t height = 0;
    const void* data = nullptr;
    size_t size = 0;
};

// How a draw combines with the target. As the game's Direct3D 9 states:
// alpha-blended programs leave the target's alpha alone (COLORWRITEENABLE
// 7), additive ones add their alpha x itself to it (SRCALPHA, ONE).
enum class BlendMode {
    Opaque,
    AlphaTest,   // discard below alpha 128/255 (the game's ALPHAREF), depth write on
    AlphaBlend,  // depth write off; draw after opaque geometry; RGB only
    Additive,    // colour x alpha added (SRCALPHA, ONE); depth write off
    Sky,         // opaque, depth write off (the sky dome, Material_Sky; Shiny Unlit Opaque)
    AddOne,      // colour and alpha added as they are (ONE, ONE); depth write off
};

// What an unblended draw writes to the target's alpha, which the puddles'
// mirror and the cars' environment map are read with (docs/formats/
// effects.md, "What the materials write to alpha").
enum class WrittenAlpha {
    Shaded,    // the shading's own alpha
    Zero,      // 0: most opaque programs (rgb x BLENDFACTOR, alpha x 0)
    Building,  // BuildingOpaque: its environment's alpha x (1 - texture alpha) / 2
};

// How the texture and tint combine.
enum class Shading {
    Textured,  // texture * tint
    Paint,     // car paint: tint (paint colour) overlaid with texture.rgb by texture.a; opaque
    Glass,     // car glass: colour as Paint; opacity from fresnel (DrawCall::fresnel) + texture.a
    Prelit,    // texture * tint * vertex colour, no lighting (the track sky)
    Unlit,     // texture * tint, no lighting
    // Night buildings (Material_BuildingOpaqueNight): lit texture where its
    // alpha is 1, the second texture (lit windows, unlit) where it is 0.
    BuildingNight,
    // Roads (Material_Tarmac, technique road3): the texture plus road noise
    // (DrawCall::detailTexture at two world scales), lit by the vertex-style
    // lights times the shadow map plus an unshadowed ambient, and a
    // highlight from the first light whose exponent and strength come from
    // the texture's alpha. docs/formats/effects.md, "Tarmac".
    Tarmac,
    // Trees (Material_TreeStandard): swaying in the wind (DrawCall::tree),
    // lit per vertex as 2 x texture x (lights x diffuse factor + ambient x
    // ambient factor), clamped to 1 before the texture; no shadow map.
    // docs/formats/material-programs.md, "Tree-Standard".
    Tree,
    // Puddles (Material_Water, the SM2 techniques): the frame's mirrored
    // scene (FrameParams::water) at the pixel's own screen place, rippled by
    // DrawCall::detailTexture (world space, scrolling); opacity = the
    // texture's alpha x DrawCall::secondTexture's blue (at uv x the water's
    // tiling) x the road's wetness x between the water's side and front
    // opacity by the viewing angle. No fog. docs/formats/effects.md, "Water".
    Water,
    // Night roads (Material_TarmacNight, road3): 2 x texture x shadow x
    // (the lights + ambient twice), plus where the texture's alpha is below 1
    // the frame's mirror (FrameParams::water.reflection, projective) moved by
    // the camber function (DrawCall::detailTexture) x DrawCall::roadShine x 8.
    // docs/formats/effects.md, "Tarmac".
    TarmacNight,
    // Crowds (Material_CrowdSprite, CrowdSpriteAnim): camera-facing quads
    // grown from an anchor along the level right axis and world up by the
    // second UV set; each spectator's cell of the sheet from its vertex
    // colour (DrawCall::crowd); colour 2 x texture x saturate(ambient x
    // tint.r, the Ambient-Multiplier), alpha-tested.
    // docs/formats/material-programs.md, "Crowd Sprite".
    Crowd,
    // Chrome (Material_Chrome, ps_1_1): 2 x lerp(the environment map along
    // the reflected view x tint, the texture x the light, the texture's
    // alpha); alpha the texture's. The cars' mirrors and trim.
    Chrome,
    // The projected car shadow (Material_BlurredShadow): the vertex colour,
    // its alpha x the mean of the texture's blue at four taps half a texel
    // of a 256 texture apart. docs/formats/effects.md, "Car shadow and neon".
    BlurredShadow,
    // The sea (Material_SeaShadow's sea2b, Material_SeaNoShadow and the
    // shadowed night effect; docs/formats/material-programs.md, "Track
    // programs"), by DrawCall::sea.
    Sea,
};

// How Shading::Textured lights a surface with an atmosphere, by the track
// program it draws (docs/formats/material-programs.md). "lights" is the sum
// of the atmosphere's three lights by the normal, "shadow" the shadow map.
enum class Lighting {
    Standard,    // 2 x texture x (lights x shadow + ambient): Standard Opaque
    Clamped,     // 2 x texture x (saturate(lights) x shadow + ambient): Standard Alpha Test, Standard Fade-Out
    ShadowOnly,  // texture x shadow: Standard Alpha Test's shadowed night effect
    Ambient,     // 2 x texture x saturate(ambient x DrawCall::lightParams.rgb): AmbientLit
    // 2 x texture x saturate(ambient + lights + s x lightParams.rgb) + saturate(s x
    // DrawCall::highlight), s light 1's Blinn highlight to the power
    // lightParams[3]: Specular Opaque.
    Specular,
    // Shiny Opaque: 2 x texture x saturate(ambient + lights), blended towards
    // the environment along the reflected view by a fresnel between
    // lightParams[1] (edge-on) and lightParams[0] (face-on), raised by the
    // environment's alpha, where the texture's alpha is below 1.
    Shiny,
    Reflected,  // texture x the environment along the reflected view: Shiny Unlit Opaque
    // Building (0x0a, the front end's garage windows): Shiny's colour; alpha
    // = lerp(lerp(lightParams[2] (Opacity), 1, the depth fade), 1, texture
    // alpha), the fade rising from DrawCall::fade[0] to fade[1] of view depth.
    Window,
};

// Opaque handles. 0 is "none".
using TextureId = uint32_t;
using MeshId = uint32_t;

struct DrawCall {
    MeshId mesh = 0;
    uint32_t firstIndex = 0;
    uint32_t indexCount = 0;
    TextureId texture = 0;  // 0 = plain white
    // Lines: the mesh's indices are pairs (a line list), drawn one pixel wide,
    // as Direct3D 9 draws line primitives (the tracks' overhead wires).
    bool lines = false;
    // Applied to the first UV set: uv * uvScale + uvOffset (scrolling,
    // tiling, and cells of animated textures).
    float uvScale[2] = {1, 1};
    float uvOffset[2] = {0, 0};
    // A second texture, used by Textured shading as a shadow map (multiplies
    // the diffuse light; sampled with Vertex::uv2) and by BuildingNight as
    // the night-light map (sampled with uv * secondUvScale). 0 = plain white.
    TextureId secondTexture = 0;
    Sampler secondSampler{Filter::Linear, Filter::Linear, Filter::Linear, AddressMode::Clamp, AddressMode::Clamp};
    float secondUvScale[2] = {1, 1};
    // A third 2D texture, sampled in world space (x, z) and wrapped: the road
    // noise of Shading::Tarmac; for Paint and Glass the Scratch texture, at
    // the mesh's UV, laid on by its alpha x the vertex colour's alpha (the
    // damage). 0 = plain white.
    TextureId detailTexture = 0;
    bool fog = true;  // fogged when the frame has an atmosphere ("Disable Fog" materials, the sky: false)
    // Lit by the atmosphere's lights 1 and 2 in the file's own colours
    // (Atmosphere::unsortedColour) instead of the sorted ones: the cars.
    bool unsortedLights = false;
    // The directional lights 1 and 2 x this, and Paint's sun and highlight
    // (the car's light level by day: docs/formats/effects.md, "The car's
    // light level"); the ambient stays.
    float lightScale = 1.0f;
    Sampler sampler;
    BlendMode blend = BlendMode::Opaque;
    Shading shading = Shading::Textured;
    WrittenAlpha alpha = WrittenAlpha::Shaded;
    // A cube map of the draw's own (BuildingOpaque's static environment) in
    // place of the frame's; 0 = the frame's.
    TextureId environment = 0;
    bool doubleSided = false;
    // The draw's geometry is mirrored (a reflection drawn by flipping its
    // model matrix): its winding is reversed, so the other side is culled,
    // as a mirrored frame does for all its draws.
    bool mirrored = false;
    // false: drawn over everything (the game's light flares, their
    // reflections and streaks, which leave occlusion to the query below).
    bool depthTest = true;
    // Depth-tested draws: passes only where the surface lies behind what the
    // frame's depth already holds (Direct3D's GREATER), writing no depth (the
    // depth of field's near planes). Always double-sided.
    bool depthGreater = false;
    // Shading::TarmacNight: NightRoadShininess.
    float roadShine = 0.0f;
    // The flares' occlusion test (docs/formats/effects.md, "Light flares"):
    // per vertex, `normal` holds a world point and uv2.x a mode (1: the alpha
    // x the share of a 32 x 32-pixel square at that point in front of the
    // frame's depth; 2: all or nothing, the sun; 0: none). Main frame only;
    // the draw has no depth test.
    bool occlusion = false;
    core::Mat4 model = core::Mat4::identity();
    float tint[4] = {1, 1, 1, 1};
    // Pulls the surface towards the camera to win depth ties with coplanar
    // geometry (decals). Same scale as a material's "Z-Bias" (0..1).
    float depthBias = 0.0f;
    // Drawn over the frame (HUD, text): `model` maps straight to the screen
    // (x and y -1..1, y up), no depth test, no fog, and the frame's debug
    // view does not apply; Opaque, AlphaBlend or Additive. Use Shading::Unlit
    // (or Prelit for cornerColoured). Overlays are culled like other
    // triangles unless doubleSided.
    bool overlay = false;
    // Overlays: a colour per corner of a unit quad whose first UVs are its
    // corners, in the order (0,0), (1,0), (0,1), (1,1) of those UVs,
    // interpolated across it (the front end's VertexColour; Shading::Prelit
    // multiplies the texture by it).
    bool cornerColoured = false;
    // Shading::Prelit: the alpha is the vertex colour's alone, not times the
    // texture's (D3D's ALPHAOP SELECTARG2 DIFFUSE): drawing a frame kept in a
    // render texture, whose alpha is what the materials wrote, by an alpha
    // of the draw's own (the motion blur, the cut transition, the depth of
    // field). Overlays and Shading::Prelit draws.
    bool vertexAlpha = false;
    float cornerColours[4][4] = {};
    // Overlays only: draws only inside this rectangle (x, y, width, height
    // as fractions of the layout area, y down; Device::setAreaAspect). A
    // width of 0: the whole area.
    float scissor[4] = {0, 0, 0, 0};
    // Overlays outside a view: -1..1 (and `scissor`) span the whole frame,
    // not the layout area: the full-screen effects over the 3D (motion blur,
    // depth of field, fades, raindrops on the screen).
    bool wholeFrame = false;
    // ...and only inside the ellipse inscribed in that rectangle, as a
    // 32-sided polygon: the game's round 3D views (the race map), which it
    // clips by filling the rectangle's corners into the stencil.
    bool scissorEllipse = false;
    // Shading::Textured with an atmosphere: the program's lighting, its
    // parameters, and Standard Fade-Out's fade by the view's depth (cm along
    // the camera's forward axis): opaque up to fade[0], gone at fade[1];
    // equal values: no fade.
    Lighting lighting = Lighting::Standard;
    float lightParams[4] = {0, 0, 0, 0};
    float highlight = 0.0f;
    float fade[2] = {0, 0};
    // Shading::Paint parameters, as the Car Body program derives them
    // (docs/formats/material-programs.md). `tint` holds the base colour.
    struct Paint {
        float metallic[3] = {0, 0, 0};      // highlight colour; 0 = not metallic
        float metallicShininess = 0.0f;     // specular exponent
        float pearlescent[3] = {0, 0, 0};   // colour at glancing angles
        float pearlescentShininess = 0.0f;  // 0 = no pearlescent shift
        float frontFresnel = 0.0f;          // reflection strength face-on ...
        float sideFresnel = 0.0f;           // ... and edge-on
    } paint;
    // Shading::Glass parameters, as the Car Glass program uploads them
    // (docs/formats/material-programs.md).
    struct Glass {
        float frontFresnel = 1.0f;  // opacity face-on
        float sideFresnel = 1.0f;   // opacity edge-on
        float fadeStart = 0.0f;     // distance (cm) where the fade begins ...
        float fadeEnd = 0.0f;       // ... and ends; equal values disable it
        float baseOpacity = 0.0f;   // opacity added at the start of the fade
    } glass;
    // Shading::Tree parameters, as the Tree-Standard program uploads them.
    // Each vertex moves by its distance from the model's origin x its
    // colour (r, g, b: a weight per axis) x the sum of `weights[i]` x
    // `sway[i]` (model space). Tree-Sprite (`sprite`) weighs the sway by
    // the vertex colour + `weights` - 1 instead, then pushes each vertex
    // along the camera's sprite axes by its second UV set x the model's
    // vertical scale: a camera-facing sprite.
    struct Tree {
        bool sprite = false;
        float sway[4][3] = {};         // C_VSC_USER c56..c59, recomputed each frame
        float weights[4] = {};         // C_VSC_RANDOM c40: per object
        float diffuse[3] = {1, 1, 1};  // the lights' factor
        float ambient[3] = {1, 1, 1};  // the ambient's factor
    } tree;
    // Shading::Crowd: the sheet's cells, which colour channel (Part: 0 R,
    // 1 G, 2 B) holds each spectator's cell, and for the animated program
    // the frame rates (the alpha picks each one's between Min and Max) and
    // the scene's time.
    struct Crowd {
        int cells[2] = {1, 1};  // X-Cells, Y-Cells
        int part = 0;
        bool animated = false;
        float minFps = 0, maxFps = 0;
        float time = 0;  // seconds
    } crowd;
    // Shading::Sea: which look, the second layer's tiling and scroll, and
    // sea2b's clock.
    struct Sea {
        // 0: sea2b (an instance with a shadow map, by day): a normal rippled
        // by the noise (DrawCall::detailTexture), the frame's environment, the
        // shadow map; 1: SeaNoShadow, two scrolled layers of the texture, the
        // zenith colour and a highlight towards the sun; 2: the same x the
        // shadow map (an instance with one at night; the effect's name is
        // probable).
        int look = 1;
        float tile[2] = {1, 1};  // layer 2 = layer 1's uv x tile + offset
        float offset[2] = {0, 0};
        float time = 0;  // sea2b: the scene's seconds / 32
    } sea;
    // Shading::Water parameters, as the Water program uploads them.
    struct Water {
        float frontOpacity = 0.0f;  // seen from straight above or at a grazing angle
        float sideOpacity = 0.0f;   // seen at about 60 degrees
        float tile[2] = {1, 1};     // U-Tile, V-Tile: the noise texture's tiling
    } water;
};

// What the pixel shader outputs. Anything but Shaded is for debugging.
enum class DebugView {
    Shaded = 0,
    Normals = 1,    // world-space normal as colour
    TexCoords = 2,  // first UV set as red/green
    VertexColour = 3,
    SecondTexture = 4,    // the second texture (shadow map) as sampled with the second UV set
    SecondTexCoords = 5,  // second UV set as red/green
};

// Scene lighting and fog as the game's track shaders use them, filled from a
// track's .atm file (docs/formats/track.md). Colours are 0..1; light colours
// may be negative (the third light darkens).
struct Atmosphere {
    float ambient[3] = {};
    struct Light {
        core::Vec3 direction = {0, -1, 0};  // direction the light travels
        float colour[3] = {};
    } lights[3];
    // Lights 1 and 2's colours as the file gives them, unsorted: the game
    // sets them again so for some draws (the port: the cars;
    // docs/formats/track.md, "`.atm`: atmosphere").
    float unsortedColour[2][3] = {};
    // ZenithColour / 511 (the sea's tint, Shading::Sea).
    float zenith[3] = {};
    float fogColour[3] = {};
    // Exponential fog by the view's depth z (cm along the camera's forward
    // axis): the fog's share is 1 - exp(-fogDensity z). 0: no fog. The game
    // sets 0.5 / FogFar (docs/formats/track.md, "`.atm`: atmosphere").
    float fogDensity = 0.0f;
};

struct FrameParams {
    DebugView debugView = DebugView::Shaded;
    core::Mat4 view = core::Mat4::identity();
    core::Vec3 cameraPosition;  // world space; must match `view`
    float fovY = 1.0f;          // radians
    // Radians across; 0: from fovY and the target's aspect (square pixels).
    // The game sets both angles (game::CameraLens).
    float fovX = 0.0f;
    float zNear = 10.0f, zFar = 100000.0f;
    // Above 0: an orthographic view instead, this many units each side of
    // the view's axis across and up (the fields of view unused).
    float orthoHalfWidth = 0.0f, orthoHalfHeight = 0.0f;
    float clearColour[4] = {0.2f, 0.22f, 0.25f, 1.0f};
    core::Vec3 lightDirection = {-0.4f, -1.0f, 0.3f};  // direction the light travels
    // With an atmosphere, lit surfaces use its lights and draw calls are fogged.
    bool hasAtmosphere = false;
    Atmosphere atmosphere;
    // Cube map reflected by car paint and glass (FrameParams-wide like the
    // game's environment map); 0 = no reflection.
    TextureId environmentMap = 0;
    // The moving cloud shadows (cloudcast.dds; 0 = none): Shading::Tarmac
    // samples it at (world . cloudU.xyz + cloudU.w, world . cloudV.xyz +
    // cloudV.w) (cCloudProject, docs/formats/effects.md "Tarmac").
    TextureId cloudTexture = 0;
    float cloudU[4] = {0, 0, 0, 0}, cloudV[4] = {0, 0, 0, 0};
    // What Shading::Water shows: `reflection`, a render texture holding the
    // scene mirrored as this frame's camera sees it (0: black), faded in by
    // the road's `wetness`; the ripple's two animations (`time` scrolls the
    // noise, `phase` turns its strength).
    struct Water {
        TextureId reflection = 0;
        float wetness = 0.0f;
        float time = 0.0f;
        float phase = 0.0f;
    } water;
    // The frame draws mirrored geometry (its models carry a reflection):
    // the triangles' winding is reversed, so the other side is culled, and
    // the tree sprites' up axis points down.
    bool mirrored = false;
    // Where the frame goes: the window (both 0), one face of a render cube
    // (0..5: +X, -X, +Y, -Y, +Z, -Z), drawn with a square aspect, or a
    // render texture (createRenderTexture), with its own aspect.
    // A render texture marked `main` is the window's own frame drawn
    // elsewhere first (a full-screen effect then shows it): it gets the
    // window's depth buffer, which the flares' occlusion test reads.
    struct Target {
        TextureId cube = 0;
        int face = 0;
        TextureId texture = 0;
        bool main = false;
    } target;
    // beginView: its rectangle is fractions of the whole frame, not of the
    // layout area (a race's split-screen halves, which fill the width).
    bool wholeFrame = false;
    // A window frame whose layout area leaves bars at the sides (wider
    // than setAreaAspect's): above 0, the bars show the area's picture
    // scaled to the frame's width, blurred, at this brightness (0..1); 0:
    // the clear colour. Backends without layout areas leave it out.
    float sideGlow = 0.0f;
};

// A frame read back from the GPU: RGBA8, rows top to bottom.
struct Image {
    uint32_t width = 0;
    uint32_t height = 0;
    std::vector<uint8_t> rgba;
};

class Device {
public:
    virtual ~Device() = default;

    virtual TextureId createTexture(TextureFormat format, const std::vector<TextureLevel>& levels) = 0;
    // A cube map: six faces in the order +X, -X, +Y, -Y, +Z, -Z (as in DDS
    // files and Direct3D), each with the same levels.
    virtual TextureId createCubeTexture(TextureFormat format, const std::vector<std::vector<TextureLevel>>& faces) = 0;
    // A cube map that frames can render into (FrameParams::target), one face
    // at a time, and that can be sampled like any cube texture (e.g. as
    // FrameParams::environmentMap). RGBA8, size x size per face, no mips.
    virtual TextureId createRenderCube(uint32_t size) = 0;
    // A 2D texture that frames can render into (FrameParams::target) and
    // that draws can then sample (e.g. a mirrored scene). RGBA8, no mips.
    virtual TextureId createRenderTexture(uint32_t width, uint32_t height) = 0;
    virtual void destroyTexture(TextureId texture) = 0;
    // New pixels for an RGBA8 texture's first level, the same size as made
    // (a movie's frames). Takes effect for frames begun after it.
    virtual void updateTexture(TextureId texture, const TextureLevel& level) = 0;

    // 16-bit indices, triangle lists, as in the game's meshes.
    virtual MeshId createMesh(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices) = 0;
    // A mesh refilled as often as every frame (particles, decals, skid
    // marks): made once, empty, then given new geometry by updateStreamMesh,
    // which replaces the old (draws already made keep what they drew).
    // Cheaper than destroying and making a mesh each frame where the backend
    // can (the Vita: no GPU memory allocated or freed). destroyMesh frees it.
    virtual MeshId createStreamMesh() = 0;
    virtual void updateStreamMesh(MeshId mesh, const std::vector<Vertex>& vertices,
                                  const std::vector<uint16_t>& indices) = 0;
    virtual void destroyMesh(MeshId mesh) = 0;

    // Returns false when there is nothing to draw into this frame (e.g. the
    // window is minimised); skip draw() and endFrame() then.
    virtual bool beginFrame(const FrameParams& params) = 0;
    virtual void draw(const DrawCall& call) = 0;
    virtual void endFrame() = 0;
    // The game's BRIGHTNESS option, 0..1: a gamma ramp over everything the
    // window shows (docs/formats/effects.md, "Brightness"); 0.5 shows the
    // frames as drawn. captureFrame() reads them before it.
    virtual void setBrightness(float brightness) = 0;
    // Multisampling of the window's frames (Engstrom's ANTI-ALIASING: 0 or
    // 1 off, else 2, 4 or 8 samples, fewer where the GPU has no more), as
    // the game's back buffer had; render textures stay single-sampled. From
    // the next frame. Backends without it ignore it.
    virtual void setMultisample(int samples) { (void)samples; }

    // The layout area: on a window (or the window's frame drawn elsewhere
    // first, Target::main) wider than `aspect` (width over height), the
    // overlays (-1..1 spans it) and views are laid out in its centred part
    // that wide, the rest left to the frame's own 3D or its clear colour
    // (side bars). 0 (the default): the whole frame. Kept until changed.
    virtual void setAreaAspect(float aspect) = 0;

    // A 3D view inside the frame being drawn (a UI window's 3d element):
    // from beginView on, draws go to `rect` (x, y, width, height as
    // fractions of the layout area, or of the frame with params.wholeFrame;
    // y down) as `params` see them (camera, lens,
    // atmosphere; the rectangle's own aspect), over what the frame holds
    // (the depth buffer is cleared, the colour kept; `params`' target and
    // clear colour are not used). endView goes back to the frame's own view.
    virtual void beginView(const FrameParams& params, const float rect[4]) = 0;
    virtual void endView() = 0;

    // Width over height of the layout area of the window frame last begun
    // (what an overlay's -1..1 spans).
    virtual float frameAspect() const = 0;

    // The most recently finished frame (waits for the GPU). For screenshots
    // and automated visual checks.
    virtual Image captureFrame() = 0;
    // A render texture's pixels (createRenderTexture), outside a frame; waits
    // for the GPU. For measurements on small textures (the exposure's).
    virtual Image readTexture(TextureId texture) = 0;

    // The device's own share of the frame time since the last call (then
    // counted afresh): draw() calls (recording them for the GPU) and
    // endFrame() (handing the frame over), and the draws. For the log's
    // frame line (play::FrameStats).
    struct Cost {
        double drawMs = 0.0;
        double submitMs = 0.0;
        uint32_t draws = 0;
    };
    virtual Cost takeCost() = 0;
    // The draws since the last takeCost (FrameStats' draws per part).
    virtual uint32_t drawsSoFar() const = 0;

    // What the device holds now: textures and meshes made and not yet
    // destroyed, and about how many bytes of pixels and geometry they keep
    // (as given; the backend's own padding not counted). For the log, to
    // see that leaving a race gives back what it took.
    struct Holding {
        uint32_t textures = 0;
        uint64_t textureBytes = 0;
        uint32_t meshes = 0;
        uint64_t meshBytes = 0;
    };
    virtual Holding holding() const = 0;

    // (Testing) a backend's render probe, a debugging aid for one GPU (the
    // vitaGL backend's: device_vitagl.cpp, Probe). 0 is off; false where a
    // backend has none.
    virtual bool setProbe(int) { return false; }
};

// "N textures (X MiB), M meshes (Y MiB)": a Holding for the log.
inline std::string describe(const Device::Holding& h) {
    const auto mib = [](uint64_t bytes) { return std::to_string((bytes + 512 * 1024) / (1024 * 1024)); };
    return std::to_string(h.textures) + " textures (" + mib(h.textureBytes) + " MiB), " + std::to_string(h.meshes) +
           " meshes (" + mib(h.meshBytes) + " MiB)";
}

// Creates the device for the backend this build was configured with.
// Throws std::runtime_error on failure.
std::unique_ptr<Device> createDevice(platform::Window& window);

} // namespace gfx
