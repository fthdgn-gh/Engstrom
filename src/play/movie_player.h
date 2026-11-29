#pragma once

// The one movie the front end plays at a time (docs/formats/front-end.md,
// "The boot"; docs/formats/movies.md): a window's Movie element names it, it
// plays (looped or once) into a texture the window draws in the element's
// rectangle. A mod can replace a movie with a file of the same name in
// another format (movies/<name>.webm, .ogv, .mkv, .mp4, .m4v, .mov, before
// the game's .bik).

#include "audio/stream.h"
#include "gfx/device.h"
#include "video/decoder.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace play {

class MoviePlayer {
public:
    MoviePlayer(gfx::Device& device, std::string installDir);
    ~MoviePlayer();
    MoviePlayer(const MoviePlayer&) = delete;
    MoviePlayer& operator=(const MoviePlayer&) = delete;

    // Plays `name` (movies/<name>); a movie already playing under that name
    // carries on. False when it cannot be played (none, or no movie support).
    bool play(const std::string& name, bool looped);
    void stop();
    const std::string& name() const { return name_; }

    // Time passes: the picture for now goes into the texture.
    void advance(double seconds);
    gfx::TextureId texture() const { return texture_; }  // 0 until the first picture
    bool finished() const;                               // a movie played once has ended
    double length() const { return decoder_ ? decoder_->seconds() : 0.0; }

    // Where a movie's sound goes: a stream of it (play::streamFile) as the
    // movie starts, and again each time a looped one starts over; null when
    // it stops. A movie without sound gives a stream that ends at once.
    using SoundOut = std::function<void(std::shared_ptr<audio::Stream> sound)>;
    void setSoundOut(SoundOut out) { soundOut_ = std::move(out); }
    // The sound track movies play from (the language's: assets::Language).
    void setAudioTrack(int track) { track_ = track; }

private:
    gfx::Device& device_;
    std::string installDir_;
    std::string name_;
    std::string path_;  // its file
    // The last movie that could not be opened: not looked for again until
    // another is asked for (windows ask every frame; the search is slow on
    // a console's memory card).
    std::string failed_;
    std::unique_ptr<video::Decoder> decoder_;
    video::Frame frame_;
    gfx::TextureId texture_ = 0;
    uint32_t textureWidth_ = 0, textureHeight_ = 0;
    double time_ = 0;
    bool looped_ = false;
    SoundOut soundOut_;
    int track_ = 0;
};

} // namespace play
