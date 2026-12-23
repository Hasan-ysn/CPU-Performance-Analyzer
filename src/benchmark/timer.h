/*
 * timer.h - High-resolution timing module.
 *
 * On Windows this uses QueryPerformanceCounter / QueryPerformanceFrequency.
 * The frequency is queried once (timer_init) and cached.
 *
 * NOTE: the performance-counter frequency is the frequency of the timer
 * hardware used by Windows, NOT the CPU clock frequency.
 *
 * A POSIX clock_gettime fallback exists ONLY so that the portable unit tests
 * can also be compiled on non-Windows machines.  The application itself is a
 * Windows program and always uses QueryPerformanceCounter.
 */
#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>
#include <stddef.h>

/* Query and cache the counter frequency. Safe to call more than once. */
void     timer_init(void);

/* Current counter value in ticks. */
uint64_t timer_now(void);

/* Counter frequency in ticks per second (cached). */
double   timer_frequency(void);

/* Convert a tick difference to seconds. */
double   timer_ticks_to_seconds(uint64_t ticks);

/* Seconds between two counter values (returns 0 if end < start). */
double   timer_elapsed_seconds(uint64_t start, uint64_t end);

/* Human-readable duration using s / ms / us / ns automatically. */
void     timer_format_duration(double seconds, char *buf, size_t bufsize);

/* Name of the underlying timer API, e.g. "QueryPerformanceCounter". */
const char *timer_source_name(void);

#endif /* TIMER_H */
