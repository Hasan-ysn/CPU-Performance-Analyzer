/*
 * benchmark_ops.c - Implementations of the benchmarked operations.
 *
 * This file is intentionally tiny and self-contained:
 *   - It is compiled with normal optimisation (-O2 or /O2), vectorisation
 *     allowed, NO fast-math and NO link-time optimisation.
 *   - The same file is compiled a second time with -S / /FA to produce the
 *     assembly listing used by the "Assembly Investigation" section.
 *
 * Each function processes all BENCH_ARRAY_SIZE (1000) elements and stores the
 * result in the output array (array2).
 */
#include <math.h>
#include "benchmark_ops.h"

/* 1. Addition:        array2[i] = array1[i] + 5.0f */
BENCH_NOINLINE void op_add(const float *restrict in, float *restrict out, float param)
{
    (void)param;
    for (int i = 0; i < BENCH_ARRAY_SIZE; i++)
        out[i] = in[i] + 5.0f;
}

/* 2. Multiplication:  array2[i] = array1[i] * 5.0f */
BENCH_NOINLINE void op_mul(const float *restrict in, float *restrict out, float param)
{
    (void)param;
    for (int i = 0; i < BENCH_ARRAY_SIZE; i++)
        out[i] = in[i] * 5.0f;
}

/* 3. Division:        array2[i] = array1[i] / 5.0f
 * (Written as a real division: without fast-math the compiler is not allowed
 *  to replace it by a multiplication with 0.2f, because 0.2 is not exactly
 *  representable and the results could differ.) */
BENCH_NOINLINE void op_div(const float *restrict in, float *restrict out, float param)
{
    (void)param;
    for (int i = 0; i < BENCH_ARRAY_SIZE; i++)
        out[i] = in[i] / 5.0f;
}

/* 4. Logarithm:       array2[i] = logf(array1[i])   (natural logarithm) */
BENCH_NOINLINE void op_log(const float *restrict in, float *restrict out, float param)
{
    (void)param;
    for (int i = 0; i < BENCH_ARRAY_SIZE; i++)
        out[i] = logf(in[i]);
}

/* 5. Subtraction (additional):  array2[i] = array1[i] - 5.0f */
BENCH_NOINLINE void op_sub(const float *restrict in, float *restrict out, float param)
{
    (void)param;
    for (int i = 0; i < BENCH_ARRAY_SIZE; i++)
        out[i] = in[i] - 5.0f;
}

/* 6. Square root (additional):  array2[i] = sqrtf(array1[i]) */
BENCH_NOINLINE void op_sqrt(const float *restrict in, float *restrict out, float param)
{
    (void)param;
    for (int i = 0; i < BENCH_ARRAY_SIZE; i++)
        out[i] = sqrtf(in[i]);
}

/* 7. Power (additional):        array2[i] = powf(array1[i], exponent)
 * The exponent arrives at run time (param), so the compiler cannot turn
 * powf(x, 2.0f) into x*x at compile time. */
BENCH_NOINLINE void op_pow(const float *restrict in, float *restrict out, float param)
{
    const float exponent = param;
    for (int i = 0; i < BENCH_ARRAY_SIZE; i++)
        out[i] = powf(in[i], exponent);
}
