#pragma once

// Minimal logging to stderr (the game wrote its debug messages with
// OutputDebugStringA), and to a file once one is set (the user's folder's
// engstrom.log: the only log a console shows anyone).

#include <string>

namespace core {

enum class LogLevel { Info, Warning, Error };

void log(LogLevel level, const std::string& message);

inline void logInfo(const std::string& message) {
    log(LogLevel::Info, message);
}
inline void logWarning(const std::string& message) {
    log(LogLevel::Warning, message);
}
inline void logError(const std::string& message) {
    log(LogLevel::Error, message);
}

// Every line from now on also into `path` (started afresh each run, each
// line flushed, never past 1 MiB), the lines logged before it first; false
// if it cannot be opened.
bool setLogFile(const std::string& path);

} // namespace core
