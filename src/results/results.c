/*
 * results.c - CSV export and result formatting.
 */
#include "results.h"
#include "../benchmark/timer.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---------------- small growable string ---------------- */
typedef struct { char *data; size_t len, cap; int failed; } StrBuf;

static void sb_printf(StrBuf *sb, const char *fmt, ...)
{
    if (sb->failed) return;
    for (;;) {
        va_list ap;
        size_t avail = sb->cap - sb->len;
        va_start(ap, fmt);
        int n = vsnprintf(sb->data + sb->len, avail, fmt, ap);
        va_end(ap);
        if (n < 0) { sb->failed = 1; return; }
        if ((size_t)n < avail) { sb->len += (size_t)n; return; }
        size_t ncap = sb->cap * 2 + (size_t)n + 1;
        char *nd = (char *)realloc(sb->data, ncap);
        if (!nd) { sb->failed = 1; return; }
        sb->data = nd;
        sb->cap = ncap;
    }
}

/* Write a CSV field, quoting it if it contains , " or newline. */
static void sb_field(StrBuf *sb, const char *s)
{
    if (!strpbrk(s, ",\"\r\n")) { sb_printf(sb, "%s", s); return; }
    sb_printf(sb, "\"");
    for (const char *p = s; *p; p++) {
        if (*p == '"') sb_printf(sb, "\"\"");
        else sb_printf(sb, "%c", *p);
    }
    sb_printf(sb, "\"");
}

static void sb_kv(StrBuf *sb, const char *key, const char *value)
{
    sb_field(sb, key);
    sb_printf(sb, ",");
    sb_field(sb, value);
    sb_printf(sb, "\n");
}

const char *results_validation_text(ValidationStatus v)
{
    switch (v) {
    case VALID_OK:     return "PASS";
    case VALID_FAILED: return "FAIL";
    default:           return "Not run";
    }
}

void results_format_time(double seconds, char *buf, size_t n)
{
    timer_format_duration(seconds, buf, n);
}

void results_format_rate(double v, char *buf, size_t n)
{
    if (v >= 1e9)      snprintf(buf, n, "%.3f G elem/s", v / 1e9);
    else if (v >= 1e6) snprintf(buf, n, "%.3f M elem/s", v / 1e6);
    else if (v >= 1e3) snprintf(buf, n, "%.3f K elem/s", v / 1e3);
    else               snprintf(buf, n, "%.3f elem/s", v);
}

int results_build_csv(const BenchRun *run, const SystemInfo *si, char **out, size_t *len)
{
    StrBuf sb = { NULL, 0, 0, 0 };
    char tmp[256];
    const BenchConfig *c;

    if (!run || !si || !out) return 0;
    *out = NULL;
    if (len) *len = 0;
    c = &run->config;

    sb.cap = 8192;
    sb.data = (char *)malloc(sb.cap);
    if (!sb.data) return 0;
    sb.data[0] = '\0';

    sb_printf(&sb, "CPU Performance Analyzer - COE380 ALU Capabilities\n");
    sb_printf(&sb, "Field,Value\n");
    sb_kv(&sb, "Timestamp", run->timestamp);
    sb_kv(&sb, "Execution mode", mode_name(c->mode));
    if (c->mode == MODE_LIVE_DEMO)
        sb_kv(&sb, "Note", "Collected in Live Demonstration Mode: visualization activity may interfere. "
                           "Not equivalent to undisturbed Accurate Benchmark Mode measurements.");
    sb_kv(&sb, "CPU", si->cpu_brand);
    sb_kv(&sb, "CPU vendor", si->cpu_vendor);
    sb_kv(&sb, "Architecture", si->architecture);
    if (si->logical_processors > 0) snprintf(tmp, sizeof tmp, "%d", si->logical_processors);
    else snprintf(tmp, sizeof tmp, "Unavailable");
    sb_kv(&sb, "Logical processors", tmp);
    sb_kv(&sb, "Instruction-set features", si->isa_features);
    sb_kv(&sb, "Operating system", si->os_name);
    sb_kv(&sb, "Compiler", si->compiler);
    sb_kv(&sb, "Compiler version", si->compiler_version);
    sb_kv(&sb, "Build configuration", si->build_config);
    sb_kv(&sb, "Benchmark compile flags", si->opt_flags);
    sb_kv(&sb, "Timer", run->timer_source);
    snprintf(tmp, sizeof tmp, "%.0f", si->perf_counter_hz);
    sb_kv(&sb, "Performance-counter frequency (Hz) [not CPU clock]", tmp);
    snprintf(tmp, sizeof tmp, "%d", BENCH_ARRAY_SIZE);
    sb_kv(&sb, "Array size (floats)", tmp);
    sb_kv(&sb, "Data type", "float (32-bit IEEE-754)");
    snprintf(tmp, sizeof tmp, "%d", c->repetitions);
    sb_kv(&sb, "Repetitions per trial", tmp);
    snprintf(tmp, sizeof tmp, "%d", c->trials);
    sb_kv(&sb, "Trials", tmp);
    snprintf(tmp, sizeof tmp, "%d", c->batch_size);
    sb_kv(&sb, "Passes per timed batch", tmp);
    sb_kv(&sb, "Warm-up", c->warmup ? "Enabled" : "Disabled");
    snprintf(tmp, sizeof tmp, "%g", (double)c->pow_exponent);
    sb_kv(&sb, "Power exponent", tmp);
    tmp[0] = '\0';
    for (int i = 0; i < run->order_count; i++) {
        if (i) strcat(tmp, " > ");
        strcat(tmp, op_short_name((OperationId)run->order[i]));
    }
    sb_kv(&sb, "Operation order", tmp[0] ? tmp : "None");
    snprintf(tmp, sizeof tmp, "%.6f", run->session_seconds);
    sb_kv(&sb, "Session wall-clock time (s)", tmp);
    sb_kv(&sb, "Cancelled", run->cancelled ? "Yes (partial results)" : "No");
    sb_printf(&sb, "\n");

    /* ---- per-operation table ---- */
    sb_printf(&sb, "Operation,Classification,Expression,Repetitions,Trials,"
                   "Mean pass time (s),Median pass time (s),Min trial pass time (s),Max trial pass time (s),"
                   "Total measured time (s),ns per element,Throughput (elements/s),"
                   "Validation,Invalid elements,Max relative error");
    for (int t = 0; t < c->trials; t++) sb_printf(&sb, ",Trial %d total (s)", t + 1);
    for (int t = 0; t < c->trials; t++) sb_printf(&sb, ",Trial %d per pass (s)", t + 1);
    sb_printf(&sb, "\n");

    for (int i = 0; i < run->order_count; i++) {
        OperationId op = (OperationId)run->order[i];
        const OpResult *r = &run->ops[op];
        if (!r->measured) continue;
        sb_field(&sb, op_name(op));
        sb_printf(&sb, ",%s,", op_is_required(op) ? "Required" : "Additional");
        sb_field(&sb, op_expression(op));
        sb_printf(&sb, ",%d,%d,%.9e,%.9e,%.9e,%.9e,%.9e,%.6f,%.6e,%s,%d,%.3e",
                  r->repetitions, r->trials_done, r->mean_pass_s, r->median_pass_s,
                  r->min_pass_s, r->max_pass_s, r->total_seconds, r->ns_per_element,
                  r->elements_per_second, results_validation_text(r->validation),
                  r->invalid_count, r->max_rel_error);
        for (int t = 0; t < c->trials; t++) {
            if (t < r->trials_done) sb_printf(&sb, ",%.9e", r->trial_seconds[t]);
            else sb_printf(&sb, ",");
        }
        for (int t = 0; t < c->trials; t++) {
            if (t < r->trials_done) sb_printf(&sb, ",%.9e", r->trial_pass_seconds[t]);
            else sb_printf(&sb, ",");
        }
        sb_printf(&sb, "\n");
    }

    if (sb.failed) { free(sb.data); return 0; }
    *out = sb.data;
    if (len) *len = sb.len;
    return 1;
}
