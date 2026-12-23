/*
 * timer.c - High-resolution timer (QueryPerformanceCounter on Windows).
 */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L   /* clock_gettime in the test-only fallback */
#endif
#include "timer.h"
#include <stdio.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

static double g_freq = 0.0;   /* cached ticks per second */

void timer_init(void)
{
    LARGE_INTEGER f;
    if (g_freq > 0.0) return;
    if (QueryPerformanceFrequency(&f) && f.QuadPart > 0)
        g_freq = (double)f.QuadPart;
    else
        g_freq = 1.0; /* never happens on Windows XP and later */
}

uint64_t timer_now(void)
{
    LARGE_INTEGER c;
    QueryPerformanceCounter(&c);
    return (uint64_t)c.QuadPart;
}

const char *timer_source_name(void) { return "QueryPerformanceCounter"; }

#else  /* ---------- portable fallback used only by unit tests ---------- */
#include <time.h>

static double g_freq = 0.0;

void timer_init(void) { g_freq = 1e9; }

uint64_t timer_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

const char *timer_source_name(void) { return "clock_gettime(CLOCK_MONOTONIC) [test build]"; }
#endif

double timer_frequency(void)
{
    if (g_freq <= 0.0) timer_init();
    return g_freq;
}

double timer_ticks_to_seconds(uint64_t ticks)
{
    return (double)ticks / timer_frequency();
}

double timer_elapsed_seconds(uint64_t start, uint64_t end)
{
    if (end < start) return 0.0;
    return timer_ticks_to_seconds(end - start);
}

void timer_format_duration(double seconds, char *buf, size_t bufsize)
{
    if (!buf || bufsize == 0) return;
    if (seconds < 0.0) seconds = 0.0;
    if (seconds >= 1.0)
        snprintf(buf, bufsize, "%.3f s", seconds);
    else if (seconds >= 1e-3)
        snprintf(buf, bufsize, "%.3f ms", seconds * 1e3);
    else if (seconds >= 1e-6)
        snprintf(buf, bufsize, "%.3f \xC2\xB5s", seconds * 1e6);   /* UTF-8 micro sign */
    else if (seconds >= 1e-8 || seconds == 0.0)
        snprintf(buf, bufsize, "%.1f ns", seconds * 1e9);
    else
        snprintf(buf, bufsize, "%.3f ns", seconds * 1e9);
}
