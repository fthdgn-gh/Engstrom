#include "assets/track/intro_camera.h"

#include "core/byte_reader.h"
#include "core/config_file.h"
#include "core/game_files.h"
#include "core/text.h"

#include <cstdint>

namespace assets {

std::map<std::string, std::string> parseByTrack(const std::string& text, const std::string& source) {
    std::map<std::string, std::string> out;
    for (const auto& [track, value] : core::parseConfig(text, source)) {
        if (!value.is_string()) core::configError(value, source, "expected \"<track>\" = \"<value>\"");
        out[core::toLower(std::string(track.str()))] = core::configText(value);
    }
    return out;
}

std::map<std::string, std::string> readByTrack(const std::string& name) {
    std::map<std::string, std::string> out;
    for (const core::GameFiles::ConfigText& layer : core::GameFiles::readConfigLayers(name)) {
        for (auto& [track, value] : parseByTrack(layer.text, layer.source)) out[track] = value;
    }
    return out;
}

IntroCamera parseIntroCamera(const std::vector<uint8_t>& data, const std::string& name) {
    core::ByteReader r(data, name);
    IntroCamera cam;
    const uint32_t shots = r.u32();
    if (shots > 64) throw core::ParseError(name + ": " + std::to_string(shots) + " shots");
    cam.shots.resize(shots);
    for (IntroShot& shot : cam.shots) {
        shot.delay = r.f32();
        const uint32_t keys = r.u32();
        if (keys == 0 || keys > 64) throw core::ParseError(name + ": " + std::to_string(keys) + " keys in a shot");
        shot.keys.resize(keys);
        // 56 bytes a key, read field by field.
        for (IntroKey& k : shot.keys) {
            k.time = r.f32();
            k.fov = r.f32();
            r.u32();  // padding (0xcccccccc): the position's unused w
            for (float& v : k.position) v = r.f32();
            for (float& v : k.rotation) v = r.f32();
            r.u32();  // padding
            k.pitch = r.f32();
            k.heading = r.f32();
            r.u32();  // 0 or padding, unused
        }
    }
    if (!r.atEnd()) throw core::ParseError(name + ": " + std::to_string(r.remaining()) + " bytes left over");
    return cam;
}

} // namespace assets
