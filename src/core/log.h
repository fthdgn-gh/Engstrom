#pragma once

// The log: to stderr, and to a file once one is set (the user's folder's
// engstrom.log: the only log a console shows anyone). The game wrote its
// debug messages with OutputDebugStringA.
//
// Four levels:
//   Error       always logged.
//   Warning     something missing or wrong that the program goes on without.
//   Info        what happened: the options read, a race's result, a save.
//   Diagnostic  for finding where time goes: frame and menu statistics,
//               timings, load summaries. Off unless turned on at run time
//               (setDiagnostics: the game's --diagnostics, or its user
//               folder's dev.toml; the viewer and the check tools turn them on).
// Warnings, notes and diagnostics are built only with ENGSTROM_LOGS (on with
// the developer tools): a release logs its errors alone.
//
// A diagnostic that costs work to make (a statistics line) asks
// diagnosticsOn() first: false at compile time in a release, so the work
// goes too. One-off lines just call logInfo and the rest.
//
// The file: errors and warnings are written at once (they survive a crash);
// other lines wait in memory until 2 s after the last write (a later line,
// or the main loop's flushLogIfDue), 16 KiB wait, or flushLog. Never a file
// write a frame (files are slow on a console's card).

#include <string>

namespace core {

enum class LogLevel { Diagnostic, Info, Warning, Error };

#if ENGSTROM_LOGS
inline constexpr bool kLogsBuilt = true;
#else
inline constexpr bool kLogsBuilt = false;
#endif

// Diagnostics on or off from now on (any thread).
void setDiagnostics(bool on);
bool diagnosticsEnabled();

// Whether a line of `level` is logged.
inline bool logOn(LogLevel level) {
    if (level == LogLevel::Error) return true;
    if (!kLogsBuilt) return false;
    return level != LogLevel::Diagnostic || diagnosticsEnabled();
}
inline bool diagnosticsOn() {
    return logOn(LogLevel::Diagnostic);
}

void log(LogLevel level, const std::string& message);

inline void logDiagnostic(const std::string& message) {
    log(LogLevel::Diagnostic, message);
}
inline void logInfo(const std::string& message) {
    log(LogLevel::Info, message);
}
inline void logWarning(const std::string& message) {
    log(LogLevel::Warning, message);
}
inline void logError(const std::string& message) {
    log(LogLevel::Error, message);
}

// Every line from now on also into `path` (started afresh each run, never
// past 1 MiB), the lines logged before it first; false if it cannot be
// opened.
bool setLogFile(const std::string& path);
// The lines waiting written now (before the program ends).
void flushLog();
// The same once they have waited 2 s: the main loop's, each frame (cheap
// when nothing waits).
void flushLogIfDue();

} // namespace core
