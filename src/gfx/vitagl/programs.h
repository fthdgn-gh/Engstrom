#pragma once

// The vitaGL backend's shader programs: the model shader's variants
// (shaders/model_vertex.cg with model_fragment.cg built with a variant's
// defines) and the brightness ramp's (shaders/present.cg). Compiled on the
// console by its shader compiler (libshacccg) when first used (0.2-0.7 s
// each), kept for the device's life, and saved compiled in a cache folder:
// the programs there are loaded as the device starts, so a program is
// compiled once, not on each run's first use (a car screen's first draw
// needed six). Each program remembers the uniform values it last had, so a
// draw sends only what changed.

#include "gfx/vitagl/uniforms.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace gfx::vitagl {

// What a model program is built for (model_fragment.cg's defines).
struct ModelVariant {
    int kind = 0;  // gfx::Shading
    bool alphaTest = false;
    bool atmosphere = false;
    bool building = false;
    bool ellipse = false;
    int light = 0;  // gfx::Lighting (Textured with an atmosphere)

    int key() const {
        return kind | (alphaTest ? 1 << 8 : 0) | (atmosphere ? 1 << 9 : 0) | (building ? 1 << 10 : 0) |
               (ellipse ? 1 << 11 : 0) | (light << 12);
    }
    std::string name() const;
};

class Program {
public:
    // A linked program (`id` 0: it could not be built), its uniforms looked up.
    Program(unsigned id, const std::string& name);
    unsigned id() const { return id_; }
    ~Program();
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;
    bool ok() const { return id_ != 0; }
    const std::string& name() const { return name_; }
    // Whether its fragment shader samples texture unit `unit` (the shaders' TEXUNITn).
    bool samples(int unit) const { return (units_ >> unit) & 1; }

    void use() const;
    // Sends the uniforms whose values changed since this program last had
    // them; returns how many. `view`: the device's count of views begun
    // (the per-view uniforms are looked at only when it has changed).
    int set(const VertexUniforms& vertex, const FragmentUniforms& fragment, uint32_t view);
    int set(const PresentUniforms& present);

private:
    struct Uniform {
        int at;           // glGetUniformLocation
        uint16_t offset;  // in its stage's struct, floats
        uint16_t floats;
        uint8_t stage;  // 0 vertex, 1 fragment, 2 present
        bool perView;   // set once a view (the device's applyView)
    };
    int send(const float* const stages[3], uint32_t view);

    unsigned id_ = 0;
    std::string name_;
    std::vector<Uniform> uniforms_;
    std::vector<float> last_;  // each uniform's last values, in uniforms_ order
    uint32_t view_ = ~0u;      // the view whose per-view uniforms were looked at last
    uint32_t units_ = 0;       // the texture units it samples, a bit each
};

class Programs {
public:
    // `cacheFolder`: where compiled programs are kept (made when first
    // needed; empty: none kept).
    explicit Programs(std::string cacheFolder);
    ~Programs();
    Programs(const Programs&) = delete;
    Programs& operator=(const Programs&) = delete;

    // Null when the console's compiler could not build it (logged once).
    Program* model(const ModelVariant& variant);
    Program* present();

private:
    unsigned compile(unsigned kind, const std::string& source, const std::string& name);
    std::unique_ptr<Program> link(unsigned vertex, unsigned fragment, const std::string& name);
    // The cache: a program's file there by what it is built from, loading
    // one (null: none, or it would not load), saving one.
    std::string cacheFile(const std::string& kind, const std::string& sources) const;
    std::unique_ptr<Program> load(const std::string& file, const std::string& name);
    void save(const Program& program, const std::string& file);
    // Every model program in the cache, at the start (stale files removed).
    void loadCache();

    std::string cacheFolder_;
    unsigned modelVertex_ = 0;  // compiled once, shared by every model program
    std::map<int, std::unique_ptr<Program>> models_;
    std::unique_ptr<Program> present_;
};

} // namespace gfx::vitagl
