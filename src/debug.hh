#pragma once

#ifdef _WIN32
#include <winsock2.h>
#include <winsock.h>
#include <winbase.h>
#endif

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>
#include <cerrno>

#ifdef ANDROID
#include "android/log.h"
#endif

inline const std::string className(const std::string& prettyFunction)
{
    size_t colons = prettyFunction.find("::");
    if (colons == std::string::npos)
        return "";

    size_t begin = prettyFunction.substr(0,colons).rfind(" ") + 1;
    size_t end = colons - begin;

    std::string partialString = prettyFunction.substr(begin, end);

    return partialString;
}

#ifdef _WIN32

static inline void win_get_last_error(void)
{
    wchar_t *s = NULL;
    FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL, WSAGetLastError(),
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        (LPWSTR)&s, 0, NULL
    );
    fprintf(stderr, "%S %d\n", s, WSAGetLastError());
    LocalFree(s);
}

#define LOG_LEVEL_ERROR "ERROR"
#define LOG_LEVEL_WARN  "WARNING"
#define LOG_LEVEL_INFO  "INFO"
#else
#define LOG_LEVEL_ERROR "\x1b[31mERROR\x1b[0m"
#define LOG_LEVEL_WARN  "\x1b[33mWARNING\x1b[0m"
#define LOG_LEVEL_INFO  "\x1b[34mINFO\x1b[0m"
#endif
#define LOG_LEVEL_DEBUG "DEBUG"
#ifdef ANDROID
static inline void uvgrtp_debug(const char *level, const char *function, const char *s, ...)
{
    android_LogPriority android_level = android_LogPriority::ANDROID_LOG_DEBUG;
    if (strcmp(level, LOG_LEVEL_ERROR) == 0) {
        android_level = android_LogPriority::ANDROID_LOG_ERROR;
    } else if (strcmp(level, LOG_LEVEL_WARN) == 0) {
        android_level = android_LogPriority::ANDROID_LOG_WARN;
    } else if (strcmp(level, LOG_LEVEL_INFO) == 0) {
        android_level = android_LogPriority::ANDROID_LOG_INFO;
    }

    va_list args;
    va_start(args, s);
    char fmt[256] = {0};
    snprintf(fmt, sizeof(fmt), "[uvgRTP][%s::%s] %s\n",
             "", function, s);
    __android_log_vprint(android_level, "UVGRTP", fmt, args);
    va_end(args);
}
#else
static inline void uvgrtp_debug(const char *level, const char *function, const char *s, ...)
{
    va_list args;
    va_start(args, s);
    char fmt[256] = {0};
    snprintf(fmt, sizeof(fmt), "[uvgRTP][%s][%s::%s] %s\n", level,
             "", function, s);
    vfprintf(stderr, fmt, args);
    va_end(args);
}
#endif

#ifndef NDEBUG
#define UVG_LOG_DEBUG(...) uvgrtp_debug(LOG_LEVEL_DEBUG, __func__, __VA_ARGS__)
#else
#define UVG_LOG_DEBUG(...) ;
#endif

#ifdef __RTP_SILENT__
#define UVG_LOG_ERROR(...) ;
#define UVG_LOG_WARN(...) ;
#define UVG_LOG_INFO(...) ;
#undef UVG_LOG_DEBUG
#define UVG_LOG_DEBUG(...) ;
#else
#define UVG_LOG_ERROR(...) uvgrtp_debug(LOG_LEVEL_ERROR, __func__, __VA_ARGS__)
#define UVG_LOG_WARN(...)  uvgrtp_debug(LOG_LEVEL_WARN,  __func__, __VA_ARGS__)
#define UVG_LOG_INFO(...)  uvgrtp_debug(LOG_LEVEL_INFO,  __func__, __VA_ARGS__)
#endif

/* Whether a message that can repeat for every packet may be printed now: the first
 * one is, then at most one every 10 s with the number left out. A peer that is out of
 * reach otherwise fills the log with several lines per packet for as long as it is gone. */
static inline bool uvgrtp_may_log(std::atomic<int64_t>& next_ms, std::atomic<uint64_t>& left_out)
{
    const int saved_errno = errno;
    const int64_t now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    int64_t next = next_ms.load(std::memory_order_relaxed);
    const bool print = now >= next && next_ms.compare_exchange_strong(next, now + 10000);

    if (!print) {
        left_out.fetch_add(1, std::memory_order_relaxed);
    } else if (const uint64_t n = left_out.exchange(0)) {
        UVG_LOG_WARN("%llu more like the next message were left out", (unsigned long long)n);
        (void)n;
    }
    errno = saved_errno;
    return print;
}

/* Runs a logging statement under the limit above; every place in the code has its own. */
#define UVG_LIMIT_LOG(statement) do { \
        static std::atomic<int64_t> next_ms_{ INT64_MIN }; \
        static std::atomic<uint64_t> left_out_{ 0 }; \
        if (uvgrtp_may_log(next_ms_, left_out_)) { statement; } \
    } while (0)

static inline void log_platform_error(const char *aux)
{
#ifndef _WIN32
        if (aux) {
            UVG_LOG_ERROR("%s: %s %d\n", aux, strerror(errno), errno);
        } else {
            UVG_LOG_ERROR("%s %d\n", strerror(errno), errno);
        }
#else
    wchar_t *s = NULL;
    FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        NULL, WSAGetLastError(),
        MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        (LPWSTR)&s, 0, NULL
    );

    if (aux) {
        UVG_LOG_ERROR("%s: %ls %d\n", aux, s, WSAGetLastError());
    } else {
        UVG_LOG_ERROR("%ls %d\n", s, WSAGetLastError());
    }
    LocalFree(s);
#endif
}
