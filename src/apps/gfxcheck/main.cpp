// gfxcheck: the graphics backend on its own, without the game's files. Draws
// cubes in several of the game's shading kinds, a render texture shown on a
// quad, a render cube reflected by car paint and chrome, compressed (BC1,
// BC2, BC3) and plain textures, an overlay, a light flare that reads the
// depth buffer, and floors showing each mipmap level in its own colour. Logs how long each new kind of draw took the
// first time (on the Vita: its shaders compiled on the console), the frame times and the memory left. For a new
// target's first run (docs/port/vita.md).
//
//   gfxcheck [--frames n]   (default 600, about ten seconds; Esc quits sooner)
//
// The frames run in three phases (all; no render texture; an empty frame),
// each logging what a frame's steps cost on average.
//
// The log goes to the user's folder's gfxcheck.log as well as stderr, and
// frame 120 to gfxcheck.png there (reading a frame back is checked too).

#include "core/log.h"
#include "core/math.h"
#include "core/png.h"
#include "gfx/device.h"
#include "platform/platform.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <string>
#include <vector>

#ifdef __vita__
#include <psp2/power.h>
#endif

namespace {

using Clock = std::chrono::steady_clock;

double millisecondsSince(Clock::time_point start) {
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

void logMemory(const char* when) {
    const std::string note = platform::memoryNote();
    if (!note.empty()) core::logInfo(std::string(when) + ": " + note);
}

// A checkerboard of `size` (a power of two) with its mipmaps, RGBA8.
gfx::TextureId checkerTexture(gfx::Device& device, uint32_t size, const uint8_t a[4], const uint8_t b[4]) {
    std::vector<std::vector<uint8_t>> pixels;
    std::vector<gfx::TextureLevel> levels;
    for (uint32_t s = size; s >= 1; s /= 2) {
        std::vector<uint8_t> level(size_t(s) * s * 4);
        const uint32_t cell = std::max(1u, s / 8);
        for (uint32_t y = 0; y < s; ++y) {
            for (uint32_t x = 0; x < s; ++x) {
                const uint8_t* c = ((x / cell + y / cell) % 2) ? a : b;
                std::copy(c, c + 4, &level[(size_t(y) * s + x) * 4]);
            }
        }
        pixels.push_back(std::move(level));
    }
    uint32_t s = size;
    for (const auto& level : pixels) {
        levels.push_back({s, s, level.data(), level.size()});
        s /= 2;
    }
    return device.createTexture(gfx::TextureFormat::RGBA8, levels);
}

// A block-compressed texture of `size` with its mipmaps: each 4x4 block a
// gradient between two RGB565 colours (BC1's colour block; BC2 and BC3 put
// 8 bytes of alpha before it, fully opaque here).
gfx::TextureId blockTexture(gfx::Device& device, gfx::TextureFormat format, uint32_t size, uint16_t c0, uint16_t c1) {
    const size_t blockBytes = format == gfx::TextureFormat::BC1 ? 8 : 16;
    std::vector<std::vector<uint8_t>> data;
    std::vector<gfx::TextureLevel> levels;
    for (uint32_t s = size; s >= 1; s /= 2) {
        const uint32_t blocks = std::max(1u, s / 4);
        std::vector<uint8_t> level;
        for (uint32_t i = 0; i < blocks * blocks; ++i) {
            if (blockBytes == 16) {
                if (format == gfx::TextureFormat::BC2) {
                    level.insert(level.end(), 8, 0xFF);  // 4-bit alphas, all 15
                } else {
                    const uint8_t bc3Alpha[8] = {255, 255, 0, 0, 0, 0, 0, 0};  // alpha0 = alpha1 = 255
                    level.insert(level.end(), bc3Alpha, bc3Alpha + 8);
                }
            }
            const bool odd = ((i % blocks) + (i / blocks)) % 2;
            const uint16_t first = odd ? c0 : c1, second = odd ? c1 : c0;
            // c0 > c1 for BC1's four-colour mode; indices 0,2,3,1 across each row.
            const uint16_t hi = std::max(first, second), lo = std::min(first, second);
            const uint8_t block[8] = {uint8_t(hi), uint8_t(hi >> 8), uint8_t(lo), uint8_t(lo >> 8),
                                      0xB4, 0xB4, 0xB4, 0xB4};
            level.insert(level.end(), block, block + 8);
        }
        data.push_back(std::move(level));
    }
    uint32_t s = size;
    for (const auto& level : data) {
        levels.push_back({s, s, level.data(), level.size()});
        s /= 2;
    }
    return device.createTexture(format, levels);
}

// The mipmap check: a `width` x `height` texture whose levels are each one
// colour (red, green, blue, yellow, magenta, cyan, white, then grey), down
// to 1 x 1. On a floor running away from the camera they show as bands, red
// nearest; all red: no mipmaps; black or garbled bands: a wrong layout.
gfx::TextureId levelsTexture(gfx::Device& device, gfx::TextureFormat format, uint32_t width, uint32_t height) {
    static const uint8_t colours[8][3] = {{255, 0, 0},   {0, 255, 0},   {0, 0, 255},     {255, 255, 0},
                                          {255, 0, 255}, {0, 255, 255}, {255, 255, 255}, {128, 128, 128}};
    std::vector<std::vector<uint8_t>> data;
    std::vector<std::pair<uint32_t, uint32_t>> sizes;
    for (uint32_t w = width, h = height, i = 0;; w = std::max(1u, w / 2), h = std::max(1u, h / 2), ++i) {
        const uint8_t* c = colours[std::min(i, 7u)];
        std::vector<uint8_t> level;
        if (format == gfx::TextureFormat::RGBA8) {
            for (uint32_t p = 0; p < w * h; ++p) level.insert(level.end(), {c[0], c[1], c[2], 255});
        } else {
            // Solid blocks: both colours the same, every index 0.
            const uint16_t rgb565 = uint16_t((c[0] >> 3) << 11 | (c[1] >> 2) << 5 | c[2] >> 3);
            const uint8_t block[8] = {
                uint8_t(rgb565), uint8_t(rgb565 >> 8), uint8_t(rgb565), uint8_t(rgb565 >> 8), 0, 0, 0, 0};
            for (uint32_t b = 0; b < std::max(1u, w / 4) * std::max(1u, h / 4); ++b) {
                if (format == gfx::TextureFormat::BC2) level.insert(level.end(), 8, 0xFF);
                if (format == gfx::TextureFormat::BC3) level.insert(level.end(), {255, 255, 0, 0, 0, 0, 0, 0});
                level.insert(level.end(), block, block + 8);
            }
        }
        data.push_back(std::move(level));
        sizes.push_back({w, h});
        if (w == 1 && h == 1) break;
    }
    std::vector<gfx::TextureLevel> levels;
    for (size_t i = 0; i < data.size(); ++i)
        levels.push_back({sizes[i].first, sizes[i].second, data[i].data(), data[i].size()});
    return device.createTexture(format, levels);
}

// A cube map of six flat colours, `size` square.
gfx::TextureId colourCube(gfx::Device& device, uint32_t size) {
    const uint8_t colours[6][4] = {{220, 60, 60, 255}, {60, 220, 60, 255},  {60, 60, 220, 255},
                                   {220, 220, 60, 255}, {60, 220, 220, 255}, {220, 60, 220, 255}};
    std::vector<std::vector<uint8_t>> pixels(6);
    std::vector<std::vector<gfx::TextureLevel>> faces(6);
    for (int f = 0; f < 6; ++f) {
        pixels[f].resize(size_t(size) * size * 4);
        for (size_t p = 0; p < pixels[f].size(); p += 4) std::copy(colours[f], colours[f] + 4, &pixels[f][p]);
        faces[f].push_back({size, size, pixels[f].data(), pixels[f].size()});
    }
    return device.createCubeTexture(gfx::TextureFormat::RGBA8, faces);
}

gfx::Vertex vertex(float x, float y, float z, float nx, float ny, float nz, float u, float v) {
    gfx::Vertex out{};
    out.position[0] = x;
    out.position[1] = y;
    out.position[2] = z;
    out.normal[0] = nx;
    out.normal[1] = ny;
    out.normal[2] = nz;
    std::fill(out.colour, out.colour + 4, uint8_t(255));
    out.uv[0] = out.uv2[0] = u;
    out.uv[1] = out.uv2[1] = v;
    return out;
}

// A cube of side 2 x `half`, 24 vertices (a normal per face).
gfx::MeshId cubeMesh(gfx::Device& device, float half, uint32_t& indexCount) {
    std::vector<gfx::Vertex> vertices;
    std::vector<uint16_t> indices;
    const float n[6][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    for (int f = 0; f < 6; ++f) {
        const core::Vec3 normal = {n[f][0], n[f][1], n[f][2]};
        // Two axes across the face, so (u x v) points along the normal.
        const core::Vec3 u = std::abs(normal.y) > 0.5f ? core::Vec3{1, 0, 0} : core::Vec3{normal.z, 0, -normal.x};
        const core::Vec3 v = {normal.y * u.z - normal.z * u.y, normal.z * u.x - normal.x * u.z,
                              normal.x * u.y - normal.y * u.x};
        const uint16_t base = uint16_t(vertices.size());
        for (int c = 0; c < 4; ++c) {
            const float su = (c & 1) ? 1.0f : -1.0f, sv = (c & 2) ? 1.0f : -1.0f;
            const core::Vec3 p = (normal + u * su + v * sv) * half;
            vertices.push_back(vertex(p.x, p.y, p.z, normal.x, normal.y, normal.z, (su + 1) / 2, (sv + 1) / 2));
        }
        const uint16_t quad[6] = {0, 1, 2, 1, 3, 2};
        for (uint16_t q : quad) indices.push_back(uint16_t(base + q));
    }
    indexCount = uint32_t(indices.size());
    return device.createMesh(vertices, indices);
}

// A unit quad in x, y (z = 0), corners' UVs 0..1, facing -z.
gfx::MeshId quadMesh(gfx::Device& device) {
    std::vector<gfx::Vertex> vertices = {vertex(-1, -1, 0, 0, 0, -1, 0, 1), vertex(1, -1, 0, 0, 0, -1, 1, 1),
                                         vertex(-1, 1, 0, 0, 0, -1, 0, 0), vertex(1, 1, 0, 0, 0, -1, 1, 0)};
    return device.createMesh(vertices, {0, 2, 1, 1, 2, 3});
}

// A floor strip for the mipmap check: x -1..1, y 0, z 0..1 (away from the
// camera), its UVs tiled 4 across and 64 along.
gfx::MeshId floorMesh(gfx::Device& device) {
    std::vector<gfx::Vertex> vertices = {vertex(-1, 0, 0, 0, 1, 0, 0, 0), vertex(1, 0, 0, 0, 1, 0, 4, 0),
                                         vertex(-1, 0, 1, 0, 1, 0, 0, 64), vertex(1, 0, 1, 0, 1, 0, 4, 64)};
    return device.createMesh(vertices, {0, 2, 1, 1, 2, 3});
}

struct Scene {
    uint32_t cubeIndices = 0;
    gfx::MeshId cube = 0, quad = 0, floor = 0;
    // The mipmap check's textures (levelsTexture): RGBA8 64 x 64, BC1 64 x
    // 64, BC1 64 x 16, BC3 16 x 64.
    gfx::TextureId levels[4] = {};
    gfx::TextureId checker = 0, bc1 = 0, bc2 = 0, bc3 = 0, environment = 0;
    gfx::TextureId mirror = 0;  // white, alpha 0: Chrome shows only its environment
    gfx::TextureId renderTexture = 0, renderCube = 0;
};

// The first time each kind of draw is seen: how long draw() took (where a
// backend builds a pipeline, and the Vita compiles its shaders).
struct FirstDraws {
    std::vector<std::string> seen;
    void draw(gfx::Device& device, const gfx::DrawCall& call, const std::string& kind) {
        const bool first = std::find(seen.begin(), seen.end(), kind) == seen.end();
        const auto start = Clock::now();
        device.draw(call);
        if (!first) return;
        seen.push_back(kind);
        core::logInfo("first " + kind + ": " + std::to_string(int(millisecondsSince(start))) + " ms");
    }
};

gfx::DrawCall cubeCall(const Scene& scene, gfx::TextureId texture, gfx::Shading shading, core::Vec3 at, float angle) {
    gfx::DrawCall call;
    call.mesh = scene.cube;
    call.indexCount = scene.cubeIndices;
    call.texture = texture;
    call.shading = shading;
    call.model = core::Mat4::translation(at) * core::Mat4::rotationY(angle) * core::Mat4::rotationX(angle * 0.7f);
    return call;
}

// The scene's cubes, as the main frame and the render targets draw them.
void drawCubes(gfx::Device& device, FirstDraws& first, const Scene& scene, float t, bool main) {
    first.draw(device, cubeCall(scene, scene.checker, gfx::Shading::Textured, {-150, 60, 0}, t), "Textured RGBA8");
    first.draw(device, cubeCall(scene, scene.bc1, gfx::Shading::Textured, {0, 60, 0}, -t), "Textured BC1");
    first.draw(device, cubeCall(scene, scene.bc2, gfx::Shading::Unlit, {150, 60, 0}, t * 0.5f), "Unlit BC2");
    if (!main) return;
    gfx::DrawCall paint = cubeCall(scene, scene.bc3, gfx::Shading::Paint, {-150, -80, 0}, t * 0.8f);
    paint.tint[0] = 0.8f, paint.tint[1] = 0.1f, paint.tint[2] = 0.1f;
    first.draw(device, paint, "Paint (render cube reflected)");
    // A mirror: the render cube (the frame's environment map) as it is.
    gfx::DrawCall chrome = cubeCall(scene, scene.mirror, gfx::Shading::Chrome, {0, -80, 0}, -t * 0.6f);
    first.draw(device, chrome, "Chrome");
    gfx::DrawCall building = cubeCall(scene, scene.checker, gfx::Shading::Textured, {150, -80, 0}, t * 0.3f);
    building.environment = scene.environment;
    building.alpha = gfx::WrittenAlpha::Building;
    first.draw(device, building, "Textured, own cube map");
    // The mipmap check: four floor strips below the cubes, running away.
    for (int i = 0; i < 4; ++i) {
        gfx::DrawCall floor;
        floor.mesh = scene.floor;
        floor.indexCount = 6;
        floor.texture = scene.levels[i];
        floor.shading = gfx::Shading::Unlit;
        floor.doubleSided = true;
        floor.sampler.addressU = floor.sampler.addressV = gfx::AddressMode::Wrap;
        const float scale[16] = {50, 0, 0, 0, 0, 1, 0, 0, 0, 0, 6000, 0, 0, 0, 0, 1};
        floor.model = core::Mat4::translation({-195.0f + 130.0f * float(i), -190, -200}) * core::Mat4::fromArray(scale);
        first.draw(device, floor, "Mipmap floor");
    }
}

void run(int frames) {
    auto window = platform::createWindow("Engstrom gfxcheck", 960, 544);
    core::setLogFile(window->settingsFolder() + "gfxcheck.log");
    core::logInfo("gfxcheck: " + std::to_string(frames) + " frames");
    logMemory("start");

    auto start = Clock::now();
    auto device = gfx::createDevice(*window);
    core::logInfo("device: " + std::to_string(int(millisecondsSince(start))) + " ms");
#ifdef __vita__
    core::logInfo("clocks: cpu " + std::to_string(scePowerGetArmClockFrequency()) + ", bus " +
                  std::to_string(scePowerGetBusClockFrequency()) + ", gpu " +
                  std::to_string(scePowerGetGpuClockFrequency()) + ", gpu crossbar " +
                  std::to_string(scePowerGetGpuXbarClockFrequency()) + " MHz");
#endif
    logMemory("device made");

    Scene scene;
    start = Clock::now();
    const uint8_t white[4] = {235, 235, 235, 255}, grey[4] = {90, 90, 110, 255};
    scene.checker = checkerTexture(*device, 256, white, grey);
    scene.bc1 = blockTexture(*device, gfx::TextureFormat::BC1, 128, 0xF800, 0x001F);  // red, blue
    scene.bc2 = blockTexture(*device, gfx::TextureFormat::BC2, 128, 0x07E0, 0xFFE0);  // green, yellow
    scene.bc3 = blockTexture(*device, gfx::TextureFormat::BC3, 128, 0xFFFF, 0x8410);  // white, grey
    scene.environment = colourCube(*device, 64);
    scene.levels[0] = levelsTexture(*device, gfx::TextureFormat::RGBA8, 64, 64);
    scene.levels[1] = levelsTexture(*device, gfx::TextureFormat::BC1, 64, 64);
    scene.levels[2] = levelsTexture(*device, gfx::TextureFormat::BC1, 64, 16);
    scene.levels[3] = levelsTexture(*device, gfx::TextureFormat::BC3, 16, 64);
    scene.floor = floorMesh(*device);
    const uint8_t clear[4] = {255, 255, 255, 0};
    scene.mirror = device->createTexture(gfx::TextureFormat::RGBA8, {{1, 1, clear, 4}});
    scene.renderTexture = device->createRenderTexture(512, 256);
    scene.renderCube = device->createRenderCube(128);
    scene.cube = cubeMesh(*device, 45.0f, scene.cubeIndices);
    scene.quad = quadMesh(*device);
    core::logInfo("textures and meshes: " + std::to_string(int(millisecondsSince(start))) + " ms");
    logMemory("scene made");

    // Three phases of a third of the frames each, to see what each step
    // costs: A everything; B without the render texture's pass; C an empty
    // main frame (clear and present only). Each logs the average time of a
    // frame's steps, its first frames (pipelines being made) left out.
    struct Phase {
        const char* name;
        bool renderTargets;  // the cube and texture passes
        bool draws;          // the main frame's draws
    };
    const Phase phases[3] = {{"A all", true, true}, {"B no render texture", false, true}, {"C empty frame", false, false}};
    const int phaseFrames = std::max(1, frames / 3);
    enum Step { Targets, MainBegin, MainDraws, MainEnd, Total, Steps };
    const char* const stepNames[Steps] = {"render targets", "main begin (screen image, vsync)", "main draws",
                                          "main end (submit, present)", "frame"};
    double sums[Steps] = {}, worst = 0;
    int counted = 0;

    FirstDraws first;
    const auto runStart = Clock::now();
    for (int frame = 0; frame < frames; ++frame) {
        platform::InputState input;
        window->pollEvents(input);
        if (input.quitRequested || input.keyEscape) break;
        const Phase& phase = phases[std::min(2, frame / phaseFrames)];
        const auto frameStart = Clock::now();
        const float t = float(std::chrono::duration<double>(frameStart - runStart).count());
        double steps[Steps] = {};

        if (phase.renderTargets) {
            // One face of the render cube a frame, seen from the scene's middle.
            gfx::FrameParams cubeFrame;
            cubeFrame.target.cube = scene.renderCube;
            cubeFrame.target.face = frame % 6;
            const core::Vec3 dirs[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
            const core::Vec3 ups[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
            cubeFrame.view =
                core::Mat4::lookAt({0, 0, -200}, core::Vec3{0, 0, -200} + dirs[frame % 6], ups[frame % 6]);
            cubeFrame.cameraPosition = {0, 0, -200};
            cubeFrame.fovY = 1.5707963f;
            cubeFrame.clearColour[0] = 0.1f, cubeFrame.clearColour[1] = 0.3f, cubeFrame.clearColour[2] = 0.5f;
            if (device->beginFrame(cubeFrame)) {
                drawCubes(*device, first, scene, t, false);
                device->endFrame();
            }

            // The render texture: the cubes from above.
            gfx::FrameParams textureFrame;
            textureFrame.target.texture = scene.renderTexture;
            textureFrame.view = core::Mat4::lookAt({0, 500, -1}, {0, 0, 0}, {0, 1, 0});
            textureFrame.cameraPosition = {0, 500, -1};
            textureFrame.clearColour[0] = 0.3f, textureFrame.clearColour[1] = 0.1f,
            textureFrame.clearColour[2] = 0.1f;
            if (device->beginFrame(textureFrame)) {
                drawCubes(*device, first, scene, t, false);
                device->endFrame();
            }
        }
        steps[Targets] = millisecondsSince(frameStart);

        // The main frame.
        auto stepStart = Clock::now();
        gfx::FrameParams params;
        params.view = core::Mat4::lookAt({0, 0, -450}, {0, 0, 0}, {0, 1, 0});
        params.cameraPosition = {0, 0, -450};
        params.fovY = 0.9f;
        params.environmentMap = scene.renderCube;
        if (!device->beginFrame(params)) continue;
        steps[MainBegin] = millisecondsSince(stepStart);
        stepStart = Clock::now();
        if (phase.draws) {
            drawCubes(*device, first, scene, t, true);

            if (phase.renderTargets) {
                gfx::DrawCall screen;  // the render texture on a quad, top right
                screen.mesh = scene.quad;
                screen.indexCount = 6;
                screen.texture = scene.renderTexture;
                screen.shading = gfx::Shading::Unlit;
                screen.overlay = true;
                const float corner[16] = {0.25f, 0, 0, 0, 0, 0.2f, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
                screen.model = core::Mat4::translation({0.7f, 0.75f, 0}) * core::Mat4::fromArray(corner);
                first.draw(*device, screen, "Overlay (render texture)");
            }

            gfx::DrawCall flare;  // a flare that reads the depth buffer at the cubes' middle
            flare.mesh = scene.quad;
            flare.indexCount = 6;
            flare.shading = gfx::Shading::Unlit;
            flare.blend = gfx::BlendMode::Additive;
            flare.depthTest = false;
            flare.occlusion = true;
            flare.tint[0] = 1.0f, flare.tint[1] = 0.8f, flare.tint[2] = 0.3f, flare.tint[3] = 0.8f;
            const float size[16] = {30, 0, 0, 0, 0, 30, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            flare.model = core::Mat4::translation({0, 60, -60}) * core::Mat4::fromArray(size);
            first.draw(*device, flare, "Flare (depth occlusion)");
        }
        steps[MainDraws] = millisecondsSince(stepStart);
        stepStart = Clock::now();
        device->endFrame();
        steps[MainEnd] = millisecondsSince(stepStart);
        steps[Total] = millisecondsSince(frameStart);

        bool shot = false;
        if (frame == std::min(120, phaseFrames / 2)) {  // in phase A
            shot = true;
            const auto shotStart = Clock::now();
            gfx::Image image = device->captureFrame();
            // Opaque: the frame's alpha holds what the materials write for
            // the mirrors (gfx::WrittenAlpha), not coverage.
            for (size_t i = 3; i < image.rgba.size(); i += 4) image.rgba[i] = 255;
            const std::string path = window->settingsFolder() + "gfxcheck.png";
            const bool saved = !image.rgba.empty() && core::writePng(path, image.width, image.height, image.rgba);
            core::logInfo(std::string(saved ? "frame saved to " + path : "frame NOT saved") + " (" +
                          std::to_string(image.width) + "x" + std::to_string(image.height) + ", " +
                          std::to_string(int(millisecondsSince(shotStart))) + " ms)");
        }

        // The first frames of a phase make pipelines; the shot's frame waits.
        if (frame % phaseFrames >= 10 && !shot) {
            for (int i = 0; i < Steps; ++i) sums[i] += steps[i];
            worst = std::max(worst, steps[Total]);
            ++counted;
        }
        if (frame % phaseFrames == phaseFrames - 1 && counted > 0) {
            std::string line = std::string("phase ") + phase.name + ", " + std::to_string(counted) + " frames:";
            for (int i = 0; i < Steps; ++i) line += std::string(" ") + stepNames[i] + " " + std::to_string(sums[i] / counted).substr(0, 5) + " ms,";
            core::logInfo(line + " worst frame " + std::to_string(worst).substr(0, 5) + " ms");
            logMemory("now");
            for (double& sum : sums) sum = 0;
            worst = 0;
            counted = 0;
        }
    }
    core::logInfo("done");
}

} // namespace

int main(int argc, char** argv) {
    core::setDiagnostics(true);  // a developer tool: the log's diagnostics too
    int frames = 600;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--frames" && i + 1 < argc) frames = std::max(1, std::atoi(argv[++i]));
    }
    try {
        run(frames);
    } catch (const std::exception& e) {
        core::logError(std::string("gfxcheck: ") + e.what());
        return 1;
    }
    return 0;
}
