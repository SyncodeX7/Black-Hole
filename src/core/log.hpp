#pragma once

#include <cstdarg>
#include <cstdio>
#include <mutex>
#include <string>

namespace eh {

enum class LogLevel { Debug, Info, Warn, Error };

void setLogLevel(LogLevel level);
LogLevel logLevel();
void logMessage(LogLevel level, const char* fmt, ...);

/// Progress updates overwrite the current terminal line. Call finishProgress()
/// before emitting any regular log line.
void progress(const char* fmt, ...);
void finishProgress();

#define EH_DEBUG(...) ::eh::logMessage(::eh::LogLevel::Debug, __VA_ARGS__)
#define EH_INFO(...) ::eh::logMessage(::eh::LogLevel::Info, __VA_ARGS__)
#define EH_WARN(...) ::eh::logMessage(::eh::LogLevel::Warn, __VA_ARGS__)
#define EH_ERROR(...) ::eh::logMessage(::eh::LogLevel::Error, __VA_ARGS__)

}  // namespace eh
