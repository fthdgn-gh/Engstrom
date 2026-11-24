// Tests for the audio mixer and the audio bank reader (no sound device or
// game files needed).

#include "assets/audio/audio_bank.h"
#include "audio/mixer.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s: %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

// A bank of one mono 16-bit sample, as the files store it.
std::vector<uint8_t> makeBank(const std::vector<int16_t>& pcm, uint32_t rate, const char* name) {
    std::vector<uint8_t> d(4 + 164, 0xcc);
    const auto put32 = [&](size_t at, uint32_t v) { std::memcpy(&d[at], &v, 4); };
    const auto put16 = [&](size_t at, uint16_t v) { std::memcpy(&d[at], &v, 2); };
    put32(0, 1);
    const size_t r = 4;
    put32(r, uint32_t(pcm.size() * 2));
    put32(r + 4, 18);
    put16(r + 8, 1);   // PCM
    put16(r + 10, 1);  // mono
    put32(r + 12, rate);
    put32(r + 16, rate * 2);  // bytes per second
    put16(r + 20, 2);         // block align
    put16(r + 22, 16);        // bits
    put16(r + 24, 0);
    put32(r + 136, uint32_t(d.size()));
    std::memset(&d[r + 148], 0, 16);
    std::memcpy(&d[r + 148], name, std::strlen(name));
    const size_t at = d.size();
    d.resize(at + pcm.size() * 2);
    std::memcpy(&d[at], pcm.data(), pcm.size() * 2);
    return d;
}

} // namespace

int main() {
    // The bank reader.
    const std::vector<int16_t> ramp = {0, 1000, 2000, 3000};
    const assets::AudioBank bank = assets::parseAudioBank(makeBank(ramp, 22050, "idle"), false, "test");
    check(bank.samples.size() == 1 && bank.find("IDLE") && bank.samples[0].sampleRate == 22050 &&
              bank.samples[0].samples == ramp,
          "bank: one mono sample, found in any case");

    // A bank's .cfg: sound names to samples.
    const auto sounds = assets::parseBankSounds(
        "[BeginSamples]\ndeclare_sample gear_in\n[EndSamples]\n[BeginSS]\nname gearup\ntype 3  \nsample gear_in\t; "
        "comment\ninstances  1\n[EndSS]\n[BeginSS]\nname Sand\nsample GRAVEL1\n[EndSS]\n");
    check(sounds.size() == 2 && sounds.at("gearup") == "gear_in" && sounds.at("sand") == "gravel1",
          "bank config: sound names to samples, lower case");

    // The mixer: a constant sound at the output rate comes out at its level,
    // equal-power panned in the middle.
    audio::Mixer mixer(1000);
    const audio::SoundId flat = mixer.createSound(std::vector<int16_t>(100, 16384), 1000);
    audio::VoiceParams p;
    const audio::VoiceId v = mixer.play(flat, p);
    std::vector<float> out(2 * 10);
    mixer.mix(out.data(), 10);
    check(std::fabs(out[0] - 0.5f) < 1e-4f && std::fabs(out[1] - out[0]) < 1e-6f,
          "mixer: a centred voice at half scale on both sides");
    // One-shot: it ends with its sound (100 samples, 10 mixed already).
    std::vector<float> rest(2 * 200);
    mixer.mix(rest.data(), 200);
    check(!mixer.playing(v) && rest[2 * 150] == 0.0f, "mixer: a one-shot ends with its sound");

    // Pitch 2 plays a ramp twice as fast; a loop wraps round.
    std::vector<int16_t> saw(10);
    for (int i = 0; i < 10; ++i) saw[size_t(i)] = int16_t(i * 1000);
    const audio::SoundId sawSound = mixer.createSound(saw, 1000);
    p.pitch = 2.0f;
    p.loop = true;
    p.pan = 1.0f;  // all right
    const audio::VoiceId looped = mixer.play(sawSound, p);
    std::vector<float> fast(2 * 8);
    mixer.mix(fast.data(), 8);  // source samples 0, 2, 4, 6, 8, 0, 2, 4
    check(std::fabs(fast[2 * 1 + 1] - 2000.0f / 32768.0f) < 1e-4f && std::fabs(fast[2 * 5 + 1]) < 1e-4f &&
              std::fabs(fast[2 * 1]) < 1e-6f,
          "mixer: pitch 2 skips samples, the loop wraps, panned right");
    check(mixer.playing(looped), "mixer: a loop keeps playing");
    mixer.destroySound(sawSound);
    check(!mixer.playing(looped), "mixer: destroying a sound stops its voices");

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
