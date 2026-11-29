#include "audio/mixer.h"

#include "core/sections.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace audio {

namespace {

// DirectSound's pan law (the game's): the side away from the
// sound turned down by (1 - |pan|), the near side at full volume.
void panGains(float pan, float volume, float& left, float& right) {
    pan = std::clamp(pan, -1.0f, 1.0f);
    left = (pan > 0.0f ? 1.0f - pan : 1.0f) * volume;
    right = (pan < 0.0f ? 1.0f + pan : 1.0f) * volume;
}

// The port's own: the mix's peaks rounded off above kKnee instead of
// clipping (the game left summing to DirectSound and Windows).
constexpr float kKnee = 0.8f;
float limit(float x) {
    const float a = std::fabs(x);
    if (a <= kKnee) return x;
    const float y = kKnee + (1.0f - kKnee) * std::tanh((a - kKnee) / (1.0f - kKnee));
    return x < 0.0f ? -y : y;
}

} // namespace

void Mixer::setOutputRate(uint32_t rate) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (rate > 0) outputRate_ = rate;
}

SoundId Mixer::createSound(std::vector<int16_t> samples, uint32_t sampleRate, int channels) {
    std::lock_guard<std::mutex> lock(mutex_);
    const SoundId id = nextSound_++;
    Sound& s = sounds_[id];
    s.samples = std::move(samples);
    s.sampleRate = sampleRate;
    s.channels = channels == 2 ? 2 : 1;
    return id;
}

SoundId Mixer::createStream(std::shared_ptr<Stream> stream, bool keepTime) {
    std::lock_guard<std::mutex> lock(mutex_);
    const SoundId id = nextSound_++;
    Sound& s = sounds_[id];
    s.stream = std::move(stream);
    s.keepTime = keepTime;
    return id;
}

void Mixer::destroySound(SoundId sound) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (auto s = sounds_.find(sound); s != sounds_.end() && s->second.stream) s->second.stream->cancel();
    sounds_.erase(sound);
    for (auto it = voices_.begin(); it != voices_.end();) {
        it = it->second.sound == sound ? voices_.erase(it) : std::next(it);
    }
}

VoiceId Mixer::play(SoundId sound, const VoiceParams& params) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto s = sounds_.find(sound);
    if (s == sounds_.end() || (s->second.samples.empty() && !s->second.stream)) return 0;
    const VoiceId id = nextVoice_++;
    Voice& v = voices_[id];
    v.sound = sound;
    v.params = params;
    if (s->second.stream) return id;  // from the stream's start
    const size_t frames = s->second.samples.size() / size_t(s->second.channels);
    v.position = double(std::clamp(params.start, 0.0f, 1.0f)) * double(frames);
    if (v.position >= double(frames)) v.position = 0;
    return id;
}

void Mixer::set(VoiceId voice, const VoiceParams& params) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = voices_.find(voice);
    if (it != voices_.end()) it->second.params = params;
}

void Mixer::setSound(VoiceId voice, SoundId sound) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto v = voices_.find(voice);
    auto s = sounds_.find(sound);
    if (v == voices_.end() || s == sounds_.end() || v->second.sound == sound || s->second.samples.empty() ||
        sounds_.at(v->second.sound).stream) {
        return;
    }
    v->second.sound = sound;
    const double frames = double(s->second.samples.size() / size_t(s->second.channels));
    v->second.position = std::fmod(v->second.position, frames);
}

void Mixer::stop(VoiceId voice) {
    std::lock_guard<std::mutex> lock(mutex_);
    voices_.erase(voice);
}

bool Mixer::playing(VoiceId voice) const {
    std::lock_guard<std::mutex> lock(mutex_);
    return voices_.count(voice) != 0;
}

void Mixer::stopAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    voices_.clear();
}

void Mixer::setMasterVolume(float volume) {
    std::lock_guard<std::mutex> lock(mutex_);
    masterVolume_ = std::max(0.0f, volume);
}

void Mixer::setTap(Tap tap) {
    std::lock_guard<std::mutex> lock(mutex_);
    tap_ = std::move(tap);
}

void Mixer::mix(float* out, size_t frames) {
    static core::Section& section = core::section("audio: mixing (its thread)");
    const core::SectionTimer timer(section);
    std::fill(out, out + frames * 2, 0.0f);
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = voices_.begin(); it != voices_.end();) {
        Voice& v = it->second;
        if (v.params.paused) {  // held where it is; no ramp from its old gains on resuming
            v.started = false;
            ++it;
            continue;
        }
        const Sound& s = sounds_.at(v.sound);
        float left, right;
        panGains(v.params.pan, std::max(v.params.volume, 0.0f) * masterVolume_, left, right);
        if (!v.started) {  // no ramp from silence at the very start
            v.gainLeft = left;
            v.gainRight = right;
            v.started = true;
        }
        const float dl = (left - v.gainLeft) / float(frames), dr = (right - v.gainRight) / float(frames);
        const bool ended = s.stream ? mixStream(v, s, out, frames, dl, dr) : mixSound(v, s, out, frames, dl, dr);
        v.gainLeft = left;
        v.gainRight = right;
        it = ended ? voices_.erase(it) : std::next(it);
    }
    for (size_t i = 0; i < frames * 2; ++i) out[i] = limit(out[i]);
    if (tap_) tap_(out, frames);
}

bool Mixer::mixSound(Voice& v, const Sound& s, float* out, size_t frames, float dl, float dr) {
    const size_t length = s.samples.size() / size_t(s.channels);  // frames
    const bool stereo = s.channels == 2;
    // Source samples per output frame.
    const double step = double(std::max(v.params.pitch, 0.0f)) * s.sampleRate / outputRate_;
    for (size_t f = 0; f < frames; ++f) {
        if (v.position >= double(length)) {
            if (!v.params.loop) return true;
            v.position = std::fmod(v.position, double(length));
        }
        // Linear interpolation; a looping sound wraps to its start.
        const size_t i = size_t(v.position);
        const float t = float(v.position - double(i));
        const size_t j = i + 1 < length ? i + 1 : (v.params.loop ? 0 : i);
        const auto at = [&](size_t frame, int channel) {
            return float(s.samples[frame * size_t(s.channels) + size_t(channel)]);
        };
        const auto lerp = [&](int channel) {
            return (at(i, channel) + (at(j, channel) - at(i, channel)) * t) / 32768.0f;
        };
        const float a = lerp(0), b = stereo ? lerp(1) : a;
        // A stereo sound keeps its sides; pan and volume weigh them as a mono one's.
        const float gl = v.gainLeft + dl * float(f), gr = v.gainRight + dr * float(f);
        out[f * 2] += a * gl;
        out[f * 2 + 1] += b * gr;
        v.position += step;
    }
    return false;
}

bool Mixer::mixStream(Voice& v, const Sound& s, float* out, size_t frames, float dl, float dr) {
    Stream& stream = *s.stream;
    if (!stream.ready()) return stream.ended();  // not open yet (or it could not be)
    const size_t c = size_t(stream.channels());
    const double step = double(std::max(v.params.pitch, 0.0f)) * stream.rate() / outputRate_;
    // The window: the frames this mix interpolates between, taken from the
    // stream as far as it has them (a keepTime stream first skipping what
    // it missed).
    size_t have = v.window.size() / c;
    const size_t need = size_t(v.position + step * double(frames)) + 2;
    if (have < need) {
        if (v.debt) v.debt -= stream.skip(v.debt);
        if (!v.debt) {
            v.window.resize(need * c);
            have += stream.read(v.window.data() + have * c, need - have);
            v.window.resize(have * c);
        }
    }
    size_t f = 0;
    for (; f < frames; ++f) {
        const size_t i = size_t(v.position);
        if (i + 1 >= have) break;
        const float t = float(v.position - double(i));
        const auto lerp = [&](size_t channel) {
            const float a = v.window[i * c + channel], b = v.window[(i + 1) * c + channel];
            return (a + (b - a) * t) / 32768.0f;
        };
        const float a = lerp(0), b = c == 2 ? lerp(1) : a;
        const float gl = v.gainLeft + dl * float(f), gr = v.gainRight + dr * float(f);
        out[f * 2] += a * gl;
        out[f * 2 + 1] += b * gr;
        v.position += step;
    }
    // Frames played past leave the window.
    const size_t past = std::min(size_t(v.position), have);
    v.window.erase(v.window.begin(), v.window.begin() + std::ptrdiff_t(past * c));
    v.position -= double(past);
    if (f == frames) return false;
    // Run short: at its end, or dry for now.
    if (stream.ended()) return v.window.size() / c <= 1;
    if (s.keepTime) v.debt += size_t(double(frames - f) * step);
    return false;
}

} // namespace audio
