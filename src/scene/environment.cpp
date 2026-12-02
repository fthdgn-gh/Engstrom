#include "scene/environment.h"

#include <cmath>

#include "assets/graphics/dds_texture.h"
#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

namespace scene {

gfx::TextureId loadEnvironmentMap(gfx::Device& device, const std::string& installDir, const std::string& name) {
    try {
        core::GameFiles files(installDir);
        files.mount("textures.dat");
        auto data = files.read("textures\\" + name + ".dds");
        if (!data) data = files.read(name + ".dds");
        if (!data) {
            core::logWarning("environment map not found: " + name);
            return 0;
        }
        const assets::DdsTexture t = assets::parseDds(*data, name + ".dds");
        if (!t.isCube() || (t.format != assets::DdtFormat::Dxt1 && t.format != assets::DdtFormat::Dxt5)) {
            core::logWarning(name + ".dds is not a DXT1/DXT4/DXT5 cube map");
            return 0;
        }
        std::vector<std::vector<gfx::TextureLevel>> faces;
        for (const auto& face : t.faces) {
            std::vector<gfx::TextureLevel> levels;
            for (const assets::DdtLevel& l : face) levels.push_back({l.width, l.height, l.data.data(), l.data.size()});
            faces.push_back(std::move(levels));
        }
        const gfx::TextureFormat format =
            t.format == assets::DdtFormat::Dxt1 ? gfx::TextureFormat::BC1 : gfx::TextureFormat::BC3;
        return device.createCubeTexture(format, faces);
    } catch (const std::exception& e) {
        core::logWarning(e.what());
        return 0;
    }
}

bool CubeFace::mayShow(const core::Vec3& offset, float radius) const {
    // The side planes of a 90-degree view are at 45 degrees: a point is
    // inside while |across| <= ahead along both axes; a sphere is outside
    // once its centre is more than radius x sqrt(2) beyond one of them.
    const core::Vec3 right = core::cross(up, forward);
    const float ahead = core::dot(offset, forward);
    const float margin = radius * 1.41421356f;
    return std::fabs(core::dot(offset, right)) - ahead <= margin && std::fabs(core::dot(offset, up)) - ahead <= margin;
}

void renderEnvironment(gfx::Device& device, gfx::TextureId cube, uint32_t side, const core::Vec3& centre,
                       gfx::FrameParams frame, const std::function<void(gfx::Device&, const CubeFace&)>& draw,
                       unsigned faces) {
    // Face order and orientation as Direct3D defines them (+X, -X, +Y, -Y, +Z, -Z).
    static const core::Vec3 kForward[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const core::Vec3 kUp[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
    frame.environmentMap = 0;  // the cube cannot reflect itself
    frame.fovY = 3.14159265f / 2.0f;
    frame.cameraPosition = centre;
    frame.target.cube = cube;
    for (int face = 0; face < 6; ++face) {
        if (!(faces & (1u << face))) continue;
        frame.view = core::Mat4::lookAt(centre, centre + kForward[face], kUp[face]);
        frame.target.face = face;
        if (device.beginFrame(frame)) {
            draw(device, CubeFace{kForward[face], kUp[face], float(side)});
            device.endFrame();
        }
    }
}

gfx::TextureId sceneEnvironment(gfx::Device& device, const std::string& installDir,
                                const assets::AtmosphereFile& atmosphere) {
    std::string name = core::toLower(atmosphere.word("Envmap"));
    if (name.empty()) name = "arcade_env";
    return loadEnvironmentMap(device, installDir, name);
}

} // namespace scene
