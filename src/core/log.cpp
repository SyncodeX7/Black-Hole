#include "core/log.hpp"

#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace eh {
namespace {

std::mutex g_mutex;
LogLevel g_level = LogLevel::Info;
bool g_progressActive = false;

const char* levelTag(LogLevel level) {
    switch (level) {
        case LogLevel::Debug: return "debug";
        case LogLevel::Info: return "info";
        case LogLevel::Warn: return "warn";
        case LogLevel::Error: return "error";
    }
    return "info";
}

void vlog(LogLevel level, const char* fmt, va_list args, FILE* stream) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_progressActive) {
        std::fputc('\n', stderr);
        g_progressActive = false;
    }
    std::fprintf(stream, "[%s] ", levelTag(level));
    std::vfprintf(stream, fmt, args);
    std::fputc('\n', stream);
    std::fflush(stream);
}

}  // namespace

void setLogLevel(LogLevel level) { g_level = level; }
LogLevel logLevel() { return g_level; }

void logMessage(LogLevel level, const char* fmt, ...) {
    if (level < g_level) {
        return;
    }
    va_list args;
    va_start(args, fmt);
    vlog(level, fmt, args, level >= LogLevel::Warn ? stderr : stdout);
    va_end(args);
}

void progress(const char* fmt, ...) {
    if (logLevel() > LogLevel::Info) {
        return;
    }
    std::lock_guard<std::mutex> lock(g_mutex);
    char buffer[512];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);
    std::fprintf(stderr, "\r\033[K%s", buffer);
    std::fflush(stderr);
    g_progressActive = true;
}

void finishProgress() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_progressActive) {
        std::fputc('\n', stderr);
        std::fflush(stderr);
        g_progressActive = false;
    }
}

}  // namespace eh
