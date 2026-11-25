#include "play/movie_player.h"

#include "core/game_files.h"
#include "core/log.h"
#include "core/text.h"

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
    stop();
    core::GameFiles files(installDir_);
    for (const char* ext : {".webm", ".ogv", ".mkv", ".bik"}) {
        const auto path = files.findLayered("movies/" + name + ext);
        if (!path) continue;
        decoder_ = video::open(*path);
        if (decoder_) break;
    }
    if (!decoder_) {
        if (video::available()) core::logWarning("movie " + name + ": cannot play");
        return false;
    }
    core::logInfo("movie " + name + ": " + std::to_string(decoder_->width()) + "x" +
                  std::to_string(decoder_->height()) + ", " + std::to_string(decoder_->seconds()) + " s");
    name_ = name;
    looped_ = looped;
    time_ = 0.0;
    advance(0.0);
    return true;
}

void MoviePlayer::stop() {
    decoder_.reset();
    name_.clear();
}

bool MoviePlayer::finished() const {
    return decoder_ && !looped_ && time_ >= decoder_->seconds();
}

void MoviePlayer::advance(double seconds) {
    if (!decoder_) return;
    time_ += seconds;
    const double length = decoder_->seconds();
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
