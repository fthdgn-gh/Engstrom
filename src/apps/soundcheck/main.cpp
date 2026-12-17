// soundcheck: plays samples from the game's audio banks through the port's
// mixer and sound output, to listen to them.
//
//   soundcheck <juiced-folder> <bank> [sample ...] [--pitch p] [--seconds s] [--wav file]
//
// <bank> is a bank folder under audio/, e.g. "cars/206", "3d" or "music".
// With no sample names it lists the bank. Each sample loops for --seconds
// (default 3) at --pitch (playback rate, default 1); a streamed bank's
// entries (the music, the speech) play their first --seconds once. --wav
// saves the last one named instead (a sample whole, a streamed entry's
// first --seconds), 16-bit.
//
//   soundcheck --file <sound file> ...
//
// decodes each file as a sound pack's is (FFmpeg: docs/port/modding.md,
// "Sound packs") and prints its rate, channels, length and tags.

#include "assets/audio/audio_bank.h"
#include "audio/mixer.h"
#include "audio/output.h"
#include "core/log.h"
#include "video/decoder.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

// --file: each file decoded whole and its tags read; 1 if any cannot be.
int checkFiles(int count, char** paths) {
    int failed = 0;
    for (int i = 0; i < count; ++i) {
        const video::Audio a = video::decodeAudio(paths[i], 0.0, 1e12);
        if (a.empty() || a.channels < 1 || a.rate == 0) {
            std::fprintf(stderr, "%s: cannot decode\n", paths[i]);
            ++failed;
            continue;
        }
        const video::Tags t = video::readTags(paths[i]);
        std::printf("%s: %u Hz, %d channel(s), %.2f s; artist \"%s\", title \"%s\"\n", paths[i], a.rate, a.channels,
                    double(a.samples.size() / size_t(a.channels)) / a.rate, t.artist.c_str(), t.title.c_str());
    }
    return failed ? 1 : 0;
}

int main(int argc, char** argv) {
    core::setDiagnostics(true);  // a developer tool: the log's diagnostics too
    if (argc >= 3 && std::string(argv[1]) == "--file") return checkFiles(argc - 2, argv + 2);
    if (argc < 3) {
        std::fprintf(stderr,
                     "usage: soundcheck <juiced-folder> <bank> [sample ...] [--pitch p] [--seconds s]\n       "
                     "soundcheck --file <sound file> ...\n");
        return 2;
    }
    const std::filesystem::path folder = std::filesystem::path(argv[1]) / "audio" / argv[2];
    std::vector<std::string> names;
    float pitch = 1.0f, seconds = 3.0f;
    std::string wav;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--pitch" && i + 1 < argc) {
            pitch = std::strtof(argv[++i], nullptr);
        } else if (a == "--wav" && i + 1 < argc) {
            wav = argv[++i];
        } else if (a == "--seconds" && i + 1 < argc) {
            seconds = std::strtof(argv[++i], nullptr);
        } else {
            names.push_back(a);
        }
    }
    try {
        const std::string bankName = folder.filename().string();
        const std::filesystem::path dat = folder / (bankName + ".dat");
        std::ifstream in(dat, std::ios::binary);
        if (!in) throw std::runtime_error("cannot open " + dat.string());
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const bool streamed = std::filesystem::exists(folder / (bankName + ".dsb"));
        const assets::AudioBank bank = assets::parseAudioBank(data, streamed, dat.string());
        if (names.empty()) {
            for (const auto& s : bank.samples) {
                std::printf("%-16s %6u Hz %7.2f s\n", s.name.c_str(), s.sampleRate,
                            double(s.samples.size()) / double(s.sampleRate));
            }
            for (const auto& s : bank.streams) {
                std::printf("%-16s stream %.2f s from %.2f s\n", s.name.c_str(), double(s.duration), double(s.start));
            }
            return 0;
        }
        // A streamed bank's entries: decoded from the .dsb (ASF / WMA).
        const auto stream = [&](const std::string& name) -> video::Audio {
            for (const auto& e : bank.streams) {
                if (e.name != name) continue;
                const std::string dsb = (folder / (bankName + ".dsb")).string();
                video::Audio a = video::decodeAudio(dsb, e.start, std::min(double(e.duration), double(seconds)));
                double sum = 0;
                for (int16_t v : a.samples) sum += double(v) * v;
                std::printf("%s: %u Hz, %d channel(s), %.2f s, RMS %.4f\n", name.c_str(), a.rate, a.channels,
                            a.rate ? double(a.samples.size()) / a.channels / a.rate : 0.0,
                            a.samples.empty() ? 0.0 : std::sqrt(sum / double(a.samples.size())) / 32768.0);
                return a;
            }
            return {};
        };
        if (!wav.empty()) {
            // A sampled bank's sample as it is, else a streamed bank's entry.
            video::Audio a;
            if (const assets::AudioSample* s = bank.find(names.back())) {
                a.samples = s->samples;
                a.rate = s->sampleRate;
                a.channels = s->channels;
            } else {
                a = stream(names.back());
            }
            std::ofstream out(wav, std::ios::binary);
            const auto u32 = [&](uint32_t v) { out.write(reinterpret_cast<const char*>(&v), 4); };
            const auto u16 = [&](uint16_t v) { out.write(reinterpret_cast<const char*>(&v), 2); };
            const auto bytes = uint32_t(a.samples.size() * 2);
            out.write("RIFF", 4);
            u32(36 + bytes);
            out.write("WAVEfmt ", 8);
            u32(16);
            u16(1);
            u16(uint16_t(a.channels));
            u32(a.rate);
            u32(a.rate * uint32_t(a.channels) * 2);
            u16(uint16_t(a.channels * 2));
            u16(16);
            out.write("data", 4);
            u32(bytes);
            out.write(reinterpret_cast<const char*>(a.samples.data()), std::streamsize(bytes));
            return a.samples.empty() ? 1 : 0;
        }
        audio::Mixer mixer;
        const auto output = audio::openOutput(mixer);
        if (!output->active()) throw std::runtime_error("no sound output");
        for (const std::string& name : names) {
            const assets::AudioSample* s = bank.find(name);
            if (!s) {
                if (const video::Audio a = stream(name); !a.empty()) {
                    const audio::SoundId sound = mixer.createSound(a.samples, a.rate, a.channels);
                    mixer.play(sound, {});
                    std::this_thread::sleep_for(std::chrono::duration<float>(seconds));
                    mixer.destroySound(sound);
                    continue;
                }
                core::logWarning("no sample " + name);
                continue;
            }
            std::printf("%s: %u Hz, pitch %.2f\n", s->name.c_str(), s->sampleRate, double(pitch));
            const audio::SoundId sound = mixer.createSound(s->samples, s->sampleRate, s->channels);
            audio::VoiceParams p;
            p.pitch = pitch;
            p.loop = true;
            mixer.play(sound, p);
            std::this_thread::sleep_for(std::chrono::duration<float>(seconds));
            mixer.destroySound(sound);
        }
        return 0;
    } catch (const std::exception& e) {
        core::logError(e.what());
        return 1;
    }
}
