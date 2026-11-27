#pragma once

// Audio banks (audio/<...>/<bank>.dat, docs/formats/audio-banks.md): a
// table of 164-byte records, then, in sampled banks, the PCM itself.
// Streamed banks (music, speech) keep their audio in <bank>.dsb (ASF/WMA,
// not decoded here): their entries say where to seek.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace assets {

struct AudioSample {
    std::string name;  // e.g. "idle", as the record names it (lower case in the files)
    uint32_t sampleRate = 0;
    int channels = 1;              // 1, or 2 (the menu music, ui/music1)
    std::vector<int16_t> samples;  // 16-bit, channels interleaved
};

struct AudioStreamEntry {
    std::string name;
    float start = 0;     // seconds into the bank's .dsb
    float duration = 0;  // seconds
};

struct AudioBank {
    std::vector<AudioSample> samples;       // sampled banks, in record order
    std::vector<AudioStreamEntry> streams;  // streamed banks

    const AudioSample* find(const std::string& name) const;  // any case, or null
};

// A bank's .cfg: the sounds the game asks for by name ([BeginSS] name ...
// sample ... [EndSS]), mapped to the sample each plays, both lower case.
std::map<std::string, std::string> parseBankSounds(const std::string& cfg);
// The titles a bank's .cfg gives its sounds (displayname "Artist - Title";
// the music's), by lower-case sound name, as written.
std::map<std::string, std::string> parseBankTitles(const std::string& cfg);

// `streamed`: the bank has a .dsb next to it. Throws core::ParseError on a
// malformed bank, or a sample that is not 16-bit PCM in one or two channels.
AudioBank parseAudioBank(const std::vector<uint8_t>& data, bool streamed, const std::string& name);

} // namespace assets
