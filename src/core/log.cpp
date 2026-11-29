#include "core/log.h"

#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace core {

namespace {

std::mutex logLock;  // lines come from more than one thread (the feeder's, jobs)
std::FILE* logFile = nullptr;
size_t written = 0;                    // bytes in the file this run
std::vector<std::string> early;        // lines before the file was opened
constexpr size_t kEarlyLines = 1000;   // at most
constexpr size_t kMaxBytes = 1 << 20;  // the file's cap (1 MiB): it never grows past it

void toFile(const std::string& line) {
    if (written >= kMaxBytes) return;
    if (written + line.size() > kMaxBytes) {
        static const char kCut[] = "(the log stops here: it is kept under 1 MiB)\n";
        std::fputs(kCut, logFile);
        written = kMaxBytes;
    } else {
        std::fputs(line.c_str(), logFile);
        written += line.size();
    }
    // Each line flushed: what was written survives a crash.
    std::fflush(logFile);
}

} // namespace

void log(LogLevel level, const std::string& message) {
    const char* prefix = level == LogLevel::Error ? "error: " : level == LogLevel::Warning ? "warning: " : "";
    std::fprintf(stderr, "%s%s\n", prefix, message.c_str());
    const std::string line = prefix + message + "\n";
    const std::lock_guard<std::mutex> lock(logLock);
    if (logFile) {
        toFile(line);
    } else if (early.size() < kEarlyLines) {
        early.push_back(line);
    }
}

bool setLogFile(const std::string& path) {
    const std::lock_guard<std::mutex> lock(logLock);
    if (logFile) std::fclose(logFile);
    logFile = std::fopen(path.c_str(), "w");
    written = 0;
    if (!logFile) return false;
    for (const std::string& line : early) toFile(line);
    early.clear();
    return true;
}

} // namespace core
