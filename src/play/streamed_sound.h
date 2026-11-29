#pragma once

// A file's sound streamed (decoded as it plays: the soundtrack, a movie's
// sound) instead of decoded whole first: the stream audio::Feeder fills, the
// file opened and read on its thread (video::openAudio), for a mixer to play
// (audio::Mixer::createStream).

#include "audio/stream.h"

#include <memory>
#include <string>

namespace play {

// The stretch from `start` for `seconds` of the file's sound (`track`: as
// video::openAudio). The stream ends failed when there is no sound to read.
std::shared_ptr<audio::Stream> streamFile(const std::string& path, double start, double seconds, int track = -1);

} // namespace play
