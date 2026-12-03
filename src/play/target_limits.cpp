#include "play/target_limits.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/log.h"
#include "platform/platform.h"

#include <algorithm>
#include <exception>

namespace play {

namespace {

TargetLimits readLimits() {
    TargetLimits limits;
    for (const core::GameFiles::ConfigText& file :
         core::GameFiles::readConfigLayers("limits/" + platform::target() + ".toml")) {
        try {
            const toml::table t = core::parseConfig(file.text, file.source);
            if (const auto faces = t["reflection"]["faces-per-frame"].value<int64_t>())
                limits.reflectionFaces = int(std::clamp<int64_t>(*faces, 1, 6));
            core::logInfo("limits: " + file.source + " (reflection: " + std::to_string(limits.reflectionFaces) +
                          " cube faces a frame at most)");
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    return limits;
}

} // namespace

const TargetLimits& targetLimits() {
    static const TargetLimits limits = readLimits();
    return limits;
}

} // namespace play
