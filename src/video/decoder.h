#pragma once

// Movies: one interface, one backend per build (docs/port/frontend.md,
// "Movies"). The FFmpeg backend reads the game's Bink 1 movies and, for
// mods, WebM (VP8, VP9) and Ogg (Theora); without FFmpeg in the build
// nothing opens and movie screens fall back to their length
// (docs/formats/movies.md).

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace video {

struct Frame {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgba;  // width x height x 4, rows top to bottom
};

// A movie's sound: 16-bit samples, `channels` (1 or 2) interleaved.
struct Audio {
    uint32_t rate = 0;
    int channels = 0;
    std::vector<int16_t> samples;
    bool empty() const { return samples.empty(); }
};

class Decoder {
public:
    virtual ~Decoder() = default;
    virtual uint32_t width() const = 0;
    virtual uint32_t height() const = 0;
    virtual double seconds() const = 0;  // the movie's length
    // The picture `t` seconds in (decoding forward from the last one asked
    // for; going back starts again from the beginning). True when `out`
    // holds a picture other than the last one given; false when it is the
    // same, or past the end.
    virtual bool frameAt(double t, Frame& out) = 0;
    // The movie's sound, all of it: its first sound track, as stereo when
    // it has more than two channels. Empty when it has none.
    // The movie's sound, decoded whole: with several tracks the one whose
    // id is `track` (Bink keeps one per language: docs/formats/movies.md;
    // none when it has no such track), a single track whatever `track`.
    virtual Audio audio(int track = 0) = 0;
};

// A stretch of a file's sound: its first sound track from `start` seconds
// for `seconds` (to its end if longer than what is left), as stereo when it
// has more than two channels. The game's streamed sound banks (the music
// and the speech, <bank>.dsb: ASF with WMA 2) hold all their entries in one
// file, each a stretch of it (docs/formats/audio-banks.md). Empty when it
// cannot be read or the build has no FFmpeg.
Audio decodeAudio(const std::string& path, double start, double seconds, int track = -1);

// Opens a movie file; null when it cannot be read, is of a kind the build
// does not decode, or the build has no movie support.
std::unique_ptr<Decoder> open(const std::string& path);

// Whether this build decodes movies at all.
bool available();

} // namespace video
