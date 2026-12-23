/*
 * cpu_info.h - Information about the host CPU, operating system, compiler
 *              and build configuration.
 *
 * Fields that cannot be determined are filled with "Unavailable" instead of
 * guessed values. The performance-counter frequency is reported separately
 * and is NOT the CPU clock frequency.
 */
#ifndef CPU_INFO_H
#define CPU_INFO_H

typedef struct {
    char   cpu_brand[96];
    char   cpu_vendor[16];
    char   architecture[48];
    int    logical_processors;     /* 0 = unavailable                     */
    char   os_name[128];
    char   compiler[64];
    char   compiler_version[96];
    char   build_config[48];
    char   opt_flags[128];
    char   isa_features[256];      /* "SSE SSE2 ... AVX2 FMA"             */
    int    cpuid_supported;
    int    has_sse2, has_avx, has_avx2, has_fma, has_avx512f;
    int    nominal_mhz;            /* registry ~MHz, 0 = unavailable       */
    double perf_counter_hz;        /* QueryPerformanceFrequency            */
} SystemInfo;

/* Collect everything once at start-up. */
void sysinfo_collect(SystemInfo *si);

/* Compile-time information about the compiler that built this program. */
const char *sysinfo_compiler_name(void);
const char *sysinfo_compiler_version(void);

#endif /* CPU_INFO_H */
