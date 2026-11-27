#include "assets/audio/audio_bank.h"

#include "core/byte_reader.h"
#include "core/text.h"

#include <cstdint>
#include <cstring>
#include <sstream>

namespace assets {

namespace {

constexpr size_t kRecordSize = 164;
constexpr uint16_t kPcm = 1;

} // namespace

const AudioSample* AudioBank::find(const std::string& name) const {
    const std::string lower = core::toLower(name);
    for (const AudioSample& s : samples) {
        if (core::toLower(s.name) == lower) return &s;
    }
    return nullptr;
}

std::map<std::string, std::string> parseBankSounds(const std::string& cfg) {
    std::map<std::string, std::string> sounds;
    std::string name, sample;
    std::istringstream in(cfg);
    for (std::string line; std::getline(in, line);) {
        line = core::trim(line.substr(0, line.find(';')));  // ';' starts a comment
        const size_t space = line.find_first_of(" \t");
        const std::string key = core::toLower(line.substr(0, space));
        const std::string value = space == std::string::npos ? "" : core::toLower(core::trim(line.substr(space)));
        if (key == "[beginss]") {
            name.clear();
            sample.clear();
        } else if (key == "name") {
            name = value;
        } else if (key == "sample") {
            sample = value;
        } else if (key == "[endss]" && !name.empty()) {
            sounds[name] = sample;
        }
    }
    return sounds;
}

std::map<std::string, std::string> parseBankTitles(const std::string& cfg) {
    std::map<std::string, std::string> titles;
    std::string name, title;
    std::istringstream in(cfg);
    for (std::string line; std::getline(in, line);) {
        line = core::trim(line);
        const size_t space = line.find_first_of(" \t");
        const std::string key = core::toLower(line.substr(0, space));
        std::string value = space == std::string::npos ? "" : core::trim(line.substr(space));
        if (key == "[beginss]") {
            name.clear();
            title.clear();
        } else if (key == "name") {
            name = core::toLower(value);
        } else if (key == "displayname") {
            if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
                value = value.substr(1, value.size() - 2);
            title = value;
        } else if (key == "[endss]" && !name.empty() && !title.empty()) {
            titles[name] = title;
        }
    }
    return titles;
}

AudioBank parseAudioBank(const std::vector<uint8_t>& data, bool streamed, const std::string& name) {
    core::ByteReader r(data, name);
    const uint32_t count = r.u32();
    if (count == 0 || 4 + size_t(count) * kRecordSize > data.size()) r.fail("not an audio bank");
    const size_t tableEnd = 4 + size_t(count) * kRecordSize;

    AudioBank bank;
    for (uint32_t k = 0; k < count; ++k) {
        r.seek(4 + size_t(k) * kRecordSize);
        const uint32_t size = r.u32();  // sampled: PCM bytes; music: whole seconds; speech: float seconds
        r.u32();                        // the format's size (18)
        const std::vector<uint8_t> format = r.bytes(18);
        r.seek(4 + size_t(k) * kRecordSize + 136);
        const uint32_t offset = r.u32();
        r.u32();
        const uint32_t start = r.u32();
        const std::string entryName = r.fixedString(16);

        if (streamed) {
            AudioStreamEntry e;
            e.name = entryName;
            if (std::memcmp(format.data(), "wmax", 4) == 0) {  // music: whole seconds
                e.duration = float(size);
                e.start = float(start);
            } else {  // speech: float seconds
                std::memcpy(&e.duration, &size, sizeof e.duration);
                std::memcpy(&e.start, &start, sizeof e.start);
            }
            bank.streams.push_back(e);
            continue;
        }

        // WAVEFORMATEX: tag, channels, rate, bytes per second, block align, bits.
        const uint16_t tag = uint16_t(format[0] | format[1] << 8);
        const uint16_t channels = uint16_t(format[2] | format[3] << 8);
        uint32_t rate = 0;
        std::memcpy(&rate, &format[4], sizeof rate);
        const uint16_t bits = uint16_t(format[14] | format[15] << 8);
        if (tag != kPcm || (channels != 1 && channels != 2) || bits != 16) {
            r.fail("sample " + entryName + " is not 16-bit PCM in one or two channels");
        }
        if (offset < tableEnd || size_t(offset) + size > data.size()) r.fail("sample " + entryName + " out of range");

        AudioSample s;
        s.name = entryName;
        s.sampleRate = rate;
        s.channels = channels;
        s.samples.resize(size / 2);
        std::memcpy(s.samples.data(), data.data() + offset, s.samples.size() * 2);  // little-endian, as the platforms
        bank.samples.push_back(std::move(s));
    }
    return bank;
}

} // namespace assets
