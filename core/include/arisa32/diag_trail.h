#pragma once

#include <string>

#ifdef ARISA32_DIAG_TRAIL
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <mutex>
#ifdef __ANDROID__
#include <android/log.h>
#endif

namespace dc4 {

struct DiagTrailState {
    std::mutex mutex;
    std::string path;
    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
    int lines = 0;
};

inline DiagTrailState& diag_trail_state() {
    static DiagTrailState state;
    return state;
}

inline void diag_trail_set_path(const std::string& path) {
    auto& s = diag_trail_state();
    std::lock_guard<std::mutex> lock(s.mutex);
    s.path = path;
    s.started = std::chrono::steady_clock::now();
    s.lines = 0;
}

inline void diag_trail_log(const char* fmt, ...) {
    auto& s = diag_trail_state();
    std::lock_guard<std::mutex> lock(s.mutex);
    if (s.lines >= 600) return;
    char body[768];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(body, sizeof(body), fmt, args);
    va_end(args);
    ++s.lines;

    const double sec = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - s.started).count();
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_INFO, "dc4", "[TRAIL +%.3fs] %s", sec, body);
#endif
    if (s.path.empty()) return;
    FILE* f = std::fopen(s.path.c_str(), "ab");
    if (!f) return;
    std::fprintf(f, "[NATIVE +%.3fs] %s\n", sec, body);
    std::fclose(f);
}

inline bool diag_trail_enabled() { return true; }

} // namespace dc4
#else
namespace dc4 {
inline void diag_trail_set_path(const std::string&) {}
inline void diag_trail_log(const char*, ...) {}
inline bool diag_trail_enabled() { return false; }
} // namespace dc4
#endif
