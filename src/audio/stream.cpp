#include "audio/stream.h"

#include <algorithm>

namespace audio {

namespace {

// A power of two: the counters' wrapping (2^32) then leaves the ring's
// places in step, and stereo frames never straddle its end.
size_t ringSize(double seconds) {
    const auto want = size_t(std::max(0.1, seconds) * 48000.0) * 2;
    size_t size = 1;
    while (size < want) size *= 2;
    return size;
}

} // namespace

Stream::Stream(double seconds) : ring_(ringSize(seconds)), mask_(uint32_t(ring_.size() - 1)) {}

void Stream::setFormat(uint32_t rate, int channels) {
    rate_ = rate;
    channels_.store(channels == 2 ? 2 : 1, std::memory_order_release);
}

size_t Stream::space() const {
    const int c = channels();
    if (c == 0) return 0;
    const uint32_t used = written_.load(std::memory_order_relaxed) - read_.load(std::memory_order_acquire);
    return (ring_.size() - used) / size_t(c);
}

size_t Stream::write(const int16_t* samples, size_t frames) {
    const int c = channels();
    frames = std::min(frames, space());
    const size_t count = frames * size_t(c);
    const uint32_t at = written_.load(std::memory_order_relaxed);
    for (size_t i = 0; i < count; ++i) ring_[(at + uint32_t(i)) & mask_] = samples[i];
    written_.store(at + uint32_t(count), std::memory_order_release);
    return frames;
}

void Stream::end(bool failed) {
    failed_.store(failed, std::memory_order_release);
    ended_.store(true, std::memory_order_release);
}

size_t Stream::available() const {
    const int c = channels();
    if (c == 0) return 0;
    return (written_.load(std::memory_order_acquire) - read_.load(std::memory_order_relaxed)) / uint32_t(c);
}

size_t Stream::read(int16_t* out, size_t frames) {
    const int c = channels();
    frames = std::min(frames, available());
    const size_t count = frames * size_t(c);
    const uint32_t at = read_.load(std::memory_order_relaxed);
    for (size_t i = 0; i < count; ++i) out[i] = ring_[(at + uint32_t(i)) & mask_];
    read_.store(at + uint32_t(count), std::memory_order_release);
    return frames;
}

size_t Stream::skip(size_t frames) {
    frames = std::min(frames, available());
    read_.fetch_add(uint32_t(frames * size_t(channels())), std::memory_order_release);
    return frames;
}

} // namespace audio
