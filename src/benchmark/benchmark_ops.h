/*
 * benchmark_ops.h - The seven floating-point operations that are benchmarked.
 *
 * COE380 - ALU Capabilities: CPU Performance Analyzer
 *
 * The implementations live in benchmark_ops.c, a separate translation unit.
 * Because the project is built WITHOUT link-time optimisation, the compiler
 * cannot inline these functions into the timing loop in benchmark.c, so every
 * call really executes the full 1000-element loop.  The functions are also
 * marked BENCH_NOINLINE as an extra safeguard.
 */
#ifndef BENCHMARK_OPS_H
#define BENCHMARK_OPS_H

/* Fixed assignment array size: exactly 1000 float elements. */
#define BENCH_ARRAY_SIZE 1000

/* The constant required by the assignment. */
#define BENCH_CONSTANT 5.0f

#if defined(_MSC_VER)
#define BENCH_NOINLINE __declspec(noinline)
#elif defined(__GNUC__)
#define BENCH_NOINLINE __attribute__((noinline))
#else
#define BENCH_NOINLINE
#endif

/*
 * Every operation has the same signature so the benchmark engine can call
 * them through one function-pointer table.
 *   in    : array1 (input,  1000 floats)
 *   out   : array2 (output, 1000 floats)
 *   param : runtime parameter (only used by op_pow as the exponent)
 */
typedef void (*BenchOpFunc)(const float *restrict in, float *restrict out, float param);

/* Required operations (original assignment) */
BENCH_NOINLINE void op_add(const float *restrict in, float *restrict out, float param);
BENCH_NOINLINE void op_mul(const float *restrict in, float *restrict out, float param);
BENCH_NOINLINE void op_div(const float *restrict in, float *restrict out, float param);
BENCH_NOINLINE void op_log(const float *restrict in, float *restrict out, float param);

/* Additional (supplementary) experiments */
BENCH_NOINLINE void op_sub(const float *restrict in, float *restrict out, float param);
BENCH_NOINLINE void op_sqrt(const float *restrict in, float *restrict out, float param);
BENCH_NOINLINE void op_pow(const float *restrict in, float *restrict out, float param);

#endif /* BENCHMARK_OPS_H */
