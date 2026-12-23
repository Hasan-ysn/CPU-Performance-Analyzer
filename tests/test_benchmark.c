/*
 * test_benchmark.c - Unit tests for the benchmark engine, statistics,
 *                    validation, CSV export and assembly analysis.
 *
 * Usage: test_benchmark [path-to-generated-assembly]
 */
#include <stdlib.h>
#include <string.h>

#include "test_common.h"
#include "../src/benchmark/benchmark.h"
#include "../src/benchmark/benchmark_ops.h"
#include "../src/benchmark/timer.h"
#include "../src/results/results.h"
#include "../src/system/cpu_info.h"
#include "../src/system/assembly_info.h"

static float in_buf[BENCH_ARRAY_SIZE];
static float out_buf[BENCH_ARRAY_SIZE];

/* 12.1 - known input 3.5f for all seven operations */
static void test_math_known_values(void)
{
    printf("[math] known values with A[0] = 3.5f\n");
    for (int i = 0; i < BENCH_ARRAY_SIZE; i++) in_buf[i] = 3.5f;

    op_add(in_buf, out_buf, 0.0f);  CHECK_NEAR(out_buf[0], 8.5, 1e-6, "3.5 + 5");
    CHECK_NEAR(out_buf[999], 8.5, 1e-6, "addition last element");
    op_sub(in_buf, out_buf, 0.0f);  CHECK_NEAR(out_buf[0], -1.5, 1e-6, "3.5 - 5");
    op_mul(in_buf, out_buf, 0.0f);  CHECK_NEAR(out_buf[0], 17.5, 1e-6, "3.5 * 5");
    op_div(in_buf, out_buf, 0.0f);  CHECK_NEAR(out_buf[0], 0.7, 1e-6, "3.5 / 5");
    op_log(in_buf, out_buf, 0.0f);  CHECK_NEAR(out_buf[0], 1.252762968495368, 1e-6, "logf(3.5)");
    op_sqrt(in_buf, out_buf, 0.0f); CHECK_NEAR(out_buf[0], 1.870828693386971, 1e-6, "sqrtf(3.5)");
    op_pow(in_buf, out_buf, 2.0f);  CHECK_NEAR(out_buf[0], 12.25, 1e-6, "powf(3.5, 2)");
    op_pow(in_buf, out_buf, -1.0f); CHECK_NEAR(out_buf[0], 1.0 / 3.5, 1e-6, "powf(3.5, -1)");
    op_pow(in_buf, out_buf, 0.5f);  CHECK_NEAR(out_buf[0], 1.870828693386971, 1e-6, "powf(3.5, 0.5)");

    /* exact IEEE results for the hardware operations */
    op_add(in_buf, out_buf, 0.0f);  CHECK(out_buf[500] == 3.5f + 5.0f, "addition exact");
    op_mul(in_buf, out_buf, 0.0f);  CHECK(out_buf[500] == 3.5f * 5.0f, "multiplication exact");
    op_div(in_buf, out_buf, 0.0f);  CHECK(out_buf[500] == 3.5f / 5.0f, "division exact (not *0.2f)");
}

static void test_inputs(void)
{
    static float a[BENCH_ARRAY_SIZE], b[BENCH_ARRAY_SIZE];
    printf("[inputs] deterministic generation\n");
    bench_generate_inputs(a, BENCH_ARRAY_SIZE);
    bench_generate_inputs(b, BENCH_ARRAY_SIZE);
    CHECK(memcmp(a, b, sizeof a) == 0, "inputs are reproducible");
    int ok = 1;
    float mn = a[0], mx = a[0];
    for (int i = 0; i < BENCH_ARRAY_SIZE; i++) {
        if (!(a[i] >= 0.1f && a[i] <= 10.0f) || !isfinite(a[i])) ok = 0;
        if (a[i] < mn) mn = a[i];
        if (a[i] > mx) mx = a[i];
    }
    CHECK(ok, "all inputs finite and in [0.1, 10.0]");
    CHECK(mn < 1.0f && mx > 9.0f, "inputs span the range (min %g max %g)", mn, mx);
    CHECK(sizeof(((BenchRun *)0)->inputs) / sizeof(float) == 1000, "array size is exactly 1000");
}

static void test_stats(void)
{
    printf("[stats] mean / median\n");
    double odd[] = { 5, 1, 3 };
    double even[] = { 4, 1, 3, 2 };
    CHECK_NEAR(bench_median(odd, 3), 3.0, 1e-12, "median odd");
    CHECK_NEAR(bench_median(even, 4), 2.5, 1e-12, "median even");
    CHECK_NEAR(bench_mean(even, 4), 2.5, 1e-12, "mean");
    CHECK(odd[0] == 5 && odd[1] == 1, "median does not reorder input");
}

static void test_config_validation(void)
{
    BenchConfig c;
    char err[128];
    printf("[config] validation\n");
    bench_default_config(&c);
    CHECK(c.repetitions == 5000 && c.trials == 7 && c.pow_exponent == 2.0f && c.warmup &&
          c.batch_size == 250 && c.op_mask == OP_MASK_ALL, "defaults match specification");
    CHECK(bench_validate_config(&c, err, sizeof err), "defaults valid");
    c.repetitions = 0;          CHECK(!bench_validate_config(&c, err, sizeof err), "reps 0 rejected");
    bench_default_config(&c); c.trials = 101; CHECK(!bench_validate_config(&c, err, sizeof err), "trials 101 rejected");
    bench_default_config(&c); c.pow_exponent = 4.5f; CHECK(!bench_validate_config(&c, err, sizeof err), "exponent 4.5 rejected");
    bench_default_config(&c); c.pow_exponent = -4.0f; CHECK(bench_validate_config(&c, err, sizeof err), "exponent -4 accepted");
    bench_default_config(&c); c.op_mask = 0; CHECK(!bench_validate_config(&c, err, sizeof err), "no ops rejected");
}

static void test_validation_detects_errors(void)
{
    static float a[BENCH_ARRAY_SIZE], o[BENCH_ARRAY_SIZE];
    int bad; double worst;
    printf("[validation] error detection\n");
    bench_generate_inputs(a, BENCH_ARRAY_SIZE);
    op_log(a, o, 0.0f);
    CHECK(bench_validate_outputs(OP_LOG, a, o, BENCH_ARRAY_SIZE, 0.0f, &bad, &worst) == VALID_OK, "log validates");
    o[10] = NAN;
    o[20] += 0.01f;
    CHECK(bench_validate_outputs(OP_LOG, a, o, BENCH_ARRAY_SIZE, 0.0f, &bad, &worst) == VALID_FAILED && bad == 2,
          "NaN + wrong value detected (bad=%d)", bad);
    o[10] = INFINITY;
    CHECK(bench_validate_outputs(OP_LOG, a, o, BENCH_ARRAY_SIZE, 0.0f, &bad, &worst) == VALID_FAILED, "infinity detected");
}

/* progress callback bookkeeping */
typedef struct {
    long long batches;
    long long last_reps_done;
    long long reps_total;
    int monotonic;
    int max_trial_seen;
    int cancel_after;   /* cancel after N callbacks (0 = never) */
    int calls;
} ProgressLog;

static int progress_cb(const BenchProgress *p, void *user)
{
    ProgressLog *log = (ProgressLog *)user;
    log->calls++;
    if (p->phase == PHASE_RUNNING) {
        log->batches++;
        if (p->reps_done < log->last_reps_done) log->monotonic = 0;
        log->last_reps_done = p->reps_done;
        if (p->trial > log->max_trial_seen) log->max_trial_seen = p->trial;
    }
    log->reps_total = p->reps_total;
    return log->cancel_after > 0 && log->calls >= log->cancel_after;
}

static BenchRun g_run;

static void test_benchmark_run(void)
{
    BenchConfig c;
    ProgressLog log;
    printf("[benchmark] full run (all ops, 600 reps x 3 trials)\n");
    bench_default_config(&c);
    c.repetitions = 600;  /* -> batches 250, 250, 100 */
    c.trials = 3;
    memset(&log, 0, sizeof log);
    log.monotonic = 1;
    int ok = bench_run(&c, &g_run, progress_cb, &log);
    CHECK(ok && !g_run.cancelled, "run completed");
    CHECK(g_run.order_count == 7 && g_run.ops_completed == 7, "seven ops measured");
    CHECK(log.batches == 7LL * 3 * 3, "3 batches per trial (got %lld)", log.batches);
    CHECK(log.last_reps_done == 7LL * 3 * 600 && log.reps_total == log.last_reps_done, "total repetitions counted");
    CHECK(log.monotonic, "progress monotonic");
    CHECK(log.max_trial_seen == 3, "trial count reported");

    for (int op = 0; op < OP_COUNT; op++) {
        const OpResult *r = &g_run.ops[op];
        double sum = 0.0, per[BENCH_MAX_TRIALS];
        int nonneg = 1;
        CHECK(r->measured && r->trials_done == 3 && r->repetitions == 600, "%s trials/reps", op_name(op));
        for (int t = 0; t < r->trials_done; t++) {
            if (r->trial_seconds[t] < 0.0) nonneg = 0;
            sum += r->trial_seconds[t];
            per[t] = r->trial_seconds[t] / 600.0;
        }
        CHECK(nonneg, "%s non-negative times", op_name(op));
        CHECK(r->total_passes == 1800, "%s total passes", op_name(op));
        CHECK_NEAR(r->total_seconds, sum, 1e-12, "total = sum of trials");
        CHECK_NEAR(r->mean_pass_s, sum / 1800.0, 1e-12, "mean pass = total / passes");
        CHECK_NEAR(r->median_pass_s, bench_median(per, 3), 1e-12, "median pass");
        CHECK(r->min_pass_s <= r->median_pass_s && r->median_pass_s <= r->max_pass_s, "min <= median <= max");
        CHECK_NEAR(r->ns_per_element, r->mean_pass_s / 1000.0 * 1e9, 1e-9, "ns per element");
        if (r->median_pass_s > 0.0)
            CHECK_NEAR(r->elements_per_second, 1000.0 / r->median_pass_s, 1e-9, "throughput = 1000 / median");
        CHECK(r->validation == VALID_OK, "%s output validated (bad=%d, maxerr=%g)", op_name(op),
              r->invalid_count, r->max_rel_error);
    }
    /* outputs stored per op match a direct recomputation */
    {
        static float o[BENCH_ARRAY_SIZE];
        op_mul(g_run.inputs, o, 0.0f);
        CHECK(memcmp(o, g_run.ops[OP_MUL].outputs, sizeof o) == 0, "stored MUL outputs correct");
        op_pow(g_run.inputs, o, 2.0f);
        CHECK(memcmp(o, g_run.ops[OP_POW].outputs, sizeof o) == 0, "stored POW outputs correct");
    }
    CHECK(bench_fastest_op(&g_run) >= 0 && bench_slowest_op(&g_run) >= 0, "fastest/slowest found");
    printf("    median pass times: ");
    for (int op = 0; op < OP_COUNT; op++) {
        char b[32];
        results_format_time(g_run.ops[op].median_pass_s, b, sizeof b);
        printf("%s=%s ", op_short_name(op), b);
    }
    printf("\n");
}

static void test_required_only_and_cancel(void)
{
    BenchConfig c;
    ProgressLog log;
    static BenchRun run;
    printf("[benchmark] required-only and cancellation\n");
    bench_default_config(&c);
    c.repetitions = 250; c.trials = 2; c.op_mask = OP_MASK_REQUIRED;
    memset(&log, 0, sizeof log);
    CHECK(bench_run(&c, &run, progress_cb, &log), "required run ok");
    CHECK(run.order_count == 4 && run.order[0] == OP_ADD && run.order[1] == OP_MUL &&
          run.order[2] == OP_DIV && run.order[3] == OP_LOG, "required order ADD MUL DIV LOG");
    CHECK(!run.ops[OP_SUB].measured && !run.ops[OP_SQRT].measured && !run.ops[OP_POW].measured,
          "additional ops not run");

    bench_default_config(&c);
    c.repetitions = 5000;
    memset(&log, 0, sizeof log);
    log.cancel_after = 5;
    CHECK(!bench_run(&c, &run, progress_cb, &log) && run.cancelled, "cancellation honoured");
    CHECK(run.ops_completed < 7, "cancelled run is partial");
}

static void test_csv(void)
{
    SystemInfo si;
    char *csv = NULL;
    size_t len = 0;
    printf("[csv] export\n");
    sysinfo_collect(&si);
    CHECK(results_build_csv(&g_run, &si, &csv, &len) && csv && len == strlen(csv), "CSV built");
    if (!csv) return;
    CHECK(strstr(csv, "Operation,Classification,Expression,Repetitions,Trials") != NULL, "header present");
    CHECK(strstr(csv, "Addition,Required,") != NULL, "required classification");
    CHECK(strstr(csv, "Power,Additional,") != NULL, "additional classification");
    CHECK(strstr(csv, "Trial 3 total (s)") != NULL && strstr(csv, "Trial 4 total (s)") == NULL, "trial columns");
    CHECK(strstr(csv, "Accurate Benchmark Mode") != NULL, "execution mode recorded");
    CHECK(strstr(csv, "Compiler version") != NULL && strstr(csv, "Build configuration") != NULL, "build info");
    CHECK(strstr(csv, "Repetitions per trial,600") != NULL, "repetitions recorded");
    /* count data rows: 7 rows each starting with an op name and having equal column count */
    int header_cols = 0, rows = 0, bad_cols = 0;
    const char *h = strstr(csv, "Operation,Classification");
    for (const char *p = h; *p && *p != '\n'; p++) if (*p == ',') header_cols++;
    const char *line = strchr(h, '\n') + 1;
    while (*line) {
        int cols = 0, inq = 0;
        const char *p = line;
        for (; *p && *p != '\n'; p++) {
            if (*p == '"') inq = !inq;
            else if (*p == ',' && !inq) cols++;
        }
        if (p > line) { rows++; if (cols != header_cols) bad_cols++; }
        line = *p ? p + 1 : p;
    }
    CHECK(rows == 7, "7 data rows (got %d)", rows);
    CHECK(bad_cols == 0, "every row has %d columns", header_cols + 1);
    free(csv);
}

static void test_assembly(const char *path)
{
    AsmReport rep;
    printf("[assembly] analysis\n");
    const char *msvc =
        "_TEXT\tSEGMENT\n"
        "op_add\tPROC\t\t\t\t\t\t; COMDAT\n"
        "; Line 20\n"
        "\tmovups\txmm0, XMMWORD PTR [rcx+rax]\n"
        "\taddps\txmm0, xmm1\n"
        "\tmovups\tXMMWORD PTR [rdx+rax], xmm0\n"
        "\tret\t0\n"
        "op_add\tENDP\n"
        "op_log\tPROC\n"
        "$LL4@op_log:\n"
        "\tmovss\txmm0, DWORD PTR [rbx+rdi]\n"
        "\tcall\tlogf\n"
        "op_log\tENDP\n"
        "op_div\tPROC\n"
        "\tvdivps\tymm0, ymm0, ymm1\n"
        "op_div\tENDP\n";
    memset(&rep, 0, sizeof rep);
    CHECK(asm_analyze_text(msvc, &rep), "MSVC listing parsed");
    CHECK(strcmp(rep.format, "MSVC listing") == 0, "MSVC format detected");
    CHECK(rep.funcs[OP_ADD].found && rep.funcs[OP_ADD].packed_fp == 1, "MSVC addps found");
    CHECK(rep.funcs[OP_LOG].calls == 1 && strstr(rep.funcs[OP_LOG].call_targets, "logf"), "MSVC logf call");
    CHECK(rep.funcs[OP_DIV].ymm == 1 && strstr(rep.funcs[OP_DIV].classification, "256-bit"), "AVX ymm detected");
    CHECK(!rep.funcs[OP_POW].found, "missing function reported");

    if (path) {
        memset(&rep, 0, sizeof rep);
        int ok = asm_analyze_file(path, &rep);
        CHECK(ok, "generated assembly parsed (%s)", rep.error);
        if (ok) {
            CHECK(rep.functions_found == 7, "all 7 functions found (%d)", rep.functions_found);
            CHECK(rep.funcs[OP_ADD].packed_fp > 0 || rep.funcs[OP_ADD].scalar_fp > 0, "add has FP instruction");
            CHECK(rep.funcs[OP_LOG].calls > 0, "log uses a library call");
            CHECK(rep.funcs[OP_POW].calls > 0, "pow uses a library call");
            for (int op = 0; op < OP_COUNT; op++)
                printf("    %-5s %-60s fp:[%s] calls:[%s]\n", op_short_name(op),
                       rep.funcs[op].classification, rep.funcs[op].fp_mnemonics, rep.funcs[op].call_targets);
        }
    }
}

int main(int argc, char **argv)
{
    timer_init();
    test_math_known_values();
    test_inputs();
    test_stats();
    test_config_validation();
    test_validation_detects_errors();
    test_benchmark_run();
    test_required_only_and_cancel();
    test_csv();
    test_assembly(argc > 1 ? argv[1] : NULL);
    return TEST_SUMMARY("test_benchmark");
}
