// vglcheck: Engstrom's own shaders through vitaGL, before a backend is built
// on it (docs/port/vita.md, "A draw's cost: vkvita against vitaGL").
//
// Reads the shaders as Cg (tools/vita/build_cgcheck.sh --shaders: vkvita's
// SPIR-V translation, each with a table of its uniforms' offsets) from
// ux0:data/vglcheck/, and appends to ux0:data/vglcheck/results.txt:
//  - SDL3 (VitaSDK's) started beside vitaGL: video, a window, gamepads, audio;
//  - each shader's compile time;
//  - the conventions, read from the displayed frame: where a quad lands for
//    a matrix uploaded raw or as a matrix, whether depth in 0..w works with
//    and without remapping z to -w..w, a cube map face as a render target;
//  - where a frame's time goes: 500 draws of 60 triangles for each pair of
//    shaders (trivial or ours) and quad size, CPU and GPU apart.

#include <SDL3/SDL.h>
#include <psp2/display.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <vitaGL.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

const char* const kFolder = "ux0:data/vglcheck/";
FILE* results = nullptr;

void note(const char* format, ...) {
    va_list args;
    va_start(args, format);
    vfprintf(results, format, args);
    va_end(args);
    fputc('\n', results);
    fflush(results);
}

uint64_t now() {
    return sceKernelGetProcessTimeWide();
}

std::string readText(const std::string& name) {
    FILE* f = fopen((kFolder + name).c_str(), "rb");
    if (!f) return {};
    std::string text;
    char buffer[4096];
    size_t n;
    while ((n = fread(buffer, 1, sizeof buffer, f)) > 0) text.append(buffer, n);
    fclose(f);
    return text;
}

// As src/gfx/sdl_gpu/device_sdl_gpu.cpp has them.
struct VertexUniforms {
    float modelViewProjection[16];
    float model[16];
    float options[4];
    float uvTransform[4];
    float sway[4][4];
    float swayWeights[4];
    float viewProjection[16];
    float spriteX[4];
    float spriteY[4];
    float frameSize[4];
    float cornerColours[4][4];
};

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
    float clipEllipse[4];
    float treeDiffuse[4];
    float treeAmbient[4];
    float cloudU[4];
    float cloudV[4];
    float cloudOn[4];
    float water[4];
    float waterFrame[4];
    float writtenAlpha[4];
    float roadNight[4];
};

// A uniform of a translated shader: where it is in the stage's struct.
struct Uniform {
    std::string name;
    uint32_t offset = 0;
    uint32_t floats = 4;
    bool matrix = false;
    bool vertex = false;
    bool perDraw = false;  // changes every draw (the rest: once a frame)
    GLint at = -1;
};

struct Sampler {
    std::string name;
    int unit = 0;
};

// The uniform table vkvita writes at the top of each shader
// ("/* uniform NAME <- set S binding B +OFFSET [stride N] */") with the
// declarations' sizes, and the samplers' units.
void parse(const std::string& text, bool vertex, std::vector<Uniform>& uniforms, std::vector<Sampler>& samplers) {
    size_t at = 0;
    while ((at = text.find("/* uniform ", at)) != std::string::npos) {
        Uniform u;
        size_t nameEnd = text.find(' ', at + 11);
        u.name = text.substr(at + 11, nameEnd - (at + 11));
        size_t plus = text.find('+', nameEnd);
        u.offset = uint32_t(strtoul(text.c_str() + plus + 1, nullptr, 10));
        u.vertex = vertex;
        // Its declaration: "uniform float4x4 NAME;" or "uniform float4 NAME[N];".
        std::string decl4x4 = "uniform float4x4 " + u.name + ";";
        std::string decl4 = "uniform float4 " + u.name;
        if (text.find(decl4x4) != std::string::npos) {
            u.floats = 16;
            u.matrix = true;
        } else {
            size_t d = text.find(decl4 + "[");
            if (d != std::string::npos) u.floats = 4 * uint32_t(strtoul(text.c_str() + d + decl4.size() + 1, nullptr, 10));
        }
        static const char* const perDraw[] = {"modelViewProjection", "_model", "vertexOptions", "uvTransform",
                                              "_tint", "FragmentUniforms_options", "cornerColours"};
        for (const char* p : perDraw)
            if (u.name.find(p) != std::string::npos) u.perDraw = true;
        uniforms.push_back(u);
        at = nameEnd;
    }
    // The Vita's own shaders (src/gfx/vitagl/shaders) have no table: their
    // uniforms are named as FragmentUniforms' fields.
    if (!vertex && text.find("/* uniform ") == std::string::npos) {
        static const struct {
            const char* name;
            uint32_t offset;
        } fields[] = {{"tint", 0},         {"lightDirection", 16}, {"options", 32},      {"cameraPosition", 48},
                      {"glassFresnel", 64}, {"glassFade", 80},     {"paintMetallic", 96}, {"paintPearl", 112},
                      {"ambient", 128},     {"atmosphereLight", 144}, {"atmosphereDir", 192}, {"fogColour", 240},
                      {"fogParams", 256},   {"secondUvScale", 272}, {"clipEllipse", 288}, {"treeDiffuse", 304},
                      {"treeAmbient", 320}, {"cloudU", 336},       {"cloudV", 352},      {"cloudOn", 368},
                      {"water", 384},       {"waterFrame", 400},   {"writtenAlpha", 416}, {"roadNight", 432}};
        for (const auto& f : fields) {
            const std::string decl = std::string("uniform float4 ") + f.name;
            size_t d = text.find(decl);
            if (d == std::string::npos) continue;
            char next = text[d + decl.size()];
            if (next != ';' && next != '[' && next != ' ') continue;
            Uniform u;
            u.name = f.name;
            u.offset = f.offset;
            if (next == '[') u.floats = 4 * uint32_t(strtoul(text.c_str() + d + decl.size() + 1, nullptr, 10));
            u.perDraw = u.name == "tint";
            uniforms.push_back(u);
        }
    }
    at = 0;
    while ((at = text.find("uniform sampler", at)) != std::string::npos) {
        size_t nameStart = text.find(' ', at + 15) + 1;
        size_t nameEnd = text.find_first_of(" :;", nameStart);
        Sampler s;
        s.name = text.substr(nameStart, nameEnd - nameStart);
        size_t unit = text.find("TEXUNIT", nameEnd);
        s.unit = int(strtol(text.c_str() + unit + 7, nullptr, 10));
        samplers.push_back(s);
        at = nameEnd;
    }
}

GLuint compile(GLenum kind, const std::string& source, const char* name) {
    GLuint shader = glCreateShader(kind);
    const char* text = source.c_str();
    GLint length = GLint(source.size());
    glShaderSource(shader, 1, &text, &length);
    uint64_t t0 = now();
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    char log[512] = "";
    GLsizei logLength = 0;
    glGetShaderInfoLog(shader, sizeof log, &logLength, log);
    note("compile %s: %s in %.0f ms%s%s", name, ok ? "ok" : "FAILED", (now() - t0) / 1000.0, logLength ? ": " : "",
         log);
    return ok ? shader : 0;
}

struct Program {
    std::string name;
    GLuint id = 0;
    std::vector<Uniform> uniforms;
};

// The attribute names of a vertex shader's main ("NAME : ATTRn").
std::vector<std::pair<std::string, int>> attributes(const std::string& text) {
    std::vector<std::pair<std::string, int>> out;
    size_t at = 0;
    while ((at = text.find(": ATTR", at)) != std::string::npos) {
        size_t end = text.rfind(' ', at - 1);
        size_t start = text.rfind(' ', end - 1) + 1;
        out.push_back({text.substr(start, end - start), int(strtol(text.c_str() + at + 6, nullptr, 10))});
        at += 6;
    }
    return out;
}

bool link(Program& p, GLuint vs, GLuint fs, const std::string& vertexText, const std::vector<Uniform>& uniforms,
          const std::vector<Sampler>& samplers) {
    if (!vs || !fs) return false;
    p.id = glCreateProgram();
    glAttachShader(p.id, vs);
    glAttachShader(p.id, fs);
    for (const auto& [name, index] : attributes(vertexText)) glBindAttribLocation(p.id, index, name.c_str());
    glLinkProgram(p.id);
    GLint ok = 0;
    glGetProgramiv(p.id, GL_LINK_STATUS, &ok);
    if (!ok) {
        note("link %s: FAILED", p.name.c_str());
        return false;
    }
    glUseProgram(p.id);
    std::string where;
    for (const auto& [name, index] : attributes(vertexText))
        where += " " + std::to_string(index) + "->" + std::to_string(glGetAttribLocation(p.id, name.c_str()));
    int found = 0;
    for (Uniform u : uniforms) {
        u.at = glGetUniformLocation(p.id, u.name.c_str());
        if (u.at >= 0) ++found;
        p.uniforms.push_back(u);
    }
    for (const Sampler& s : samplers) glUniform1i(glGetUniformLocation(p.id, s.name.c_str()), s.unit);
    note("link %s: ok, %d of %d uniforms found, attributes%s", p.name.c_str(), found, int(uniforms.size()),
         where.c_str());
    return true;
}

// The stage structs' bytes, for a uniform's offset.
VertexUniforms vu;
FragmentUniforms fu;

void setUniforms(const Program& p, bool all, bool asMatrix) {
    for (const Uniform& u : p.uniforms) {
        if (u.at < 0 || (!all && !u.perDraw)) continue;
        const float* data = reinterpret_cast<const float*>(
            (u.vertex ? reinterpret_cast<const uint8_t*>(&vu) : reinterpret_cast<const uint8_t*>(&fu)) + u.offset);
        if (u.matrix && asMatrix)
            glUniformMatrix4fv(u.at, 1, GL_FALSE, data);
        else
            glUniform4fv(u.at, GLsizei(u.floats / 4), data);
    }
}

// The displayed frame's pixel (x right, y down from the top left), after the
// frame just swapped is on screen.
uint32_t screenPixel(int x, int y) {
    SceDisplayFrameBuf fb{};
    fb.size = sizeof fb;
    sceDisplayWaitVblankStart();
    sceDisplayWaitVblankStart();
    if (sceDisplayGetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME) < 0 || !fb.base) return 0xdeadbeef;
    return static_cast<const uint32_t*>(fb.base)[y * int(fb.pitch) + x];
}

// Row-major, column vectors (core::Mat4): scale s, then move by (x, y, z).
void placeQuad(float s, float x, float y, float z) {
    float m[16] = {s, 0, 0, x, 0, s, 0, y, 0, 0, 1, z, 0, 0, 0, 1};
    memcpy(vu.modelViewProjection, m, sizeof m);
    memcpy(vu.model, m, sizeof m);
}

void defaults() {
    memset(&vu, 0, sizeof vu);
    memset(&fu, 0, sizeof fu);
    placeQuad(1, 0, 0, 0.5f);
    vu.uvTransform[0] = vu.uvTransform[1] = 1;
    for (float& t : fu.tint) t = 1;
    fu.lightDirection[1] = -1;
    fu.ambient[0] = fu.ambient[1] = fu.ambient[2] = 1;
    fu.secondUvScale[0] = fu.secondUvScale[1] = 1;
    fu.treeDiffuse[0] = fu.treeDiffuse[1] = fu.treeDiffuse[2] = 1;
    fu.water[2] = fu.water[3] = 1;
}

const char* describe(uint32_t pixel, uint32_t clear) {
    static char text[64];
    if (pixel == clear) return "clear";
    snprintf(text, sizeof text, "%08x", (unsigned)pixel);
    return text;
}

}  // namespace

int main(int, char**) {
    sceIoMkdir("ux0:data/vglcheck", 0777);
    results = fopen("ux0:data/vglcheck/results.txt", "a");
    if (!results) return 1;
    note("vglcheck start");

    // SDL3 beside vitaGL, as the game would have it.
    bool sdl = SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_AUDIO);
    note("SDL_Init: %s %s", sdl ? "ok" : "FAILED", sdl ? "" : SDL_GetError());
    SDL_Window* window = SDL_CreateWindow("vglcheck", 960, 544, 0);
    note("SDL_CreateWindow: %s %s", window ? "ok" : "FAILED", window ? "" : SDL_GetError());
    int pads = 0;
    SDL_free(SDL_GetGamepads(&pads));
    note("gamepads: %d", pads);
    SDL_AudioSpec spec{SDL_AUDIO_S16, 2, 48000};
    SDL_AudioStream* audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    note("audio stream: %s %s", audio ? "ok" : "FAILED", audio ? "" : SDL_GetError());

    // Returns GL_FALSE here although everything after works (2026-11-29).
    bool gl = vglInitExtended(0, 960, 544, 16 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE);
    note("vglInitExtended: %s", gl ? "true" : "false");

    // The shaders.
    const std::string vertexText = readText("ModelVertex.cg");
    if (vertexText.empty()) {
        note("ModelVertex.cg missing; copy build/tools/cg-all/*.cg to ux0:data/vglcheck/");
        return 0;
    }
    std::string remappedText = vertexText;
    {
        const std::string a = "stage_output_io_8 = io_8;";
        size_t at = remappedText.find(a);
        if (at != std::string::npos)
            remappedText.replace(at, a.size(),
                                 "stage_output_io_8 = float4(io_8.x, io_8.y, io_8.z * 2.0f - io_8.w, io_8.w);");
        else
            note("no io_8 in the vertex shader: remapping skipped");
    }
    std::vector<Uniform> vertexUniforms;
    std::vector<Sampler> vertexSamplers;
    parse(vertexText, true, vertexUniforms, vertexSamplers);
    GLuint vs = compile(GL_CG_VERTEX_SHADER_EXT, vertexText, "ModelVertex");
    GLuint vsRemapped = compile(GL_CG_VERTEX_SHADER_EXT, remappedText, "ModelVertex (z remapped)");

    // Textured, Paint, Unlit, Tarmac, Tree (gfx::Shading 0, 1, 4, 6, 7).
    const int kinds[] = {0, 1, 4, 6, 7};
    std::vector<Program> programs;
    Program unlit, unlitRemapped;
    // Each fragment shader with its own uniforms and samplers, for section 4.
    struct Fragment {
        GLuint shader = 0;
        std::vector<Uniform> uniforms;
        std::vector<Sampler> samplers;
    };
    Fragment fragments[16];  // 0..12 the translated kinds, 13.. the Vita's own (section 4)
    for (int kind : kinds) {
        std::string name = "ModelFragment" + std::to_string(kind);
        std::string text = readText(name + ".cg");
        std::vector<Uniform> uniforms = vertexUniforms;
        std::vector<Sampler> samplers;
        parse(text, false, uniforms, samplers);
        GLuint fs = compile(GL_CG_FRAGMENT_SHADER_EXT, text, name.c_str());
        fragments[kind].shader = fs;
        fragments[kind].uniforms.assign(uniforms.begin() + vertexUniforms.size(), uniforms.end());
        fragments[kind].samplers = samplers;
        Program p;
        p.name = name;
        if (link(p, vs, fs, vertexText, uniforms, samplers)) programs.push_back(p);
        if (kind == 4) {
            unlit = p;
            unlitRemapped.name = name + " (z remapped)";
            link(unlitRemapped, vsRemapped, fs, remappedText, uniforms, samplers);
        }
    }
    if (programs.empty() || !unlit.id) {
        note("no programs; stopping");
        fclose(results);
        sceKernelExitProcess(0);
    }

    // The mesh: gfx::Vertex (44 bytes), a 6 x 6 grid over 0..1, 60 triangles.
    struct Vertex {
        float position[3], normal[3];
        uint8_t colour[4];
        float uv[2], uv2[2];
    };
    const int grid = 6;
    std::vector<Vertex> vertices;
    for (int y = 0; y < grid; y++)
        for (int x = 0; x < grid; x++) {
            float u = x / float(grid - 1), v = y / float(grid - 1);
            vertices.push_back({{u, v, 0}, {0, 0, 1}, {255, 255, 255, 255}, {u, v}, {u, v}});
        }
    std::vector<uint16_t> indices;
    for (int y = 0; y < grid - 1; y++)
        for (int x = 0; x < grid - 1; x++) {
            uint16_t a = uint16_t(y * grid + x), b = a + 1, c = a + grid, d = c + 1;
            for (uint16_t i : {a, b, c, b, d, c}) indices.push_back(i);
        }
    indices.resize(60 * 3);
    GLuint buffers[2];
    glGenBuffers(2, buffers);
    glBindBuffer(GL_ARRAY_BUFFER, buffers[0]);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(vertices.size() * sizeof(Vertex)), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(indices.size() * 2), indices.data(), GL_STATIC_DRAW);
    for (int i = 0; i < 5; i++) glEnableVertexAttribArray(i);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 44, (void*)0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 44, (void*)12);
    glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, 44, (void*)24);
    glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, 44, (void*)28);
    glVertexAttribPointer(4, 2, GL_FLOAT, GL_FALSE, 44, (void*)36);
    const GLsizei indexCount = GLsizei(indices.size());

    // Textures: 300 of 64 x 64, white first; a cube for unit 2.
    const int textureCount = 300;
    std::vector<GLuint> textures(textureCount);
    glGenTextures(textureCount, textures.data());
    std::vector<uint8_t> pixels(64 * 64 * 4);
    for (int t = 0; t < textureCount; t++) {
        for (int i = 0; i < 64 * 64; i++) {
            pixels[i * 4 + 0] = t ? uint8_t(t * 37 + (i & 63)) : 255;
            pixels[i * 4 + 1] = t ? uint8_t(t * 91 + (i >> 6)) : 255;
            pixels[i * 4 + 2] = t ? uint8_t(t * 13) : 255;
            pixels[i * 4 + 3] = 255;
        }
        glBindTexture(GL_TEXTURE_2D, textures[t]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }
    GLuint cube;
    glGenTextures(1, &cube);
    glBindTexture(GL_TEXTURE_CUBE_MAP, cube);
    for (int face = 0; face < 6; face++) {
        for (int i = 0; i < 64 * 64; i++) {
            pixels[i * 4 + 0] = uint8_t(40 * face);
            pixels[i * 4 + 1] = 128;
            pixels[i * 4 + 2] = 128;
            pixels[i * 4 + 3] = 255;
        }
        glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, 0, GL_RGBA, 64, 64, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                     pixels.data());
    }
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    const auto bindAll = [&](int a, int b) {
        GLuint units[6] = {textures[a], textures[b], cube, textures[5], textures[6], textures[7]};
        for (int u = 5; u >= 0; u--) {
            glActiveTexture(GL_TEXTURE0 + u);
            glBindTexture(u == 2 ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D, units[u]);
        }
    };

    // Conventions, read from the screen. Clear: dark blue.
    const uint32_t clear = 0xff400000;  // A8B8G8R8: blue 0x40
    glClearColor(0, 0, 0.25f, 1);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDisable(GL_CULL_FACE);
    const auto frameOf = [&](const Program& p, bool asMatrix, auto&& draws) {
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glUseProgram(p.id);
        bindAll(0, 0);
        draws(asMatrix);
        vglSwapBuffers(GL_FALSE);
    };
    // 1. A quad scaled to a quarter and moved to x, y 0.5..0.75 (up = +y):
    //    the top right quarter of the screen, at (780, 102).
    for (int asMatrix = 0; asMatrix < 2; asMatrix++) {
        frameOf(unlit, asMatrix, [&](bool m) {
            defaults();
            placeQuad(0.25f, 0.5f, 0.5f, 0.5f);
            setUniforms(unlit, true, m);
            glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_SHORT, (void*)0);
        });
        const int px[][2] = {{780, 102}, {780, 442}, {180, 102}, {180, 442}};
        const char* names[] = {"top right", "bottom right", "top left", "bottom left"};
        std::string seen;
        for (int i = 0; i < 4; i++)
            seen += std::string(" ") + names[i] + "=" + describe(screenPixel(px[i][0], px[i][1]), clear);
        note("quad at top right, matrix %s:%s", asMatrix ? "as a matrix" : "raw", seen.c_str());
    }
    // 2. Depth in 0..w: red at z 0.3, then green at 0.6 over it, LESS. Red
    //    should stay; then green at 0.1 should win.
    for (int remapped = 0; remapped < 2; remapped++) {
        const Program& p = remapped ? unlitRemapped : unlit;
        if (!p.id) continue;
        frameOf(p, false, [&](bool) {
            defaults();
            placeQuad(1.0f, -0.5f, -0.5f, 0.3f);
            fu.tint[1] = fu.tint[2] = 0;
            setUniforms(p, true, false);
            glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_SHORT, (void*)0);
            defaults();
            placeQuad(1.0f, -0.5f, -0.5f, 0.6f);
            fu.tint[0] = fu.tint[2] = 0;
            setUniforms(p, true, false);
            glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_SHORT, (void*)0);
            // A second pair to the left: red at 0.3, green at 0.1.
            defaults();
            placeQuad(0.4f, -0.9f, -0.2f, 0.3f);
            fu.tint[1] = fu.tint[2] = 0;
            setUniforms(p, true, false);
            glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_SHORT, (void*)0);
            defaults();
            placeQuad(0.4f, -0.9f, -0.2f, 0.1f);
            fu.tint[0] = fu.tint[2] = 0;
            setUniforms(p, true, false);
            glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_SHORT, (void*)0);
        });
        note("depth%s: red 0.3 then green 0.6 shows %s; red 0.3 then green 0.1 shows %s",
             remapped ? " (z remapped)" : "", describe(screenPixel(480, 272), clear),
             describe(screenPixel(140, 272), clear));
    }

    // 3. Cube faces as render targets: each face attached and cleared to its
    //    own colour (red = 40 x face), then each direction sampled.
    {
        GLuint fbo;
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        std::string statuses;
        for (int face = 0; face < 6; face++) {
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + face, cube,
                                   0);
            char s[16];
            snprintf(s, sizeof s, " %04x", (unsigned)glCheckFramebufferStatus(GL_FRAMEBUFFER));
            statuses += s;
            glViewport(0, 0, 64, 64);
            glClearColor(40 * face / 255.0f, 1, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, 960, 544);
        glClearColor(0, 0, 0.25f, 1);
        note("cube faces' framebuffer status:%s (complete %04x)", statuses.c_str(), (unsigned)GL_FRAMEBUFFER_COMPLETE);
        static const char* cubeVertex =
            "void main(float3 aPos : ATTR0, float4 out pos : POSITION) {\n"
            "    pos = float4(aPos.xy * 2.0 - 1.0, 0.5, 1.0);\n"
            "}\n";
        static const char* cubeFragment =
            "float4 main(uniform samplerCUBE cube : TEXUNIT0, uniform float4 direction) : COLOR {\n"
            "    return texCUBE(cube, direction.xyz);\n"
            "}\n";
        GLuint cv = compile(GL_CG_VERTEX_SHADER_EXT, cubeVertex, "cube check vertex");
        GLuint cf = compile(GL_CG_FRAGMENT_SHADER_EXT, cubeFragment, "cube check fragment");
        if (cv && cf) {
            GLuint p = glCreateProgram();
            glAttachShader(p, cv);
            glAttachShader(p, cf);
            glBindAttribLocation(p, 0, "aPos");
            glLinkProgram(p);
            glUseProgram(p);
            GLint direction = glGetUniformLocation(p, "direction");
            const float dirs[6][4] = {{1, 0, 0, 0}, {-1, 0, 0, 0}, {0, 1, 0, 0},
                                      {0, -1, 0, 0}, {0, 0, 1, 0}, {0, 0, -1, 0}};
            const char* names[6] = {"+X", "-X", "+Y", "-Y", "+Z", "-Z"};
            std::string seen;
            for (int i = 0; i < 6; i++) {
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_CUBE_MAP, cube);
                glUniform4fv(direction, 1, dirs[i]);
                glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_SHORT, (void*)0);
                vglSwapBuffers(GL_FALSE);
                uint32_t px = screenPixel(480, 272);
                char s[48];
                snprintf(s, sizeof s, " %s=face %d (%08x)", names[i], int((px & 0xff) + 20) / 40, (unsigned)px);
                seen += s;
            }
            note("cube sampled (face = the one rendered to; want +X=0 ... -Z=5):%s", seen.c_str());
        }
    }

    // 4. Where a frame's time goes: 500 draws of 60 triangles, one program,
    //    per-draw uniforms, for each pair of shaders and quad size. Issuing
    //    is the CPU's; "GPU tail" what glFinish then waits; frame with the
    //    swap.
    static const char* trivialVertex =
        "void main(float3 aPos : ATTR0, float2 aUv : ATTR3, uniform float4x4 mvp,\n"
        "          out float4 pos : POSITION, out float3 t0 : TEXCOORD0, out float4 t1 : TEXCOORD1,\n"
        "          out float2 t2 : TEXCOORD2, out float3 t3 : TEXCOORD3, out float2 t4 : TEXCOORD4,\n"
        "          out float4 t5 : TEXCOORD5, out float t6 : TEXCOORD6) {\n"
        "    pos = mul(mvp, float4(aPos, 1.0));\n"
        "    t0 = float3(0.0, 1.0, 0.0); t1 = float4(1.0, 1.0, 1.0, 1.0); t2 = aUv; t3 = aPos;\n"
        "    t4 = aUv; t5 = pos; t6 = 0.0;\n"
        "}\n";
    static const char* trivialFragment =
        "float4 main(float2 uv : TEXCOORD2, uniform sampler2D tex : TEXUNIT0) : COLOR {\n"
        "    return tex2D(tex, uv);\n"
        "}\n";
    GLuint tvs = compile(GL_CG_VERTEX_SHADER_EXT, trivialVertex, "trivial vertex");
    GLuint tfs = compile(GL_CG_FRAGMENT_SHADER_EXT, trivialFragment, "trivial fragment");
    std::vector<Uniform> trivialVertexUniforms(1);
    trivialVertexUniforms[0].name = "mvp";
    trivialVertexUniforms[0].floats = 16;
    trivialVertexUniforms[0].vertex = true;
    trivialVertexUniforms[0].perDraw = true;
    std::vector<Sampler> trivialSamplers(1);
    trivialSamplers[0].name = "tex";
    const std::string trivialVertexText = trivialVertex;

    struct Pair {
        std::string name;
        Program program;
    };
    const auto pair = [&](const char* name, bool modelVertex, int kind) {
        Pair p;
        p.name = name;
        p.program.name = name;
        std::vector<Uniform> uniforms = modelVertex ? vertexUniforms : trivialVertexUniforms;
        std::vector<Sampler> samplers = trivialSamplers;
        GLuint fs = tfs;
        if (kind >= 0) {
            uniforms.insert(uniforms.end(), fragments[kind].uniforms.begin(), fragments[kind].uniforms.end());
            samplers = fragments[kind].samplers;
            fs = fragments[kind].shader;
        }
        link(p.program, modelVertex ? vs : tvs, fs, modelVertex ? vertexText : trivialVertexText, uniforms, samplers);
        return p;
    };
    // The Vita's own fragment shaders (src/gfx/vitagl/shaders), as 13, 14, 15.
    const char* const vitaShaders[] = {"vita_unlit.cg", "vita_textured.cg", "vita_tarmac.cg"};
    for (int i = 0; i < 3; i++) {
        std::string text = readText(vitaShaders[i]);
        if (text.empty()) {
            note("%s missing", vitaShaders[i]);
            continue;
        }
        std::vector<Sampler> samplers;
        parse(text, false, fragments[13 + i].uniforms, samplers);
        fragments[13 + i].samplers = samplers;
        fragments[13 + i].shader = compile(GL_CG_FRAGMENT_SHADER_EXT, text, vitaShaders[i]);
    }
    std::vector<Pair> pairs;
    pairs.push_back(pair("trivial + trivial", false, -1));
    pairs.push_back(pair("model vertex + trivial", true, -1));
    pairs.push_back(pair("trivial + Unlit", false, 4));
    pairs.push_back(pair("model vertex + Unlit", true, 4));
    pairs.push_back(pair("model vertex + Textured", true, 0));
    pairs.push_back(pair("model vertex + Tarmac", true, 6));
    pairs.push_back(pair("model vertex + Tree", true, 7));
    pairs.push_back(pair("model vertex + Vita Unlit", true, 13));
    pairs.push_back(pair("model vertex + Vita Textured", true, 14));
    pairs.push_back(pair("model vertex + Vita Tarmac", true, 15));

    struct Case {
        int pair;
        float scale;  // the quad's side, of the screen's half
    };
    // The translated shaders against the Vita's own, small and large quads.
    const Case cases[] = {{0, 0.06f}, {3, 0.06f}, {7, 0.06f}, {3, 0.2f}, {7, 0.2f}, {4, 0.06f}, {8, 0.06f},
                          {4, 0.2f},  {8, 0.2f},  {5, 0.06f}, {9, 0.06f}, {5, 0.2f}, {9, 0.2f}};
    const int draws = 500;
    defaults();
    for (const Case& c : cases) {
        const Program& p = pairs[c.pair].program;
        if (!p.id) continue;
        glUseProgram(p.id);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        setUniforms(p, true, false);
        uint64_t issue = 0, tail = 0, whole = 0;
        int counted = 0;
        uint64_t frameStart = now();
        for (int frame = 0; frame < 50; frame++) {
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            bindAll(0, 0);
            uint64_t t0 = now();
            for (int d = 0; d < draws; d++) {
                placeQuad(c.scale, -0.95f + (d % 50) * 0.038f, -0.95f + (d / 50 % 10) * 0.18f, 0.5f);
                fu.tint[0] = float(d & 7) / 7.0f;
                setUniforms(p, false, false);
                glActiveTexture(GL_TEXTURE1);
                glBindTexture(GL_TEXTURE_2D, textures[(d * 7 + 3) % textureCount]);
                glActiveTexture(GL_TEXTURE0);
                glBindTexture(GL_TEXTURE_2D, textures[d % textureCount]);
                glDrawElements(GL_TRIANGLES, indexCount, GL_UNSIGNED_SHORT, (void*)0);
            }
            uint64_t t1 = now();
            glFinish();
            uint64_t t2 = now();
            vglSwapBuffers(GL_FALSE);
            uint64_t t3 = now();
            if (frame >= 10) {
                issue += t1 - t0;
                tail += t2 - t1;
                whole += t3 - frameStart;
                counted++;
            }
            frameStart = t3;
        }
        const float side = c.scale * 0.5f;
        note("%s, quads %.0f x %.0f px: issuing %.2f us a draw, GPU tail %.1f ms, frame %.1f ms",
             pairs[c.pair].name.c_str(), side * 960, side * 544, double(issue) / counted / draws,
             tail / 1000.0 / counted, whole / 1000.0 / counted);
    }
    note("done");
    fclose(results);
    sceKernelExitProcess(0);
    return 0;
}
