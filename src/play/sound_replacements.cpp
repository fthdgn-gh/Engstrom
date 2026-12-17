#include "play/sound_replacements.h"

#include "core/log.h"
#include "core/sound_files.h"
#include "core/text.h"
#include "video/decoder.h"

#include <map>
#include <memory>

namespace play {

std::optional<assets::AudioSample> decodeSoundFile(const std::string& path) {
    // A little past the limit, to tell a long file from one just at it.
    video::Audio a = video::decodeAudio(path, 0.0, kMaxReplacementSeconds + 0.1);
    if (a.empty() || a.rate == 0 || a.channels < 1) {
        core::logWarning("sound packs: cannot decode " + path);
        return std::nullopt;
    }
    const size_t limit = size_t(kMaxReplacementSeconds * a.rate) * size_t(a.channels);
    if (a.samples.size() > limit) {
        core::logWarning("sound packs: " + path + " cut to " + std::to_string(int(kMaxReplacementSeconds)) + " s");
        a.samples.resize(limit);
    }
    assets::AudioSample s;
    s.name = path;
    s.sampleRate = a.rate;
    s.channels = a.channels;
    s.samples = std::move(a.samples);
    return s;
}

game::RaceAudio::ReplaceSound raceSoundReplacer() {
    // The bank (under audio/) each folder replaces; the cars' banks (3d,
    // wet, the engines) are not among them.
    auto files = std::make_shared<std::map<std::string, std::map<std::string, std::string>>>();
    (*files)["ui/race/race"] = core::replacementSounds("sounds/race");
    (*files)["cruise/cruise"] = core::replacementSounds("sounds/cruise");
    return [files](const std::string& bank, const std::string& name) -> std::optional<assets::AudioSample> {
        const auto b = files->find(bank);
        if (b == files->end()) return std::nullopt;
        const auto f = b->second.find(core::toLower(name));
        if (f == b->second.end()) return std::nullopt;
        core::logInfo("sound packs: " + bank + " " + name + " from " + f->second);
        return decodeSoundFile(f->second);
    };
}

} // namespace play
