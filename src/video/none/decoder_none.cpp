// A build without movie support: nothing opens (docs/port/frontend.md, "Movies").

#include "video/decoder.h"

namespace video {

std::unique_ptr<Decoder> open(const std::string&) {
    return nullptr;
}

bool available() {
    return false;
}

} // namespace video
