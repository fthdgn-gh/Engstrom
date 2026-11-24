#include "core/log.h"

#include <cstdio>

namespace core {

void log(LogLevel level, const std::string& message) {
    const char* prefix = level == LogLevel::Error ? "error: " : level == LogLevel::Warning ? "warning: " : "";
    std::fprintf(stderr, "%s%s\n", prefix, message.c_str());
}

} // namespace core
