#include "play/streamed_sound.h"

#include "audio/feeder.h"
#include "video/decoder.h"

namespace play {

namespace {

class FileSource final : public audio::StreamSource {
public:
    FileSource(std::string path, double start, double seconds, int track)
        : path_(std::move(path)), start_(start), seconds_(seconds), track_(track) {}

    bool open(uint32_t& rate, int& channels) override {
        reader_ = video::openAudio(path_, start_, seconds_, track_);
        if (!reader_) return false;
        rate = reader_->rate();
        channels = reader_->channels();
        return true;
    }
    size_t read(int16_t* out, size_t frames) override { return reader_->read(out, frames); }

private:
    std::string path_;
    double start_, seconds_;
    int track_;
    std::unique_ptr<video::AudioReader> reader_;
};

} // namespace

std::shared_ptr<audio::Stream> streamFile(const std::string& path, double start, double seconds, int track) {
    return audio::feeder().start(std::make_unique<FileSource>(path, start, seconds, track));
}

} // namespace play
