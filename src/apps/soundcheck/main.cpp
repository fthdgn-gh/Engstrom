// soundcheck: plays samples from the game's audio banks through the port's
// mixer and sound output, to listen to them.
//
//   soundcheck <juiced-folder> <bank> [sample ...] [--pitch p] [--seconds s]
//
// <bank> is a bank folder under audio/, e.g. "cars/206" or "3d". With no
// sample names it lists the bank. Each sample loops for --seconds
// (default 3) at --pitch (playback rate, default 1).

#include "assets/audio/audio_bank.h"
#include "audio/mixer.h"
#include "audio/output.h"
#include "core/log.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: soundcheck <juiced-folder> <bank> [sample ...] [--pitch p] [--seconds s]\n");
        return 2;
    }
    const std::filesystem::path folder = std::filesystem::path(argv[1]) / "audio" / argv[2];
    std::vector<std::string> names;
    float pitch = 1.0f, seconds = 3.0f;
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--pitch" && i + 1 < argc) {
            pitch = std::strtof(argv[++i], nullptr);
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
                std::printf("%-16s stream %.2f s from %.2f s (not playable yet)\n", s.name.c_str(), double(s.duration),
                            double(s.start));
            }
            return 0;
        }
        audio::Mixer mixer;
        const auto output = audio::openOutput(mixer);
        if (!output->active()) throw std::runtime_error("no sound output");
        for (const std::string& name : names) {
            const assets::AudioSample* s = bank.find(name);
            if (!s) {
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
