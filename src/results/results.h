/*
 * results.h - Formatting helpers and CSV export of benchmark results.
 *
 * The CSV text is built in memory so it can be unit-tested; the GUI writes
 * it to the file chosen by the user. Only measured values are exported.
 */
#ifndef RESULTS_H
#define RESULTS_H

#include <stddef.h>
#include "../benchmark/benchmark.h"
#include "../system/cpu_info.h"

/* Build the complete CSV document. *out is malloc'ed (caller frees).
 * Returns 1 on success. */
int  results_build_csv(const BenchRun *run, const SystemInfo *si, char **out, size_t *len);

/* "12.345 us" style formatting */
void results_format_time(double seconds, char *buf, size_t n);

/* "1.234 G elem/s" style formatting */
void results_format_rate(double per_second, char *buf, size_t n);

const char *results_validation_text(ValidationStatus v);

#endif /* RESULTS_H */
