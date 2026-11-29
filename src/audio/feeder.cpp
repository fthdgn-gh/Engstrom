#include "audio/feeder.h"

#include "core/sections.h"

#include <chrono>

namespace audio {

namespace {

constexpr size_t kChunk = 2048;  // frames read at a time
// How often the thread looks again while every stream is full: well inside
// what a stream holds (seconds), so none runs dry.
constexpr auto kInterval = std::chrono::milliseconds(20);

} // namespace

Feeder::Feeder() : thread_([this] { run(); }, core::CoreUse::Background) {}

Feeder::~Feeder() {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
    }
    wake_.notify_one();
    thread_.join();
}

std::shared_ptr<Stream> Feeder::start(std::unique_ptr<StreamSource> source, double seconds) {
    auto stream = std::make_shared<Stream>(seconds);
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        added_.push_back({stream, std::move(source), false});
    }
    wake_.notify_one();
    return stream;
}

bool Feeder::feed(Feed& f) {
    // Not wanted: cancelled, or held by the feeder alone.
    if (f.stream->cancelled() || f.stream.use_count() == 1) return false;
    if (!f.opened) {
        uint32_t rate = 0;
        int channels = 0;
        if (!f.source->open(rate, channels) || rate == 0) {
            f.stream->end(true);
            return false;
        }
        f.stream->setFormat(rate, channels);
        f.opened = true;
    }
    std::vector<int16_t> chunk(kChunk * 2);
    while (f.stream->space() >= kChunk) {
        static core::Section& section = core::section("audio: decoding streams (feeder)");
        const core::SectionTimer timer(section);
        const size_t got = f.source->read(chunk.data(), kChunk);
        f.stream->write(chunk.data(), got);
        if (got < kChunk) {
            f.stream->end();
            return false;
        }
    }
    return true;
}

void Feeder::run() {
    std::vector<Feed> feeds;
    for (;;) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait_for(lock, kInterval, [this] { return quit_ || !added_.empty(); });
            if (quit_) break;
            for (Feed& f : added_) feeds.push_back(std::move(f));
            added_.clear();
        }
        // (Sources are closed here too: on this thread, as they were read.)
        for (size_t i = 0; i < feeds.size();) {
            if (feed(feeds[i])) {
                ++i;
            } else {
                feeds.erase(feeds.begin() + std::ptrdiff_t(i));
            }
        }
    }
}

Feeder& feeder() {
    static Feeder f;
    return f;
}

} // namespace audio
