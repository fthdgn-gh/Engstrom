#pragma once

// Sound handed from the thread decoding it to the mixer playing it, a piece
// at a time (streamed: the soundtrack, a movie's sound), instead of decoded
// whole first: a ring of 16-bit frames, written by one thread and read by
// the mixer's, neither waiting for the other. audio::Feeder writes them.

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace audio {

class Stream {
public:
    // Room for `seconds` of 48 kHz stereo (or more: a power of two of samples).
    explicit Stream(double seconds = 2.0);

    // The writer's -------------------------------------------------------
    // The sound's rate and channels (1 or 2), once, before the first write.
    void setFormat(uint32_t rate, int channels);
    size_t space() const;  // frames that fit now
    size_t write(const int16_t* samples, size_t frames);  // as many as fit
    // No more to come: `failed` when there was none to read at all.
    void end(bool failed = false);

    // The reader's (the mixer) -------------------------------------------
    // The format, once one is set (ready()).
    bool ready() const { return channels_.load(std::memory_order_acquire) != 0; }
    uint32_t rate() const { return rate_; }
    int channels() const { return channels_.load(std::memory_order_acquire); }
    size_t available() const;  // frames to read now
    size_t read(int16_t* out, size_t frames);
    size_t skip(size_t frames);
    // end() was called and everything written has been read.
    bool ended() const { return ended_.load(std::memory_order_acquire) && available() == 0; }
    bool failed() const { return failed_.load(std::memory_order_acquire); }

    // Either side: not wanted any more (the writer stops feeding it).
    void cancel() { cancelled_.store(true, std::memory_order_release); }
    bool cancelled() const { return cancelled_.load(std::memory_order_acquire); }

private:
    std::vector<int16_t> ring_;
    uint32_t mask_;  // ring_.size() - 1
    uint32_t rate_ = 0;
    std::atomic<int> channels_{0};
    // Samples written and read, ever (unsigned: their difference stays
    // right as they wrap).
    std::atomic<uint32_t> written_{0}, read_{0};
    std::atomic<bool> ended_{false}, failed_{false}, cancelled_{false};
};

} // namespace audio
