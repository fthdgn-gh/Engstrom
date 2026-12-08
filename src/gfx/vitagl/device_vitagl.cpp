// vitaGL implementation of gfx::Device: the PS Vita (docs/port/vita.md, "The
// vitaGL backend"). OpenGL ES over the Vita's GXM, with shaders of its own
// (src/gfx/vitagl/shaders, programs.cpp) that do only each draw's work.
//
// Two things differ from the SDL GPU backend underneath, not in the picture:
// - Cube maps are atlases: six faces in a 3 x 2 grid of one 2D texture
//   (+X -X +Y, then -Y +Z -Z), since vitaGL cannot draw into a cube's face.
//   Render cubes draw each face into its cell; loaded cubes are decoded into
//   one. The shaders find the face themselves (model_fragment.cg).
// - Off-screen frames (render textures, cube faces, the frame kept for the
//   brightness ramp) are drawn upside down, so their rows lie top first as
//   Direct3D's do: vitaGL's framebuffers put GL's bottom row first. The
//   shaders that read them at a screen place (the puddles, the night roads)
//   and overlays showing them then need nothing of their own.

#include "core/log.h"
#include "core/sections.h"
#include "gfx/block_decode.h"
#include "gfx/device.h"
#include "gfx/vitagl/draw_profile.h"
#include "gfx/vitagl/programs.h"
#include "gfx/vitagl/uniforms.h"
#include "platform/platform.h"

#include <psp2/display.h>
#include <psp2/kernel/processmgr.h>
#include <vitaGL.h>

// vitaGL's swizzles (in libvitaGL, not its header): `width`, `height` and
// `stride` in elements (a compressed texture's blocks), `tileSize` the
// side of the square tiles a rectangle is laid out in.
extern "C" {
void SwizzleTexData64Bpp(uint8_t* dst, uint8_t* src, uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                         uint32_t stride, uint32_t tileSize);
void SwizzleTexData128Bpp(uint8_t* dst, uint8_t* src, uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                          uint32_t stride, uint32_t tileSize);
}

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace gfx {

namespace {

using vitagl::DrawProfile;
using vitagl::FragmentUniforms;
using vitagl::ModelVariant;
using vitagl::PresentUniforms;
using vitagl::Program;
using vitagl::VertexUniforms;

constexpr int kScreenWidth = 960;
constexpr int kScreenHeight = 544;

// Main memory vitaGL leaves to others (the console's shader compiler, the
// threads' stacks) when it takes its pools at the start.
constexpr int kMemoryLeft = 32 * 1024 * 1024;

// Depth-buffer offset per unit of DrawCall::depthBias, as the SDL GPU
// backend's (its depth runs 0..1 there too before the shader remaps it).
constexpr float kDepthBiasScale = 1e-4f;

// Mipmaps: a texture whose sides are powers of two gets its whole chain,
// written by us into one block of the GPU's memory and handed to vitaGL as
// it is (vglSetupTexture; docs/port/vita.md, "Mipmaps"). vitaGL's own
// uploads, a level at a time, grew the chain so that its larger levels came
// out black, and glGenerateMipmap scrambled compressed textures
// (2026-11-29).

constexpr bool powerOfTwo(uint32_t n) {
    return n != 0 && (n & (n - 1)) == 0;
}

// A texture's chain as GXM reads it, in one block of GPU memory: the levels
// one after the other, each from the given levels while they halve as they
// should. Compressed: each level's 4 x 4 blocks swizzled (a level under
// 4 pixels takes one block), by vitaGL's own swizzle, at vitaGL's own
// offsets. RGBA8: linear, rows padded to 8 pixels, as vitaGL lays out the
// chains it makes, ending where a side reaches 1. Hands it to the bound
// texture; false (nothing changed) when it cannot (one level, or no memory).
bool uploadChain(TextureFormat format, const std::vector<TextureLevel>& levels) {
    const uint32_t width = levels[0].width, height = levels[0].height;
    if (levels.size() < 2 || !powerOfTwo(width) || !powerOfTwo(height)) return false;
    const bool compressed = format != TextureFormat::RGBA8;
    const size_t blockBytes = format == TextureFormat::BC1 ? 8 : 16;
    const auto levelBytes = [&](uint32_t w, uint32_t h) {
        return compressed ? size_t((w + 3) / 4) * ((h + 3) / 4) * blockBytes : size_t(std::max(w, 8u)) * h * 4;
    };
    // The levels to use, and the block's size.
    size_t count = 0, bytes = 0;
    for (uint32_t w = width, h = height; count < levels.size() && count < 16; ++count) {
        const TextureLevel& level = levels[count];
        if (level.width != w || level.height != h || !level.data ||
            level.size < (compressed ? levelBytes(w, h) : size_t(w) * h * 4))
            break;
        bytes += levelBytes(w, h);
        if (!compressed && (w == 1 || h == 1)) {
            ++count;
            break;
        }
        if (w == 1 && h == 1) {
            ++count;
            break;
        }
        w = std::max(1u, w / 2);
        h = std::max(1u, h / 2);
    }
    if (count < 2) return false;
    auto* memory = static_cast<uint8_t*>(vglForceAllocAligned(16, uint32_t(bytes), GL_TRUE));
    if (!memory) return false;
    uint8_t* out = memory;
    for (size_t i = 0; i < count; ++i) {
        const TextureLevel& level = levels[i];
        const uint32_t w = level.width, h = level.height;
        auto* in = static_cast<uint8_t*>(const_cast<void*>(level.data));
        if (compressed) {
            // In blocks: the level's sides, and the swizzle's square tiles
            // (the shorter side), as vitaGL swizzles a compressed texture.
            const uint32_t bw = (w + 3) / 4, bh = (h + 3) / 4, tile = (std::min(w, h) + 3) / 4;
            if (blockBytes == 8)
                SwizzleTexData64Bpp(out, in, 0, 0, bw, bh, bw, tile);
            else
                SwizzleTexData128Bpp(out, in, 0, 0, bw, bh, bw, tile);
        } else {
            const size_t stride = size_t(std::max(w, 8u)) * 4;
            for (uint32_t y = 0; y < h; ++y) std::memcpy(out + y * stride, in + size_t(y) * w * 4, size_t(w) * 4);
        }
        out += levelBytes(w, h);
    }
    const SceGxmTextureFormat gxm = format == TextureFormat::BC1   ? SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR
                                    : format == TextureFormat::BC2 ? SCE_GXM_TEXTURE_FORMAT_UBC2_ABGR
                                    : format == TextureFormat::BC3 ? SCE_GXM_TEXTURE_FORMAT_UBC3_ABGR
                                                                   : SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR;
    vglSetupTexture(GL_TEXTURE_2D, memory, gxm, compressed ? SCE_GXM_TEXTURE_SWIZZLED : SCE_GXM_TEXTURE_LINEAR,
                    GLsizei(width), GLsizei(height), GLsizei(count));
    return true;
}

// Adds the time it lives to a Device::Cost field while the log's
// diagnostics are on (the kernel's microsecond clock: a read costs ~0.4 us,
// steady_clock more).
class CostTimer {
public:
    explicit CostTimer(double& total) : total_(core::diagnosticsOn() ? &total : nullptr) {
        if (total_) start_ = sceKernelGetProcessTimeWide();
    }
    ~CostTimer() {
        if (total_) *total_ += double(sceKernelGetProcessTimeWide() - start_) / 1000.0;
    }
    CostTimer(const CostTimer&) = delete;
    CostTimer& operator=(const CostTimer&) = delete;

private:
    double* total_;  // none: diagnostics off
    uint64_t start_ = 0;
};

// The device's textures or meshes, each at its id (0: none). A slot whose
// GL name is 0 is empty (never made, or destroyed). A removed slot is used
// again (a session makes thousands: each race's), under a new generation:
// an id is its slot and the slot's generation then, so an old id finds
// nothing rather than what took its place.
template <typename T>
class Slots {
public:
    uint32_t add(const T& value) {
        uint32_t slot;
        if (!free_.empty()) {
            slot = free_.back();
            free_.pop_back();
            items_[slot] = value;
        } else {
            slot = uint32_t(items_.size());
            items_.push_back(value);
            generations_.push_back(0);
        }
        return slot | uint32_t(generations_[slot]) << kSlotBits;
    }
    T* find(uint32_t id) {
        const uint32_t slot = id & kSlotMask;
        if (slot == 0 || slot >= items_.size() || generations_[slot] != id >> kSlotBits) return nullptr;
        T& item = items_[slot];
        return item.name() ? &item : nullptr;
    }
    // The slot of `id` (emptied by the caller) free to use again.
    void remove(uint32_t id) {
        const uint32_t slot = id & kSlotMask;
        if (slot == 0 || slot >= items_.size() || generations_[slot] != id >> kSlotBits) return;
        generations_[slot] = (generations_[slot] + 1) & kGenerationMask;
        free_.push_back(slot);
    }
    std::vector<T>& all() { return items_; }
    const std::vector<T>& all() const { return items_; }

private:
    static constexpr uint32_t kSlotBits = 20;  // a million live at once
    static constexpr uint32_t kSlotMask = (1u << kSlotBits) - 1;
    static constexpr uint32_t kGenerationMask = (1u << (32 - kSlotBits)) - 1;
    std::vector<T> items_ = std::vector<T>(1);  // slot 0 stays empty
    std::vector<uint16_t> generations_ = std::vector<uint16_t>(1);
    std::vector<uint32_t> free_;
};

// A GL texture's sampler state before any draw has set it (no draw asks
// for a lodBias of -1).
constexpr Sampler kUnsetSampler{Filter::Nearest,    Filter::Nearest,    Filter::Nearest,
                                AddressMode::Clamp, AddressMode::Clamp, -1.0f};

// A texture as the device keeps it.
struct Texture {
    GLuint gl = 0;
    uint32_t width = 0, height = 0;
    bool mipmapped = false;
    uint32_t cubeFace = 0;   // a cube atlas: the side of a face (0: a plain 2D texture)
    GLuint framebuffer = 0;  // a render texture or render cube
    bool standIn = false;    // a one-colour stand-in: any sampler state does
    uint64_t bytes = 0;      // the pixels it keeps, about (Device::holding)
    // A texture given new pixels (updateTexture: a movie's frames): three GL
    // textures taking turns, `gl` the one written last (0: never updated).
    GLuint turns[3] = {};
    int turn = 0;
    // The sampler state it was last given (applied when a draw wants another).
    Sampler sampler = kUnsetSampler;

    GLuint name() const { return gl; }
};

struct Mesh {
    GLuint vertices = 0;
    GLuint indices = 0;
    // A stream mesh (createStreamMesh): its geometry stays in main memory and
    // is drawn from client arrays, which vitaGL copies into its circular
    // per-frame pool at each draw: refilling it allocates no GPU memory.
    bool stream = false;
    std::vector<Vertex> streamVertices;
    std::vector<uint16_t> streamIndices;
    uint64_t bytes = 0;  // the geometry given (Device::holding)

    GLuint name() const { return stream ? 1u : vertices; }
};

bool sameSampler(const Sampler& a, const Sampler& b) {
    return a.minFilter == b.minFilter && a.magFilter == b.magFilter && a.mipFilter == b.mipFilter &&
           a.addressU == b.addressU && a.addressV == b.addressV && a.lodBias == b.lodBias;
}

class VitaGlDevice final : public Device {
public:
    explicit VitaGlDevice(platform::Window& window) {
        // Returns GL_FALSE on an ordinary start (it is true only when the
        // size had to be lowered), so not checked.
        vglInitExtended(0, kScreenWidth, kScreenHeight, kMemoryLeft, SCE_GXM_MULTISAMPLE_NONE);
        core::logInfo("gfx: vitaGL");
        programs_ = std::make_unique<vitagl::Programs>(window.settingsFolder() + "/shaders");
#ifdef ENGSTROM_VITAGL_PROFILE
        profile_ = std::make_unique<DrawProfile>();
#endif
        const uint8_t white[4] = {255, 255, 255, 255};
        whiteTexture_ = createTexture(TextureFormat::RGBA8, {{1, 1, white, 4}});
        const uint8_t black[4] = {0, 0, 0, 0};
        const std::vector<TextureLevel> blackFace = {{1, 1, black, 4}};
        blackTexture_ = createTexture(TextureFormat::RGBA8, blackFace);
        blackCube_ = createCubeTexture(TextureFormat::RGBA8, std::vector<std::vector<TextureLevel>>(6, blackFace));
        // A unit quad (the brightness ramp's full-screen draw).
        std::vector<Vertex> quad(4);
        const float corners[4][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
        for (int i = 0; i < 4; ++i) {
            quad[i].position[0] = corners[i][0];
            quad[i].position[1] = corners[i][1];
        }
        unitQuad_ = createMesh(quad, {0, 1, 2, 2, 1, 3});
        for (TextureId id : {whiteTexture_, blackTexture_, blackCube_}) textures_.find(id)->standIn = true;
        logPools("started");
        glEnable(GL_SCISSOR_TEST);
        glDepthFunc(GL_LEQUAL);
        for (int i = 0; i < 5; ++i) glEnableVertexAttribArray(i);
    }

    ~VitaGlDevice() override {
        for (Texture& t : textures_.all())
            if (t.gl) release(t);
        for (Mesh& m : meshes_.all())
            if (m.vertices) release(m);
        if (keptFrame_) release(*keptFrame_);
        programs_.reset();
    }

    // Textures --------------------------------------------------------------

    TextureId createTexture(TextureFormat format, const std::vector<TextureLevel>& levels) override {
        static core::Section& making = core::section("gfx: textures made");
        const core::SectionTimer timer(making);
        if (levels.empty()) return 0;
        Texture t;
        t.width = levels[0].width;
        t.height = levels[0].height;
        glGenTextures(1, &t.gl);
        bindForUpload(t.gl);  // the unit's binding changed under the draws' bookkeeping
        t.bytes = levels[0].size;
        if (uploadChain(format, levels)) {
            t.mipmapped = true;
            for (size_t i = 1; i < levels.size(); ++i) t.bytes += levels[i].size;
        } else if (format == TextureFormat::RGBA8) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GLsizei(t.width), GLsizei(t.height), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         levels[0].data);
        } else if (powerOfTwo(t.width) && powerOfTwo(t.height)) {
            const GLenum gl = format == TextureFormat::BC1   ? GL_COMPRESSED_RGBA_S3TC_DXT1_EXT
                              : format == TextureFormat::BC2 ? GL_COMPRESSED_RGBA_S3TC_DXT3_EXT
                                                             : GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
            glCompressedTexImage2D(GL_TEXTURE_2D, 0, gl, GLsizei(t.width), GLsizei(t.height), 0,
                                   GLsizei(levels[0].size), levels[0].data);
        } else {
            // Compressed at a size that is not a power of two: decoded here,
            // its first level only (the Vita's GPU keeps such sizes swizzled
            // badly; gfx/block_decode.h).
            const TextureLevel& level = levels[0];
            const std::vector<uint8_t> rgba =
                decodeBlocks(format, level.width, level.height, static_cast<const uint8_t*>(level.data), level.size);
            if (rgba.empty()) {
                glDeleteTextures(1, &t.gl);
                return 0;
            }
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GLsizei(level.width), GLsizei(level.height), 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, rgba.data());
            t.bytes = rgba.size();
        }
        return keep(t);
    }

    TextureId createCubeTexture(TextureFormat format, const std::vector<std::vector<TextureLevel>>& faces) override {
        if (faces.size() != 6 || faces[0].empty()) return 0;
        const uint32_t side = faces[0][0].width;
        // The atlas: each face's first level, decoded, in its cell.
        std::vector<uint8_t> atlas(size_t(side) * 3 * side * 2 * 4);
        for (int f = 0; f < 6; ++f) {
            const TextureLevel& level = faces[f][0];
            if (level.width != side || level.height != side) return 0;
            std::vector<uint8_t> decoded;
            const uint8_t* rgba = static_cast<const uint8_t*>(level.data);
            if (format != TextureFormat::RGBA8) {
                decoded = decodeBlocks(format, side, side, rgba, level.size);
                if (decoded.empty()) return 0;
                rgba = decoded.data();
            }
            const size_t column = f % 3, row = f / 3;
            for (uint32_t y = 0; y < side; ++y)
                std::memcpy(&atlas[((row * side + y) * 3 * side + column * side) * 4], rgba + size_t(y) * side * 4,
                            side * 4);
        }
        Texture t;
        t.width = side * 3;
        t.height = side * 2;
        t.cubeFace = side;
        t.bytes = atlas.size();
        glGenTextures(1, &t.gl);
        bindForUpload(t.gl);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GLsizei(t.width), GLsizei(t.height), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     atlas.data());
        return keep(t);
    }

    TextureId createRenderCube(uint32_t size) override {
        Texture t = renderTarget(size * 3, size * 2);
        t.cubeFace = size;
        return keep(t);
    }

    TextureId createRenderTexture(uint32_t width, uint32_t height) override {
        return keep(renderTarget(width, height));
    }

    void destroyTexture(TextureId texture) override {
        Texture* t = textures_.find(texture);
        if (!t) return;
        release(*t);
        textures_.remove(texture);
        std::fill(std::begin(bound_), std::end(bound_), 0);
    }

    // Into the memory of the texture the GPU drew from longest ago, row by
    // row. (vitaGL's glTexSubImage2D first moves a texture drawn in the last
    // frames to new memory, copying it whole: two copies and an allocation a
    // movie frame.) Its textures are linear, rows padded to 8 texels.
    void updateTexture(TextureId texture, const TextureLevel& level) override {
        Texture* t = textures_.find(texture);
        if (!t || !level.data || level.width != t->width || level.height != t->height) return;
        if (!t->turns[0]) {
            t->turns[0] = t->gl;
            t->bytes *= 3;
            for (int i = 1; i < 3; ++i) {
                glGenTextures(1, &t->turns[i]);
                bindForUpload(t->turns[i]);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GLsizei(t->width), GLsizei(t->height), 0, GL_RGBA,
                             GL_UNSIGNED_BYTE, nullptr);
            }
        }
        t->turn = (t->turn + 1) % 3;
        t->gl = t->turns[t->turn];
        t->sampler = kUnsetSampler;  // this GL texture's own state is set by the next draw
        bindForUpload(t->gl);
        auto* memory = static_cast<uint8_t*>(vglGetTexDataPointer(GL_TEXTURE_2D));
        if (!memory) {
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, GLsizei(level.width), GLsizei(level.height), GL_RGBA,
                            GL_UNSIGNED_BYTE, level.data);
            return;
        }
        const size_t row = size_t(level.width) * 4, pitch = size_t((level.width + 7) & ~7u) * 4;
        const auto* pixels = static_cast<const uint8_t*>(level.data);
        for (uint32_t y = 0; y < level.height; ++y) std::memcpy(memory + y * pitch, pixels + y * row, row);
    }

    // Meshes ------------------------------------------------------------------

    MeshId createMesh(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices) override {
        static core::Section& making = core::section("gfx: meshes made");
        const core::SectionTimer timer(making);
        Mesh m;
        glGenBuffers(1, &m.vertices);
        glBindBuffer(GL_ARRAY_BUFFER, m.vertices);
        glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(vertices.size() * sizeof(Vertex)), vertices.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &m.indices);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.indices);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(indices.size() * sizeof(uint16_t)), indices.data(),
                     GL_STATIC_DRAW);
        m.bytes = vertices.size() * sizeof(Vertex) + indices.size() * sizeof(uint16_t);
        boundMesh_ = 0;
        return meshes_.add(m);
    }

    MeshId createStreamMesh() override {
        Mesh m;
        m.stream = true;
        return meshes_.add(m);
    }

    void updateStreamMesh(MeshId id, const std::vector<Vertex>& vertices,
                          const std::vector<uint16_t>& indices) override {
        Mesh* m = meshes_.find(id);
        if (!m || !m->stream) return;
        m->streamVertices = vertices;
        m->streamIndices = indices;
        m->bytes = vertices.size() * sizeof(Vertex) + indices.size() * sizeof(uint16_t);
        if (boundMesh_ == id) boundMesh_ = 0;
    }

    void destroyMesh(MeshId mesh) override {
        static core::Section& freeing = core::section("gfx: meshes freed");
        const core::SectionTimer timer(freeing);
        Mesh* m = meshes_.find(mesh);
        if (!m) return;
        release(*m);
        meshes_.remove(mesh);
        boundMesh_ = 0;
    }

    // Frames ------------------------------------------------------------------

    bool beginFrame(const FrameParams& params) override {
        Target target;
        float aspect = float(kScreenWidth) / float(kScreenHeight);
        const Texture* cube = find(params.target.cube);
        const Texture* texture = find(params.target.texture);
        if (cube && cube->cubeFace) {
            // A face of a render cube: its cell of the atlas, square.
            const int side = int(cube->cubeFace);
            target = {cube->framebuffer,
                      (params.target.face % 3) * side,
                      (params.target.face / 3) * side,
                      side,
                      side,
                      int(cube->height),
                      true,
                      true};
            aspect = 1.0f;
        } else if (texture && texture->framebuffer) {
            target = {texture->framebuffer, 0,   0, int(texture->width), int(texture->height),
                      int(texture->height), true};
            aspect = texture->height ? float(texture->width) / float(texture->height) : 1.0f;
        } else {
            // The screen; through a kept frame when the brightness ramps.
            screenFrame_ = true;
            if (brightness_ != 0.5f) {
                if (!keptFrame_) keptFrame_ = std::make_unique<Texture>(renderTarget(kScreenWidth, kScreenHeight));
                target = {keptFrame_->framebuffer, 0, 0, kScreenWidth, kScreenHeight, kScreenHeight, true};
            } else {
                target = {0, 0, 0, kScreenWidth, kScreenHeight, kScreenHeight, false};
            }
            frameAspect_ = aspect;
        }
        target_ = target;
        glBindFramebuffer(GL_FRAMEBUFFER, target_.framebuffer);
        frameParams_ = params;
        frameViewAspect_ = aspect;
        setView(0, 0, target_.width, target_.height);
        applyView(params, aspect);
        glClearColor(params.clearColour[0], params.clearColour[1], params.clearColour[2], params.clearColour[3]);
        glDepthMask(GL_TRUE);
        state_.depthWrite = 1;
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        state_.alphaWrite = 1;
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        return true;
    }

    void beginView(const FrameParams& params, const float rect[4]) override {
        const int x = int(rect[0] * float(target_.width)), y = int(rect[1] * float(target_.height));
        const int w = std::max(1, int(std::ceil(rect[2] * float(target_.width))));
        const int h = std::max(1, int(std::ceil(rect[3] * float(target_.height))));
        setView(x, y, w, h);
        applyView(params, float(w) / float(h));
        glDepthMask(GL_TRUE);
        state_.depthWrite = 1;
        glClear(GL_DEPTH_BUFFER_BIT);
    }

    void endView() override {
        setView(0, 0, target_.width, target_.height);
        applyView(frameParams_, frameViewAspect_);
    }

    // (Testing) the render probes setProbe cycles through, each changing
    // the draws one way to see which part a GPU-only fault is in. The screen
    // shows the probe's number as white squares in its top left corner.
    enum class Probe { Off, NoCulling, NoDepthTest, RoadsTextured, GroundMagenta, NoFog, NoBlending, Count };
    static constexpr const char* kProbeNames[] = {
        "off", "no culling", "no depth test", "roads as Textured", "ground magenta", "no fog", "no blending"};

    bool setProbe(int probe) override {
        probe_ = Probe(((probe % int(Probe::Count)) + int(Probe::Count)) % int(Probe::Count));
        core::logInfo(std::string("gfx: probe ") + std::to_string(int(probe_)) + ", " + kProbeNames[int(probe_)]);
        return true;
    }

    void draw(const DrawCall& call) override {
        const bool road = call.shading == Shading::Tarmac || call.shading == Shading::TarmacNight;
        if (probe_ == Probe::RoadsTextured && road) {
            DrawCall c = call;
            c.shading = Shading::Textured;
            drawCall(c);
        } else if (probe_ == Probe::GroundMagenta && !call.overlay && (road || call.secondTexture)) {
            DrawCall c = call;
            c.shading = Shading::Unlit;
            c.texture = 0;
            c.tint[0] = 1, c.tint[1] = 0, c.tint[2] = 1, c.tint[3] = 1;
            drawCall(c);
        } else {
            drawCall(call);
        }
    }

    void drawCall(const DrawCall& call) {
        const CostTimer timer(cost_.drawMs);
        ++cost_.draws;
        const Mesh* mesh = meshes_.find(call.mesh);
        if (!mesh || call.indexCount == 0) return;
        if (mesh->stream && size_t(call.firstIndex) + call.indexCount > mesh->streamIndices.size()) return;

        // The flares take the game's path for GPUs without occlusion queries:
        // at full strength, depth-tested (docs/formats/effects.md, "Light
        // flares"). Other additive draws without a depth test go over all.
        const bool queryless = call.occlusion;
        const bool overDepth = !call.depthTest && call.blend == BlendMode::Additive && !call.overlay && !queryless;
        const BlendMode blend = call.overlay ? (call.blend == BlendMode::Opaque || call.blend == BlendMode::Additive
                                                    ? call.blend
                                                    : BlendMode::AlphaBlend)
                                : overDepth  ? BlendMode::Additive
                                             : call.blend;

        ModelVariant variant = variantOf(call, blend);
        Program* program = programs_->model(variant);
        if (!program) return;
        // (Measured from here: a program's first use compiles its shaders.)
        if (profile_) profile_->begin(target_.cube);
        if (program != state_.program) {
            program->use();
            state_.program = program;
            if (profile_) profile_->count(DrawProfile::Counter::Programs);
        }

        // Fixed-function state.
        setBlend(probe_ == Probe::NoBlending && !call.overlay ? BlendMode::Opaque : blend, call.overlay);
        const bool depthTested = !call.overlay && !overDepth && probe_ != Probe::NoDepthTest;
        const bool greater = depthTested && call.depthGreater;
        setDepth(depthTested, depthTested && !greater && (blend == BlendMode::Opaque || blend == BlendMode::AlphaTest),
                 greater);
        // Direct3D's rule: clockwise triangles face the viewer; a mirrored
        // frame (or draw) reverses that, and so does an upside-down one.
        const bool culled = !call.doubleSided && !call.lines && !call.depthGreater;
        const bool flipWinding = (mirrored_ != call.mirrored) != target_.upsideDown;
        setCull(culled && probe_ != Probe::NoCulling ? (flipWinding ? 2 : 1) : 0);

        // The scissor: the view's, or an overlay's own rectangle.
        if (call.overlay && call.scissor[2] > 0.0f) {
            const int x = int(call.scissor[0] * float(target_.width)), y = int(call.scissor[1] * float(target_.height));
            setScissor(x, y, int(std::ceil(call.scissor[2] * float(target_.width))),
                       int(std::ceil(call.scissor[3] * float(target_.height))));
        } else {
            setScissor(view_[0], view_[1], view_[2], view_[3]);
        }

        bindMesh(call.mesh, *mesh);
        if (!profile_) {
            bindTextures(call, *program);
            fillUniforms(call, blend, variant);
            program->set(vertexUniforms_, fragmentUniforms_, viewCount_);
            drawElements(call, *mesh);
            return;
        }
        // The same, measured part by part (draw_profile.h).
        using Part = DrawProfile::Part;
        profile_->mark(Part::State);
        bindTextures(call, *program);
        profile_->mark(Part::Textures);
        fillUniforms(call, blend, variant);
        profile_->mark(Part::Uniforms);
        profile_->count(DrawProfile::Counter::UniformsSent,
                        program->set(vertexUniforms_, fragmentUniforms_, viewCount_));
        profile_->mark(Part::Send);
        if (profile_->probe() == DrawProfile::Probe::OnePixel) {
            glScissor(0, 0, 1, 1);
            std::fill(std::begin(state_.scissor), std::end(state_.scissor), -1);
        }
        if (profile_->probe() != DrawProfile::Probe::NoDraws) drawElements(call, *mesh);
        profile_->mark(Part::Draw);
    }

    void endFrame() override {
        const CostTimer timer(cost_.submitMs);
        if (!screenFrame_) return;
        screenFrame_ = false;
        if (profile_) profile_->frame();
        if (target_.framebuffer && keptFrame_) present();
        if (probe_ != Probe::Off) drawProbeMarks();
        vglSwapBuffers(GL_FALSE);
    }

    void setBrightness(float brightness) override { brightness_ = std::clamp(brightness, 0.0f, 1.0f); }

    float frameAspect() const override { return frameAspect_; }

    // The screen (960x544) is narrower than the area Engstrom asks for
    // (16:9): the layout area is always the whole frame here.
    void setAreaAspect(float) override {}

    // The frame on the display (the last one swapped), rows top first.
    Image captureFrame() override {
        sceDisplayWaitVblankStart();
        SceDisplayFrameBuf fb{};
        fb.size = sizeof fb;
        if (sceDisplayGetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME) < 0 || !fb.base) return {};
        Image image;
        image.width = fb.width;
        image.height = fb.height;
        image.rgba.resize(size_t(fb.width) * fb.height * 4);
        for (uint32_t y = 0; y < fb.height; ++y)
            std::memcpy(&image.rgba[size_t(y) * fb.width * 4],
                        static_cast<const uint8_t*>(fb.base) + size_t(y) * fb.pitch * 4, size_t(fb.width) * 4);
        for (size_t i = 3; i < image.rgba.size(); i += 4) image.rgba[i] = 255;
        return image;
    }

    // A render texture's pixels: its rows lie top first (drawn upside down).
    Image readTexture(TextureId texture) override {
        const Texture* t = find(texture);
        if (!t || !t->framebuffer) return {};
        Image image;
        image.width = t->width;
        image.height = t->height;
        image.rgba.resize(size_t(t->width) * t->height * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, t->framebuffer);
        glReadPixels(0, 0, GLsizei(t->width), GLsizei(t->height), GL_RGBA, GL_UNSIGNED_BYTE, image.rgba.data());
        glBindFramebuffer(GL_FRAMEBUFFER, target_.framebuffer);
        return image;
    }

    Cost takeCost() override {
        const Cost cost = cost_;
        cost_ = {};
        return cost;
    }
    uint32_t drawsSoFar() const override { return cost_.draws; }

    Holding holding() const override {
        Holding h;
        for (const Texture& t : textures_.all()) {
            if (!t.gl) continue;
            ++h.textures;
            h.textureBytes += t.bytes;
        }
        for (const Mesh& m : meshes_.all()) {
            if (!m.name()) continue;
            ++h.meshes;
            h.meshBytes += m.bytes;
        }
        return h;
    }

private:
    // Where a frame goes: a framebuffer (0: the screen) and the frame's
    // rectangle in it (a cube face's cell), in rows from the top as the
    // frame is drawn.
    struct Target {
        GLuint framebuffer = 0;
        int x = 0, y = 0, width = kScreenWidth, height = kScreenHeight;
        int framebufferHeight = kScreenHeight;
        bool upsideDown = false;  // off-screen: drawn upside down (rows top first)
        bool cube = false;        // a render cube's face (the reflection)
    };

    // GL's state as the draws last set it (-1: unknown).
    struct State {
        Program* program = nullptr;
        int blend = -1;
        int alphaWrite = -1;
        int depthTest = -1;
        int depthWrite = -1;
        int depthGreater = -1;
        int cull = -1;  // 0 none, 1 back, 2 front
        int scissor[4] = {-1, -1, -1, -1};
    };

    void drawElements(const DrawCall& call, const Mesh& mesh) {
        // A stream mesh's indices from main memory (vitaGL copies them).
        const void* indices = mesh.stream ? static_cast<const void*>(mesh.streamIndices.data() + call.firstIndex)
                                          : reinterpret_cast<const void*>(uintptr_t(call.firstIndex) * 2);
        glDrawElements(call.lines ? GL_LINES : GL_TRIANGLES, GLsizei(call.indexCount), GL_UNSIGNED_SHORT, indices);
    }

    // A texture bound to unit 0 to fill it (the draws' bookkeeping told).
    void bindForUpload(GLuint gl) {
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, gl);
        bound_[0] = gl;
    }

    // vitaGL's memory pools, free and in all (main memory, the GPU's CDRAM,
    // physically contiguous memory), in the log: they hold every texture.
    static void logPools(const std::string& when) {
        const auto mib = [](size_t bytes) { return std::to_string(bytes / (1024 * 1024)); };
        core::logDiagnostic("gfx: pools " + when + ": main " + mib(vglMemFree(VGL_MEM_RAM)) + " of " +
                            mib(vglMemTotal(VGL_MEM_RAM)) + " MiB free, cdram " + mib(vglMemFree(VGL_MEM_VRAM)) +
                            " of " + mib(vglMemTotal(VGL_MEM_VRAM)) + ", phycont " + mib(vglMemFree(VGL_MEM_PHYCONT)) +
                            " of " + mib(vglMemTotal(VGL_MEM_PHYCONT)));
    }

    TextureId keep(const Texture& t) {
        if (++texturesMade_ % 100 == 0) logPools("after " + std::to_string(texturesMade_) + " textures");
        return textures_.add(t);
    }

    const Texture* find(TextureId id) { return textures_.find(id); }

    Texture renderTarget(uint32_t width, uint32_t height) {
        Texture t;
        t.width = width;
        t.height = height;
        t.bytes = uint64_t(width) * height * 4;
        glGenTextures(1, &t.gl);
        bindForUpload(t.gl);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, GLsizei(width), GLsizei(height), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glGenFramebuffers(1, &t.framebuffer);
        glBindFramebuffer(GL_FRAMEBUFFER, t.framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t.gl, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, target_.framebuffer);
        return t;
    }

    void release(Texture& t) {
        // A render target first waits for the GPU: vitaGL keeps a texture's
        // memory for the frames in flight only when a draw sampled it, and
        // one only drawn into and read back (the exposure's, read frames
        // late) is freed at once, under passes still writing it.
        if (t.framebuffer) {
            glFinish();
            glDeleteFramebuffers(1, &t.framebuffer);
        }
        if (t.turns[0]) {
            glDeleteTextures(3, t.turns);
        } else if (t.gl) {
            glDeleteTextures(1, &t.gl);
        }
        t = {};
    }

    void release(Mesh& m) {
        glDeleteBuffers(1, &m.vertices);
        glDeleteBuffers(1, &m.indices);
        m = {};
    }

    // A rectangle of the frame (pixels, rows from the top) in GL's terms.
    void glRect(int x, int y, int w, int h, int out[4]) const {
        const int row = target_.y + y;
        out[0] = target_.x + x;
        out[1] = target_.upsideDown ? row : target_.framebufferHeight - row - h;
        out[2] = w;
        out[3] = h;
    }

    // Where draws go: the frame, or a view inside it.
    void setView(int x, int y, int w, int h) {
        view_[0] = x, view_[1] = y, view_[2] = w, view_[3] = h;
        int r[4];
        glRect(x, y, w, h, r);
        glViewport(r[0], r[1], r[2], r[3]);
        setScissor(x, y, w, h);
        frameSize_[0] = float(w);
        frameSize_[1] = float(h);
    }

    void setScissor(int x, int y, int w, int h) {
        int r[4];
        glRect(x, y, w, h, r);
        if (std::equal(r, r + 4, state_.scissor)) return;
        glScissor(r[0], r[1], r[2], r[3]);
        std::copy(r, r + 4, state_.scissor);
    }

    void setBlend(BlendMode blend, bool overlay) {
        // Alpha blending writes RGB only (the game's blended programs mask
        // the alpha), except over the front end; additive adds alpha x alpha
        // (Direct3D 9 blends alpha with the colour's factors); AddOne adds
        // colour and alpha as they are.
        const int mode = blend == BlendMode::AlphaBlend ? 1
                         : blend == BlendMode::Additive ? 2
                         : blend == BlendMode::AddOne   ? 3
                                                        : 0;
        if (mode != state_.blend) {
            if (mode == 0) {
                glDisable(GL_BLEND);
            } else if (mode == 3) {
                glEnable(GL_BLEND);
                glBlendFunc(GL_ONE, GL_ONE);
            } else {
                glEnable(GL_BLEND);
                glBlendFuncSeparate(GL_SRC_ALPHA, mode == 2 ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA, GL_SRC_ALPHA, GL_ONE);
            }
            state_.blend = mode;
        }
        const int alphaWrite = mode == 1 && !overlay ? 0 : 1;
        if (alphaWrite != state_.alphaWrite) {
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, alphaWrite ? GL_TRUE : GL_FALSE);
            state_.alphaWrite = alphaWrite;
        }
    }

    void setDepth(bool test, bool write, bool greater = false) {
        if (int(greater) != state_.depthGreater) {
            glDepthFunc(greater ? GL_GREATER : GL_LEQUAL);
            state_.depthGreater = greater;
        }
        if (int(test) != state_.depthTest) {
            if (test)
                glEnable(GL_DEPTH_TEST);
            else
                glDisable(GL_DEPTH_TEST);
            state_.depthTest = test;
        }
        if (int(write) != state_.depthWrite) {
            glDepthMask(write ? GL_TRUE : GL_FALSE);
            state_.depthWrite = write;
        }
    }

    void setCull(int cull) {
        if (cull == state_.cull) return;
        if (cull == 0) {
            glDisable(GL_CULL_FACE);
        } else {
            // The reversed rule as the front face turned, never GL_FRONT:
            // vitaGL sets the GPU's cull mode only for GL_BACK (change_cull_mode;
            // with GL_FRONT on a render target it leaves the last draw's, and
            // the console then drops whole meshes, the roads among them).
            glEnable(GL_CULL_FACE);
            glFrontFace(cull == 1 ? GL_CW : GL_CCW);
            glCullFace(GL_BACK);
        }
        state_.cull = cull;
    }

    void bindMesh(MeshId id, const Mesh& m) {
        if (id == boundMesh_) return;
        if (profile_) profile_->count(DrawProfile::Counter::Meshes);
        // A buffer's attributes are offsets into it; a stream mesh's are
        // pointers into its vertices, set again at every draw (they move
        // when it is refilled).
        const uint8_t* base = m.stream ? reinterpret_cast<const uint8_t*>(m.streamVertices.data()) : nullptr;
        const auto at = [base](size_t offset) -> const void* {
            return base ? static_cast<const void*>(base + offset) : reinterpret_cast<const void*>(offset);
        };
        glBindBuffer(GL_ARRAY_BUFFER, m.vertices);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m.indices);
        glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), at(offsetof(Vertex, position)));
        glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), at(offsetof(Vertex, normal)));
        glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex), at(offsetof(Vertex, colour)));
        glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), at(offsetof(Vertex, uv)));
        glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), at(offsetof(Vertex, uv2)));
        boundMesh_ = m.stream ? 0 : id;
    }

    // A texture on a unit, with the sampler state the draw wants.
    void bindTexture(int unit, Texture* t, const Sampler& sampler) {
        if (bound_[unit] != t->gl) {
            glActiveTexture(GL_TEXTURE0 + unit);
            glBindTexture(GL_TEXTURE_2D, t->gl);
            bound_[unit] = t->gl;
            if (profile_) profile_->count(DrawProfile::Counter::TextureBinds);
        }
        if (t->standIn || sameSampler(t->sampler, sampler)) return;
        if (profile_) profile_->count(DrawProfile::Counter::Samplers);
        glActiveTexture(GL_TEXTURE0 + unit);
        const auto filter = [](Filter f) { return f == Filter::Nearest ? GL_NEAREST : GL_LINEAR; };
        GLint min = filter(sampler.minFilter);
        if (t->mipmapped) {
            min = sampler.minFilter == Filter::Nearest
                      ? (sampler.mipFilter == Filter::Nearest ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_LINEAR)
                      : (sampler.mipFilter == Filter::Nearest ? GL_LINEAR_MIPMAP_NEAREST : GL_LINEAR_MIPMAP_LINEAR);
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter(sampler.magFilter));
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                        sampler.addressU == AddressMode::Clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
                        sampler.addressV == AddressMode::Clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT);
        if (sampler.lodBias != t->sampler.lodBias) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_LOD_BIAS, sampler.lodBias);
        t->sampler = sampler;
    }

    Texture* texture(TextureId id, TextureId fallback) {
        Texture* t = textures_.find(id);
        return t ? t : textures_.find(fallback);
    }

    // The draw's textures on the units its program samples (the others keep
    // what they had: vitaGL looks only at a program's own).
    void bindTextures(const DrawCall& call, const Program& program) {
        static const Sampler wrap{Filter::Linear, Filter::Linear, Filter::Linear, AddressMode::Wrap, AddressMode::Wrap};
        static const Sampler clamp{Filter::Linear, Filter::Linear, Filter::Linear, AddressMode::Clamp,
                                   AddressMode::Clamp};
        if (program.samples(0)) bindTexture(0, texture(call.texture, whiteTexture_), call.sampler);
        if (program.samples(1)) bindTexture(1, texture(call.secondTexture, whiteTexture_), call.secondSampler);
        // The cube atlas's face side goes into the uniforms either way.
        Texture* environment = texture(call.environment ? call.environment : environmentMap_, blackCube_);
        if (!environment->cubeFace) environment = textures_.find(blackCube_);
        environmentFace_ = environment->cubeFace;
        if (program.samples(2)) bindTexture(2, environment, clamp);
        if (program.samples(3)) bindTexture(3, texture(call.detailTexture, whiteTexture_), wrap);
        if (program.samples(4)) bindTexture(4, texture(cloudTexture_, whiteTexture_), wrap);
        if (program.samples(5)) bindTexture(5, texture(water_.reflection, blackTexture_), clamp);
    }

    // The program for a draw: its shading kind and what it needs of it.
    ModelVariant variantOf(const DrawCall& call, BlendMode blend) const {
        ModelVariant v;
        v.kind = int(call.shading);
        v.atmosphere = hasAtmosphere_;
        // Roads, trees and night roads have their own formulas only with an
        // atmosphere; without, they shade as Textured (as model.hlsl).
        if (!hasAtmosphere_ && (call.shading == Shading::Tarmac || call.shading == Shading::Tree ||
                                call.shading == Shading::TarmacNight || call.shading == Shading::Sea))
            v.kind = int(Shading::Textured);
        const Shading kind = Shading(v.kind);
        const bool testsAlpha = kind == Shading::Textured || kind == Shading::Prelit || kind == Shading::Unlit ||
                                kind == Shading::Tree || kind == Shading::Crowd;
        v.alphaTest = blend == BlendMode::AlphaTest && testsAlpha;
        const bool unblended = blend == BlendMode::Opaque || blend == BlendMode::AlphaTest;
        v.building = kind == Shading::Textured && unblended && !call.overlay && call.alpha == WrittenAlpha::Building;
        v.ellipse = call.overlay && call.scissorEllipse && call.scissor[2] > 0.0f;
        if (kind == Shading::Textured && hasAtmosphere_ && !call.overlay) v.light = int(call.lighting);
        if (kind == Shading::Sea) v.light = call.sea.look;  // (LIGHT picks the sea's look)
        return v;
    }

    void fillUniforms(const DrawCall& call, BlendMode blend, const ModelVariant& variant) {
        VertexUniforms& vu = vertexUniforms_;
        const core::Mat4 mvp = call.overlay ? call.model : viewProjection_ * call.model;
        std::memcpy(vu.modelViewProjection, mvp.m, sizeof mvp.m);
        std::memcpy(vu.model, call.model.m, sizeof call.model.m);
        vu.vertexOptions[0] = call.depthBias * kDepthBiasScale;
        vu.vertexOptions[1] = 0.0f;
        vu.vertexOptions[3] = 0.0f;
        vu.uvTransform[0] = call.uvScale[0];
        vu.uvTransform[1] = call.uvScale[1];
        vu.uvTransform[2] = call.uvOffset[0];
        vu.uvTransform[3] = call.uvOffset[1];
        const float* m = call.model.m;
        if (call.shading == Shading::Tree) {
            vu.vertexOptions[1] = call.tree.sprite ? 2.0f : 1.0f;
            for (int i = 0; i < 4; ++i) std::memcpy(vu.sway[i], call.tree.sway[i], sizeof call.tree.sway[i]);
            std::memcpy(vu.swayWeights, call.tree.weights, sizeof vu.swayWeights);
            std::memcpy(vu.spriteX, spriteX_, sizeof spriteX_);
            vu.spriteX[3] = std::sqrt(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]);  // cModelScale.y (GUESS, as SDL's)
        }
        if (call.shading == Shading::Crowd) {
            vu.vertexOptions[1] = 3.0f;
            const DrawCall::Crowd& c = call.crowd;
            const float cells[4] = {float(c.cells[0]), float(c.cells[1]), float(c.part), c.animated ? 1.0f : 0.0f};
            const float anim[4] = {c.minFps, c.maxFps, c.time, 0.0f};
            std::memcpy(vu.sway[0], cells, sizeof cells);
            std::memcpy(vu.sway[1], anim, sizeof anim);
            std::memcpy(vu.spriteX, spriteX_, sizeof spriteX_);
            vu.spriteX[3] = std::sqrt(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]);
        }
        if (call.overlay && call.cornerColoured) {
            vu.vertexOptions[3] = 1.0f;
            std::memcpy(vu.cornerColours, call.cornerColours, sizeof vu.cornerColours);
        }
        vu.frame[0] = target_.upsideDown ? -1.0f : 1.0f;

        FragmentUniforms& fu = fragmentUniforms_;
        std::memcpy(fu.tint, call.tint, sizeof fu.tint);
        fu.secondUvScale[0] = call.secondUvScale[0];
        fu.secondUvScale[1] = call.secondUvScale[1];
        if (variant.ellipse) {
            const float w = frameSize_[0], h = frameSize_[1];
            fu.clipEllipse[0] = (call.scissor[0] + call.scissor[2] * 0.5f) * w;
            fu.clipEllipse[1] = (call.scissor[1] + call.scissor[3] * 0.5f) * h;
            fu.clipEllipse[2] = call.scissor[2] * 0.5f * w;
            fu.clipEllipse[3] = call.scissor[3] * 0.5f * h;
            fu.frameSize[0] = w;
            fu.frameSize[1] = h;
        }
        fu.fogColour[3] =
            hasAtmosphere_ && call.fog && !call.overlay && atmosphere_.fogDensity > 0.0f && probe_ != Probe::NoFog
                ? 1.0f
                : 0.0f;
        const DrawCall::Glass& g = call.glass;
        const bool paint = call.shading == Shading::Paint;
        fu.glassFresnel[0] = paint ? call.paint.frontFresnel : g.frontFresnel;
        fu.glassFresnel[1] = paint ? call.paint.sideFresnel : g.sideFresnel;
        fu.glassFade[0] = g.fadeStart;
        fu.glassFade[1] = g.fadeEnd > g.fadeStart ? 1.0f / (g.fadeEnd - g.fadeStart) : 0.0f;
        fu.glassFade[3] = g.baseOpacity;
        const DrawCall::Paint& p = call.paint;
        std::memcpy(fu.paintMetallic, p.metallic, sizeof p.metallic);
        fu.paintMetallic[3] = p.metallicShininess;
        std::memcpy(fu.paintPearl, p.pearlescent, sizeof p.pearlescent);
        fu.paintPearl[3] = p.pearlescentShininess;
        std::memcpy(fu.treeDiffuse, call.tree.diffuse, sizeof call.tree.diffuse);
        std::memcpy(fu.treeAmbient, call.tree.ambient, sizeof call.tree.ambient);
        fu.water[0] = call.water.frontOpacity;
        fu.water[1] = call.water.sideOpacity;
        fu.water[2] = call.water.tile[0];
        fu.water[3] = call.water.tile[1];
        fu.roadNight[0] = call.roadShine;
        fu.lightModel[1] = call.highlight;
        fu.lightModel[2] = call.fade[0];
        fu.lightModel[3] = call.fade[1] > call.fade[0] ? 1.0f / (call.fade[1] - call.fade[0]) : 0.0f;
        std::memcpy(fu.lightParams, call.lightParams, sizeof fu.lightParams);
        fu.lightDirection[3] = call.lightScale;
        if (call.shading == Shading::Sea) {
            fu.seaLayer[0] = call.sea.tile[0];
            fu.seaLayer[1] = call.sea.tile[1];
            fu.seaLayer[2] = call.sea.offset[0];
            fu.seaLayer[3] = call.sea.offset[1];
            std::memcpy(fu.seaSky, atmosphere_.zenith, sizeof atmosphere_.zenith);
            fu.seaSky[3] = call.sea.time;
            for (int c = 0; c < 3; ++c) fu.seaSun[c] = std::clamp(2.0f * atmosphere_.unsortedColour[0][c], 0.0f, 1.0f);
        }
        if (hasAtmosphere_) {
            const Atmosphere& a = atmosphere_;
            for (int i = 0; i < 2; ++i) {
                const float* colour = call.unsortedLights ? a.unsortedColour[i] : a.lights[i].colour;
                for (int c = 0; c < 3; ++c) fu.atmosphereLight[i][c] = colour[c] * call.lightScale;
            }
        }
        // Only unblended draws choose their written alpha: a blended draw's
        // alpha weighs its colour.
        const bool unblended = blend == BlendMode::Opaque || blend == BlendMode::AlphaTest || blend == BlendMode::Sky;
        fu.alphaRules[0] = unblended && !call.overlay && call.alpha == WrittenAlpha::Zero ? 0.0f : 1.0f;
        fu.alphaRules[1] = call.environment ? 1.0f : 0.0f;
        fu.alphaRules[2] = call.vertexAlpha ? 1.0f : 0.0f;
        fu.environmentInset[0] = environmentFace_ ? 0.5f / float(environmentFace_) : 0.0f;
    }

    // The camera, lens and lighting draws are seen with (a frame's or a
    // view's), and the uniforms that hold for all its draws.
    void applyView(const FrameParams& params, float aspect) {
        ++viewCount_;  // (the programs look at the per-view uniforms again)
        const float lensAspect =
            params.fovX > 0.0f ? std::tan(params.fovX * 0.5f) / std::tan(params.fovY * 0.5f) : aspect;
        const core::Mat4 projection =
            params.orthoHalfWidth > 0.0f
                ? core::Mat4::orthographic(params.orthoHalfWidth, params.orthoHalfHeight, params.zNear, params.zFar)
                : core::Mat4::perspective(params.fovY, lensAspect, params.zNear, params.zFar);
        viewProjection_ = projection * params.view;
        // The tree sprites' axes: the camera's level right axis and the axis
        // at right angles to it and the view (C_VSC_SPRITE_X, _Y).
        const core::Vec3 f{params.view.m[8], params.view.m[9], params.view.m[10]};
        const core::Vec3 x = core::normalize(core::Vec3{f.z, 0.0f, -f.x});
        const core::Vec3 y = core::normalize(core::cross(f, x));
        spriteX_[0] = x.x, spriteX_[1] = x.y, spriteX_[2] = x.z;
        spriteY_[0] = y.x, spriteY_[1] = params.mirrored ? -y.y : y.y, spriteY_[2] = y.z;
        // The view's own vertex uniforms (per view: Program skips them till the next).
        std::memcpy(vertexUniforms_.viewProjection, viewProjection_.m, sizeof viewProjection_.m);
        std::memcpy(vertexUniforms_.spriteY, spriteY_, sizeof spriteY_);
        if (params.debugView != DebugView::Shaded && !debugViewNoted_) {
            core::logWarning("gfx: the vitaGL backend draws no debug views");
            debugViewNoted_ = true;
        }
        hasAtmosphere_ = params.hasAtmosphere;
        environmentMap_ = params.environmentMap;
        cloudTexture_ = params.cloudTexture;
        water_ = params.water;
        mirrored_ = params.mirrored;
        atmosphere_ = params.atmosphere;

        FragmentUniforms& fu = fragmentUniforms_;
        const core::Vec3 light = core::normalize(params.lightDirection);
        fu.lightDirection[0] = light.x, fu.lightDirection[1] = light.y, fu.lightDirection[2] = light.z;
        fu.cameraPosition[0] = params.cameraPosition.x;
        fu.cameraPosition[1] = params.cameraPosition.y;
        fu.cameraPosition[2] = params.cameraPosition.z;
        const Atmosphere& a = params.atmosphere;
        std::memcpy(fu.ambient, a.ambient, sizeof a.ambient);
        for (int i = 0; i < 3; ++i) {
            std::memcpy(fu.atmosphereLight[i], a.lights[i].colour, sizeof a.lights[i].colour);
            fu.atmosphereDir[i][0] = a.lights[i].direction.x;
            fu.atmosphereDir[i][1] = a.lights[i].direction.y;
            fu.atmosphereDir[i][2] = a.lights[i].direction.z;
        }
        std::memcpy(fu.fogColour, a.fogColour, sizeof a.fogColour);
        // The camera's forward axis (the view's third row): the fog's depth.
        fu.fogParams[0] = params.view.m[8];
        fu.fogParams[1] = params.view.m[9];
        fu.fogParams[2] = params.view.m[10];
        fu.fogParams[3] = a.fogDensity;
        std::memcpy(fu.cloudU, params.cloudU, sizeof fu.cloudU);
        std::memcpy(fu.cloudV, params.cloudV, sizeof fu.cloudV);
        fu.cloudOn[0] = params.cloudTexture ? 1.0f : 0.0f;
        fu.waterFrame[0] = params.water.wetness;
        fu.waterFrame[1] = params.water.time;
        fu.waterFrame[2] = params.water.phase;
    }

    // The kept frame to the screen through the brightness ramp (present.cg).
    // The probe's number as white squares in the screen's top left corner.
    void drawProbeMarks() {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        target_ = {};
        glEnable(GL_SCISSOR_TEST);
        glClearColor(1, 1, 1, 1);
        for (int i = 0; i < int(probe_); ++i) {
            glScissor(8 + i * 20, kScreenHeight - 24, 14, 14);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        std::fill(std::begin(state_.scissor), std::end(state_.scissor), -1);
    }

    void present() {
        Program* program = programs_->present();
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        target_ = {};
        setView(0, 0, kScreenWidth, kScreenHeight);
        if (!program) return;
        program->use();
        state_.program = nullptr;
        setBlend(BlendMode::Opaque, true);
        setDepth(false, false);
        setCull(0);
        PresentUniforms u{};
        u.ramp[0] = 1.0f + (brightness_ - 0.5f) * 0.15f;
        program->set(u);
        static const Sampler nearest{Filter::Nearest, Filter::Nearest, Filter::Nearest, AddressMode::Clamp,
                                     AddressMode::Clamp};
        bindTexture(0, keptFrame_.get(), nearest);
        bindMesh(unitQuad_, *meshes_.find(unitQuad_));
        glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_SHORT, nullptr);
    }

    std::unique_ptr<vitagl::Programs> programs_;
    std::unique_ptr<DrawProfile> profile_;  // a measuring build only
    Slots<Texture> textures_;
    Slots<Mesh> meshes_;
    uint32_t texturesMade_ = 0;  // for the pools' log
    TextureId whiteTexture_ = 0, blackTexture_ = 0, blackCube_ = 0;
    MeshId unitQuad_ = 0;
    Probe probe_ = Probe::Off;            // (testing) setProbe's
    std::unique_ptr<Texture> keptFrame_;  // the screen's frame when the brightness ramps

    Target target_;
    bool screenFrame_ = false;  // the frame being drawn goes to the screen
    int view_[4] = {0, 0, kScreenWidth, kScreenHeight};
    float frameSize_[2] = {kScreenWidth, kScreenHeight};
    FrameParams frameParams_;
    float frameViewAspect_ = 1.0f;
    float frameAspect_ = float(kScreenWidth) / float(kScreenHeight);
    float brightness_ = 0.5f;

    core::Mat4 viewProjection_ = core::Mat4::identity();
    float spriteX_[4] = {1, 0, 0, 0}, spriteY_[4] = {0, 1, 0, 0};
    bool hasAtmosphere_ = false;
    Atmosphere atmosphere_;
    TextureId environmentMap_ = 0, cloudTexture_ = 0;
    FrameParams::Water water_;
    bool mirrored_ = false;
    bool debugViewNoted_ = false;
    uint32_t environmentFace_ = 0;  // the bound cube atlas's face side

    State state_;
    GLuint bound_[6] = {};  // the texture on each unit
    MeshId boundMesh_ = 0;
    uint32_t viewCount_ = 0;  // views begun (applyView)
    VertexUniforms vertexUniforms_{};
    FragmentUniforms fragmentUniforms_{};
    Cost cost_;
};

} // namespace

std::unique_ptr<Device> createDevice(platform::Window& window) {
    return std::make_unique<VitaGlDevice>(window);
}

} // namespace gfx
