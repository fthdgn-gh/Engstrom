// SDL3 GPU implementation of gfx::Device: Vulkan, Direct3D 12 or Metal,
// chosen by SDL at runtime.
//
// Frames are drawn into an off-screen RGBA8 colour target and then blitted
// to the window, so captureFrame() can read them back on every backend.

#include "gfx/block_decode.h"
#include "gfx/device.h"
#include "gfx/sdl_gpu/gpu_buffers.h"
#include "core/log.h"
#include "platform/platform.h"

#include <SDL3/SDL.h>
#ifdef __vita__
#include <vkvita/vkvita.h>
#endif
#include <algorithm>
#include <cmath>

#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <tuple>
#include <unordered_map>

namespace gfx {

namespace {

#include "shaders/compiled_shaders.inc"

namespace {
// One shader stage as compiled for each GPU backend (tools/compile_shaders.py).
struct ShaderCode {
    const unsigned char* spirv;
    size_t spirvSize;
    const unsigned char* dxil;
    size_t dxilSize;
    const unsigned char* msl;  // Metal source text
    size_t mslSize;
};
#define ENGSTROM_SHADER(name)                                                                                         \
    ShaderCode {                                                                                                      \
        k##name##Spirv, sizeof k##name##Spirv, k##name##Dxil, sizeof k##name##Dxil, k##name##Msl, sizeof k##name##Msl \
    }
// What vkvita (the PS Vita: Vulkan over GXM) cannot do: sample a depth
// buffer (its log says so, and the GPU crashes). There the flares take the
// game's own path for GPUs without occlusion queries (draw()).
#ifdef __vita__
constexpr bool kDepthSampling = false;
#else
constexpr bool kDepthSampling = true;
#endif

// Compressed textures of any size: the Vita's GXM stores them swizzled, which
// only works at power-of-two sizes (others come out scrambled), so there
// the rest are decoded to RGBA8 first (gfx/block_decode.h).
#ifdef __vita__
constexpr bool kCompressedAnySize = false;
#else
constexpr bool kCompressedAnySize = true;
#endif

// Every shader compiled when the device is made: the Vita compiles them on
// the console, and its compiler fails or crashes when memory is short (a
// track loading), not at the start. It keeps them (vkvita's cache), so only
// the first start takes the time.
#ifdef __vita__
constexpr bool kCompileShadersFirst = true;
#else
constexpr bool kCompileShadersFirst = false;
#endif

// Adds the time it lives to a Device::Cost field (while the log's
// diagnostics are on: the frame line's).
class CostTimer {
public:
    explicit CostTimer(double& total) : total_(core::diagnosticsOn() ? &total : nullptr) {
        if (total_) start_ = SDL_GetPerformanceCounter();
    }
    ~CostTimer() {
        if (total_)
            *total_ += double(SDL_GetPerformanceCounter() - start_) * 1000.0 / double(SDL_GetPerformanceFrequency());
    }
    CostTimer(const CostTimer&) = delete;
    CostTimer& operator=(const CostTimer&) = delete;

private:
    double* total_;
    Uint64 start_ = 0;
};

constexpr bool powerOfTwo(uint32_t n) {
    return n != 0 && (n & (n - 1)) == 0;
}

// model.hlsl's fragment shader, one variant per gfx::Shading kind
// (ENGSTROM_SHADING, tools/compile_shaders.py): each carries only its own
// kind's code, which small GPUs' shader compilers need (the PS Vita's fails
// on all of them in one).
constexpr int kShadingKinds = int(Shading::Sea) + 1;
const ShaderCode kModelFragments[kShadingKinds] = {
    ENGSTROM_SHADER(ModelFragment0),  ENGSTROM_SHADER(ModelFragment1),  ENGSTROM_SHADER(ModelFragment2),
    ENGSTROM_SHADER(ModelFragment3),  ENGSTROM_SHADER(ModelFragment4),  ENGSTROM_SHADER(ModelFragment5),
    ENGSTROM_SHADER(ModelFragment6),  ENGSTROM_SHADER(ModelFragment7),  ENGSTROM_SHADER(ModelFragment8),
    ENGSTROM_SHADER(ModelFragment9),  ENGSTROM_SHADER(ModelFragment10), ENGSTROM_SHADER(ModelFragment11),
    ENGSTROM_SHADER(ModelFragment12), ENGSTROM_SHADER(ModelFragment13),
};
} // namespace

struct UploadedMesh {
    SDL_GPUBuffer* vertices = nullptr;
    SDL_GPUBuffer* indices = nullptr;
    size_t bytes = 0;  // the geometry given (Device::holding)
};

struct VertexUniforms {
    float modelViewProjection[16];
    float model[16];
    float options[4];      // x: depth bias, y: 1 = tree sway, 2 = tree sprite, z: 1 = occlusion test
    float uvTransform[4];  // xy: scale, zw: offset
    float sway[4][4];      // Shading::Tree: the sway vectors (xyz)
    float swayWeights[4];  // ... and their weights
    float viewProjection[16];
    float spriteX[4];  // tree sprites: the camera's sprite axes (world), w: the model's vertical scale
    float spriteY[4];
    float frameSize[4];         // the flares' occlusion test: the frame in pixels
    float cornerColours[4][4];  // DrawCall::cornerColours (options w = 1)
};

// Depth-buffer offset per unit of DrawCall::depthBias. Chosen so a bias of
// 0.4 (decals) separates surfaces about 1 cm apart at 5 m with the viewer's
// near plane; to be revisited once the game's own value is known.
constexpr float kDepthBiasScale = 1e-4f;

struct FragmentUniforms {
    float tint[4];
    float lightDirection[4];
    float options[4];
    float cameraPosition[4];
    float glassFresnel[4];
    float glassFade[4];
    float paintMetallic[4];
    float paintPearl[4];
    float ambient[4];
    float atmosphereLight[3][4];
    float atmosphereDir[3][4];
    float fogColour[4];
    float fogParams[4];
    float secondUvScale[4];
    float clipEllipse[4];  // centre x, y and radii (pixels); radius 0: off
    float treeDiffuse[4];  // Shading::Tree: the lights' factor
    float treeAmbient[4];  // ... and the ambient's
    float cloudU[4];       // FrameParams::cloudU, cloudV: the cloud shadows' projection
    float cloudV[4];
    float cloudOn[4];       // x: 1 with a cloud texture
    float water[4];         // Shading::Water: front and side opacity, the noise's tiling
    float waterFrame[4];    // the frame's road wetness, the ripple's time and phase
    float writtenAlpha[4];  // x: gfx::WrittenAlpha, y: 1 with the draw's own environment
    float roadNight[4];     // x: Shading::TarmacNight's shine
    float lightModel[4];    // x: gfx::Lighting, y: DrawCall::highlight, z: fade start, w: 1 / (end - start) (0: off)
    float lightParams[4];   // DrawCall::lightParams
    float seaLayer[4];      // Shading::Sea: layer 2's tile (xy) and offset from layer 1's uv (zw)
    float seaSky[4];        // rgb: the zenith colour / 511, w: sea2b's clock
    float seaSun[4];        // rgb: SeaNoShadow's highlight colour, saturate(2 x light 1's colour)
};

[[noreturn]] void fail(const std::string& what) {
    throw std::runtime_error(what + ": " + SDL_GetError());
}

class SdlGpuDevice final : public Device {
public:
    explicit SdlGpuDevice(platform::Window& window) : window_(static_cast<SDL_Window*>(window.nativeHandle())) {
        device_ = createDevice(depthClamp_);
        if (!device_) fail("SDL_CreateGPUDevice");
        if (!depthClamp_) core::logInfo("gfx: the GPU has no depth clamping; the pipelines clip depth instead");
        // Block-compressed (DXT) textures sampled as they are, where the GPU
        // can: not every iPhone's (Metal's supportsBCTextureCompression), nor
        // the iOS simulator's. Elsewhere they are decoded to RGBA8 as they load.
        for (const SDL_GPUTextureFormat bc : {SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM, SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM,
                                              SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM}) {
            for (const SDL_GPUTextureType type : {SDL_GPU_TEXTURETYPE_2D, SDL_GPU_TEXTURETYPE_CUBE}) {
                if (!SDL_GPUTextureSupportsFormat(device_, bc, type, SDL_GPU_TEXTUREUSAGE_SAMPLER))
                    blockTextures_ = false;
            }
        }
        if (!blockTextures_)
            core::logInfo("gfx: the GPU samples no DXT (BC) textures; they are decoded to RGBA8 as they load");
        if (!SDL_ClaimWindowForGPUDevice(device_, window_)) fail("SDL_ClaimWindowForGPUDevice");
#ifdef __vita__
        // vkvita: compiled shaders kept on the memory card, and no wait for
        // the whole GPU before each copy (it runs copies on the CPU). Every
        // upload here goes to a buffer or texture SDL has cycled away from
        // what the GPU still reads, so the wait only stalled (docs/port/vita.md).
        VkvConfig vkv;
        vkvGetConfig(&vkv);
        vkvSetCompatFlags(vkv.compatFlags | VKV_COMPAT_SHADER_CACHE | VKV_COMPAT_FAST_TRANSFERS);
#endif
        buffers_ = std::make_unique<GpuBuffers>(device_);
        SDL_Log("gfx: SDL GPU backend '%s'", SDL_GetGPUDeviceDriver(device_));

        colourFormat_ = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        // Sampled too: the flares' occlusion test reads the frame's depth.
        depthFormat_ =
            SDL_GPUTextureSupportsFormat(device_, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTURETYPE_2D,
                                         SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER)
                ? SDL_GPU_TEXTUREFORMAT_D32_FLOAT
                : SDL_GPU_TEXTUREFORMAT_D16_UNORM;
        const uint8_t white[4] = {255, 255, 255, 255};
        whiteTexture_ = createTexture(TextureFormat::RGBA8, {{1, 1, white, 4}});
        const uint8_t black[4] = {0, 0, 0, 0};
        const std::vector<TextureLevel> blackFace = {{1, 1, black, 4}};
        blackCube_ = createCubeTexture(TextureFormat::RGBA8, std::vector<std::vector<TextureLevel>>(6, blackFace));
        blackTexture_ = createTexture(TextureFormat::RGBA8, blackFace);
        wrapSampler_ = samplerFor({Filter::Linear, Filter::Linear, Filter::Linear, AddressMode::Wrap, AddressMode::Wrap});
        clampSampler_ =
            samplerFor({Filter::Linear, Filter::Linear, Filter::Linear, AddressMode::Clamp, AddressMode::Clamp});
        pointSampler_ =
            samplerFor({Filter::Nearest, Filter::Nearest, Filter::Nearest, AddressMode::Clamp, AddressMode::Clamp});
        if (kCompileShadersFirst) compileShaders();
    }

    ~SdlGpuDevice() override {
        SDL_WaitForGPUIdle(device_);
        for (auto& [id, tex] : textures_) SDL_ReleaseGPUTexture(device_, tex);
        for (auto& [id, mesh] : meshes_) releaseMesh(mesh);
        buffers_->releaseAll();
        for (auto& [key, sampler] : samplers_) SDL_ReleaseGPUSampler(device_, sampler);
        for (auto& [key, pipeline] : pipelines_) {
            if (pipeline) SDL_ReleaseGPUGraphicsPipeline(device_, pipeline);
        }
        for (SDL_GPUShader* shader : vertexShaders_) {
            if (shader) SDL_ReleaseGPUShader(device_, shader);
        }
        for (SDL_GPUShader* shader : fragmentShaders_) {
            if (shader) SDL_ReleaseGPUShader(device_, shader);
        }
        if (presentPipeline_) SDL_ReleaseGPUGraphicsPipeline(device_, presentPipeline_);
        if (depthTexture_) SDL_ReleaseGPUTexture(device_, depthTexture_);
        for (auto& [size, depth] : offscreenDepths_) SDL_ReleaseGPUTexture(device_, depth);
        if (colourTexture_) SDL_ReleaseGPUTexture(device_, colourTexture_);
        if (msaaColour_) SDL_ReleaseGPUTexture(device_, msaaColour_);
        if (msaaDepth_) SDL_ReleaseGPUTexture(device_, msaaDepth_);
        for (const GlowLevel& level : glowLevels_) SDL_ReleaseGPUTexture(device_, level.texture);
        SDL_ReleaseWindowFromGPUDevice(device_, window_);
        SDL_DestroyGPUDevice(device_);
    }

    TextureId createTexture(TextureFormat format, const std::vector<TextureLevel>& levels) override {
        if (!blockTextures_ && format != TextureFormat::RGBA8) return upload(TextureFormat::RGBA8, {decoded(format, levels)});
        if (!kCompressedAnySize && format != TextureFormat::RGBA8 && !levels.empty() &&
            !(powerOfTwo(levels[0].width) && powerOfTwo(levels[0].height))) {
            // Decoded here (its first level only: the GPU keeps no more of a
            // size that is not a power of two).
            const TextureLevel& level = levels[0];
            std::vector<uint8_t> rgba = decodeBlocks(format, level.width, level.height,
                                                     static_cast<const uint8_t*>(level.data), level.size);
            core::logDiagnostic("gfx: a " + std::to_string(level.width) + "x" + std::to_string(level.height) +
                                " compressed texture decoded (not a power of two)");
            if (rgba.empty()) return 0;
            return upload(TextureFormat::RGBA8, {{{level.width, level.height, rgba.data(), rgba.size()}}});
        }
        return upload(format, {levels});
    }

    TextureId createCubeTexture(TextureFormat format, const std::vector<std::vector<TextureLevel>>& faces) override {
        if (faces.size() != 6) return 0;
        if (!blockTextures_ && format != TextureFormat::RGBA8) {
            std::vector<std::vector<TextureLevel>> rgba;
            for (const std::vector<TextureLevel>& face : faces) rgba.push_back(decoded(format, face));
            return upload(TextureFormat::RGBA8, rgba);
        }
        return upload(format, faces);
    }

    // `levels` of a block-compressed `format` as RGBA8 (blockTextures_
    // false): the pixels kept in decodedPixels_ until the upload has copied
    // them. A level too short for its size ends the levels there.
    std::vector<TextureLevel> decoded(TextureFormat format, const std::vector<TextureLevel>& levels) {
        std::vector<TextureLevel> out;
        for (const TextureLevel& level : levels) {
            std::vector<uint8_t> rgba =
                decodeBlocks(format, level.width, level.height, static_cast<const uint8_t*>(level.data), level.size);
            if (rgba.empty()) break;
            decodedPixels_.push_back(std::move(rgba));
            out.push_back({level.width, level.height, decodedPixels_.back().data(), decodedPixels_.back().size()});
        }
        return out;
    }

    // One layer: a 2D texture; six: a cube map.
    TextureId upload(TextureFormat format, const std::vector<std::vector<TextureLevel>>& layers) {
        const std::vector<TextureLevel>& levels = layers[0];
        if (levels.empty()) {
            decodedPixels_.clear();
            return 0;
        }
        SDL_GPUTextureCreateInfo info{};
        info.type = layers.size() == 6 ? SDL_GPU_TEXTURETYPE_CUBE : SDL_GPU_TEXTURETYPE_2D;
        info.format = format == TextureFormat::BC1   ? SDL_GPU_TEXTUREFORMAT_BC1_RGBA_UNORM
                      : format == TextureFormat::BC3 ? SDL_GPU_TEXTUREFORMAT_BC3_RGBA_UNORM
                      : format == TextureFormat::BC2 ? SDL_GPU_TEXTUREFORMAT_BC2_RGBA_UNORM
                                                     : SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
        info.width = levels[0].width;
        info.height = levels[0].height;
        info.layer_count_or_depth = Uint32(layers.size());
        info.num_levels = Uint32(levels.size());
        SDL_GPUTexture* texture = SDL_CreateGPUTexture(device_, &info);
        if (!texture) fail("SDL_CreateGPUTexture");

        size_t total = 0;
        for (const auto& layer : layers) {
            for (const TextureLevel& l : layer) total += l.size;
        }
        SDL_GPUTransferBuffer* staging = createStaging(total);
        auto* mapped = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(device_, staging, false));
        size_t offset = 0;
        for (const auto& layer : layers) {
            for (const TextureLevel& l : layer) {
                SDL_memcpy(mapped + offset, l.data, l.size);
                offset += l.size;
            }
        }
        SDL_UnmapGPUTransferBuffer(device_, staging);

        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        offset = 0;
        for (Uint32 layer = 0; layer < layers.size(); ++layer) {
            for (Uint32 level = 0; level < layers[layer].size() && level < levels.size(); ++level) {
                SDL_GPUTextureTransferInfo src{};
                src.transfer_buffer = staging;
                src.offset = Uint32(offset);
                SDL_GPUTextureRegion dst{};
                dst.texture = texture;
                dst.mip_level = level;
                dst.layer = layer;
                dst.w = layers[layer][level].width;
                dst.h = layers[layer][level].height;
                dst.d = 1;
                SDL_UploadToGPUTexture(copy, &src, &dst, false);
                offset += layers[layer][level].size;
            }
        }
        SDL_EndGPUCopyPass(copy);
        SDL_SubmitGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTransferBuffer(device_, staging);
        decodedPixels_.clear();     // (copied into the staging buffer)
        buffers_->inFlight(total);  // a load's textures: a bounded amount in flight

        const TextureId id = nextId_++;
        textures_[id] = texture;
        textureBytes_[id] = total;
        return id;
    }

    void updateTexture(TextureId texture, const TextureLevel& level) override {
        auto it = textures_.find(texture);
        if (it == textures_.end() || !level.data || level.size == 0) return;
        SDL_GPUTransferBuffer* staging = createStaging(level.size);
        void* mapped = SDL_MapGPUTransferBuffer(device_, staging, false);
        SDL_memcpy(mapped, level.data, level.size);
        SDL_UnmapGPUTransferBuffer(device_, staging);
        // Its own command buffer, submitted now: it runs before the frame
        // that samples the texture (same queue, submission order).
        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureTransferInfo src{};
        src.transfer_buffer = staging;
        SDL_GPUTextureRegion dst{};
        dst.texture = it->second;
        dst.w = level.width;
        dst.h = level.height;
        dst.d = 1;
        SDL_UploadToGPUTexture(copy, &src, &dst, true);  // cycled: the GPU may still read the last contents
        SDL_EndGPUCopyPass(copy);
        SDL_SubmitGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTransferBuffer(device_, staging);
    }

    void destroyTexture(TextureId texture) override {
        auto it = textures_.find(texture);
        if (it == textures_.end()) return;
        SDL_ReleaseGPUTexture(device_, it->second);
        textures_.erase(it);
        textureBytes_.erase(texture);
        renderCubeSizes_.erase(texture);
        renderTextureSizes_.erase(texture);
    }

    MeshId createMesh(const std::vector<Vertex>& vertices, const std::vector<uint16_t>& indices) override {
        UploadedMesh mesh;
        mesh.vertices = buffers_->create(SDL_GPU_BUFFERUSAGE_VERTEX, vertices.data(), vertices.size() * sizeof(Vertex));
        mesh.indices = buffers_->create(SDL_GPU_BUFFERUSAGE_INDEX, indices.data(), indices.size() * sizeof(uint16_t));
        mesh.bytes = vertices.size() * sizeof(Vertex) + indices.size() * sizeof(uint16_t);
        const MeshId id = nextId_++;
        meshes_[id] = mesh;
        return id;
    }

    MeshId createStreamMesh() override {
        const MeshId id = nextId_++;
        meshes_[id] = {};
        return id;
    }

    void updateStreamMesh(MeshId id, const std::vector<Vertex>& vertices,
                          const std::vector<uint16_t>& indices) override {
        // New pooled buffers each time (the old go back to the pool once
        // the frames that drew them are done).
        auto it = meshes_.find(id);
        if (it == meshes_.end()) return;
        releaseMesh(it->second);
        it->second = {};
        if (vertices.empty() || indices.empty()) return;
        it->second.vertices =
            buffers_->create(SDL_GPU_BUFFERUSAGE_VERTEX, vertices.data(), vertices.size() * sizeof(Vertex));
        it->second.indices =
            buffers_->create(SDL_GPU_BUFFERUSAGE_INDEX, indices.data(), indices.size() * sizeof(uint16_t));
        it->second.bytes = vertices.size() * sizeof(Vertex) + indices.size() * sizeof(uint16_t);
    }

    void destroyMesh(MeshId mesh) override {
        auto it = meshes_.find(mesh);
        if (it == meshes_.end()) return;
        releaseMesh(it->second);
        meshes_.erase(it);
    }

    TextureId createRenderCube(uint32_t size) override {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_CUBE;
        info.format = colourFormat_;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.width = size;
        info.height = size;
        info.layer_count_or_depth = 6;
        info.num_levels = 1;
        SDL_GPUTexture* texture = SDL_CreateGPUTexture(device_, &info);
        if (!texture) fail("SDL_CreateGPUTexture (render cube)");
        const TextureId id = nextId_++;
        textures_[id] = texture;
        textureBytes_[id] = uint64_t(size) * size * 4 * 6;
        renderCubeSizes_[id] = size;
        return id;
    }

    TextureId createRenderTexture(uint32_t width, uint32_t height) override {
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = colourFormat_;
        info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        SDL_GPUTexture* texture = SDL_CreateGPUTexture(device_, &info);
        if (!texture) fail("SDL_CreateGPUTexture (render texture)");
        const TextureId id = nextId_++;
        textures_[id] = texture;
        textureBytes_[id] = uint64_t(width) * height * 4;
        renderTextureSizes_[id] = {width, height};
        return id;
    }

    bool beginFrame(const FrameParams& params) override {
        buffers_->beginFrame();
        cmd_ = SDL_AcquireGPUCommandBuffer(device_);
        if (!cmd_) fail("SDL_AcquireGPUCommandBuffer");
        SDL_GPUTexture* colourTarget = colourTexture_;
        SDL_GPUTexture* depthTarget = depthTexture_;
        SDL_GPUTexture* resolve = nullptr;
        SDL_GPUSampleCount samples = SDL_GPU_SAMPLECOUNT_1;
        Uint32 layer = 0;
        float aspect = 1.0f;
        auto cube = renderCubeSizes_.find(params.target.cube);
        auto texture = renderTextureSizes_.find(params.target.texture);
        if (cube != renderCubeSizes_.end()) {
            // A face of a render cube: no swapchain, a depth buffer of its size.
            frameSize_[0] = frameSize_[1] = cube->second;
            colourTarget = textures_.at(params.target.cube);
            depthTarget = offscreenDepth(cube->second, cube->second);
            layer = Uint32(params.target.face);
        } else if (texture != renderTextureSizes_.end()) {
            // A render texture: likewise, with its own aspect.
            const auto [width, height] = texture->second;
            frameSize_[0] = width;
            frameSize_[1] = height;
            colourTarget = textures_.at(params.target.texture);
            // The window's frame drawn here first: the window's depth, if it fits.
            const bool windowSized = params.target.main && targetWidth_ == width && targetHeight_ == height;
            depthTarget = windowSized ? depthTexture_ : offscreenDepth(width, height);
            aspect = height ? float(width) / float(height) : 1.0f;
            // With anti-aliasing on, the window's frame drawn here (a race
            // through its post effects) is multisampled too, resolved into
            // this texture. (The game's went single-sampled: the option is
            // the port's, off as the game was by default.)
            if (windowSized && msaaColour_) {
                colourTarget = msaaColour_;
                depthTarget = msaaDepth_;
                resolve = textures_.at(params.target.texture);
                samples = msaaCount_;
            }
        } else {
            Uint32 width = 0, height = 0;
            if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd_, window_, &swapchain_, &width, &height)) {
                fail("SDL_WaitAndAcquireGPUSwapchainTexture");
            }
            if (!swapchain_) {  // minimised
                SDL_SubmitGPUCommandBuffer(cmd_);
                cmd_ = nullptr;
                return false;
            }
            ensureTargets(width, height);
            frameSize_[0] = width;
            frameSize_[1] = height;
            colourTarget = colourTexture_;
            depthTarget = depthTexture_;
            if (msaaColour_) {
                // Multisampled, resolved into the colour target at each
                // pass's end (and its depth not sampled: no flare test).
                colourTarget = msaaColour_;
                depthTarget = msaaDepth_;
                resolve = colourTexture_;
                samples = msaaCount_;
            }
            aspect = height ? float(width) / float(height) : 1.0f;
        }

        // The layout area: the window's frame (here, or first in a render
        // texture of its size) narrowed to areaAspect_; otherwise all of it.
        const bool windowFrame = cube == renderCubeSizes_.end() &&
                                 (texture == renderTextureSizes_.end() ||
                                  (params.target.main && targetWidth_ == frameSize_[0] &&
                                   targetHeight_ == frameSize_[1]));
        area_[0] = area_[1] = 0.0f;
        area_[2] = float(frameSize_[0]);
        area_[3] = float(frameSize_[1]);
        if (windowFrame && areaAspect_ > 0.0f && area_[2] > areaAspect_ * area_[3]) {
            area_[2] = std::round(areaAspect_ * area_[3]);
            area_[0] = std::floor((float(frameSize_[0]) - area_[2]) * 0.5f);
        }
        if (!params.target.cube && !params.target.texture) frameAspect_ = area_[2] / area_[3];
        applyView(params, aspect);
        frameParams_ = params;
        frameViewAspect_ = aspect;
        viewport_[0] = viewport_[1] = 0.0f;
        viewport_[2] = float(frameSize_[0]);
        viewport_[3] = float(frameSize_[1]);
        inView_ = false;

        passColour_ = colourTarget;
        passResolve_ = resolve;
        passSamples_ = samples;
        passLayer_ = layer;
        passDepth_ = depthTarget;
        mainFrame_ = depthTarget == depthTexture_;
        SDL_memcpy(clearColour_, params.clearColour, sizeof clearColour_);
        beginPass(true, true, true);
        return true;
    }

    // The camera, lens and lighting draws are seen with (a frame's or a
    // view's).
    void applyView(const FrameParams& params, float aspect) {
        // An explicit horizontal angle: the aspect that gives it with fovY.
        const float lensAspect =
            params.fovX > 0.0f ? std::tan(params.fovX * 0.5f) / std::tan(params.fovY * 0.5f) : aspect;
        const core::Mat4 projection =
            params.orthoHalfWidth > 0.0f
                ? core::Mat4::orthographic(params.orthoHalfWidth, params.orthoHalfHeight, params.zNear, params.zFar)
                : core::Mat4::perspective(params.fovY, lensAspect, params.zNear, params.zFar);
        viewProjection_ = projection * params.view;
        // Tree sprites' axes, as the game sets them per view: the camera's level right axis and
        // the axis at right angles to it and the view (C_VSC_SPRITE_X, _Y).
        {
            const core::Vec3 f{params.view.m[8], params.view.m[9], params.view.m[10]};
            const core::Vec3 x = core::normalize(core::Vec3{f.z, 0.0f, -f.x});
            const core::Vec3 y = core::normalize(core::cross(f, x));
            spriteX_[0] = x.x, spriteX_[1] = x.y, spriteX_[2] = x.z;
            spriteY_[0] = y.x, spriteY_[1] = params.mirrored ? -y.y : y.y, spriteY_[2] = y.z;
        }
        const core::Vec3 light = core::normalize(params.lightDirection);
        lightDirection_[0] = light.x;
        lightDirection_[1] = light.y;
        lightDirection_[2] = light.z;
        debugView_ = float(params.debugView);
        cameraPosition_[0] = params.cameraPosition.x;
        cameraPosition_[1] = params.cameraPosition.y;
        cameraPosition_[2] = params.cameraPosition.z;
        hasAtmosphere_ = params.hasAtmosphere;
        environmentMap_ = params.environmentMap;
        cloudTexture_ = params.cloudTexture;
        water_ = params.water;
        mirrored_ = params.mirrored;
        SDL_memcpy(cloudU_, params.cloudU, sizeof cloudU_);
        SDL_memcpy(cloudV_, params.cloudV, sizeof cloudV_);
        atmosphere_ = params.atmosphere;
        // The camera's forward axis (the view matrix's third row): the fog's depth.
        viewForward_[0] = params.view.m[8];
        viewForward_[1] = params.view.m[9];
        viewForward_[2] = params.view.m[10];
    }

    void setAreaAspect(float aspect) override { areaAspect_ = std::max(0.0f, aspect); }

    void beginView(const FrameParams& params, const float rect[4]) override {
        if (!pass_) return;
        const float whole[4] = {0.0f, 0.0f, float(frameSize_[0]), float(frameSize_[1])};
        const float* in = params.wholeFrame ? whole : area_;
        viewport_[0] = in[0] + rect[0] * in[2];
        viewport_[1] = in[1] + rect[1] * in[3];
        viewport_[2] = std::max(1.0f, rect[2] * in[2]);
        viewport_[3] = std::max(1.0f, rect[3] * in[3]);
        inView_ = true;
        applyView(params, viewport_[2] / viewport_[3]);
        viewMainFrame_ = mainFrame_;
        mainFrame_ = false;  // the flares' occlusion test reads the frame's depth: not in a view
        beginPass(false, true, true);
    }

    void endView() override {
        if (!pass_) return;
        viewport_[0] = viewport_[1] = 0.0f;
        viewport_[2] = float(frameSize_[0]);
        viewport_[3] = float(frameSize_[1]);
        inView_ = false;
        applyView(frameParams_, frameViewAspect_);
        mainFrame_ = viewMainFrame_;
        beginPass(false, false, true);
    }

    // Starts the frame's render pass (clearing at the frame's start), or
    // starts it again to switch the depth buffer between attached and
    // sampled (the flares' occlusion test).
    void beginPass(bool clear, bool withDepth) { beginPass(clear, clear, withDepth); }
    void beginPass(bool clear, bool clearDepth, bool withDepth) {
        if (pass_) SDL_EndGPURenderPass(pass_);
        SDL_GPUColorTargetInfo colour{};
        colour.texture = passColour_;
        colour.layer_or_depth_plane = passLayer_;
        colour.clear_color = {clearColour_[0], clearColour_[1], clearColour_[2], clearColour_[3]};
        colour.load_op = clear ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        colour.store_op = SDL_GPU_STOREOP_STORE;
        if (passResolve_) {
            colour.store_op = SDL_GPU_STOREOP_RESOLVE_AND_STORE;
            colour.resolve_texture = passResolve_;
        }
        SDL_GPUDepthStencilTargetInfo depth{};
        depth.texture = passDepth_;
        depth.clear_depth = 1.0f;
        depth.load_op = clearDepth ? SDL_GPU_LOADOP_CLEAR : SDL_GPU_LOADOP_LOAD;
        depth.store_op = SDL_GPU_STOREOP_STORE;
        depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
        depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
        pass_ = SDL_BeginGPURenderPass(cmd_, &colour, 1, withDepth ? &depth : nullptr);
        bound_ = {};
        depthAttached_ = withDepth;
        setViewport(viewport_);
    }

    void setViewport(const float rect[4]) {
        if (bound_.viewportSet && std::memcmp(bound_.viewport, rect, sizeof bound_.viewport) == 0) return;
        const SDL_GPUViewport viewport{rect[0], rect[1], rect[2], rect[3], 0.0f, 1.0f};
        SDL_SetGPUViewport(pass_, &viewport);
        SDL_memcpy(bound_.viewport, rect, sizeof bound_.viewport);
        bound_.viewportSet = true;
    }

    Cost takeCost() override {
        const Cost cost = cost_;
        cost_ = {};
        return cost;
    }
    uint32_t drawsSoFar() const override { return cost_.draws; }

    Holding holding() const override {
        Holding h;
        h.textures = uint32_t(textures_.size());
        for (const auto& [id, bytes] : textureBytes_) h.textureBytes += bytes;
        h.meshes = uint32_t(meshes_.size());
        for (const auto& [id, mesh] : meshes_) h.meshBytes += mesh.bytes;
        return h;
    }

    void draw(const DrawCall& call) override {
        const CostTimer timer(cost_.drawMs);
        ++cost_.draws;
        auto mesh = meshes_.find(call.mesh);
        if (!pass_ || mesh == meshes_.end() || !mesh->second.vertices || call.indexCount == 0) return;

        // The occlusion test reads the main frame's depth, so it draws in a
        // pass without it; anything else wants it back.
        const bool occlusion =
            call.occlusion && kDepthSampling && mainFrame_ && call.blend == BlendMode::Additive && !call.overlay;
        // Without depth sampling (kDepthSampling) the game's own path for
        // GPUs without occlusion queries: the flares at full strength,
        // depth-tested (docs/formats/effects.md, "Light flares").
        const bool queryless = call.occlusion && (!kDepthSampling || passResolve_);
        const bool overDepth = !call.depthTest && call.blend == BlendMode::Additive && !call.overlay && !queryless;
        // Overlays blend, add (the front end's Additive), or (a full-screen
        // image shown as it is) neither; flares add.
        const BlendMode blend =
            call.overlay ? (call.blend == BlendMode::Opaque || call.blend == BlendMode::Additive ? call.blend
                                                                                                : BlendMode::AlphaBlend)
            : occlusion || overDepth ? BlendMode::Additive
                                     : call.blend;
        const int variant = call.overlay                 ? (call.doubleSided ? kOverlay : kOverlayCulled)
                            : occlusion                  ? kSampledDepth
                            : overDepth                  ? kNoDepthTest
                            : call.depthGreater          ? kDepthGreater
                            : call.lines                 ? 2
                            : call.doubleSided           ? 1
                            : mirrored_ != call.mirrored ? kMirrored
                                                         : 0;
        // None when the GPU's shader compiler could not build it (logged
        // once): the draw is left out.
        SDL_GPUGraphicsPipeline* drawPipeline = pipeline(blend, variant, call.shading);
        if (!drawPipeline) return;
        if (occlusion == depthAttached_) beginPass(false, !occlusion);
        if (bound_.pipeline != drawPipeline) {
            SDL_BindGPUGraphicsPipeline(pass_, drawPipeline);
            bound_.pipeline = drawPipeline;
        }

        // Where the draw goes: a view's rectangle; outside one, an overlay's
        // layout area (or the whole frame), the 3D the whole frame.
        const float whole[4] = {0.0f, 0.0f, float(frameSize_[0]), float(frameSize_[1])};
        const float* layout = call.wholeFrame ? whole : area_;  // overlays' scissor and ellipse
        setViewport(inView_ || !call.overlay ? viewport_ : layout);

        // The scissor rectangle: the viewport's, unless an overlay sets one.
        const float* vp = bound_.viewport;
        SDL_Rect scissor{int(vp[0]), int(vp[1]), int(std::ceil(vp[2])), int(std::ceil(vp[3]))};
        if (call.overlay && call.scissor[2] > 0.0f) {
            scissor = {int(layout[0] + call.scissor[0] * layout[2]), int(layout[1] + call.scissor[1] * layout[3]),
                       int(std::ceil(call.scissor[2] * layout[2])), int(std::ceil(call.scissor[3] * layout[3]))};
        }
        // Inside the frame: a view or overlay reaching past its edges (the
        // custom race's map starts a pixel or two above the screen) would
        // give a scissor Vulkan and Metal take as invalid (drivers drop the
        // draws; llvmpipe and Direct3D let it pass).
        {
            const int fw = int(frameSize_[0]), fh = int(frameSize_[1]);
            const int x0 = std::clamp(scissor.x, 0, fw), y0 = std::clamp(scissor.y, 0, fh);
            const int x1 = std::clamp(scissor.x + scissor.w, x0, fw);
            const int y1 = std::clamp(scissor.y + scissor.h, y0, fh);
            scissor = {x0, y0, x1 - x0, y1 - y0};
        }
        if (!bound_.scissorSet || std::memcmp(&bound_.scissor, &scissor, sizeof scissor) != 0) {
            SDL_SetGPUScissor(pass_, &scissor);
            bound_.scissor = scissor;
            bound_.scissorSet = true;
        }

        // Buffers and textures are bound every draw: an upload may have
        // cycled one to new memory under the same handle, which SDL only
        // looks up as it binds (and skips itself when nothing changed).
        SDL_GPUBufferBinding vertexBinding{mesh->second.vertices, 0};
        SDL_BindGPUVertexBuffers(pass_, 0, &vertexBinding, 1);
        SDL_GPUBufferBinding indexBinding{mesh->second.indices, 0};
        SDL_BindGPUIndexBuffer(pass_, &indexBinding, SDL_GPU_INDEXELEMENTSIZE_16BIT);

        auto texture = textures_.find(call.texture ? call.texture : whiteTexture_);
        auto second = textures_.find(call.secondTexture ? call.secondTexture : whiteTexture_);
        const TextureId cube = call.environment ? call.environment : environmentMap_;
        auto environment = textures_.find(cube ? cube : blackCube_);
        if (environment == textures_.end()) environment = textures_.find(blackCube_);
        auto detail = textures_.find(call.detailTexture ? call.detailTexture : whiteTexture_);
        if (detail == textures_.end()) detail = textures_.find(whiteTexture_);
        auto cloud = textures_.find(cloudTexture_ ? cloudTexture_ : whiteTexture_);
        if (cloud == textures_.end()) cloud = textures_.find(whiteTexture_);
        auto reflection = textures_.find(water_.reflection ? water_.reflection : blackTexture_);
        if (reflection == textures_.end()) reflection = textures_.find(blackTexture_);
        const SDL_GPUTextureSamplerBinding samplers[] = {
            {texture->second, rememberedSampler(call.sampler, drawSampler_)},
            {second->second, rememberedSampler(call.secondSampler, secondSampler_)},
            {environment->second, clampSampler_},
            {detail->second, wrapSampler_},
            {cloud->second, wrapSampler_},
            {reflection->second, clampSampler_}};
        SDL_BindGPUFragmentSamplers(pass_, 0, samplers, 6);
        if (occlusion) {  // only the flares' vertex shader reads it
            const SDL_GPUTextureSamplerBinding depthBinding{depthTexture_, pointSampler_};
            SDL_BindGPUVertexSamplers(pass_, 0, &depthBinding, 1);
        }

        VertexUniforms vu{};
        const core::Mat4 mvp = call.overlay ? call.model : viewProjection_ * call.model;
        SDL_memcpy(vu.modelViewProjection, mvp.m, sizeof mvp.m);
        SDL_memcpy(vu.model, call.model.m, sizeof call.model.m);
        vu.options[0] = call.depthBias * kDepthBiasScale;
        vu.uvTransform[0] = call.uvScale[0];
        vu.uvTransform[1] = call.uvScale[1];
        vu.uvTransform[2] = call.uvOffset[0];
        vu.uvTransform[3] = call.uvOffset[1];
        if (call.shading == Shading::Tree) {
            vu.options[1] = call.tree.sprite ? 2.0f : 1.0f;
            for (int i = 0; i < 4; ++i) SDL_memcpy(vu.sway[i], call.tree.sway[i], sizeof call.tree.sway[i]);
            SDL_memcpy(vu.swayWeights, call.tree.weights, sizeof vu.swayWeights);
            SDL_memcpy(vu.viewProjection, viewProjection_.m, sizeof viewProjection_.m);
            SDL_memcpy(vu.spriteX, spriteX_, sizeof spriteX_);
            SDL_memcpy(vu.spriteY, spriteY_, sizeof spriteY_);
            // cModelScale.y (GUESS: the instance's vertical scale).
            const float* m = call.model.m;
            vu.spriteX[3] = std::sqrt(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]);
        }
        if (call.shading == Shading::Crowd) {
            // The crowd parameters ride in the sway slots (unused by crowds).
            vu.options[1] = 3.0f;
            const DrawCall::Crowd& c = call.crowd;
            const float cells[4] = {float(c.cells[0]), float(c.cells[1]), float(c.part), c.animated ? 1.0f : 0.0f};
            const float anim[4] = {c.minFps, c.maxFps, c.time, 0.0f};
            SDL_memcpy(vu.sway[0], cells, sizeof cells);
            SDL_memcpy(vu.sway[1], anim, sizeof anim);
            SDL_memcpy(vu.viewProjection, viewProjection_.m, sizeof viewProjection_.m);
            SDL_memcpy(vu.spriteX, spriteX_, sizeof spriteX_);
            const float* m = call.model.m;
            vu.spriteX[3] = std::sqrt(m[1] * m[1] + m[5] * m[5] + m[9] * m[9]);  // cModelScale.y
        }
        if (occlusion) {
            vu.options[2] = 1.0f;
            SDL_memcpy(vu.viewProjection, viewProjection_.m, sizeof viewProjection_.m);
            vu.frameSize[0] = float(frameSize_[0]);
            vu.frameSize[1] = float(frameSize_[1]);
        }
        if (call.overlay && call.cornerColoured) {
            vu.options[3] = 1.0f;
            SDL_memcpy(vu.cornerColours, call.cornerColours, sizeof vu.cornerColours);
        }
        SDL_PushGPUVertexUniformData(cmd_, 0, &vu, sizeof vu);

        FragmentUniforms fu{};
        SDL_memcpy(fu.tint, call.tint, sizeof fu.tint);
        SDL_memcpy(fu.lightDirection, lightDirection_, sizeof lightDirection_);
        fu.lightDirection[3] = call.lightScale;
        fu.options[0] = call.blend == BlendMode::AlphaTest ? 128.0f / 255.0f : 0.0f;
        fu.lightModel[0] = float(call.lighting);
        fu.lightModel[1] = call.highlight;
        fu.lightModel[2] = call.fade[0];
        fu.lightModel[3] = call.fade[1] > call.fade[0] ? 1.0f / (call.fade[1] - call.fade[0]) : 0.0f;
        SDL_memcpy(fu.lightParams, call.lightParams, sizeof fu.lightParams);
        // (The fog's forward axis is set with the atmosphere: Clamped's and
        // Window's fade read it.)
        if (call.shading == Shading::Sea) {
            fu.lightModel[0] = float(call.sea.look);
            fu.seaLayer[0] = call.sea.tile[0];
            fu.seaLayer[1] = call.sea.tile[1];
            fu.seaLayer[2] = call.sea.offset[0];
            fu.seaLayer[3] = call.sea.offset[1];
            SDL_memcpy(fu.seaSky, atmosphere_.zenith, sizeof atmosphere_.zenith);
            fu.seaSky[3] = call.sea.time;
            for (int c = 0; c < 3; ++c) fu.seaSun[c] = std::clamp(2.0f * atmosphere_.unsortedColour[0][c], 0.0f, 1.0f);
        }
        fu.options[1] = call.vertexAlpha ? -1.0f : call.overlay ? 0.0f : debugView_;
        fu.options[2] = float(call.shading);
        fu.secondUvScale[0] = call.secondUvScale[0];
        fu.secondUvScale[1] = call.secondUvScale[1];
        if (call.overlay && call.scissorEllipse && call.scissor[2] > 0.0f) {
            const float* in = call.wholeFrame ? whole : area_;
            fu.clipEllipse[0] = in[0] + (call.scissor[0] + call.scissor[2] * 0.5f) * in[2];
            fu.clipEllipse[1] = in[1] + (call.scissor[1] + call.scissor[3] * 0.5f) * in[3];
            fu.clipEllipse[2] = call.scissor[2] * 0.5f * in[2];
            fu.clipEllipse[3] = call.scissor[3] * 0.5f * in[3];
        }
        SDL_memcpy(fu.cameraPosition, cameraPosition_, sizeof cameraPosition_);
        if (hasAtmosphere_) {
            const Atmosphere& a = atmosphere_;
            fu.options[3] = 1.0f;
            SDL_memcpy(fu.ambient, a.ambient, sizeof a.ambient);
            for (int i = 0; i < 3; ++i) {
                SDL_memcpy(fu.atmosphereLight[i], a.lights[i].colour, sizeof a.lights[i].colour);
                if (call.unsortedLights && i < 2)
                    SDL_memcpy(fu.atmosphereLight[i], a.unsortedColour[i], sizeof a.unsortedColour[i]);
                if (i < 2)
                    for (int c = 0; c < 3; ++c) fu.atmosphereLight[i][c] *= call.lightScale;
                const core::Vec3 d = a.lights[i].direction;
                fu.atmosphereDir[i][0] = d.x;
                fu.atmosphereDir[i][1] = d.y;
                fu.atmosphereDir[i][2] = d.z;
            }
            SDL_memcpy(fu.fogColour, a.fogColour, sizeof a.fogColour);
            fu.fogColour[3] = call.fog && !call.overlay && a.fogDensity > 0.0f ? 1.0f : 0.0f;
            fu.fogParams[0] = viewForward_[0];
            fu.fogParams[1] = viewForward_[1];
            fu.fogParams[2] = viewForward_[2];
            fu.fogParams[3] = a.fogDensity;
        }
        const DrawCall::Glass& g = call.glass;
        // Fresnel (front, side): the glass's opacity, the paint's reflection.
        const bool paint = call.shading == Shading::Paint;
        fu.glassFresnel[0] = paint ? call.paint.frontFresnel : g.frontFresnel;
        fu.glassFresnel[1] = paint ? call.paint.sideFresnel : g.sideFresnel;
        fu.glassFade[0] = g.fadeStart;
        fu.glassFade[1] = g.fadeEnd > g.fadeStart ? 1.0f / (g.fadeEnd - g.fadeStart) : 0.0f;
        fu.glassFade[3] = g.baseOpacity;
        const DrawCall::Paint& p = call.paint;
        SDL_memcpy(fu.paintMetallic, p.metallic, sizeof p.metallic);
        fu.paintMetallic[3] = p.metallicShininess;
        SDL_memcpy(fu.paintPearl, p.pearlescent, sizeof p.pearlescent);
        fu.paintPearl[3] = p.pearlescentShininess;
        SDL_memcpy(fu.treeDiffuse, call.tree.diffuse, sizeof call.tree.diffuse);
        SDL_memcpy(fu.treeAmbient, call.tree.ambient, sizeof call.tree.ambient);
        SDL_memcpy(fu.cloudU, cloudU_, sizeof cloudU_);
        SDL_memcpy(fu.cloudV, cloudV_, sizeof cloudV_);
        fu.cloudOn[0] = cloudTexture_ ? 1.0f : 0.0f;
        fu.water[0] = call.water.frontOpacity;
        fu.water[1] = call.water.sideOpacity;
        fu.water[2] = call.water.tile[0];
        fu.water[3] = call.water.tile[1];
        fu.waterFrame[0] = water_.wetness;
        fu.waterFrame[1] = water_.time;
        fu.waterFrame[2] = water_.phase;
        // Only unblended draws choose their written alpha: a blended draw's
        // alpha weighs its colour.
        const bool unblended =
            call.blend == BlendMode::Opaque || call.blend == BlendMode::AlphaTest || call.blend == BlendMode::Sky;
        fu.writtenAlpha[0] = unblended && !call.overlay ? float(call.alpha) : 0.0f;
        fu.writtenAlpha[1] = call.environment ? 1.0f : 0.0f;
        fu.roadNight[0] = call.roadShine;
        SDL_PushGPUFragmentUniformData(cmd_, 0, &fu, sizeof fu);

        SDL_DrawGPUIndexedPrimitives(pass_, call.indexCount, 1, call.firstIndex, 0, 0);
    }

    void setBrightness(float brightness) override { brightness_ = std::clamp(brightness, 0.0f, 1.0f); }
    void setMultisample(int samples) override {
#ifndef __vita__
        msaaWanted_ = samples;
#else
        (void)samples;  // vkvita: not tried
#endif
    }

    void endFrame() override {
        const CostTimer timer(cost_.submitMs);
        if (pass_) SDL_EndGPURenderPass(pass_);
        pass_ = nullptr;
        if (cmd_ && swapchain_ && frameParams_.sideGlow > 0.0f && area_[0] >= 1.0f) glowSides(frameParams_.sideGlow);
        // vkvita (the Vita) blits on the CPU after waiting for the GPU: a
        // draw there always, a blit elsewhere unless the brightness ramps.
#ifdef __vita__
        constexpr bool kBlitOnCpu = true;
#else
        constexpr bool kBlitOnCpu = false;
#endif
        if (cmd_ && swapchain_ && (kBlitOnCpu || brightness_ != 0.5f)) {
            present();
        } else if (cmd_ && swapchain_) {
            SDL_GPUBlitInfo blit{};
            blit.source = {colourTexture_, 0, 0, 0, 0, targetWidth_, targetHeight_};
            blit.destination = {swapchain_, 0, 0, 0, 0, targetWidth_, targetHeight_};
            blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
            blit.filter = SDL_GPU_FILTER_NEAREST;
            SDL_BlitGPUTexture(cmd_, &blit);
        }
        buffers_->submit();  // the frame's uploads first
        if (cmd_) SDL_SubmitGPUCommandBuffer(cmd_);
        pass_ = nullptr;
        cmd_ = nullptr;
        swapchain_ = nullptr;
    }

    float frameAspect() const override { return frameAspect_; }

    Image captureFrame() override {
        if (!colourTexture_) return {};
        return download(colourTexture_, targetWidth_, targetHeight_);
    }

    Image readTexture(TextureId texture) override {
        const auto size = renderTextureSizes_.find(texture);
        if (size == renderTextureSizes_.end()) return {};
        return download(textures_.at(texture), size->second.first, size->second.second);
    }

    // A texture's pixels, copied back and waited for.
    Image download(SDL_GPUTexture* texture, Uint32 width, Uint32 height) {
        Image image;
        image.width = width;
        image.height = height;
        const size_t size = size_t(width) * height * 4;

        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        info.size = Uint32(size);
        SDL_GPUTransferBuffer* readback = SDL_CreateGPUTransferBuffer(device_, &info);
        if (!readback) fail("SDL_CreateGPUTransferBuffer (download)");

        SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device_);
        SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
        SDL_GPUTextureRegion src{};
        src.texture = texture;
        src.w = width;
        src.h = height;
        src.d = 1;
        SDL_GPUTextureTransferInfo dst{};
        dst.transfer_buffer = readback;
        SDL_DownloadFromGPUTexture(copy, &src, &dst);
        SDL_EndGPUCopyPass(copy);
        SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
        SDL_WaitForGPUFences(device_, true, &fence, 1);
        SDL_ReleaseGPUFence(device_, fence);

        const auto* pixels = static_cast<const uint8_t*>(SDL_MapGPUTransferBuffer(device_, readback, false));
        image.rgba.assign(pixels, pixels + size);
        SDL_UnmapGPUTransferBuffer(device_, readback);
        SDL_ReleaseGPUTransferBuffer(device_, readback);
        return image;
    }

private:
    static bool debugMode() {
#ifdef NDEBUG
        return false;
#else
        return true;
#endif
    }

    // Vulkan where the system has it: the backend the renderer is made and
    // checked on. SDL 3.4 tries Direct3D 12 first on Windows, where a race
    // crashed inside SDL (D3D12_INTERNAL_WriteGPUDescriptors, 2026-12-04).
    // Otherwise SDL's own order; SDL_GPU_DRIVER (its hint) still chooses.
    //
    // Of the GPU features SDL asks for by default, the renderer uses only
    // depth clamping (its pipelines leave enable_depth_clip off): the others
    // are not asked for, so a GPU without them (many phones') still
    // qualifies. One without depth clamping too gets a device without it,
    // and `depthClamp` says so: the pipelines then clip instead.
    static SDL_GPUDevice* createDevice(bool& depthClamp) {
        SDL_PropertiesID props = SDL_CreateProperties();
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_SPIRV_BOOLEAN, true);
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_DXIL_BOOLEAN, true);
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_SHADERS_MSL_BOOLEAN, true);
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_DEBUGMODE_BOOLEAN, debugMode());
#ifdef SDL_PROP_GPU_DEVICE_CREATE_FEATURE_DEPTH_CLAMPING_BOOLEAN  // SDL 3.4's
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_ANISOTROPY_BOOLEAN, false);
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_CLIP_DISTANCE_BOOLEAN, false);
        SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_INDIRECT_DRAW_FIRST_INSTANCE_BOOLEAN, false);
#endif
        depthClamp = true;
        if (!SDL_GetHint(SDL_HINT_GPU_DRIVER)) {
            SDL_SetStringProperty(props, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING, "vulkan");
            if (!SDL_GPUSupportsProperties(props)) {
#ifdef SDL_PROP_GPU_DEVICE_CREATE_FEATURE_DEPTH_CLAMPING_BOOLEAN
                SDL_SetBooleanProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_DEPTH_CLAMPING_BOOLEAN, false);
                depthClamp = !SDL_GPUSupportsProperties(props);
                if (depthClamp) SDL_ClearProperty(props, SDL_PROP_GPU_DEVICE_CREATE_FEATURE_DEPTH_CLAMPING_BOOLEAN);
#endif
                if (depthClamp) SDL_ClearProperty(props, SDL_PROP_GPU_DEVICE_CREATE_NAME_STRING);
            }
        }
        SDL_GPUDevice* device = SDL_CreateGPUDeviceWithProperties(props);
        SDL_DestroyProperties(props);
        return device;
    }

    SDL_GPUShader* createShader(SDL_GPUShaderStage stage, const ShaderCode& code, Uint32 samplers,
                                Uint32 uniformBuffers) {
        SDL_GPUShaderCreateInfo info{};
        info.stage = stage;
        info.num_samplers = samplers;
        info.num_uniform_buffers = uniformBuffers;
        const SDL_GPUShaderFormat formats = SDL_GetGPUShaderFormats(device_);
        if (formats & SDL_GPU_SHADERFORMAT_SPIRV) {
            info.format = SDL_GPU_SHADERFORMAT_SPIRV;
            info.code = code.spirv;
            info.code_size = code.spirvSize;
            info.entrypoint = stage == SDL_GPU_SHADERSTAGE_VERTEX ? "VSMain" : "PSMain";
        } else if (formats & SDL_GPU_SHADERFORMAT_DXIL) {
            info.format = SDL_GPU_SHADERFORMAT_DXIL;
            info.code = code.dxil;
            info.code_size = code.dxilSize;
            info.entrypoint = stage == SDL_GPU_SHADERSTAGE_VERTEX ? "VSMain" : "PSMain";
        } else if (formats & SDL_GPU_SHADERFORMAT_MSL) {
            info.format = SDL_GPU_SHADERFORMAT_MSL;
            info.code = code.msl;
            info.code_size = code.mslSize;
            info.entrypoint = stage == SDL_GPU_SHADERSTAGE_VERTEX ? "VSMain" : "PSMain";
        } else {
            throw std::runtime_error("gfx: no compiled shaders for this GPU backend");
        }
        SDL_GPUShader* shader = SDL_CreateGPUShader(device_, &info);
        if (!shader) fail("SDL_CreateGPUShader");
        return shader;
    }

    // FrameParams::sideGlow: the layout area halved again and again by
    // linear blits (each a 2x2 average) to some 30 pixels across, that
    // stretched over the bars as the area's picture would lie scaled to the
    // frame's width (its middle rows), then darkened to `brightness`.
    void glowSides(float brightness) {
        const Uint32 areaX = Uint32(area_[0]), areaW = Uint32(area_[2]), areaH = Uint32(area_[3]);
        if (glowSize_[0] != areaW || glowSize_[1] != areaH) {
            for (const GlowLevel& level : glowLevels_) SDL_ReleaseGPUTexture(device_, level.texture);
            glowLevels_.clear();
            Uint32 w = areaW, h = areaH;
            while (w > 32 && h > 2) {
                w = (w + 1) / 2, h = (h + 1) / 2;
                SDL_GPUTextureCreateInfo info{};
                info.type = SDL_GPU_TEXTURETYPE_2D;
                info.format = colourFormat_;
                info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
                info.width = w;
                info.height = h;
                info.layer_count_or_depth = 1;
                info.num_levels = 1;
                SDL_GPUTexture* texture = SDL_CreateGPUTexture(device_, &info);
                if (!texture) fail("SDL_CreateGPUTexture (side glow)");
                glowLevels_.push_back({texture, w, h});
            }
            glowSize_[0] = areaW, glowSize_[1] = areaH;
        }
        if (glowLevels_.empty()) return;

        const auto blit = [&](SDL_GPUTexture* from, const float src[4], SDL_GPUTexture* to, const Uint32 dst[4]) {
            SDL_GPUBlitInfo b{};
            b.source = {from, 0, 0, Uint32(src[0]), Uint32(src[1]), Uint32(std::max(1.0f, src[2])),
                        Uint32(std::max(1.0f, src[3]))};
            b.destination = {to, 0, 0, dst[0], dst[1], dst[2], dst[3]};
            b.load_op = to == colourTexture_ ? SDL_GPU_LOADOP_LOAD : SDL_GPU_LOADOP_DONT_CARE;
            b.filter = SDL_GPU_FILTER_LINEAR;
            SDL_BlitGPUTexture(cmd_, &b);
        };
        {
            const float src[4] = {float(areaX), 0.0f, float(areaW), float(areaH)};
            const Uint32 dst[4] = {0, 0, glowLevels_[0].width, glowLevels_[0].height};
            blit(colourTexture_, src, glowLevels_[0].texture, dst);
        }
        for (size_t i = 1; i < glowLevels_.size(); ++i) {
            const GlowLevel& from = glowLevels_[i - 1];
            const float src[4] = {0.0f, 0.0f, float(from.width), float(from.height)};
            const Uint32 dst[4] = {0, 0, glowLevels_[i].width, glowLevels_[i].height};
            blit(from.texture, src, glowLevels_[i].texture, dst);
        }

        // Frame pixels to the smallest level's: the area's picture scaled by
        // `s` to the frame's width, its middle rows on the frame's height.
        const GlowLevel& small = glowLevels_.back();
        const float frameW = float(frameSize_[0]), frameH = float(frameSize_[1]);
        const float s = frameW / float(areaW);
        const float kx = float(small.width) / float(areaW), ky = float(small.height) / float(areaH);
        const float top = (frameH * (s - 1.0f) * 0.5f) / s * ky, rows = frameH / s * ky;
        const Uint32 right = areaX + areaW;
        const float leftSrc[4] = {0.0f, top, std::round(float(areaX) / s * kx), rows};
        const float rightSrc[4] = {std::floor(float(right) / s * kx), top,
                                   std::round((frameW - float(right)) / s * kx), rows};
        const Uint32 leftDst[4] = {0, 0, areaX, frameSize_[1]};
        const Uint32 rightDst[4] = {right, 0, frameSize_[0] - right, frameSize_[1]};
        blit(small.texture, leftSrc, colourTexture_, leftDst);
        if (rightDst[2] > 0) blit(small.texture, rightSrc, colourTexture_, rightDst);

        // Darkened: black over the bars (the overlays' own path).
        if (brightness >= 1.0f) return;
        if (!glowQuad_) {
            const auto corner = [](float x, float y) {
                Vertex v{};
                v.position[0] = x * 2.0f - 1.0f;
                v.position[1] = 1.0f - y * 2.0f;
                v.normal[2] = 1;
                v.colour[0] = v.colour[1] = v.colour[2] = v.colour[3] = 255;
                v.uv[0] = x, v.uv[1] = y;
                return v;
            };
            glowQuad_ = createMesh({corner(0, 0), corner(1, 0), corner(0, 1), corner(1, 1)}, {0, 1, 2, 2, 1, 3});
        }
        viewport_[0] = viewport_[1] = 0.0f;
        viewport_[2] = frameW, viewport_[3] = frameH;
        inView_ = false;
        beginPass(false, false, true);
        DrawCall call;
        call.mesh = glowQuad_;
        call.indexCount = 6;
        call.blend = BlendMode::AlphaBlend;
        call.shading = Shading::Unlit;
        call.overlay = true;
        call.wholeFrame = true;
        call.fog = false;
        call.doubleSided = true;
        call.tint[0] = call.tint[1] = call.tint[2] = 0.0f;
        call.tint[3] = 1.0f - std::max(brightness, 0.0f);
        call.scissor[0] = 0.0f, call.scissor[1] = 0.0f;
        call.scissor[2] = float(areaX) / frameW, call.scissor[3] = 1.0f;
        draw(call);
        call.scissor[0] = (float(right) + 0.5f) / frameW;  // not a pixel of the area
        call.scissor[2] = 1.0f - call.scissor[0];
        if (call.scissor[2] > 0.0f) draw(call);
        SDL_EndGPURenderPass(pass_);
        pass_ = nullptr;
    }

    // The frame to the window through the brightness ramp (present.hlsl).
    void present() {
        if (!presentPipeline_) {
            SDL_GPUShader* vs = createShader(SDL_GPU_SHADERSTAGE_VERTEX, ENGSTROM_SHADER(PresentVertex), 0, 0);
            SDL_GPUShader* fs = createShader(SDL_GPU_SHADERSTAGE_FRAGMENT, ENGSTROM_SHADER(PresentFragment), 1, 1);
            SDL_GPUColorTargetDescription target{};
            target.format = SDL_GetGPUSwapchainTextureFormat(device_, window_);
            SDL_GPUGraphicsPipelineCreateInfo info{};
            info.vertex_shader = vs;
            info.fragment_shader = fs;
            info.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
            info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
            info.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
            info.rasterizer_state.enable_depth_clip = !depthClamp_;
            info.target_info.color_target_descriptions = &target;
            info.target_info.num_color_targets = 1;
            presentPipeline_ = SDL_CreateGPUGraphicsPipeline(device_, &info);
            SDL_ReleaseGPUShader(device_, vs);
            SDL_ReleaseGPUShader(device_, fs);
            if (!presentPipeline_) fail("SDL_CreateGPUGraphicsPipeline");
        }
        SDL_GPUColorTargetInfo colour{};
        colour.texture = swapchain_;
        colour.load_op = SDL_GPU_LOADOP_DONT_CARE;
        colour.store_op = SDL_GPU_STOREOP_STORE;
        SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd_, &colour, 1, nullptr);
        SDL_BindGPUGraphicsPipeline(pass, presentPipeline_);
        Sampler nearest;
        nearest.minFilter = nearest.magFilter = nearest.mipFilter = Filter::Nearest;
        nearest.addressU = nearest.addressV = AddressMode::Clamp;
        const SDL_GPUTextureSamplerBinding binding{colourTexture_, samplerFor(nearest)};
        SDL_BindGPUFragmentSamplers(pass, 0, &binding, 1);
        const float ramp[4] = {1.0f + (brightness_ - 0.5f) * 0.15f, 0, 0, 0};
        SDL_PushGPUFragmentUniformData(cmd_, 0, ramp, sizeof ramp);
        SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
        SDL_EndGPURenderPass(pass);
    }

    // One pipeline for each shading kind and the flares', which compiles all
    // of model.hlsl's shaders (kCompileShadersFirst).
    void compileShaders() {
        const auto start = SDL_GetTicks();
        for (int kind = 0; kind < kShadingKinds; ++kind) pipeline(BlendMode::Opaque, 0, Shading(kind));
        if (kDepthSampling) pipeline(BlendMode::Additive, kSampledDepth, Shading::Unlit);
        core::logDiagnostic("gfx: shaders compiled in " + std::to_string(SDL_GetTicks() - start) + " ms");
    }

    // The shaders, made when first needed: model.hlsl's vertex shader
    // (`occlusion`: the flares', with their occlusion test, which reads the
    // frame's depth) and its fragment shader for `shading`.
    SDL_GPUShader* vertexShader(bool occlusion) {
        SDL_GPUShader*& shader = vertexShaders_[occlusion ? 1 : 0];
        if (!shader) {
            shader = occlusion ? createShader(SDL_GPU_SHADERSTAGE_VERTEX, ENGSTROM_SHADER(ModelVertexOcclusion), 1, 1)
                               : createShader(SDL_GPU_SHADERSTAGE_VERTEX, ENGSTROM_SHADER(ModelVertex), 0, 1);
        }
        return shader;
    }
    SDL_GPUShader* fragmentShader(Shading shading) {
        SDL_GPUShader*& shader = fragmentShaders_[int(shading)];
        if (!shader) shader = createShader(SDL_GPU_SHADERSTAGE_FRAGMENT, kModelFragments[int(shading)], 6, 1);
        return shader;
    }

    // The pipeline for a blend, a variant (kOverlay...) and a shading kind,
    // made when first needed. Null when the GPU's shader compiler cannot
    // build it (the PS Vita's has limits of its own): logged once, and the
    // draws that want it are left out.
    SDL_GPUGraphicsPipeline* pipeline(BlendMode blend, int variant, Shading shading) {
        const auto key = std::make_tuple(blend, variant, shading, passSamples_);
        auto found = pipelines_.find(key);
        if (found != pipelines_.end()) return found->second;

        SDL_GPUShader* vertex = vertexShader(variant == kSampledDepth);
        SDL_GPUShader* fragment = fragmentShader(shading);
        const SDL_GPUVertexBufferDescription buffer{0, sizeof(Vertex), SDL_GPU_VERTEXINPUTRATE_VERTEX, 0};
        const SDL_GPUVertexAttribute attributes[] = {
            {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, Uint32(offsetof(Vertex, position))},
            {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, Uint32(offsetof(Vertex, normal))},
            {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, Uint32(offsetof(Vertex, colour))},
            {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, Uint32(offsetof(Vertex, uv))},
            {4, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, Uint32(offsetof(Vertex, uv2))},
        };
        const bool overlay = variant == kOverlay || variant == kOverlayCulled;
        const bool flare = variant == kNoDepthTest || variant == kSampledDepth;
        const bool doubleSided = variant != 0 && variant != kOverlayCulled && variant != kMirrored;
        // (lines are never culled)
        const bool lines = variant == 2;
        SDL_GPUColorTargetDescription target{};
        target.format = colourFormat_;
        if (blend == BlendMode::AddOne) {
            SDL_GPUColorTargetBlendState& b = target.blend_state;
            b.enable_blend = true;
            b.src_color_blendfactor = b.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            b.src_alpha_blendfactor = b.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            b.color_blend_op = b.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        } else if (blend == BlendMode::AlphaBlend || blend == BlendMode::Additive) {
            SDL_GPUColorTargetBlendState& b = target.blend_state;
            b.enable_blend = true;
            b.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
            b.dst_color_blendfactor = blend == BlendMode::Additive ? SDL_GPU_BLENDFACTOR_ONE
                                                                   : SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            b.color_blend_op = SDL_GPU_BLENDOP_ADD;
            // Alpha as Direct3D 9 blends it (no separate alpha blend):
            // additive adds src.a x src.a; alpha blending does not
            // write it at all (the game's blended programs mask it).
            b.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
            b.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            b.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
            if (blend == BlendMode::AlphaBlend && !overlay) {
                b.enable_color_write_mask = true;
                b.color_write_mask =
                    SDL_GPU_COLORCOMPONENT_R | SDL_GPU_COLORCOMPONENT_G | SDL_GPU_COLORCOMPONENT_B;
            }
        }

        SDL_GPUGraphicsPipelineCreateInfo info{};
        info.vertex_shader = vertex;
        info.fragment_shader = fragment;
        info.vertex_input_state = {&buffer, 1, attributes, 5};
        info.primitive_type = lines ? SDL_GPU_PRIMITIVETYPE_LINELIST : SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        info.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        // Direct3D convention: clockwise triangles face the viewer.
        // A mirrored frame reverses the winding: the game culls CW then.
        info.rasterizer_state.cull_mode = doubleSided            ? SDL_GPU_CULLMODE_NONE
                                          : variant == kMirrored ? SDL_GPU_CULLMODE_FRONT
                                                                 : SDL_GPU_CULLMODE_BACK;
        info.rasterizer_state.front_face = SDL_GPU_FRONTFACE_CLOCKWISE;
        info.rasterizer_state.enable_depth_clip = !depthClamp_;  // clamped where the GPU can
        info.depth_stencil_state.enable_depth_test = !overlay && !flare;
        info.depth_stencil_state.enable_depth_write =
            !overlay && !flare && variant != kDepthGreater &&
            (blend == BlendMode::Opaque || blend == BlendMode::AlphaTest);
        info.depth_stencil_state.compare_op =
            variant == kDepthGreater ? SDL_GPU_COMPAREOP_GREATER : SDL_GPU_COMPAREOP_LESS_OR_EQUAL;
        info.target_info.color_target_descriptions = &target;
        info.target_info.num_color_targets = 1;
        info.target_info.depth_stencil_format = depthFormat_;
        info.target_info.has_depth_stencil_target = variant != kSampledDepth;
        info.multisample_state.sample_count = passSamples_;

        SDL_GPUGraphicsPipeline* made = SDL_CreateGPUGraphicsPipeline(device_, &info);
        if (!made) {
            core::logWarning("gfx: no pipeline for shading " + std::to_string(int(shading)) + ", blend " +
                             std::to_string(int(blend)) + ", variant " + std::to_string(variant) +
                             " (its draws are left out): " + SDL_GetError());
        }
        pipelines_[key] = made;
        return made;
    }

    // A draw's sampler as the last draw had it, and SDL's for it: consecutive
    // draws mostly share theirs (samplerFor's map lookup skipped).
    struct RememberedSampler {
        Sampler sampler;
        SDL_GPUSampler* made = nullptr;
    };
    SDL_GPUSampler* rememberedSampler(const Sampler& s, RememberedSampler& last) {
        if (!last.made || s.minFilter != last.sampler.minFilter || s.magFilter != last.sampler.magFilter ||
            s.mipFilter != last.sampler.mipFilter || s.addressU != last.sampler.addressU ||
            s.addressV != last.sampler.addressV || s.lodBias != last.sampler.lodBias) {
            last = {s, samplerFor(s)};
        }
        return last.made;
    }

    SDL_GPUSampler* samplerFor(const Sampler& s) {
        const auto key = std::make_tuple(s.minFilter, s.magFilter, s.mipFilter, s.addressU, s.addressV, s.lodBias);
        auto it = samplers_.find(key);
        if (it != samplers_.end()) return it->second;
        auto filter = [](Filter f) { return f == Filter::Nearest ? SDL_GPU_FILTER_NEAREST : SDL_GPU_FILTER_LINEAR; };
        auto address = [](AddressMode a) {
            return a == AddressMode::Clamp ? SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE
                                           : SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        };
        SDL_GPUSamplerCreateInfo info{};
        info.min_filter = filter(s.minFilter);
        info.mag_filter = filter(s.magFilter);
        info.mipmap_mode =
            s.mipFilter == Filter::Nearest ? SDL_GPU_SAMPLERMIPMAPMODE_NEAREST : SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        info.address_mode_u = address(s.addressU);
        info.address_mode_v = address(s.addressV);
        info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        info.mip_lod_bias = s.lodBias;
        info.max_lod = 1000.0f;
        SDL_GPUSampler* sampler = SDL_CreateGPUSampler(device_, &info);
        if (!sampler) fail("SDL_CreateGPUSampler");
        samplers_[key] = sampler;
        return sampler;
    }

    SDL_GPUTransferBuffer* createStaging(size_t size) {
        SDL_GPUTransferBufferCreateInfo info{};
        info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        info.size = Uint32(size);
        SDL_GPUTransferBuffer* staging = SDL_CreateGPUTransferBuffer(device_, &info);
        if (!staging) fail("SDL_CreateGPUTransferBuffer");
        return staging;
    }

    void releaseMesh(UploadedMesh& mesh) {
        buffers_->release(mesh.vertices);
        buffers_->release(mesh.indices);
    }

    // (Re)creates the off-screen colour and depth targets at the window size.
    void ensureTargets(Uint32 width, Uint32 height) {
        // The sample count wanted, as many as the GPU has for both formats.
        SDL_GPUSampleCount count = SDL_GPU_SAMPLECOUNT_1;
        for (const auto& [n, c] : {std::pair{8, SDL_GPU_SAMPLECOUNT_8}, std::pair{4, SDL_GPU_SAMPLECOUNT_4},
                                  std::pair{2, SDL_GPU_SAMPLECOUNT_2}}) {
            if (msaaWanted_ >= n && SDL_GPUTextureSupportsSampleCount(device_, colourFormat_, c) &&
                SDL_GPUTextureSupportsSampleCount(device_, depthFormat_, c)) {
                count = c;
                break;
            }
        }
        const bool sized = colourTexture_ && targetWidth_ == width && targetHeight_ == height;
        if (sized && count == msaaCount_ && (count == SDL_GPU_SAMPLECOUNT_1) == !msaaColour_) return;
        if (msaaColour_) SDL_ReleaseGPUTexture(device_, msaaColour_);
        if (msaaDepth_) SDL_ReleaseGPUTexture(device_, msaaDepth_);
        msaaColour_ = msaaDepth_ = nullptr;
        msaaCount_ = count;
        if (count != SDL_GPU_SAMPLECOUNT_1) {
            SDL_GPUTextureCreateInfo info{};
            info.type = SDL_GPU_TEXTURETYPE_2D;
            info.width = width;
            info.height = height;
            info.layer_count_or_depth = 1;
            info.num_levels = 1;
            info.sample_count = count;
            info.format = colourFormat_;
            info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
            msaaColour_ = SDL_CreateGPUTexture(device_, &info);
            info.format = depthFormat_;
            info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
            msaaDepth_ = SDL_CreateGPUTexture(device_, &info);
            if (!msaaColour_ || !msaaDepth_) {  // left single-sampled
                core::logWarning(std::string("gfx: no multisampled targets: ") + SDL_GetError());
                if (msaaColour_) SDL_ReleaseGPUTexture(device_, msaaColour_);
                if (msaaDepth_) SDL_ReleaseGPUTexture(device_, msaaDepth_);
                msaaColour_ = msaaDepth_ = nullptr;
                msaaWanted_ = 0;
                msaaCount_ = SDL_GPU_SAMPLECOUNT_1;
            } else {
                core::logInfo("gfx: anti-aliasing " + std::to_string(1 << int(count)) + "x");
            }
        }
        if (sized) return;
        if (colourTexture_) SDL_ReleaseGPUTexture(device_, colourTexture_);
        if (depthTexture_) SDL_ReleaseGPUTexture(device_, depthTexture_);
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        info.format = colourFormat_;
        info.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        colourTexture_ = SDL_CreateGPUTexture(device_, &info);
        if (!colourTexture_) fail("SDL_CreateGPUTexture (colour target)");
        info.format = depthFormat_;
        info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | (kDepthSampling ? SDL_GPU_TEXTUREUSAGE_SAMPLER : 0);
        depthTexture_ = SDL_CreateGPUTexture(device_, &info);
        if (!depthTexture_) fail("SDL_CreateGPUTexture (depth)");
        targetWidth_ = width;
        targetHeight_ = height;
    }

    SDL_Window* window_ = nullptr;
    SDL_GPUDevice* device_ = nullptr;
    bool depthClamp_ = true;  // the device clamps depth (createDevice)
    bool blockTextures_ = true;                       // the GPU samples BC1/2/3 textures (else decoded)
    std::vector<std::vector<uint8_t>> decodedPixels_;  // decoded()'s, until upload copies them
    std::unique_ptr<GpuBuffers> buffers_;  // the meshes' buffers and their uploads
    SDL_GPUTextureFormat colourFormat_ = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    SDL_GPUTextureFormat depthFormat_ = SDL_GPU_TEXTUREFORMAT_D16_UNORM;
    SDL_GPUTexture* colourTexture_ = nullptr;
    SDL_GPUTexture* depthTexture_ = nullptr;
    // The frame's targets, to start its pass again (beginPass).
    SDL_GPUTexture* passColour_ = nullptr;
    SDL_GPUTexture* passResolve_ = nullptr;  // a multisampled pass's resolve target
    SDL_GPUSampleCount passSamples_ = SDL_GPU_SAMPLECOUNT_1;
    // setMultisample: the samples asked for, the window's multisampled
    // targets and their count (none: single-sampled).
    int msaaWanted_ = 0;
    SDL_GPUTexture* msaaColour_ = nullptr;
    SDL_GPUTexture* msaaDepth_ = nullptr;
    SDL_GPUSampleCount msaaCount_ = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture* passDepth_ = nullptr;
    Uint32 passLayer_ = 0;
    float clearColour_[4] = {0, 0, 0, 0};
    bool mainFrame_ = false;      // drawing into the window's targets
    bool viewMainFrame_ = false;  // mainFrame_ outside the view being drawn
    FrameParams frameParams_;     // the frame's own view (endView goes back to it)
    float frameViewAspect_ = 1.0f;
    float viewport_[4] = {0, 0, 1, 1};
    float viewForward_[3] = {
        0, 0, 1};  // the camera's forward axis, world space  // where draws go, pixels: the frame, or a view
    bool depthAttached_ = false;  // the pass has the depth buffer attached
    SDL_GPUTexture* swapchain_ = nullptr;
    SDL_GPUGraphicsPipeline* presentPipeline_ = nullptr;  // made when first needed
    float brightness_ = 0.5f;
    Uint32 targetWidth_ = 0, targetHeight_ = 0;

    Cost cost_;  // takeCost
    // The pipeline and scissor the render pass has set (draw skips setting
    // them again); cleared by beginPass, after which SDL wants them afresh.
    struct Bound {
        SDL_GPUGraphicsPipeline* pipeline = nullptr;
        SDL_Rect scissor{};
        bool scissorSet = false;
        float viewport[4] = {};
        bool viewportSet = false;
    } bound_;
    float areaAspect_ = 0.0f;  // setAreaAspect
    float area_[4] = {0, 0, 1, 1};  // the layout area of the frame being drawn, pixels
    bool inView_ = false;           // between beginView and endView
    RememberedSampler drawSampler_, secondSampler_;  // the draws' own (rememberedSampler)
    SDL_GPUSampler* wrapSampler_ = nullptr;   // linear, wrapped: the road noise, the clouds
    SDL_GPUSampler* clampSampler_ = nullptr;  // linear, clamped: the cube maps, the puddles' mirror
    SDL_GPUSampler* pointSampler_ = nullptr;  // nearest, clamped: the frame's depth
    std::map<std::tuple<BlendMode, int, Shading, SDL_GPUSampleCount>, SDL_GPUGraphicsPipeline*> pipelines_;  // null: could not be made
    SDL_GPUShader* vertexShaders_[2] = {};  // plain, the flares'
    SDL_GPUShader* fragmentShaders_[kShadingKinds] = {};
    std::map<std::tuple<Filter, Filter, Filter, AddressMode, AddressMode, float>, SDL_GPUSampler*> samplers_;
    std::unordered_map<TextureId, SDL_GPUTexture*> textures_;
    std::unordered_map<TextureId, uint64_t> textureBytes_;  // the pixels given (holding)
    std::unordered_map<MeshId, UploadedMesh> meshes_;
    uint32_t nextId_ = 1;
    // Render cubes: their face size, and one depth buffer for drawing them.
    std::map<TextureId, uint32_t> renderCubeSizes_;
    std::map<TextureId, std::pair<uint32_t, uint32_t>> renderTextureSizes_;
    std::map<std::pair<uint32_t, uint32_t>, SDL_GPUTexture*> offscreenDepths_;

    // The depth buffer of off-screen frames (render cube faces and render
    // textures), remade when the size changes.
    // The depth buffer for off-screen targets of a size, made once: the
    // cube faces and the puddles' mirror both render every frame.
    SDL_GPUTexture* offscreenDepth(uint32_t width, uint32_t height) {
        SDL_GPUTexture*& depth = offscreenDepths_[{width, height}];
        if (depth) return depth;
        SDL_GPUTextureCreateInfo info{};
        info.type = SDL_GPU_TEXTURETYPE_2D;
        info.format = depthFormat_;
        info.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        info.width = width;
        info.height = height;
        info.layer_count_or_depth = 1;
        info.num_levels = 1;
        depth = SDL_CreateGPUTexture(device_, &info);
        if (!depth) fail("SDL_CreateGPUTexture (off-screen depth)");
        return depth;
    }

    TextureId whiteTexture_ = 0;
    TextureId blackCube_ = 0;     // bound when the frame has no environment map
    TextureId blackTexture_ = 0;  // ... and when it has no water reflection
    TextureId environmentMap_ = 0;
    TextureId cloudTexture_ = 0;
    FrameParams::Water water_;
    bool mirrored_ = false;
    float cloudU_[4] = {}, cloudV_[4] = {};

    SDL_GPUCommandBuffer* cmd_ = nullptr;
    SDL_GPURenderPass* pass_ = nullptr;
    core::Mat4 viewProjection_ = core::Mat4::identity();
    float spriteX_[4] = {1, 0, 0, 0}, spriteY_[4] = {0, 1, 0, 0};
    float frameAspect_ = 1.0f;
    Uint32 frameSize_[2] = {1, 1};  // the swapchain frame being drawn, pixels
    // glowSides: the layout area halved, and halved again (largest first),
    // for an area this size; the quad that darkens the bars.
    struct GlowLevel {
        SDL_GPUTexture* texture = nullptr;
        Uint32 width = 0, height = 0;
    };
    std::vector<GlowLevel> glowLevels_;
    Uint32 glowSize_[2] = {0, 0};
    MeshId glowQuad_ = 0;
    // Pipeline variants: 0 culled triangles, 1 double-sided, 2 lines, 3 overlay,
    // 4 culled overlay (closed shapes drawn without depth: the map markers).
    static constexpr int kOverlay = 3;
    static constexpr int kOverlayCulled = 4;
    static constexpr int kMirrored = 5;
    static constexpr int kNoDepthTest = 6;   // additive over everything
    static constexpr int kSampledDepth = 7;  // additive in a pass whose depth is sampled (occlusion test)
    static constexpr int kDepthGreater = 8;  // depth-tested GREATER, no depth writes (DrawCall::depthGreater)
    float lightDirection_[4] = {0, -1, 0, 0};
    float debugView_ = 0.0f;
    float cameraPosition_[4] = {};
    bool hasAtmosphere_ = false;
    Atmosphere atmosphere_;
};

} // namespace

std::unique_ptr<Device> createDevice(platform::Window& window) {
    return std::make_unique<SdlGpuDevice>(window);
}

} // namespace gfx
