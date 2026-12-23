/*
 * assembly_info.h - Reads the compiler-generated assembly of benchmark_ops.c
 *                   and summarises the floating-point instructions used by
 *                   each operation function.
 *
 * Supported formats:
 *   - GCC / MinGW-w64 / Clang  "-S -masm=intel" output   (label "op_add:")
 *   - MSVC "/FA" or "/FAs" listing                        ("op_add PROC")
 *
 * The analysis is a heuristic text scan: it reports what the compiler
 * actually emitted on this machine; output differs between compilers,
 * versions and target options.
 */
#ifndef ASSEMBLY_INFO_H
#define ASSEMBLY_INFO_H

#include "../benchmark/benchmark.h"

#define ASM_RELEVANT_MAX 2048

typedef struct {
    int  found;
    int  instructions;      /* total instruction lines in the function  */
    int  scalar_fp;         /* e.g. addss, mulss, divss, sqrtss          */
    int  packed_fp;         /* e.g. addps, mulps, divps, sqrtps          */
    int  avx;               /* VEX-encoded (v-prefixed) FP instructions  */
    int  ymm;               /* instructions using 256-bit ymm registers  */
    int  zmm;               /* instructions using 512-bit zmm registers  */
    int  calls;             /* call / tail-jump to an external function  */
    char call_targets[160];
    char fp_mnemonics[160]; /* distinct FP arithmetic mnemonics found    */
    char classification[128];
    char relevant[ASM_RELEVANT_MAX]; /* selected instruction lines (\n)  */
} AsmFunctionInfo;

typedef struct {
    int  loaded;
    char path[520];
    char error[256];
    char format[32];        /* "GCC/Clang (Intel syntax)" or "MSVC listing" */
    long file_size;
    int  functions_found;
    AsmFunctionInfo funcs[OP_COUNT];
} AsmReport;

/* Read and analyse a file (UTF-8 path). Returns 1 on success. */
int  asm_analyze_file(const char *path_utf8, AsmReport *rep);

/* Analyse assembly text already in memory (used by tests). */
int  asm_analyze_text(const char *text, AsmReport *rep);

#endif /* ASSEMBLY_INFO_H */
