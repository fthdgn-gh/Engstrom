// A build without movie support: nothing opens (docs/port/frontend.md, "Movies").

#include "video/decoder.h"

namespace video {

std::unique_ptr<Decoder> open(const std::string&) {
    return nullptr;
}

Audio decodeAudio(const std::string&, double, double, int) {
    return {};
}

std::unique_ptr<AudioReader> openAudio(const std::string&, double, double, int) {
    return nullptr;
}

bool available() {
    return false;
}

} // namespace video
