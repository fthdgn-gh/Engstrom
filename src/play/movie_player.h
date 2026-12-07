#pragma once

// The one movie the front end plays at a time (docs/formats/front-end.md,
// "The boot"; docs/formats/movies.md): a window's Movie element names it, it
// plays (looped or once) into a texture the window draws in the element's
// rectangle. A mod can replace a movie with a file of the same name in
// another format (movies/<name>.webm, .ogv, .mkv, .mp4, .m4v, .mov, before
// the game's .bik).
//
// A movie decodes on a thread of its own: the frame's thread says what time
// it is and takes the newest picture decoded (a slow target's decoding
// would otherwise hold every frame up); the picture may be a decode's time
// behind the sound. The first picture is decoded at once, so a new movie
// never opens on the last one's.

#include "audio/stream.h"
#include "core/crt_random.h"
#include "core/thread.h"
#include "gfx/device.h"
#include "video/decoder.h"

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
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
    double length() const { return playing() ? length_ : 0.0; }

    // Where a movie's sound goes: a stream of it (play::streamFile) as the
    // movie starts, and again each time a looped one starts over; null when
    // it stops. A movie without sound gives a stream that ends at once.
    using SoundOut = std::function<void(std::shared_ptr<audio::Stream> sound)>;
    void setSoundOut(SoundOut out) { soundOut_ = std::move(out); }
    // The sound track movies play from (the language's: assets::Language).
    void setAudioTrack(int track) { track_ = track; }

private:
    bool playing() const { return !name_.empty(); }
    void upload();
    // The decoding thread: pictures for the time asked for, until told to quit.
    void decode();
    void stopDecoding();

    gfx::Device& device_;
    std::string installDir_;
    std::string name_;
    std::string path_;  // its file
    // The last movie that could not be opened: not looked for again until
    // another is asked for (windows ask every frame; the search is slow on
    // a console's memory card).
    std::string failed_;
    core::CrtRandom random_;                   // a missing take's stand-in (whose stream the game draws from is Open)
    std::unique_ptr<video::Decoder> decoder_;  // the decoding thread's, once it runs
    double length_ = 0;
    video::Frame frame_;  // the picture last uploaded
    gfx::TextureId texture_ = 0;
    uint32_t textureWidth_ = 0, textureHeight_ = 0;
    double time_ = 0;
    bool looped_ = false;
    SoundOut soundOut_;
    int track_ = 0;

    // Between the frame's thread and the decoding thread (under mutex_).
    core::Thread thread_;
    std::mutex mutex_;
    std::condition_variable wake_;
    double wanted_ = -1.0;  // the time a picture is wanted for (-1: none new)
    video::Frame decoded_;  // the newest picture decoded
    bool fresh_ = false;    // decoded_ not yet taken
    bool quit_ = false;
};

} // namespace play
