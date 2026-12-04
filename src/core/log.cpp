#include "core/log.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

namespace core {

namespace {

std::atomic<bool> diagnostics{false};
std::mutex logLock;  // lines come from more than one thread (the feeder's, jobs)
std::FILE* logFile = nullptr;
size_t written = 0;                    // bytes in the file this run
std::string waiting;                   // lines not written yet
std::vector<std::string> early;        // lines before the file was opened
constexpr size_t kEarlyLines = 1000;   // at most
constexpr size_t kMaxBytes = 1 << 20;  // the file's cap (1 MiB): it never grows past it
constexpr size_t kWaitBytes = 16 * 1024;
constexpr auto kWaitTime = std::chrono::seconds(2);
std::chrono::steady_clock::time_point lastWrite;

// The waiting lines into the file (under logLock).
void write() {
    if (!logFile || waiting.empty()) return;
    if (written < kMaxBytes) {
        if (written + waiting.size() > kMaxBytes) {
            waiting.resize(kMaxBytes - written);
            waiting += "\n(the log stops here: it is kept under 1 MiB)\n";
        }
        std::fputs(waiting.c_str(), logFile);
        std::fflush(logFile);
        written += waiting.size();
    }
    waiting.clear();
    lastWrite = std::chrono::steady_clock::now();
}

// The waiting lines written as the program ends, however it ends normally
// (declared after what it uses, so destroyed before it).
struct FlushAtExit {
    ~FlushAtExit() { flushLog(); }
} flushAtExit;

} // namespace

void setDiagnostics(bool on) {
    diagnostics = on;
}

bool diagnosticsEnabled() {
    return diagnostics.load(std::memory_order_relaxed);
}

void log(LogLevel level, const std::string& message) {
    if (!logOn(level)) return;
    const char* prefix = level == LogLevel::Error ? "error: " : level == LogLevel::Warning ? "warning: " : "";
    std::fprintf(stderr, "%s%s\n", prefix, message.c_str());
    const std::string line = prefix + message + "\n";
    const std::lock_guard<std::mutex> lock(logLock);
    if (!logFile) {
        if (early.size() < kEarlyLines) early.push_back(line);
        return;
    }
    waiting += line;
    if (level >= LogLevel::Warning || waiting.size() >= kWaitBytes ||
        std::chrono::steady_clock::now() - lastWrite >= kWaitTime) {
        write();
    }
}

bool setLogFile(const std::string& path) {
    const std::lock_guard<std::mutex> lock(logLock);
    if (logFile) {
        write();
        std::fclose(logFile);
    }
    logFile = std::fopen(path.c_str(), "w");
    written = 0;
    if (!logFile) return false;
    for (const std::string& line : early) waiting += line;
    early.clear();
    write();
    return true;
}

void flushLog() {
    const std::lock_guard<std::mutex> lock(logLock);
    write();
}

void flushLogIfDue() {
    if (!kLogsBuilt) return;  // (errors are written at once)
    const std::lock_guard<std::mutex> lock(logLock);
    if (!waiting.empty() && std::chrono::steady_clock::now() - lastWrite >= kWaitTime) write();
}

} // namespace core
