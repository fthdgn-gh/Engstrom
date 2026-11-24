#include "assets/track/intro_camera.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <sstream>

namespace assets {

std::map<std::string, std::string> parseDistricts(const std::string& text) {
    std::map<std::string, std::string> out;
    std::istringstream in(text);
    std::string line;
    int number = 0;
    const auto trim = [](std::string s) {
        const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
        return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    };
    while (std::getline(in, line)) {
        ++number;
        line = trim(line.substr(0, line.find('#')));
        if (line.empty()) continue;
        const size_t eq = line.find('=');
        const std::string track = eq == std::string::npos ? "" : trim(line.substr(0, eq));
        const std::string district = eq == std::string::npos ? "" : trim(line.substr(eq + 1));
        if (track.empty() || district.empty()) {
            throw core::ParseError("districts.txt line " + std::to_string(number) + ": expected <track> = <district>");
        }
        out[core::toLower(track)] = district;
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
