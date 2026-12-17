/* hostlog.cpp — see hostlog.h. Thread-safe (the switch is concurrent). */
#include "hostlog.h"
#include <cstdio>
#include <cstdarg>
#include <mutex>

static std::FILE* g_lf = 0;
static std::mutex g_lm;

void HostLogOpen(const char* filename) {
    std::lock_guard<std::mutex> lk(g_lm);
    if (!g_lf && filename) g_lf = std::fopen(filename, "a");
}

void HostLog(const char* fmt, ...) {
    char buf[1024];
    va_list ap; va_start(ap, fmt); std::vsnprintf(buf, sizeof(buf), fmt, ap); va_end(ap);
    std::lock_guard<std::mutex> lk(g_lm);
    std::fputs(buf, stdout); std::fflush(stdout);
    if (g_lf) { std::fputs(buf, g_lf); std::fflush(g_lf); }
}
