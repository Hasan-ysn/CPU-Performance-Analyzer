/*
 * benchmark.c - Benchmark engine.
 *
 * Measurement method (per operation):
 *   1. Untimed warm-up passes (caches, branch predictors, CPU frequency ramp).
 *   2. For each trial: run 'repetitions' complete 1000-element passes in
 *      batches of ~250. Only the batch itself is inside the timed interval:
 *          t0 = now(); for (k < batch) op(array1, array2, p); t1 = now();
 *      Progress is reported AFTER t1, so GUI work is never timed.
 *   3. After all trials, compute statistics and validate array2 against a
 *      double-precision reference (outside timing).
 */
#include "benchmark.h"
#include "timer.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/* The two assignment arrays: exactly 1000 floats each.                */
/* ------------------------------------------------------------------ */
static float array1[BENCH_ARRAY_SIZE];   /* input  */
static float array2[BENCH_ARRAY_SIZE];   /* output */

/* ------------------------------------------------------------------ */
/* Metadata                                                            */
/* ------------------------------------------------------------------ */
static const char *const k_names[OP_COUNT] = {
    "Addition", "Multiplication", "Division", "Logarithm",
    "Subtraction", "Square Root", "Power"
};
static const char *const k_short[OP_COUNT] = {
    "ADD", "MUL", "DIV", "LOG", "SUB", "SQRT", "POW"
};
static const char *const k_expr[OP_COUNT] = {
    "array2[i] = array1[i] + 5.0f",
    "array2[i] = array1[i] * 5.0f",
    "array2[i] = array1[i] / 5.0f",
    "array2[i] = logf(array1[i])",
    "array2[i] = array1[i] - 5.0f",
    "array2[i] = sqrtf(array1[i])",
    "array2[i] = powf(array1[i], exponent)"
};
static const char *const k_cfunc[OP_COUNT] = {
    "op_add", "op_mul", "op_div", "op_log", "op_sub", "op_sqrt", "op_pow"
};
static const BenchOpFunc k_funcs[OP_COUNT] = {
    op_add, op_mul, op_div, op_log, op_sub, op_sqrt, op_pow
};

const char *op_name(OperationId op)            { return (op >= 0 && op < OP_COUNT) ? k_names[op] : "?"; }
const char *op_short_name(OperationId op)      { return (op >= 0 && op < OP_COUNT) ? k_short[op] : "?"; }
const char *op_expression(OperationId op)      { return (op >= 0 && op < OP_COUNT) ? k_expr[op]  : "?"; }
const char *op_c_function_name(OperationId op) { return (op >= 0 && op < OP_COUNT) ? k_cfunc[op] : "?"; }
BenchOpFunc op_function(OperationId op)        { return (op >= 0 && op < OP_COUNT) ? k_funcs[op] : NULL; }
int         op_is_required(OperationId op)     { return op == OP_ADD || op == OP_MUL || op == OP_DIV || op == OP_LOG; }

const char *mode_name(ExecMode m)
{
    return m == MODE_LIVE_DEMO ? "Live Demonstration Mode" : "Accurate Benchmark Mode";
}

/* ------------------------------------------------------------------ */
/* Configuration                                                       */
/* ------------------------------------------------------------------ */
void bench_default_config(BenchConfig *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->repetitions  = BENCH_DEFAULT_REPETITIONS;
    cfg->trials       = BENCH_DEFAULT_TRIALS;
    cfg->pow_exponent = BENCH_DEFAULT_EXPONENT;
    cfg->warmup       = 1;
    cfg->batch_size   = BENCH_DEFAULT_BATCH;
    cfg->op_mask      = OP_MASK_ALL;
    cfg->mode         = MODE_ACCURATE;
}

int bench_validate_config(const BenchConfig *cfg, char *err, int errsize)
{
#define FAIL(...) do { if (err && errsize > 0) snprintf(err, (size_t)errsize, __VA_ARGS__); return 0; } while (0)
    if (!cfg) FAIL("No configuration.");
    if (cfg->repetitions < BENCH_MIN_REPETITIONS || cfg->repetitions > BENCH_MAX_REPETITIONS)
        FAIL("Repetitions must be between %d and %d.", BENCH_MIN_REPETITIONS, BENCH_MAX_REPETITIONS);
    if (cfg->trials < BENCH_MIN_TRIALS || cfg->trials > BENCH_MAX_TRIALS)
        FAIL("Trials must be between %d and %d.", BENCH_MIN_TRIALS, BENCH_MAX_TRIALS);
    if (!isfinite(cfg->pow_exponent) || cfg->pow_exponent < BENCH_MIN_EXPONENT ||
        cfg->pow_exponent > BENCH_MAX_EXPONENT)
        FAIL("Power exponent must be between %.1f and %.1f.", BENCH_MIN_EXPONENT, BENCH_MAX_EXPONENT);
    if (cfg->batch_size < 1)
        FAIL("Batch size must be at least 1.");
    if ((cfg->op_mask & OP_MASK_ALL) == 0)
        FAIL("Select at least one operation.");
    if (err && errsize > 0) err[0] = '\0';
    return 1;
#undef FAIL
}

/* ------------------------------------------------------------------ */
/* Deterministic input generation                                      */
/* Linear congruential generator with a fixed seed -> identical inputs */
/* on every run and every machine. Values lie in [0.1, 10.0].          */
/* ------------------------------------------------------------------ */
void bench_generate_inputs(float *dst, int n)
{
    uint32_t state = 380u;  /* fixed seed (course number) */
    for (int i = 0; i < n; i++) {
        state = state * 1664525u + 1013904223u;
        double u = (double)(state >> 8) / 16777215.0;   /* 0.0 .. 1.0 */
        float v = (float)(0.1 + 9.9 * u);
        if (!(v > 0.0f) || !isfinite(v)) v = 1.0f;       /* never happens */
        dst[i] = v;
    }
}

/* ------------------------------------------------------------------ */
/* Statistics                                                          */
/* ------------------------------------------------------------------ */
static int cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return (x > y) - (x < y);
}

double bench_median(const double *values, int n)
{
    double tmp[BENCH_MAX_TRIALS];
    if (n <= 0) return 0.0;
    if (n > BENCH_MAX_TRIALS) n = BENCH_MAX_TRIALS;
    memcpy(tmp, values, (size_t)n * sizeof(double));
    qsort(tmp, (size_t)n, sizeof(double), cmp_double);
    if (n % 2) return tmp[n / 2];
    return 0.5 * (tmp[n / 2 - 1] + tmp[n / 2]);
}

double bench_mean(const double *values, int n)
{
    double s = 0.0;
    if (n <= 0) return 0.0;
    for (int i = 0; i < n; i++) s += values[i];
    return s / n;
}

/* ------------------------------------------------------------------ */
/* Validation (independent double-precision reference)                 */
/* ------------------------------------------------------------------ */
double bench_reference(OperationId op, float x, float exponent)
{
    double d = (double)x;
    switch (op) {
    case OP_ADD:  return d + 5.0;
    case OP_MUL:  return d * 5.0;
    case OP_DIV:  return d / 5.0;
    case OP_LOG:  return log(d);
    case OP_SUB:  return d - 5.0;
    case OP_SQRT: return sqrt(d);
    case OP_POW:  return pow(d, (double)exponent);
    default:      return NAN;
    }
}

ValidationStatus bench_validate_outputs(OperationId op, const float *in,
                                        const float *out, int n, float exponent,
                                        int *invalid_count, double *max_rel_err)
{
    int bad = 0;
    double worst = 0.0;
    for (int i = 0; i < n; i++) {
        double ref = bench_reference(op, in[i], exponent);
        double got = (double)out[i];
        if (!isfinite(got) || !isfinite(ref)) { bad++; continue; }
        double scale = fabs(ref) > 1.0 ? fabs(ref) : 1.0;  /* rel for big, abs for small */
        double err = fabs(got - ref) / scale;
        if (err > worst) worst = err;
        if (err > BENCH_VALIDATION_TOL) bad++;
    }
    if (invalid_count) *invalid_count = bad;
    if (max_rel_err) *max_rel_err = worst;
    return bad == 0 ? VALID_OK : VALID_FAILED;
}

/* ------------------------------------------------------------------ */
/* Fastest / slowest                                                   */
/* ------------------------------------------------------------------ */
int bench_fastest_op(const BenchRun *run)
{
    int best = -1;
    if (!run) return -1;
    for (int i = 0; i < OP_COUNT; i++)
        if (run->ops[i].measured &&
            (best < 0 || run->ops[i].median_pass_s < run->ops[best].median_pass_s))
            best = i;
    return best;
}

int bench_slowest_op(const BenchRun *run)
{
    int worst = -1;
    if (!run) return -1;
    for (int i = 0; i < OP_COUNT; i++)
        if (run->ops[i].measured &&
            (worst < 0 || run->ops[i].median_pass_s > run->ops[worst].median_pass_s))
            worst = i;
    return worst;
}

/* ------------------------------------------------------------------ */
/* Main benchmark loop                                                 */
/* ------------------------------------------------------------------ */
static void finish_stats(OpResult *r)
{
    r->total_seconds = 0.0;
    for (int t = 0; t < r->trials_done; t++) {
        r->total_seconds += r->trial_seconds[t];
        r->trial_pass_seconds[t] = r->trial_seconds[t] / (double)r->repetitions;
    }
    r->total_passes = (long long)r->repetitions * r->trials_done;
    r->mean_pass_s  = r->total_passes > 0 ? r->total_seconds / (double)r->total_passes : 0.0;
    r->median_pass_s = bench_median(r->trial_pass_seconds, r->trials_done);
    r->min_pass_s = r->max_pass_s = r->trials_done > 0 ? r->trial_pass_seconds[0] : 0.0;
    for (int t = 1; t < r->trials_done; t++) {
        if (r->trial_pass_seconds[t] < r->min_pass_s) r->min_pass_s = r->trial_pass_seconds[t];
        if (r->trial_pass_seconds[t] > r->max_pass_s) r->max_pass_s = r->trial_pass_seconds[t];
    }
    r->ns_per_element = r->mean_pass_s / (double)BENCH_ARRAY_SIZE * 1e9;
    r->elements_per_second = r->median_pass_s > 0.0 ? (double)BENCH_ARRAY_SIZE / r->median_pass_s : 0.0;
}

static void stamp_time(char *buf, size_t n)
{
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    if (lt) strftime(buf, n, "%Y-%m-%d %H:%M:%S", lt);
    else snprintf(buf, n, "unknown");
}

int bench_run(const BenchConfig *cfg, BenchRun *run, BenchProgressFn cb, void *user)
{
    BenchProgress pr;
    int selected[OP_COUNT];
    int nsel = 0;

    memset(run, 0, sizeof(*run));
    if (!bench_validate_config(cfg, NULL, 0)) return 0;
    run->config = *cfg;
    timer_init();
    snprintf(run->timer_source, sizeof(run->timer_source), "%s", timer_source_name());
    stamp_time(run->timestamp, sizeof(run->timestamp));

    for (int op = 0; op < OP_COUNT; op++)
        if (cfg->op_mask & OP_MASK(op)) selected[nsel++] = op;

    /* --- Preparation (not timed) --- */
    memset(&pr, 0, sizeof(pr));
    pr.op_total = nsel;
    pr.trials = cfg->trials;
    pr.repetitions = cfg->repetitions;
    pr.reps_total = (long long)nsel * cfg->trials * cfg->repetitions;
    pr.phase = PHASE_PREPARING;
    pr.op = (OperationId)selected[0];
    if (cb && cb(&pr, user)) { run->cancelled = 1; return 0; }

    bench_generate_inputs(array1, BENCH_ARRAY_SIZE);
    memset(array2, 0, sizeof(array2));
    memcpy(run->inputs, array1, sizeof(array1));

    const uint64_t session_start = timer_now();

    for (int s = 0; s < nsel; s++) {
        const OperationId op = (OperationId)selected[s];
        const BenchOpFunc fn = k_funcs[op];
        const float param = cfg->pow_exponent;
        OpResult *r = &run->ops[op];

        r->repetitions = cfg->repetitions;
        pr.op = op;
        pr.op_index = s;
        pr.op_compute_seconds = 0.0;
        pr.trial = 0;
        pr.repetition = 0;

        /* --- Warm-up (not timed) --- */
        if (cfg->warmup) {
            pr.phase = PHASE_WARMUP;
            if (cb && cb(&pr, user)) { run->cancelled = 1; break; }
            for (int k = 0; k < BENCH_WARMUP_PASSES; k++)
                fn(array1, array2, param);
        }

        pr.phase = PHASE_RUNNING;
        for (int t = 0; t < cfg->trials && !run->cancelled; t++) {
            double trial_acc = 0.0;
            int done = 0;
            pr.trial = t + 1;
            while (done < cfg->repetitions) {
                int batch = cfg->repetitions - done;
                if (batch > cfg->batch_size) batch = cfg->batch_size;

                /* ======== TIMED REGION: only the computation ======== */
                const uint64_t t0 = timer_now();
                for (int k = 0; k < batch; k++)
                    fn(array1, array2, param);
                const uint64_t t1 = timer_now();
                /* ==================================================== */

                trial_acc += timer_elapsed_seconds(t0, t1);
                done += batch;

                /* progress is reported after the timed batch */
                pr.repetition = done;
                pr.reps_done += batch;
                pr.op_compute_seconds += timer_elapsed_seconds(t0, t1);
                if (cb && cb(&pr, user)) { run->cancelled = 1; break; }
            }
            if (run->cancelled) break;
            r->trial_seconds[t] = trial_acc;
            r->trials_done = t + 1;
        }
        if (run->cancelled) break;

        /* --- Statistics & validation (not timed) --- */
        finish_stats(r);
        r->validation = bench_validate_outputs(op, array1, array2, BENCH_ARRAY_SIZE,
                                               param, &r->invalid_count, &r->max_rel_error);
        memcpy(r->outputs, array2, sizeof(array2));
        r->measured = 1;
        run->order[run->order_count++] = op;
        run->ops_completed++;

        pr.ops_completed = run->ops_completed;
        pr.phase = PHASE_OP_DONE;
        if (cb && cb(&pr, user)) { run->cancelled = 1; break; }
    }

    run->session_seconds = timer_elapsed_seconds(session_start, timer_now());
    if (!run->cancelled) {
        pr.phase = PHASE_FINISHED;
        if (cb) cb(&pr, user);
    }
    return run->cancelled ? 0 : 1;
}
