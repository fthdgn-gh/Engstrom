#pragma once

// A route's track intro: scripts.dat <route>_intro.cam, the camera shots
// shown before a race. Format:
// docs/formats/cameras.md, "Track intro".

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace assets {

struct IntroKey {
    float time = 0;                    // seconds to the next key; the last key: how long it holds
    float fov = 1;                     // field of view scale (x 1.16235 rad, as the chase camera's)
    float position[3] = {};            // cm, world
    float rotation[4] = {1, 0, 0, 0};  // quaternion w, x, y, z
    // The editor's angles of the view direction, stored but not read by
    // the game's playback: asin(forward.y), atan2(-forward.x, forward.z).
    float pitch = 0, heading = 0;
};

struct IntroShot {
    float delay = 0;  // seconds on the first key before it moves
    std::vector<IntroKey> keys;
};

struct IntroCamera {
    std::vector<IntroShot> shots;
};

// A config file of "<track>" = "<value>" (config/districts.toml: the
// district each track's intro caption names; config/scattered-effects.toml),
// by the track's name in lower case. Throws core::ParseError, naming
// `source`, on a value that is not text.
std::map<std::string, std::string> parseByTrack(const std::string& text, const std::string& source);
// config/<name> of the port and of the mods after it (parseByTrack): each
// sets the tracks it names.
std::map<std::string, std::string> readByTrack(const std::string& name);

// Throws core::ParseError on a malformed file.
IntroCamera parseIntroCamera(const std::vector<uint8_t>& data, const std::string& name);

} // namespace assets
