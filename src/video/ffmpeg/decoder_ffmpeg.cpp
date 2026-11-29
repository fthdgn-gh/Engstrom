// Movies through FFmpeg's libavformat and libavcodec, built with only the
// decoders the port needs (tools/build_ffmpeg.sh; docs/port/frontend.md,
// "Movies").

#include "video/decoder.h"

#include "core/log.h"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>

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

// A file's path as FFmpeg is to open it: through its file protocol by name,
// or a console's device prefix (the Vita's "ux0:") is taken for a protocol.
std::string fileUrl(const std::string& path) {
    return "file:" + path;
}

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
        sws_freeContext(sws_);
        av_frame_free(&frame_);
        av_packet_free(&packet_);
        avcodec_free_context(&codec_);
        avformat_close_input(&format_);
    }

    bool open(const std::string& path) {
        path_ = path;
        if (const int e = avformat_open_input(&format_, fileUrl(path).c_str(), nullptr, nullptr); e < 0) {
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
        timeBase_ = av_q2d(format_->streams[stream_]->time_base);
        const AVStream* s = format_->streams[stream_];
        if (s->duration > 0) {
            length_ = double(s->duration) * timeBase_;
        } else if (format_->duration > 0) {
            length_ = double(format_->duration) / AV_TIME_BASE;
        }
        return packet_ && frame_;
    }

    Audio audio(int track) override {
        // A second reading of the file, for its sound only, decoded whole.
        return decodeAudio(path_, 0.0, 1e12, track);
    }

    uint32_t width() const override { return uint32_t(codec_->width); }
    uint32_t height() const override { return uint32_t(codec_->height); }
    double seconds() const override { return length_; }

    bool frameAt(double t, Frame& out) override {
        if (t < shown_) rewind();
        bool got = false;
        for (;;) {
            if (!pending_) {
                if (!decodeNext()) break;
                pending_ = true;
            }
            // Show the decoded picture once its time has come (the first one
            // at once).
            if (pendingTime_ > t && (shown_ >= 0.0 || got)) break;
            convert(out);
            shown_ = pendingTime_;
            pending_ = false;
            got = true;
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

    void convert(Frame& out) {
        const int w = frame_->width, h = frame_->height;
        sws_ = sws_getCachedContext(sws_, w, h, AVPixelFormat(frame_->format), w, h, AV_PIX_FMT_RGBA, SWS_BILINEAR,
                                    nullptr, nullptr, nullptr);
        out.width = uint32_t(w);
        out.height = uint32_t(h);
        out.rgba.resize(size_t(w) * size_t(h) * 4);
        uint8_t* dst[4] = {out.rgba.data(), nullptr, nullptr, nullptr};
        const int stride[4] = {w * 4, 0, 0, 0};
        sws_scale(sws_, frame_->data, frame_->linesize, 0, h, dst, stride);
    }

    std::string path_;
    AVFormatContext* format_ = nullptr;
    AVCodecContext* codec_ = nullptr;
    SwsContext* sws_ = nullptr;
    AVPacket* packet_ = nullptr;
    AVFrame* frame_ = nullptr;
    int stream_ = -1;
    double timeBase_ = 0, length_ = 0;
    double shown_ = -1.0, pendingTime_ = 0;  // the picture last given; the decoded one waiting
    bool pending_ = false, ended_ = false;
};

} // namespace

Audio decodeAudio(const std::string& path, double start, double seconds, int track) {
    av_log_set_level(AV_LOG_ERROR);  // not ASF's notes on its timestamps
    Audio out;
    AVFormatContext* format = nullptr;
    if (const int e = avformat_open_input(&format, fileUrl(path).c_str(), nullptr, nullptr); e < 0) {
        failed("opening", path, e);
        return out;
    }
    AVCodecContext* codec = nullptr;
    AVPacket* packet = av_packet_alloc();
    AVFrame* frame = av_frame_alloc();
    const AVCodec* decoder = nullptr;
    int stream = avformat_find_stream_info(format, nullptr) >= 0
                     ? av_find_best_stream(format, AVMEDIA_TYPE_AUDIO, -1, -1, &decoder, 0)
                     : -1;
    // Several tracks (a Bink movie's languages): the one with the id asked
    // for, else none.
    if (stream >= 0 && track >= 0) {
        std::vector<int> audio;
        for (unsigned i = 0; i < format->nb_streams; ++i) {
            if (format->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) audio.push_back(int(i));
        }
        if (audio.size() > 1) {
            stream = -1;
            for (int i : audio) {
                if (format->streams[i]->id == track) stream = i;
            }
            decoder = stream >= 0 ? avcodec_find_decoder(format->streams[stream]->codecpar->codec_id) : nullptr;
        }
    }
    // (No audio stream is no failure: many movies are silent.)
    if (stream >= 0 && decoder && packet && frame) codec = avcodec_alloc_context3(decoder);
    const bool opened = codec && avcodec_parameters_to_context(codec, format->streams[stream]->codecpar) >= 0 &&
                        avcodec_open2(codec, decoder, nullptr) >= 0;
    if (stream >= 0 && decoder && !opened) failed("opening the audio decoder", path);
    if (opened) {
        out.rate = uint32_t(codec->sample_rate);
        out.channels = std::clamp(codec->ch_layout.nb_channels, 1, 2);
        const AVRational base = format->streams[stream]->time_base;
        // Seek a second before the start (ASF seeks land a little late);
        // the blocks are then trimmed to the stretch by their timestamps,
        // sample by sample.
        if (start > 0.0) {
            const auto at = int64_t(std::max(0.0, start - 1.0) / av_q2d(base));
            av_seek_frame(format, stream, at, AVSEEK_FLAG_BACKWARD);
        }
        const auto first = int64_t(std::llround(start * out.rate));
        const auto end = seconds >= 1e11 ? INT64_MAX : first + int64_t(std::llround(seconds * out.rate));
        std::vector<int16_t> block;
        bool done = false;
        // Blocks follow on from the last. A timestamp places one only where
        // it disagrees by more than 0.1 s (an ASF packet's blocks share its
        // timestamp); after a seek nothing is placed until one has one.
        int64_t cursor = 0;
        bool placed = start <= 0.0;
        const auto drain = [&] {
            while (!done && avcodec_receive_frame(codec, frame) == 0) {
                const int64_t pts = frame->best_effort_timestamp;
                if (pts == AV_NOPTS_VALUE && !placed) continue;
                int64_t at = cursor;
                if (pts != AV_NOPTS_VALUE) {
                    const auto stamped = int64_t(std::llround(double(pts) * av_q2d(base) * out.rate));
                    if (!placed || stamped - cursor > int64_t(out.rate) / 10) at = stamped;  // forward only
                }
                placed = true;
                block.clear();
                appendSamples(*frame, out.channels, block);
                const int64_t count = int64_t(block.size()) / out.channels;
                const int64_t from = std::clamp<int64_t>(first - at, 0, count);
                const int64_t to = std::clamp<int64_t>(end - at, 0, count);
                if (to > from) {
                    out.samples.insert(out.samples.end(), block.begin() + from * out.channels,
                                       block.begin() + to * out.channels);
                }
                cursor = at + count;
                if (cursor >= end) done = true;
            }
        };
        while (!done && av_read_frame(format, packet) >= 0) {
            if (packet->stream_index == stream && avcodec_send_packet(codec, packet) >= 0) drain();
            av_packet_unref(packet);
        }
        if (!done) {
            avcodec_send_packet(codec, nullptr);
            drain();
        }
    }
    av_frame_free(&frame);
    av_packet_free(&packet);
    avcodec_free_context(&codec);
    avformat_close_input(&format);
    if (out.samples.empty()) {
        if (opened) core::logWarning("ffmpeg: no sound decoded from " + path);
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
