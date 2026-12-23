/*
 * benchmark.h - Benchmark engine: arrays, configuration, timing loop,
 *               statistics and validation.
 *
 * This module has no GUI dependency. Progress is reported through a callback
 * that is invoked AFTER each timed batch, outside the measured interval.
 */
#ifndef BENCHMARK_H
#define BENCHMARK_H

#include <stdint.h>
#include "benchmark_ops.h"

/* ---- Operation identifiers (required ones first) ---- */
typedef enum {
    OP_ADD = 0,   /* required   */
    OP_MUL,       /* required   */
    OP_DIV,       /* required   */
    OP_LOG,       /* required   */
    OP_SUB,       /* additional */
    OP_SQRT,      /* additional */
    OP_POW,       /* additional */
    OP_COUNT
} OperationId;

#define OP_MASK(op)        (1u << (op))
#define OP_MASK_REQUIRED   (OP_MASK(OP_ADD) | OP_MASK(OP_MUL) | OP_MASK(OP_DIV) | OP_MASK(OP_LOG))
#define OP_MASK_ALL        ((1u << OP_COUNT) - 1u)

/* ---- Limits and defaults ---- */
#define BENCH_DEFAULT_REPETITIONS 5000
#define BENCH_DEFAULT_TRIALS      7
#define BENCH_DEFAULT_EXPONENT    2.0f
#define BENCH_DEFAULT_BATCH       250
#define BENCH_WARMUP_PASSES       200

#define BENCH_MIN_REPETITIONS     1
#define BENCH_MAX_REPETITIONS     1000000
#define BENCH_MIN_TRIALS          1
#define BENCH_MAX_TRIALS          100
#define BENCH_MIN_EXPONENT        (-4.0f)
#define BENCH_MAX_EXPONENT        4.0f

/* Relative tolerance used for result validation. */
#define BENCH_VALIDATION_TOL      1e-5

typedef enum {
    MODE_ACCURATE = 0,     /* official measurements                      */
    MODE_LIVE_DEMO = 1     /* register animation runs while measuring    */
} ExecMode;

typedef struct {
    int      repetitions;   /* complete 1000-element passes per trial     */
    int      trials;        /* number of trials per operation             */
    float    pow_exponent;  /* exponent for op_pow                        */
    int      warmup;        /* non-zero = run an untimed warm-up first    */
    int      batch_size;    /* passes per timed batch (default 250)       */
    unsigned op_mask;       /* which operations to run (OP_MASK bits)     */
    ExecMode mode;          /* recorded with the results                  */
} BenchConfig;

typedef enum {
    VALID_NOT_RUN = 0,
    VALID_OK,
    VALID_FAILED
} ValidationStatus;

/* Results for one operation. All per-pass times are for one complete
 * 1000-element pass. */
typedef struct {
    int      measured;                      /* 1 if all trials completed   */
    int      trials_done;
    int      repetitions;                   /* passes per trial            */
    double   trial_seconds[BENCH_MAX_TRIALS];   /* total time per trial    */
    double   trial_pass_seconds[BENCH_MAX_TRIALS]; /* trial time / reps    */

    double   total_seconds;        /* sum of all measured batches          */
    long long total_passes;        /* repetitions * trials                 */
    double   mean_pass_s;          /* total_seconds / total_passes         */
    double   median_pass_s;        /* median of trial_pass_seconds (MAIN)  */
    double   min_pass_s;           /* fastest trial, per pass              */
    double   max_pass_s;           /* slowest trial, per pass              */
    double   ns_per_element;       /* mean_pass_s / 1000 * 1e9             */
    double   elements_per_second;  /* 1000 / median_pass_s                 */

    ValidationStatus validation;
    int      invalid_count;        /* elements outside tolerance / NaN     */
    double   max_rel_error;

    float    outputs[BENCH_ARRAY_SIZE]; /* copy of array2 after this op    */
} OpResult;

typedef struct {
    BenchConfig config;
    OpResult    ops[OP_COUNT];
    int         order[OP_COUNT];   /* execution order of measured ops     */
    int         order_count;
    int         cancelled;
    int         ops_completed;
    float       inputs[BENCH_ARRAY_SIZE]; /* copy of array1 used            */
    double      session_seconds;   /* wall-clock duration of the run      */
    char        timestamp[32];     /* local time "YYYY-MM-DD HH:MM:SS"    */
    char        timer_source[64];
} BenchRun;

/* Progress information delivered after each timed batch. */
typedef struct {
    OperationId op;
    int  op_index;            /* 0-based index among selected ops         */
    int  op_total;            /* number of selected ops                   */
    int  trial;               /* 1-based current trial                    */
    int  trials;
    int  repetition;          /* passes completed in the current trial    */
    int  repetitions;
    long long reps_done;      /* passes completed in the whole session    */
    long long reps_total;
    double op_compute_seconds;/* accumulated measured time of current op  */
    int  ops_completed;
    int  phase;               /* BenchPhase                               */
} BenchProgress;

typedef enum {
    PHASE_PREPARING = 0,
    PHASE_WARMUP,
    PHASE_RUNNING,
    PHASE_OP_DONE,
    PHASE_FINISHED
} BenchPhase;

/* Callback: return non-zero to request cancellation. */
typedef int (*BenchProgressFn)(const BenchProgress *p, void *user);

/* ---- API ---- */

/* Fill a config with the project defaults (all seven ops selected). */
void        bench_default_config(BenchConfig *cfg);

/* Validate a config. Returns 1 if valid, otherwise 0 and an error text. */
int         bench_validate_config(const BenchConfig *cfg, char *err, int errsize);

/* Deterministically generate the input values (0.1 .. 10.0) into dst. */
void        bench_generate_inputs(float *dst, int n);

/* Run the benchmark. 'run' is fully initialised by this call.
 * Returns 1 on success, 0 if cancelled or the config is invalid. */
int         bench_run(const BenchConfig *cfg, BenchRun *run,
                      BenchProgressFn cb, void *user);

/* Reference value of an operation for one input, computed in double
 * precision independently of benchmark_ops.c (used for validation). */
double      bench_reference(OperationId op, float x, float exponent);

/* Validate an output array against the double-precision reference. */
ValidationStatus bench_validate_outputs(OperationId op, const float *in,
                                        const float *out, int n, float exponent,
                                        int *invalid_count, double *max_rel_err);

/* Statistics helpers (exposed for unit tests). */
double      bench_median(const double *values, int n);
double      bench_mean(const double *values, int n);

/* Metadata */
const char *op_name(OperationId op);          /* "Addition"                 */
const char *op_short_name(OperationId op);    /* "ADD"                      */
const char *op_expression(OperationId op);    /* "array2[i] = array1[i] + 5.0f" */
int         op_is_required(OperationId op);
BenchOpFunc op_function(OperationId op);
const char *op_c_function_name(OperationId op); /* "op_add"                 */
const char *mode_name(ExecMode m);

/* Index of fastest/slowest measured op by median pass time (-1 if none). */
int         bench_fastest_op(const BenchRun *run);
int         bench_slowest_op(const BenchRun *run);

#endif /* BENCHMARK_H */
