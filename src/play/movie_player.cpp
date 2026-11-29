#include "play/movie_player.h"

#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

#include <chrono>
#include <cmath>

namespace play {

MoviePlayer::MoviePlayer(gfx::Device& device, std::string installDir)
    : device_(device), installDir_(std::move(installDir)) {}

MoviePlayer::~MoviePlayer() {
    if (texture_) device_.destroyTexture(texture_);
}

bool MoviePlayer::play(const std::string& name, bool looped) {
    if (decoder_ && core::toLower(name) == core::toLower(name_)) {
        looped_ = looped;
        return true;
    }
    if (!decoder_ && core::toLower(name) == failed_) return false;
    stop();
    core::GameFiles files(installDir_);
    for (const char* ext : {".webm", ".ogv", ".mkv", ".mp4", ".m4v", ".mov", ".bik"}) {
        const auto path = files.findLayered("movies/" + name + ext);
        if (!path) continue;
        decoder_ = video::open(*path);
        if (decoder_) break;
    }
    if (!decoder_) {
        if (video::available()) core::logWarning("movie " + name + ": cannot play");
        failed_ = core::toLower(name);
        return false;
    }
    failed_.clear();
    core::logInfo("movie " + name + ": " + std::to_string(decoder_->width()) + "x" +
                  std::to_string(decoder_->height()) + ", " + std::to_string(decoder_->seconds()) + " s");
    name_ = name;
    looped_ = looped;
    time_ = 0.0;
    if (soundOut_) {
        const auto before = std::chrono::steady_clock::now();
        sound_ = decoder_->audio(track_);
        if (!sound_.empty()) {
            const double ms =
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
            core::logInfo("movie " + name + ": sound " + std::to_string(sound_.rate) + " Hz x" +
                          std::to_string(sound_.channels) + ", " +
                          std::to_string(double(sound_.samples.size()) / sound_.channels / sound_.rate) + " s (" +
                          std::to_string(int(ms)) + " ms to decode)");
            soundOut_(&sound_);
        }
    }
    advance(0.0);
    return true;
}

void MoviePlayer::stop() {
    if (soundOut_ && !sound_.empty()) soundOut_(nullptr);
    sound_ = {};
    decoder_.reset();
    name_.clear();
}

bool MoviePlayer::finished() const {
    return decoder_ && !looped_ && time_ >= decoder_->seconds();
}

void MoviePlayer::advance(double seconds) {
    if (!decoder_) return;
    const double length = decoder_->seconds();
    // A looped movie starting over starts its sound over.
    if (looped_ && length > 0.0 && soundOut_ && !sound_.empty() &&
        std::floor((time_ + seconds) / length) > std::floor(time_ / length)) {
        soundOut_(&sound_);
    }
    time_ += seconds;
    double t = time_;
    if (looped_ && length > 0.0) t = std::fmod(time_, length);
    if (!decoder_->frameAt(t, frame_)) return;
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

} // namespace play
