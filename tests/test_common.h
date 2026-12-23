/* test_common.h - minimal assertion helpers for the unit tests. */
#ifndef TEST_COMMON_H
#define TEST_COMMON_H

#include <math.h>
#include <stdio.h>

static int g_tests_run = 0;
static int g_tests_failed = 0;

#define CHECK(cond, ...) do {                                         \
        g_tests_run++;                                                \
        if (!(cond)) {                                                \
            g_tests_failed++;                                         \
            printf("  FAIL  %s:%d: ", __FILE__, __LINE__);            \
            printf(__VA_ARGS__);                                      \
            printf("\n");                                             \
        }                                                             \
    } while (0)

#define CHECK_NEAR(a, b, tol, what) do {                              \
        double _a = (double)(a), _b = (double)(b);                    \
        double _s = fabs(_b) > 1.0 ? fabs(_b) : 1.0;                  \
        CHECK(fabs(_a - _b) / _s <= (tol), "%s: got %.9g expected %.9g", (what), _a, _b); \
    } while (0)

#define TEST_SUMMARY(name) (printf("%s: %d checks, %d failed -> %s\n", (name), \
        g_tests_run, g_tests_failed, g_tests_failed ? "FAILED" : "PASSED"), g_tests_failed ? 1 : 0)

#endif
