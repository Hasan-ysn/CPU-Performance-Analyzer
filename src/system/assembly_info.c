/*
 * assembly_info.c - Heuristic scanner for compiler-generated assembly.
 */
#include "assembly_info.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

/* ------------------------------------------------------------------ */
static void append(char *dst, size_t cap, const char *src)
{
    size_t n = strlen(dst), m = strlen(src);
    if (n + m + 1 > cap) return;   /* silently drop when full */
    memcpy(dst + n, src, m + 1);
}

static void append_unique_word(char *dst, size_t cap, const char *word)
{
    /* add "word" to a space-separated list if not already present */
    size_t wl = strlen(word);
    const char *p = dst;
    while ((p = strstr(p, word)) != NULL) {
        int start_ok = (p == dst) || p[-1] == ' ';
        int end_ok = p[wl] == '\0' || p[wl] == ' ';
        if (start_ok && end_ok) return;
        p += wl;
    }
    if (dst[0]) append(dst, cap, " ");
    append(dst, cap, word);
}

static int op_from_name(const char *name, size_t len)
{
    for (int op = 0; op < OP_COUNT; op++) {
        const char *fn = op_c_function_name((OperationId)op);
        if (strlen(fn) == len && strncmp(fn, name, len) == 0) return op;
    }
    return -1;
}

/* Is mnemonic m (lower case) a floating-point arithmetic instruction?
 * Returns 0 = no, 1 = scalar, 2 = packed. Sets *vex for v-prefix. */
static int classify_fp(const char *m, int *vex)
{
    static const char *const bases[] = {
        "add", "sub", "mul", "div", "sqrt", "min", "max", "rcp", "rsqrt", NULL
    };
    *vex = 0;
    if (m[0] == 'v') {
        if (strncmp(m, "vfmadd", 6) == 0 || strncmp(m, "vfmsub", 6) == 0 ||
            strncmp(m, "vfnmadd", 7) == 0 || strncmp(m, "vfnmsub", 7) == 0) {
            size_t l = strlen(m);
            *vex = 1;
            if (l >= 2 && (strcmp(m + l - 2, "ss") == 0 || strcmp(m + l - 2, "sd") == 0)) return 1;
            return 2;
        }
        *vex = 1;
        m++;
    }
    for (int i = 0; bases[i]; i++) {
        size_t bl = strlen(bases[i]);
        if (strncmp(m, bases[i], bl) == 0 && strlen(m) == bl + 2) {
            const char *suf = m + bl;
            if (strcmp(suf, "ss") == 0 || strcmp(suf, "sd") == 0) return 1;
            if (strcmp(suf, "ps") == 0 || strcmp(suf, "pd") == 0) return 2;
        }
    }
    *vex = 0;
    return 0;
}

static int is_interesting_move(const char *m)
{
    const char *x = (m[0] == 'v') ? m + 1 : m;
    return strcmp(x, "movups") == 0 || strcmp(x, "movaps") == 0 || strcmp(x, "movss") == 0 ||
           strcmp(x, "shufps") == 0 || strcmp(x, "broadcastss") == 0 || strcmp(x, "movd") == 0 ||
           strcmp(x, "cvtss2sd") == 0 || strcmp(x, "cvtsd2ss") == 0;
}

static void finish_classification(AsmFunctionInfo *f)
{
    int veclib = strstr(f->call_targets, "vdecl") || strstr(f->call_targets, "svml") ||
                 strstr(f->call_targets, "_ZGV");
    if (f->packed_fp > 0 && f->zmm > 0)
        snprintf(f->classification, sizeof f->classification, "Vector SIMD (AVX-512, 512-bit: 16 floats per instruction)");
    else if (f->packed_fp > 0 && f->ymm > 0)
        snprintf(f->classification, sizeof f->classification, "Vector SIMD (AVX, 256-bit: 8 floats per instruction)");
    else if (f->packed_fp > 0)
        snprintf(f->classification, sizeof f->classification, "Vector SIMD (%s packed, 128-bit: 4 floats per instruction)",
                 f->avx ? "AVX" : "SSE");
    else if (veclib)
        snprintf(f->classification, sizeof f->classification, "Vectorised math-library call (multi-instruction routine)");
    else if (f->scalar_fp > 0 && f->calls > 0)
        snprintf(f->classification, sizeof f->classification, "Scalar hardware instruction + library call (fallback path)");
    else if (f->scalar_fp > 0)
        snprintf(f->classification, sizeof f->classification, "Scalar hardware instruction (1 float per instruction)");
    else if (f->calls > 0)
        snprintf(f->classification, sizeof f->classification, "Math-library call (software algorithm, many instructions)");
    else
        snprintf(f->classification, sizeof f->classification, "No floating-point arithmetic instruction identified");
}

/* ------------------------------------------------------------------ */
int asm_analyze_text(const char *text, AsmReport *rep)
{
    char path_keep[sizeof rep->path];
    long size_keep = rep->file_size;
    memcpy(path_keep, rep->path, sizeof path_keep);
    memset(rep, 0, sizeof(*rep));
    memcpy(rep->path, path_keep, sizeof path_keep);
    rep->file_size = size_keep;

    if (!text) { snprintf(rep->error, sizeof rep->error, "No assembly text."); return 0; }
    int msvc = strstr(text, "PROC") != NULL && strstr(text, "ENDP") != NULL;
    snprintf(rep->format, sizeof rep->format, "%s", msvc ? "MSVC listing" : "GCC/Clang (Intel syntax)");

    int cur = -1;
    const char *p = text;
    char line[512];

    while (*p) {
        /* copy one line */
        size_t n = 0;
        while (p[n] && p[n] != '\n') n++;
        size_t cl = n < sizeof line - 1 ? n : sizeof line - 1;
        memcpy(line, p, cl);
        line[cl] = '\0';
        p += n;
        if (*p == '\n') p++;
        /* strip CR and trailing spaces */
        size_t ll = strlen(line);
        while (ll > 0 && (line[ll - 1] == '\r' || line[ll - 1] == ' ' || line[ll - 1] == '\t')) line[--ll] = '\0';

        /* --- function start? (label at column 0) --- */
        if (line[0] && !isspace((unsigned char)line[0])) {
            /* MinGW GCC may put the assembly symbol in double quotes. */
            int quoted = line[0] == '"';
            const char *name = line + quoted;
            size_t idl = 0;
            while (isalnum((unsigned char)name[idl]) || name[idl] == '_') idl++;
            const char *rest = name + idl;
            if (idl > 0 && (!quoted || *rest == '"')) {
                int op = op_from_name(name, idl);
                rest += quoted;
                int is_label = (rest[0] == ':');
                int is_proc = 0, is_endp = 0;
                if (!is_label) {
                    while (*rest == ' ' || *rest == '\t') rest++;
                    is_proc = strncmp(rest, "PROC", 4) == 0;
                    is_endp = strncmp(rest, "ENDP", 4) == 0;
                }
                if (op >= 0 && (is_label || is_proc)) {
                    cur = op;
                    if (!rep->funcs[op].found) rep->functions_found++;
                    rep->funcs[op].found = 1;
                    continue;
                }
                if (is_endp) { cur = -1; continue; }
                /* another global symbol label ends the current function */
                if (is_label && line[0] != '.' && line[0] != '$' && cur >= 0 && op < 0 &&
                    strncmp(line, "$L", 2) != 0) {
                    /* local GCC labels start with '.', MSVC with '$'; others end the function */
                    cur = -1;
                }
            }
        }
        if (cur < 0) continue;

        /* --- inside a function --- */
        char *s = line;
        while (*s == ' ' || *s == '\t') s++;
        if (!*s || *s == ';' || *s == '#') continue;
        if (*s == '.') {
            if (strncmp(s, ".seh_endproc", 12) == 0 || strncmp(s, ".cfi_endproc", 12) == 0 ||
                strncmp(s, ".size", 5) == 0)
                cur = -1;
            continue;
        }
        size_t sl = strlen(s);
        if (sl > 0 && s[sl - 1] == ':') continue;      /* local label */
        /* drop trailing comment */
        char *cmt = strchr(s, ';');
        if (cmt) { *cmt = '\0'; sl = strlen(s); while (sl > 0 && isspace((unsigned char)s[sl - 1])) s[--sl] = '\0'; }
        if (!*s) continue;

        /* mnemonic */
        char mn[32];
        size_t ml = 0;
        while (s[ml] && !isspace((unsigned char)s[ml]) && ml < sizeof mn - 1) {
            mn[ml] = (char)tolower((unsigned char)s[ml]);
            ml++;
        }
        mn[ml] = '\0';
        if (strcmp(mn, "npad") == 0) continue;
        const char *ops = s + ml;
        while (*ops == ' ' || *ops == '\t') ops++;

        AsmFunctionInfo *f = &rep->funcs[cur];
        f->instructions++;
        int vex = 0;
        int kind = classify_fp(mn, &vex);
        int relevant = 0;
        if (kind) {
            if (kind == 1) f->scalar_fp++; else f->packed_fp++;
            if (vex) f->avx++;
            if (strstr(ops, "ymm")) f->ymm++;
            if (strstr(ops, "zmm")) f->zmm++;
            append_unique_word(f->fp_mnemonics, sizeof f->fp_mnemonics, mn);
            relevant = 1;
        } else if (strcmp(mn, "call") == 0 ||
                   (strcmp(mn, "jmp") == 0 && (strstr(ops, "logf") || strstr(ops, "powf") || strstr(ops, "sqrtf")))) {
            char target[64];
            size_t tl = 0;
            const char *t = ops;
            if (strncmp(t, "QWORD PTR ", 10) == 0) t += 10;
            while (t[tl] && !isspace((unsigned char)t[tl]) && tl < sizeof target - 1) { target[tl] = t[tl]; tl++; }
            target[tl] = '\0';
            f->calls++;
            append_unique_word(f->call_targets, sizeof f->call_targets, target);
            relevant = 1;
        } else if (is_interesting_move(mn) || (mn[0] == 'j' && strcmp(mn, "jmp") != 0)) {
            relevant = 1;
        }
        if (relevant) {
            char buf[160];
            snprintf(buf, sizeof buf, "%-10s %s\n", mn, ops);
            append(f->relevant, sizeof f->relevant, buf);
        }
    }

    for (int op = 0; op < OP_COUNT; op++)
        if (rep->funcs[op].found) finish_classification(&rep->funcs[op]);
        else snprintf(rep->funcs[op].classification, sizeof rep->funcs[op].classification, "Function not found in listing");

    if (rep->functions_found == 0) {
        snprintf(rep->error, sizeof rep->error, "No benchmark functions (op_add ... op_pow) were found in the file.");
        return 0;
    }
    rep->loaded = 1;
    return 1;
}

/* ------------------------------------------------------------------ */
static char *read_whole_file(const char *path_utf8, long *size_out, char *err, size_t errn)
{
    char *buf = NULL;
    long size = 0;
#ifdef _WIN32
    wchar_t wpath[520];
    if (!MultiByteToWideChar(CP_UTF8, 0, path_utf8, -1, wpath, 520)) {
        snprintf(err, errn, "Invalid path."); return NULL;
    }
    HANDLE h = CreateFileW(wpath, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) { snprintf(err, errn, "Assembly file not found. Build the 'assembly' target first."); return NULL; }
    LARGE_INTEGER li;
    if (!GetFileSizeEx(h, &li) || li.QuadPart > 64 * 1024 * 1024) { CloseHandle(h); snprintf(err, errn, "Cannot read file size."); return NULL; }
    size = (long)li.QuadPart;
    buf = (char *)malloc((size_t)size + 1);
    if (!buf) { CloseHandle(h); snprintf(err, errn, "Out of memory."); return NULL; }
    DWORD got = 0;
    if (!ReadFile(h, buf, (DWORD)size, &got, NULL) || (long)got != size) {
        CloseHandle(h); free(buf); snprintf(err, errn, "Cannot read file."); return NULL;
    }
    CloseHandle(h);
#else
    FILE *fp = fopen(path_utf8, "rb");
    if (!fp) { snprintf(err, errn, "Assembly file not found. Build the 'assembly' target first."); return NULL; }
    fseek(fp, 0, SEEK_END);
    size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (size < 0 || size > 64L * 1024 * 1024) { fclose(fp); snprintf(err, errn, "Cannot read file size."); return NULL; }
    buf = (char *)malloc((size_t)size + 1);
    if (!buf) { fclose(fp); snprintf(err, errn, "Out of memory."); return NULL; }
    if (fread(buf, 1, (size_t)size, fp) != (size_t)size) { fclose(fp); free(buf); snprintf(err, errn, "Cannot read file."); return NULL; }
    fclose(fp);
#endif
    buf[size] = '\0';
    *size_out = size;
    return buf;
}

int asm_analyze_file(const char *path_utf8, AsmReport *rep)
{
    memset(rep, 0, sizeof(*rep));
    snprintf(rep->path, sizeof rep->path, "%s", path_utf8 ? path_utf8 : "");
    long size = 0;
    char err[256] = "";
    char *text = read_whole_file(rep->path, &size, err, sizeof err);
    if (!text) { snprintf(rep->error, sizeof rep->error, "%s", err); return 0; }
    rep->file_size = size;
    int ok = asm_analyze_text(text, rep);
    free(text);
    return ok;
}
