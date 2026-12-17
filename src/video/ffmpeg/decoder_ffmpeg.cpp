// Movies through FFmpeg's libavformat and libavcodec, built with only the
// decoders the port needs (tools/build_ffmpeg.sh; docs/port/frontend.md,
// "Movies").

#include "video/decoder.h"

#include "core/log.h"
#include "core/sections.h"
#include "core/storage.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavformat/avio.h>
#include <libavutil/imgutils.h>
#include <libavutil/mem.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>

namespace video {

namespace {

// A step that failed, in the log with FFmpeg's reason: false.
bool failed(const char* step, const std::string& path, int code = 0) {
    std::string reason;
    if (code < 0) {
        char text[AV_ERROR_MAX_STRING_SIZE] = {};
        av_strerror(code, text, sizeof text);
        reason = std::string(": ") + text;
    }
    core::logWarning(std::string("ffmpeg: ") + step + " failed for " + path + reason);
    return false;
}

// Held while FFmpeg opens or closes anything: built without threads (the
// Vita's), its one-time set-ups are not guarded, and readers run on other
// threads than the movies. Decoding in contexts of their own needs no lock.
// Never destroyed: readers may close as the program's statics go.
std::mutex& ffmpegLock() {
    static auto* lock = new std::mutex;
    return *lock;
}

// A file's path as FFmpeg is to open it: through its file protocol by name,
// or a console's device prefix (the Vita's "ux0:") is taken for a protocol.
std::string fileUrl(const std::string& path) {
    return "file:" + path;
}

// A file FFmpeg reads through core::storage (one in a folder a platform
// serves, such as Android's chosen folder, which has no path FFmpeg could
// open), or by its path with FFmpeg's own file protocol.
class Input {
public:
    ~Input() {
        if (io_) av_freep(&io_->buffer);
        avio_context_free(&io_);
    }

    // Opens `path` into `format` (avformat_open_input's).
    int open(AVFormatContext*& format, const std::string& path) {
        if (!core::storage::inTree(path)) return avformat_open_input(&format, fileUrl(path).c_str(), nullptr, nullptr);
        file_ = core::storage::open(path);
        if (!file_) return AVERROR(ENOENT);
        constexpr int kBuffer = 64 * 1024;
        auto* buffer = static_cast<unsigned char*>(av_malloc(kBuffer));
        io_ = buffer ? avio_alloc_context(buffer, kBuffer, 0, this, &Input::read, nullptr, &Input::seek) : nullptr;
        if (!io_) {
            av_free(buffer);
            return AVERROR(ENOMEM);
        }
        format = avformat_alloc_context();
        if (!format) return AVERROR(ENOMEM);
        format->pb = io_;  // (avformat_close_input leaves it: freed here)
        return avformat_open_input(&format, nullptr, nullptr, nullptr);
    }

private:
    static int read(void* opaque, uint8_t* out, int size) {
        auto& in = *static_cast<Input*>(opaque);
        const uint64_t left = in.file_->size() - std::min(in.at_, in.file_->size());
        const size_t n = size_t(std::min<uint64_t>(uint64_t(size), left));
        if (n == 0) return AVERROR_EOF;
        if (!in.file_->readAt(in.at_, out, n)) return AVERROR(EIO);
        in.at_ += n;
        return int(n);
    }

    static int64_t seek(void* opaque, int64_t offset, int whence) {
        auto& in = *static_cast<Input*>(opaque);
        const auto size = int64_t(in.file_->size());
        switch (whence & ~AVSEEK_FORCE) {
            case AVSEEK_SIZE:
                return size;
            case SEEK_SET:
                break;
            case SEEK_CUR:
                offset += int64_t(in.at_);
                break;
            case SEEK_END:
                offset += size;
                break;
            default:
                return AVERROR(EINVAL);
        }
        if (offset < 0) return AVERROR(EINVAL);
        in.at_ = uint64_t(offset);
        return offset;
    }

    std::unique_ptr<core::storage::File> file_;
    AVIOContext* io_ = nullptr;
    uint64_t at_ = 0;
};

// One decoded block of sound, appended to `out` as 16-bit samples of
// `channels` (the first two of the block's).
void appendSamples(const AVFrame& frame, int channels, std::vector<int16_t>& out) {
    const int have = frame.ch_layout.nb_channels;
    const auto format = AVSampleFormat(frame.format);
    const bool planar = av_sample_fmt_is_planar(format) != 0;
    const auto sample = [&](int i, int c) -> float {
        const int ch = std::min(c, have - 1);
        const uint8_t* plane = planar ? frame.extended_data[ch] : frame.extended_data[0];
        const int at = planar ? i : i * have + ch;
        switch (av_get_packed_sample_fmt(format)) {
            case AV_SAMPLE_FMT_FLT:
                return reinterpret_cast<const float*>(plane)[at];
            case AV_SAMPLE_FMT_S16:
                return reinterpret_cast<const int16_t*>(plane)[at] / 32768.0f;
            case AV_SAMPLE_FMT_S32:
                return float(reinterpret_cast<const int32_t*>(plane)[at] / 2147483648.0);
            case AV_SAMPLE_FMT_DBL:
                return float(reinterpret_cast<const double*>(plane)[at]);
            default:
                return 0.0f;
        }
    };
    for (int i = 0; i < frame.nb_samples; ++i) {
        for (int c = 0; c < channels; ++c) {
            const float v = std::clamp(sample(i, c), -1.0f, 1.0f);
            out.push_back(int16_t(std::lround(v * 32767.0f)));
        }
    }
}

class FfmpegDecoder final : public Decoder {
public:
    ~FfmpegDecoder() override {
        const std::lock_guard<std::mutex> lock(ffmpegLock());
        sws_freeContext(sws_);
        av_frame_free(&frame_);
        av_frame_free(&due_);
        av_packet_free(&packet_);
        avcodec_free_context(&codec_);
        avformat_close_input(&format_);
    }

    bool open(const std::string& path) {
        const std::lock_guard<std::mutex> lock(ffmpegLock());
        path_ = path;
        if (const int e = input_.open(format_, path); e < 0) {
            return failed("opening", path, e);
        }
        if (const int e = avformat_find_stream_info(format_, nullptr); e < 0) return failed("reading streams", path, e);
        const AVCodec* codec = nullptr;
        stream_ = av_find_best_stream(format_, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
        if (stream_ < 0 || !codec) return failed("finding a video stream", path, stream_);
        codec_ = avcodec_alloc_context3(codec);
        if (!codec_ || avcodec_parameters_to_context(codec_, format_->streams[stream_]->codecpar) < 0) {
            return failed("setting up the decoder", path);
        }
        if (const int e = avcodec_open2(codec_, codec, nullptr); e < 0) return failed("opening the decoder", path, e);
        packet_ = av_packet_alloc();
        frame_ = av_frame_alloc();
        due_ = av_frame_alloc();
        timeBase_ = av_q2d(format_->streams[stream_]->time_base);
        const AVStream* s = format_->streams[stream_];
        if (s->duration > 0) {
            length_ = double(s->duration) * timeBase_;
        } else if (format_->duration > 0) {
            length_ = double(format_->duration) / AV_TIME_BASE;
        }
        return packet_ && frame_ && due_;
    }

    uint32_t width() const override { return uint32_t(codec_->width); }
    uint32_t height() const override { return uint32_t(codec_->height); }
    double seconds() const override { return length_; }

    bool frameAt(double t, Frame& out) override {
        static core::Section& decoding = core::section("movie: decode");
        static core::Section& converting = core::section("movie: convert");
        if (t < shown_) rewind();
        bool got = false;
        {
            const core::SectionTimer timer(decoding);
            for (;;) {
                if (!pending_) {
                    if (!decodeNext()) break;
                    pending_ = true;
                }
                // A decoded picture is due once its time has come (the first
                // one at once); of several due, only the last is converted.
                if (pendingTime_ > t && (shown_ >= 0.0 || got)) break;
                av_frame_unref(due_);
                av_frame_move_ref(due_, frame_);
                shown_ = pendingTime_;
                pending_ = false;
                got = true;
            }
        }
        if (got) {
            const core::SectionTimer timer(converting);
            convert(*due_, out);
        }
        return got;
    }

private:
    bool decodeNext() {
        for (;;) {
            const int r = avcodec_receive_frame(codec_, frame_);
            if (r == 0) {
                const int64_t pts = frame_->best_effort_timestamp;
                pendingTime_ = pts == AV_NOPTS_VALUE ? shown_ + 1.0 / 25.0 : double(pts) * timeBase_;
                return true;
            }
            if (r != AVERROR(EAGAIN) || ended_) return false;
            if (av_read_frame(format_, packet_) < 0) {
                ended_ = true;
                avcodec_send_packet(codec_, nullptr);  // let the decoder give what it holds
                continue;
            }
            if (packet_->stream_index == stream_) avcodec_send_packet(codec_, packet_);
            av_packet_unref(packet_);
        }
    }

    void rewind() {
        av_seek_frame(format_, stream_, 0, AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(codec_);
        shown_ = -1.0;
        pending_ = false;
        ended_ = false;
    }

    void convert(const AVFrame& frame, Frame& out) {
        const int w = frame.width, h = frame.height;
        sws_ = sws_getCachedContext(sws_, w, h, AVPixelFormat(frame.format), w, h, AV_PIX_FMT_RGBA, SWS_BILINEAR,
                                    nullptr, nullptr, nullptr);
        out.width = uint32_t(w);
        out.height = uint32_t(h);
        out.rgba.resize(size_t(w) * size_t(h) * 4);
        uint8_t* dst[4] = {out.rgba.data(), nullptr, nullptr, nullptr};
        const int stride[4] = {w * 4, 0, 0, 0};
        sws_scale(sws_, frame.data, frame.linesize, 0, h, dst, stride);
    }

    std::string path_;
    Input input_;  // format_'s source (outlives it: closed in the destructor's body)
    AVFormatContext* format_ = nullptr;
    AVCodecContext* codec_ = nullptr;
    SwsContext* sws_ = nullptr;
    AVPacket* packet_ = nullptr;
    AVFrame* frame_ = nullptr;  // the picture decoded last
    AVFrame* due_ = nullptr;    // the last one due, kept to be converted
    int stream_ = -1;
    double timeBase_ = 0, length_ = 0;
    double shown_ = -1.0, pendingTime_ = 0;  // the picture last given; the decoded one waiting
    bool pending_ = false, ended_ = false;
};

// A stretch of a file's sound, decoded a block at a time.
class FfmpegAudioReader final : public AudioReader {
public:
    ~FfmpegAudioReader() override {
        const std::lock_guard<std::mutex> lock(ffmpegLock());
        av_frame_free(&frame_);
        av_packet_free(&packet_);
        avcodec_free_context(&codec_);
        avformat_close_input(&format_);
    }

    // False when there is no sound to read (a silent movie is no failure:
    // only a decoder that will not open is logged).
    bool open(const std::string& path, double start, double seconds, int track) {
        const std::lock_guard<std::mutex> lock(ffmpegLock());
        path_ = path;
        av_log_set_level(AV_LOG_ERROR);  // not ASF's notes on its timestamps
        if (const int e = input_.open(format_, path); e < 0) {
            return failed("opening", path, e);
        }
        packet_ = av_packet_alloc();
        frame_ = av_frame_alloc();
        const AVCodec* decoder = nullptr;
        stream_ = avformat_find_stream_info(format_, nullptr) >= 0
                      ? av_find_best_stream(format_, AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0)
                      : -1;
        // Several tracks (a Bink movie's languages): the one with the id
        // asked for, else none.
        if (stream_ >= 0 && track >= 0) {
            std::vector<int> audio;
            for (unsigned i = 0; i < format_->nb_streams; ++i) {
                if (format_->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) audio.push_back(int(i));
            }
            if (audio.size() > 1) {
                stream_ = -1;
                for (int i : audio) {
                    if (format_->streams[i]->id == track) stream_ = i;
                }
                decoder = stream_ >= 0 ? avcodec_find_decoder(format_->streams[stream_]->codecpar->codec_id) : nullptr;
            }
        }
        if (stream_ < 0 || !decoder || !packet_ || !frame_) return false;
        codec_ = avcodec_alloc_context3(decoder);
        if (!codec_ || avcodec_parameters_to_context(codec_, format_->streams[stream_]->codecpar) < 0 ||
            avcodec_open2(codec_, decoder, nullptr) < 0) {
            return failed("opening the audio decoder", path);
        }
        rate_ = uint32_t(codec_->sample_rate);
        channels_ = std::clamp(codec_->ch_layout.nb_channels, 1, 2);
        base_ = format_->streams[stream_]->time_base;
        // Seek a second before the start (ASF seeks land a little late); the
        // blocks are then trimmed to the stretch by their timestamps, sample
        // by sample.
        if (start > 0.0) {
            const auto at = int64_t(std::max(0.0, start - 1.0) / av_q2d(base_));
            av_seek_frame(format_, stream_, at, AVSEEK_FLAG_BACKWARD);
        }
        first_ = int64_t(std::llround(start * rate_));
        end_ = seconds >= 1e11 ? INT64_MAX : first_ + int64_t(std::llround(seconds * rate_));
        placed_ = start <= 0.0;
        return true;
    }

    uint32_t rate() const override { return rate_; }
    int channels() const override { return channels_; }

    size_t read(int16_t* out, size_t frames) override {
        size_t done = 0;
        while (done < frames) {
            if (offset_ >= pending_.size() && !decodeMore()) break;
            const size_t take = std::min(frames - done, (pending_.size() - offset_) / size_t(channels_));
            std::copy_n(pending_.begin() + std::ptrdiff_t(offset_), take * size_t(channels_),
                        out + done * size_t(channels_));
            offset_ += take * size_t(channels_);
            done += take;
        }
        return done;
    }

private:
    // The next decoded blocks of the stretch into pending_; false at its end.
    bool decodeMore() {
        pending_.clear();
        offset_ = 0;
        while (!ended_) {
            while (!ended_ && avcodec_receive_frame(codec_, frame_) == 0) place(*frame_);
            if (!pending_.empty()) return true;
            if (ended_ || flushed_) break;
            if (av_read_frame(format_, packet_) < 0) {
                avcodec_send_packet(codec_, nullptr);  // let the decoder give what it holds
                flushed_ = true;
                continue;
            }
            if (packet_->stream_index == stream_) avcodec_send_packet(codec_, packet_);
            av_packet_unref(packet_);
        }
        ended_ = true;
        return !pending_.empty();
    }

    // A block, trimmed to the stretch. Blocks follow on from the last; a
    // timestamp places one only where it disagrees by more than 0.1 s (an
    // ASF packet's blocks share its timestamp); after a seek nothing is
    // placed until one has one.
    void place(const AVFrame& frame) {
        const int64_t pts = frame.best_effort_timestamp;
        if (pts == AV_NOPTS_VALUE && !placed_) return;
        int64_t at = cursor_;
        if (pts != AV_NOPTS_VALUE) {
            const auto stamped = int64_t(std::llround(double(pts) * av_q2d(base_) * rate_));
            if (!placed_ || stamped - cursor_ > int64_t(rate_) / 10) at = stamped;  // forward only
        }
        placed_ = true;
        block_.clear();
        appendSamples(frame, channels_, block_);
        const int64_t count = int64_t(block_.size()) / channels_;
        const int64_t from = std::clamp<int64_t>(first_ - at, 0, count);
        const int64_t to = std::clamp<int64_t>(end_ - at, 0, count);
        if (to > from) {
            pending_.insert(pending_.end(), block_.begin() + from * channels_, block_.begin() + to * channels_);
        }
        cursor_ = at + count;
        if (cursor_ >= end_) ended_ = true;
    }

    std::string path_;
    Input input_;  // format_'s source (outlives it: closed in the destructor's body)
    AVFormatContext* format_ = nullptr;
    AVCodecContext* codec_ = nullptr;
    AVPacket* packet_ = nullptr;
    AVFrame* frame_ = nullptr;
    int stream_ = -1;
    AVRational base_{1, 1};
    uint32_t rate_ = 0;
    int channels_ = 1;
    int64_t first_ = 0, end_ = 0;  // the stretch, in frames of the file's sound
    int64_t cursor_ = 0;           // where the next block goes
    bool placed_ = false, flushed_ = false, ended_ = false;
    std::vector<int16_t> block_;    // a decoded block, before trimming
    std::vector<int16_t> pending_;  // decoded, not yet read
    size_t offset_ = 0;             // samples of pending_ read
};

} // namespace

std::unique_ptr<AudioReader> openAudio(const std::string& path, double start, double seconds, int track) {
    auto reader = std::make_unique<FfmpegAudioReader>();
    if (!reader->open(path, start, seconds, track)) return nullptr;
    return reader;
}

Tags readTags(const std::string& path) {
    Tags out;
    const std::lock_guard<std::mutex> lock(ffmpegLock());
    av_log_set_level(AV_LOG_ERROR);
    Input input;
    AVFormatContext* format = nullptr;
    if (input.open(format, path) < 0) return out;
    // The first of each found: an MP3's ID3, a FLAC's and an M4A's tags are
    // the file's; Ogg keeps its Vorbis comments on the stream.
    const auto take = [&](const AVDictionary* tags) {
        const auto get = [&](const char* key) {
            const AVDictionaryEntry* e = av_dict_get(tags, key, nullptr, 0);
            return e && e->value ? std::string(e->value) : std::string();
        };
        if (out.title.empty()) out.title = get("title");
        if (out.artist.empty()) out.artist = get("artist");
        if (out.artist.empty()) out.artist = get("album_artist");
    };
    take(format->metadata);
    for (unsigned i = 0; i < format->nb_streams; ++i) {
        if (format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) take(format->streams[i]->metadata);
    }
    avformat_close_input(&format);  // before `input` goes: it may be reading through it
    return out;
}

Audio decodeAudio(const std::string& path, double start, double seconds, int track) {
    Audio out;
    const std::unique_ptr<AudioReader> reader = openAudio(path, start, seconds, track);
    if (!reader) return out;
    out.rate = reader->rate();
    out.channels = reader->channels();
    constexpr size_t kChunk = 4096;
    for (;;) {
        const size_t have = out.samples.size();
        out.samples.resize(have + kChunk * size_t(out.channels));
        const size_t got = reader->read(out.samples.data() + have, kChunk);
        out.samples.resize(have + got * size_t(out.channels));
        if (got < kChunk) break;
    }
    if (out.samples.empty()) {
        core::logWarning("ffmpeg: no sound decoded from " + path);
        return {};
    }
    return out;
}

std::unique_ptr<Decoder> open(const std::string& path) {
    auto d = std::make_unique<FfmpegDecoder>();
    if (!d->open(path)) return nullptr;
    return d;
}

bool available() {
    return true;
}

} // namespace video
