// Tests for the audio mixer and the audio bank reader (no sound device or
// game files needed).

#include "assets/audio/audio_bank.h"
#include "audio/feeder.h"
#include "audio/mixer.h"
#include "audio/stream.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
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

// A ramp of `frames` mono frames at 1000 Hz (frame k: k), as a stream source.
class RampSource final : public audio::StreamSource {
public:
    explicit RampSource(size_t frames) : frames_(frames) {}
    bool open(uint32_t& rate, int& channels) override {
        rate = 1000;
        channels = 1;
        return true;
    }
    size_t read(int16_t* out, size_t frames) override {
        size_t n = 0;
        for (; n < frames && next_ < frames_; ++n) out[n] = int16_t(next_++ % 30000);
        return n;
    }

private:
    size_t frames_, next_ = 0;
};

// Frame k of a ramp as the mixer gives it (a centred voice: full scale).
float rampValue(size_t k) {
    return float(k % 30000) / 32768.0f;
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

    // A stream's ring: what goes in comes out in order, round and round.
    {
        audio::Stream ring(0.1);
        ring.setFormat(1000, 2);
        std::vector<int16_t> in(2 * 700), back(2 * 700);
        bool same = true;
        int16_t next = 0, expect = 0;
        for (int round = 0; round < 200; ++round) {
            for (auto& x : in) x = next++;
            const size_t put = ring.write(in.data(), 700);
            const size_t got = ring.read(back.data(), put);
            for (size_t i = 0; i < got * 2; ++i) same = same && back[i] == expect++;
            same = same && put == 700 && got == 700;
        }
        check(same, "stream: frames come out as they went in, across the ring's end");
    }

    // A streamed voice plays what has come, is silent while it runs dry and
    // carries on (losing nothing), and ends with its stream.
    {
        audio::Mixer m(1000);
        auto stream = std::make_shared<audio::Stream>(0.1);
        stream->setFormat(1000, 1);
        std::vector<int16_t> ramp(60);
        for (size_t k = 0; k < ramp.size(); ++k) ramp[k] = int16_t(k);
        stream->write(ramp.data(), 30);
        const audio::VoiceId voice = m.play(m.createStream(stream, false), {});
        std::vector<float> o(2 * 40);
        m.mix(o.data(), 40);  // 29 played (each between two frames), then dry
        check(std::fabs(o[2 * 28] - rampValue(28)) < 1e-6f && o[2 * 29] == 0.0f && m.playing(voice),
              "stream voice: plays what came, silent while dry, still playing");
        stream->write(ramp.data() + 30, 30);
        stream->end();
        m.mix(o.data(), 40);  // on from frame 29: nothing lost
        check(std::fabs(o[0] - rampValue(29)) < 1e-6f && std::fabs(o[2 * 29] - rampValue(58)) < 1e-6f,
              "stream voice: carries on where it was");
        check(!m.playing(voice), "stream voice: ends with its stream");
    }

    // keepTime: what the voice missed while dry is skipped once there is more.
    {
        audio::Mixer m(1000);
        auto stream = std::make_shared<audio::Stream>(0.1);
        stream->setFormat(1000, 1);
        std::vector<int16_t> ramp(100);
        for (size_t k = 0; k < ramp.size(); ++k) ramp[k] = int16_t(k);
        stream->write(ramp.data(), 10);
        m.play(m.createStream(stream, true), {});
        std::vector<float> o(2 * 20);
        m.mix(o.data(), 20);  // 9 played, 11 missed
        stream->write(ramp.data() + 10, 90);
        m.mix(o.data(), 5);
        check(o[2 * 1] >= rampValue(20) && o[2 * 1] <= rampValue(22), "stream voice: keepTime skips what it missed");
    }

    // The feeder: a source read on its thread, played whole and in order.
    {
        audio::Mixer m(1000);
        const auto stream = audio::feeder().start(std::make_unique<RampSource>(5000), 0.1);
        const audio::VoiceId voice = m.play(m.createStream(stream, false), {});
        std::vector<float> o(2 * 50);
        std::vector<float> ramp;  // what was heard, the silence while it ran dry left out
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (m.playing(voice) && std::chrono::steady_clock::now() < until) {
            m.mix(o.data(), 50);
            for (size_t f = 0; f < 50; ++f)
                if (o[2 * f] != 0.0f) ramp.push_back(o[2 * f]);
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        // Frames 1..4998: frame 0 is silent, the last has none to pair with.
        bool inOrder = ramp.size() == 4998;
        for (size_t k = 0; inOrder && k < ramp.size(); ++k) inOrder = std::fabs(ramp[k] - rampValue(k + 1)) < 1e-6f;
        check(!m.playing(voice) && inOrder, "feeder: a stream fed on its thread plays whole, in order, and ends");
    }

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "passed", failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
