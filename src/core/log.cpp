#include "core/log.h"

#include <cstdio>
#include <string>
#include <vector>

namespace core {

namespace {

std::FILE* logFile = nullptr;
std::vector<std::string> early;       // lines before the file was opened
constexpr size_t kEarlyLines = 1000;  // at most

} // namespace

void log(LogLevel level, const std::string& message) {
    const char* prefix = level == LogLevel::Error ? "error: " : level == LogLevel::Warning ? "warning: " : "";
    std::fprintf(stderr, "%s%s\n", prefix, message.c_str());
    const std::string line = prefix + message + "\n";
    if (logFile) {
        // Each line flushed: what was written survives a crash.
        std::fputs(line.c_str(), logFile);
        std::fflush(logFile);
    } else if (early.size() < kEarlyLines) {
        early.push_back(line);
    }
}

bool setLogFile(const std::string& path) {
    if (logFile) std::fclose(logFile);
    logFile = std::fopen(path.c_str(), "w");
    if (!logFile) return false;
    for (const std::string& line : early) std::fputs(line.c_str(), logFile);
    early.clear();
    std::fflush(logFile);
    return true;
}

} // namespace core
