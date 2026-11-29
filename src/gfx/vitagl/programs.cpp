#include "gfx/vitagl/programs.h"

#include "core/log.h"

#include <vitaGL.h>
#include <vitashark.h>

#include <chrono>
#include <cstddef>
#include <cstring>

namespace gfx::vitagl {

namespace {

// The shaders' sources (src/gfx/vitagl/shaders/*.cg), put in by the build
// (src/gfx/CMakeLists.txt): kModelVertexCg, kModelFragmentCg, kPresentCg.
#include "vitagl_shaders.inc"

// Every uniform a program may have: its name in the shaders, its stage
// (0 vertex, 1 fragment, 2 present) and place in that stage's struct.
struct Field {
    const char* name;
    uint8_t stage;
    uint16_t offset;  // floats
    uint16_t floats;
};
#define ENGSTROM_FIELD(stage, type, field) \
    Field { #field, stage, uint16_t(offsetof(type, field) / 4), uint16_t(sizeof(type::field) / 4) }
const Field kFields[] = {
    ENGSTROM_FIELD(0, VertexUniforms, modelViewProjection),
    ENGSTROM_FIELD(0, VertexUniforms, model),
    ENGSTROM_FIELD(0, VertexUniforms, vertexOptions),
    ENGSTROM_FIELD(0, VertexUniforms, uvTransform),
    ENGSTROM_FIELD(0, VertexUniforms, sway),
    ENGSTROM_FIELD(0, VertexUniforms, swayWeights),
    ENGSTROM_FIELD(0, VertexUniforms, viewProjection),
    ENGSTROM_FIELD(0, VertexUniforms, spriteX),
    ENGSTROM_FIELD(0, VertexUniforms, spriteY),
    ENGSTROM_FIELD(0, VertexUniforms, cornerColours),
    ENGSTROM_FIELD(0, VertexUniforms, frame),
    ENGSTROM_FIELD(1, FragmentUniforms, tint),
    ENGSTROM_FIELD(1, FragmentUniforms, lightDirection),
    ENGSTROM_FIELD(1, FragmentUniforms, cameraPosition),
    ENGSTROM_FIELD(1, FragmentUniforms, ambient),
    ENGSTROM_FIELD(1, FragmentUniforms, atmosphereLight),
    ENGSTROM_FIELD(1, FragmentUniforms, atmosphereDir),
    ENGSTROM_FIELD(1, FragmentUniforms, fogColour),
    ENGSTROM_FIELD(1, FragmentUniforms, fogParams),
    ENGSTROM_FIELD(1, FragmentUniforms, glassFresnel),
    ENGSTROM_FIELD(1, FragmentUniforms, glassFade),
    ENGSTROM_FIELD(1, FragmentUniforms, paintMetallic),
    ENGSTROM_FIELD(1, FragmentUniforms, paintPearl),
    ENGSTROM_FIELD(1, FragmentUniforms, secondUvScale),
    ENGSTROM_FIELD(1, FragmentUniforms, clipEllipse),
    ENGSTROM_FIELD(1, FragmentUniforms, frameSize),
    ENGSTROM_FIELD(1, FragmentUniforms, treeDiffuse),
    ENGSTROM_FIELD(1, FragmentUniforms, treeAmbient),
    ENGSTROM_FIELD(1, FragmentUniforms, cloudU),
    ENGSTROM_FIELD(1, FragmentUniforms, cloudV),
    ENGSTROM_FIELD(1, FragmentUniforms, cloudOn),
    ENGSTROM_FIELD(1, FragmentUniforms, water),
    ENGSTROM_FIELD(1, FragmentUniforms, waterFrame),
    ENGSTROM_FIELD(1, FragmentUniforms, roadNight),
    ENGSTROM_FIELD(1, FragmentUniforms, alphaRules),
    ENGSTROM_FIELD(1, FragmentUniforms, environmentInset),
    ENGSTROM_FIELD(2, PresentUniforms, ramp),
};
#undef ENGSTROM_FIELD

// The samplers' texture units (the shaders' TEXUNITn).
const char* const kSamplers[] = {"albedoTexture", "secondTexture", "environmentTexture",
                                 "detailTexture", "cloudTexture",  "reflectionTexture"};

// gfx::Vertex's attributes, in order (model_vertex.cg's inputs).
const char* const kAttributes[] = {"position", "normal", "colour", "uv", "uv2"};

// What the console's compiler says about a shader: vitaGL keeps its messages
// to itself, so a failed shader is compiled again through vitashark (which
// vitaGL has started) with a log callback.
std::string* collected = nullptr;

void collect(const char* message, shark_log_level level, int line) {
    if (!collected) return;
    *collected += std::string("\n  ") + (level == SHARK_LOG_ERROR ? "error" : "warning") + " line " +
                  std::to_string(line) + ": " + message;
}

std::string compilerMessages(unsigned kind, const std::string& source) {
    std::string messages;
    collected = &messages;
    shark_install_log_cb(collect);
    shark_set_warnings_level(SHARK_WARN_SILENT);
    uint32_t size = 0;
    shark_compile_shader_extended(source.c_str(), &size,
                                  kind == GL_CG_VERTEX_SHADER_EXT ? SHARK_VERTEX_SHADER : SHARK_FRAGMENT_SHADER,
                                  SHARK_OPT_FAST, 1, 0, 1);
    shark_clear_output();
    collected = nullptr;
    return messages.empty() ? " (no messages)" : messages;
}

// Whether n floats hold the same values (NaN, as last_ starts, never does).
// Compared as floats: newlib's memcmp goes a byte at a time.
bool same(const float* a, const float* b, int n) {
    for (int i = 0; i < n; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

double millisecondsSince(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

std::string ModelVariant::name() const {
    std::string n = "model " + std::to_string(kind);
    if (alphaTest) n += " alpha-test";
    if (atmosphere) n += " atmosphere";
    if (building) n += " building";
    if (ellipse) n += " ellipse";
    return n;
}

Program::Program(unsigned id, const std::string& name) : id_(id), name_(name) {
    if (!id_) return;
    glUseProgram(id_);
    for (const Field& f : kFields) {
        const GLint at = glGetUniformLocation(id_, f.name);
        if (at < 0) continue;
        uniforms_.push_back({at, f.offset, f.floats, f.stage});
        // NaN: never equal, so the first set() sends every uniform.
        last_.insert(last_.end(), f.floats, __builtin_nanf(""));
    }
    for (int unit = 0; unit < 6; ++unit) {
        const GLint at = glGetUniformLocation(id_, kSamplers[unit]);
        if (at < 0) continue;
        glUniform1i(at, unit);
        units_ |= 1u << unit;
    }
    const GLint frameAt = glGetUniformLocation(id_, "frameTexture");
    if (frameAt >= 0) {
        glUniform1i(frameAt, 0);
        units_ |= 1u;
    }
}

Program::~Program() {
    if (id_) glDeleteProgram(id_);
}

void Program::use() const {
    glUseProgram(id_);
}

int Program::set(const VertexUniforms& vertex, const FragmentUniforms& fragment) {
    const float* const stages[3] = {reinterpret_cast<const float*>(&vertex), reinterpret_cast<const float*>(&fragment),
                                    nullptr};
    return send(stages);
}

int Program::set(const PresentUniforms& present) {
    const float* const stages[3] = {nullptr, nullptr, reinterpret_cast<const float*>(&present)};
    return send(stages);
}

int Program::send(const float* const stages[3]) {
    int sent = 0;
    float* last = last_.data();
    for (const Uniform& u : uniforms_) {
        const float* values = stages[u.stage];
        if (values) {
            values += u.offset;
            if (!same(last, values, u.floats)) {
                // Matrices too, as four rows: vitaGL copies them as they are.
                glUniform4fv(u.at, u.floats / 4, values);
                std::memcpy(last, values, u.floats * sizeof(float));
                ++sent;
            }
        }
        last += u.floats;
    }
    return sent;
}

Programs::Programs() = default;

Programs::~Programs() {
    if (modelVertex_) glDeleteShader(modelVertex_);
}

unsigned Programs::compile(unsigned kind, const std::string& source, const std::string& name) {
    const auto start = std::chrono::steady_clock::now();
    const GLuint shader = glCreateShader(kind);
    const char* text = source.c_str();
    const GLint length = GLint(source.size());
    glShaderSource(shader, 1, &text, &length);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        core::logWarning("gfx: the shader compiler failed on " + name + ":" + compilerMessages(kind, source));
        glDeleteShader(shader);
        return 0;
    }
    core::logInfo("gfx: compiled " + name + " in " + std::to_string(int(millisecondsSince(start))) + " ms");
    return shader;
}

std::unique_ptr<Program> Programs::link(unsigned vertex, unsigned fragment, const std::string& name) {
    if (!vertex || !fragment) return std::make_unique<Program>(0, name);
    const GLuint id = glCreateProgram();
    glAttachShader(id, vertex);
    glAttachShader(id, fragment);
    for (int i = 0; i < 5; ++i) glBindAttribLocation(id, i, kAttributes[i]);
    glLinkProgram(id);
    GLint ok = 0;
    glGetProgramiv(id, GL_LINK_STATUS, &ok);
    if (!ok) {
        core::logWarning("gfx: could not link " + name);
        glDeleteProgram(id);
        return std::make_unique<Program>(0, name);
    }
    return std::make_unique<Program>(id, name);
}

Program* Programs::model(const ModelVariant& variant) {
    std::unique_ptr<Program>& program = models_[variant.key()];
    if (!program) {
        if (!modelVertex_) modelVertex_ = compile(GL_CG_VERTEX_SHADER_EXT, kModelVertexCg, "the model vertex shader");
        const std::string defines = "#define KIND " + std::to_string(variant.kind) +
                                    "\n#define ALPHA_TEST " + (variant.alphaTest ? "1" : "0") +
                                    "\n#define ATMOSPHERE " + (variant.atmosphere ? "1" : "0") +
                                    "\n#define BUILDING " + (variant.building ? "1" : "0") +
                                    "\n#define ELLIPSE " + (variant.ellipse ? "1" : "0") + "\n";
        const GLuint fragment = compile(GL_CG_FRAGMENT_SHADER_EXT, defines + kModelFragmentCg, variant.name());
        program = link(modelVertex_, fragment, variant.name());
        if (fragment) glDeleteShader(fragment);
    }
    return program->ok() ? program.get() : nullptr;
}

Program* Programs::present() {
    if (!present_) {
        const GLuint vertex = compile(GL_CG_VERTEX_SHADER_EXT, std::string("#define VERTEX 1\n") + kPresentCg,
                                      "the present vertex shader");
        const GLuint fragment = compile(GL_CG_FRAGMENT_SHADER_EXT, std::string("#define VERTEX 0\n") + kPresentCg,
                                        "the present fragment shader");
        present_ = link(vertex, fragment, "present");
    }
    return present_->ok() ? present_.get() : nullptr;
}

} // namespace gfx::vitagl
