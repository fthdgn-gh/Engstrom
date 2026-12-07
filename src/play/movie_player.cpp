#include "play/movie_player.h"

#include "core/game_files.h"
#include "core/log.h"
#include "core/sections.h"
#include "core/text.h"
#include "play/streamed_sound.h"

#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace play {

MoviePlayer::MoviePlayer(gfx::Device& device, std::string installDir)
    : device_(device), installDir_(std::move(installDir)) {}

MoviePlayer::~MoviePlayer() {
    stopDecoding();
    if (texture_) device_.destroyTexture(texture_);
}

bool MoviePlayer::play(const std::string& name, bool looped) {
    if (playing() && core::toLower(name) == core::toLower(name_)) {
        looped_ = looped;
        return true;
    }
    if (!playing() && core::toLower(name) == failed_) return false;
    stop();
    using Clock = std::chrono::steady_clock;
    const auto msSince = [](Clock::time_point t) {
        return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
    };
    const Clock::time_point start = Clock::now();
    double findMs = 0.0;
    core::GameFiles files(installDir_);
    const auto open = [&](const std::string& file) {
        for (const char* ext : {".webm", ".ogv", ".mkv", ".mp4", ".m4v", ".mov", ".bik"}) {
            Clock::time_point t = Clock::now();
            const auto path = files.findLayered("movies/" + file + ext);
            findMs += msSince(t);
            if (!path) continue;
            decoder_ = video::open(*path);
            if (!decoder_) continue;
            path_ = *path;
            return true;
        }
        return false;
    };
    if (!open(name) && !name.empty() && std::isdigit(static_cast<unsigned char>(name.back()))) {
        // A missing numbered take: take 1 or 2 in its place, in a random
        // order (the game's movie open; the leaders' clips lack many takes).
        const int r = random_.next() & 1;
        for (const int take : {r, 1 - r}) {
            std::string other = name;
            other.back() = char('1' + take);
            if (other != name && open(other)) {
                core::logInfo("movie " + name + ": missing, " + other + " instead");
                break;
            }
        }
    }
    if (!decoder_) {
        if (video::available()) core::logWarning("movie " + name + ": cannot play");
        failed_ = core::toLower(name);
        return false;
    }
    failed_.clear();
    length_ = decoder_->seconds();
    core::logInfo("movie " + name + ": " + std::to_string(decoder_->width()) + "x" +
                  std::to_string(decoder_->height()) + ", " + std::to_string(length_) + " s");
    name_ = name;
    looped_ = looped;
    time_ = 0.0;
    const double openMs = msSince(start) - findMs;
    Clock::time_point t = Clock::now();
    if (soundOut_) soundOut_(streamFile(path_, 0.0, 1e12, track_));
    const double soundMs = msSince(t);
    // The first picture now, then the thread decodes the rest.
    t = Clock::now();
    if (decoder_->frameAt(0.0, frame_)) upload();
    if (core::diagnosticsOn()) {
        char line[200];
        std::snprintf(
            line, sizeof line,
            "movie %s: started in %.0f ms (finding %.0f, opening %.0f, its sound %.0f, the first picture %.0f)",
            name.c_str(), msSince(start), findMs, openMs, soundMs, msSince(t));
        core::logDiagnostic(line);
    }
    quit_ = false;
    wanted_ = -1.0;
    fresh_ = false;
    // On the jobs' core, not the sound's: a large picture (the THQ logo's
    // 1024x768) takes most of a 25 fps frame to decode on the Vita, and the
    // movie's sound decodes on the sound's core meanwhile. The front end
    // leaves the jobs' core mostly idle.
    thread_ = core::Thread([this] { decode(); }, core::CoreUse::Jobs);
    return true;
}

void MoviePlayer::stop() {
    if (soundOut_ && playing()) soundOut_(nullptr);
    stopDecoding();
    decoder_.reset();
    name_.clear();
}

void MoviePlayer::stopDecoding() {
    if (!thread_.joinable()) return;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        quit_ = true;
    }
    wake_.notify_one();
    thread_.join();  // (waits out the picture being decoded)
}

bool MoviePlayer::finished() const {
    return playing() && !looped_ && time_ >= length_;
}

void MoviePlayer::advance(double seconds) {
    if (!playing()) return;
    // A looped movie starting over starts its sound over.
    if (looped_ && length_ > 0.0 && soundOut_ &&
        std::floor((time_ + seconds) / length_) > std::floor(time_ / length_)) {
        soundOut_(streamFile(path_, 0.0, 1e12, track_));
    }
    time_ += seconds;
    double t = time_;
    if (looped_ && length_ > 0.0) t = std::fmod(time_, length_);
    bool got = false;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        wanted_ = t;
        if (fresh_) {
            std::swap(frame_, decoded_);
            fresh_ = false;
            got = true;
        }
    }
    wake_.notify_one();
    if (got) upload();
}

void MoviePlayer::upload() {
    static core::Section& uploading = core::section("movie: upload");
    const core::SectionTimer timer(uploading);
    const gfx::TextureLevel level{frame_.width, frame_.height, frame_.rgba.data(), frame_.rgba.size()};
    if (!texture_ || textureWidth_ != frame_.width || textureHeight_ != frame_.height) {
        if (texture_) device_.destroyTexture(texture_);
        texture_ = device_.createTexture(gfx::TextureFormat::RGBA8, {level});
        textureWidth_ = frame_.width;
        textureHeight_ = frame_.height;
    } else {
        device_.updateTexture(texture_, level);
    }
}

void MoviePlayer::decode() {
    video::Frame picture;
    for (;;) {
        double t;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return quit_ || wanted_ >= 0.0; });
            if (quit_) return;
            t = wanted_;
            wanted_ = -1.0;
        }
        if (!decoder_->frameAt(t, picture)) continue;
        const std::lock_guard<std::mutex> lock(mutex_);
        std::swap(decoded_, picture);  // (a picture not yet taken is replaced: it is late)
        fresh_ = true;
    }
}

} // namespace play
