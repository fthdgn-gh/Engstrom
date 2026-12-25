#include "play/target_limits.h"

#include "core/config_file.h"
#include "core/game_files.h"
#include "core/layers.h"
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
            if (const auto detail = t["effects"]["detail"].value<double>())
                limits.effectDetail = float(std::clamp(*detail, 0.0, 8.0));
            if (const auto late = t["exposure"]["frames-late"].value<int64_t>())
                limits.exposureLate = int(std::clamp<int64_t>(*late, 0, 4));
            limits.wholeCity = t["free-roam"]["whole-city"].value_or(limits.wholeCity);
            core::logInfo("limits: " + file.source + " (reflection: " + std::to_string(limits.reflectionFaces) +
                          " cube faces a frame at most; effect detail " +
                          std::to_string(limits.effectDetail).substr(0, 4) + "; exposure read " +
                          std::to_string(limits.exposureLate) + " measurements late)");
        } catch (const std::exception& e) {
            core::logWarning(e.what());
        }
    }
    return limits;
}

} // namespace

const TargetLimits& targetLimits() {
    static TargetLimits limits = readLimits();
    static unsigned readIn = core::layersGeneration();
    if (readIn != core::layersGeneration()) {  // the mods changed: read again
        limits = readLimits();
        readIn = core::layersGeneration();
    }
    return limits;
}

} // namespace play
