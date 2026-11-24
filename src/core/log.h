#pragma once

// Minimal logging to stderr (the game wrote its debug messages with
// OutputDebugStringA).

#include <string>

namespace core {

enum class LogLevel { Info, Warning, Error };

void log(LogLevel level, const std::string& message);

inline void logInfo(const std::string& message) { log(LogLevel::Info, message); }
inline void logWarning(const std::string& message) { log(LogLevel::Warning, message); }
inline void logError(const std::string& message) { log(LogLevel::Error, message); }

} // namespace core
