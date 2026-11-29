#pragma once

// The thread that decodes streamed sound (audio::Stream) ahead of the
// mixers playing it: each stream's source is opened there (opening a file
// and seeking into it can take a moment on a slow target) and read a piece
// at a time while its stream has room. One thread for every stream there is.
// A stream is fed until it ends, is cancelled, or no one else holds it.

#include "audio/stream.h"
#include "core/thread.h"

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace audio {

// Where a stream's sound comes from: opened and read on the feeder's thread.
class StreamSource {
public:
    virtual ~StreamSource() = default;
    // False when there is nothing to read (the stream then ends, failed).
    virtual bool open(uint32_t& rate, int& channels) = 0;
    // Up to `frames` frames; fewer only at the end (0: ended).
    virtual size_t read(int16_t* out, size_t frames) = 0;
};

class Feeder {
public:
    Feeder();
    ~Feeder();
    Feeder(const Feeder&) = delete;
    Feeder& operator=(const Feeder&) = delete;

    // A stream of `source` with room for `seconds`, fed from now on.
    std::shared_ptr<Stream> start(std::unique_ptr<StreamSource> source, double seconds = 2.0);

private:
    struct Feed {
        std::shared_ptr<Stream> stream;
        std::unique_ptr<StreamSource> source;
        bool opened = false;
    };
    void run();
    // Feeds one stream as far as it has room; false once it is done with.
    bool feed(Feed& f);

    std::mutex mutex_;
    std::condition_variable wake_;
    std::vector<Feed> added_;  // started, not yet taken up by the thread
    bool quit_ = false;
    core::Thread thread_;
};

// The program's feeder, started on first use.
Feeder& feeder();

} // namespace audio
