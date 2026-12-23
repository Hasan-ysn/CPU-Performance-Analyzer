/*
 * cpu_info.c - CPU identification (CPUID), OS version, compiler and build
 *              information.
 */
#include "cpu_info.h"
#include "../benchmark/timer.h"

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define CPA_X86 1
#if defined(_MSC_VER) && !defined(__clang__)
#include <intrin.h>
#else
#include <cpuid.h>
#endif
#endif

/* Values injected by CMake (see CMakeLists.txt). */
#ifndef CPA_BUILD_TYPE
#define CPA_BUILD_TYPE "Unknown"
#endif
#ifndef CPA_OPT_FLAGS
#define CPA_OPT_FLAGS "Unknown"
#endif

#define STR_(x) #x
#define STR(x)  STR_(x)

/* ------------------------------------------------------------------ */
/* Compiler information (fixed at compile time)                        */
/* ------------------------------------------------------------------ */
const char *sysinfo_compiler_name(void)
{
#if defined(__clang__)
    return "Clang";
#elif defined(__MINGW64__) && defined(__GNUC__)
    return "MinGW-w64 GCC";
#elif defined(__GNUC__)
    return "GCC";
#elif defined(_MSC_VER)
    return "Microsoft Visual C++ (MSVC)";
#else
    return "Unknown compiler";
#endif
}

const char *sysinfo_compiler_version(void)
{
#if defined(__clang__)
    return __clang_version__;
#elif defined(__GNUC__)
    return __VERSION__;
#elif defined(_MSC_VER)
    return "_MSC_FULL_VER " STR(_MSC_FULL_VER);
#else
    return "Unavailable";
#endif
}

/* ------------------------------------------------------------------ */
/* CPUID                                                               */
/* ------------------------------------------------------------------ */
#ifdef CPA_X86
static void cpuid(uint32_t leaf, uint32_t sub, uint32_t r[4])
{
#if defined(_MSC_VER) && !defined(__clang__)
    int regs[4];
    __cpuidex(regs, (int)leaf, (int)sub);
    for (int i = 0; i < 4; i++) r[i] = (uint32_t)regs[i];
#else
    unsigned a = 0, b = 0, c = 0, d = 0;
    __cpuid_count(leaf, sub, a, b, c, d);
    r[0] = a; r[1] = b; r[2] = c; r[3] = d;
#endif
}

static uint64_t read_xcr0(void)
{
#if defined(_MSC_VER) && !defined(__clang__)
    return (uint64_t)_xgetbv(0);
#else
    uint32_t eax, edx;
    __asm__ __volatile__("xgetbv" : "=a"(eax), "=d"(edx) : "c"(0));
    return ((uint64_t)edx << 32) | eax;
#endif
}

static void trim(char *s)
{
    char *p = s;
    while (*p == ' ') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    size_t n = strlen(s);
    while (n > 0 && s[n - 1] == ' ') s[--n] = '\0';
}

static void collect_cpuid(SystemInfo *si)
{
    uint32_t r[4];
    cpuid(0, 0, r);
    uint32_t max_leaf = r[0];
    memcpy(si->cpu_vendor + 0, &r[1], 4);
    memcpy(si->cpu_vendor + 4, &r[3], 4);
    memcpy(si->cpu_vendor + 8, &r[2], 4);
    si->cpu_vendor[12] = '\0';
    si->cpuid_supported = 1;

    cpuid(0x80000000u, 0, r);
    if (r[0] >= 0x80000004u) {
        char brand[49];
        for (uint32_t i = 0; i < 3; i++) {
            cpuid(0x80000002u + i, 0, r);
            memcpy(brand + i * 16, r, 16);
        }
        brand[48] = '\0';
        trim(brand);
        snprintf(si->cpu_brand, sizeof si->cpu_brand, "%s", brand);
    }

    char isa[256] = "";
    if (max_leaf >= 1) {
        cpuid(1, 0, r);
        uint32_t ecx = r[2], edx = r[3];
        int osxsave = (ecx >> 27) & 1;
        int avx_os = 0;
        if (osxsave) avx_os = (read_xcr0() & 0x6) == 0x6;
        if (edx & (1u << 25)) strcat(isa, "SSE ");
        if (edx & (1u << 26)) { strcat(isa, "SSE2 "); si->has_sse2 = 1; }
        if (ecx & (1u << 0))  strcat(isa, "SSE3 ");
        if (ecx & (1u << 9))  strcat(isa, "SSSE3 ");
        if (ecx & (1u << 19)) strcat(isa, "SSE4.1 ");
        if (ecx & (1u << 20)) strcat(isa, "SSE4.2 ");
        if ((ecx & (1u << 28)) && avx_os) { strcat(isa, "AVX "); si->has_avx = 1; }
        if ((ecx & (1u << 12)) && avx_os) { strcat(isa, "FMA3 "); si->has_fma = 1; }
        if (max_leaf >= 7) {
            cpuid(7, 0, r);
            if ((r[1] & (1u << 5)) && avx_os) { strcat(isa, "AVX2 "); si->has_avx2 = 1; }
            if ((r[1] & (1u << 16)) && avx_os && osxsave && (read_xcr0() & 0xE0) == 0xE0) {
                strcat(isa, "AVX-512F "); si->has_avx512f = 1;
            }
        }
    }
    trim(isa);
    snprintf(si->isa_features, sizeof si->isa_features, "%s", isa[0] ? isa : "Unavailable");
}
#endif /* CPA_X86 */

/* ------------------------------------------------------------------ */
/* Windows-specific information                                        */
/* ------------------------------------------------------------------ */
#ifdef _WIN32
static int reg_read_string(HKEY root, const wchar_t *key, const wchar_t *value, char *out, int outsize)
{
    HKEY h;
    wchar_t buf[256];
    DWORD type = 0, size = sizeof(buf) - sizeof(wchar_t);
    int ok = 0;
    if (RegOpenKeyExW(root, key, 0, KEY_READ, &h) != ERROR_SUCCESS) return 0;
    if (RegQueryValueExW(h, value, NULL, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS && type == REG_SZ) {
        buf[size / sizeof(wchar_t)] = L'\0';
        ok = WideCharToMultiByte(CP_UTF8, 0, buf, -1, out, outsize, NULL, NULL) > 0;
    }
    RegCloseKey(h);
    return ok;
}

static int reg_read_dword(HKEY root, const wchar_t *key, const wchar_t *value, DWORD *out)
{
    HKEY h;
    DWORD type = 0, size = sizeof(DWORD);
    int ok = 0;
    if (RegOpenKeyExW(root, key, 0, KEY_READ, &h) != ERROR_SUCCESS) return 0;
    if (RegQueryValueExW(h, value, NULL, &type, (LPBYTE)out, &size) == ERROR_SUCCESS && type == REG_DWORD)
        ok = 1;
    RegCloseKey(h);
    return ok;
}

typedef LONG (WINAPI *RtlGetVersionFn)(OSVERSIONINFOW *);

static void collect_windows(SystemInfo *si)
{
    /* Architecture & logical processors */
    SYSTEM_INFO sys;
    GetNativeSystemInfo(&sys);
    switch (sys.wProcessorArchitecture) {
    case PROCESSOR_ARCHITECTURE_AMD64: snprintf(si->architecture, sizeof si->architecture, "x64 (AMD64)"); break;
    case PROCESSOR_ARCHITECTURE_INTEL: snprintf(si->architecture, sizeof si->architecture, "x86"); break;
#ifdef PROCESSOR_ARCHITECTURE_ARM64
    case PROCESSOR_ARCHITECTURE_ARM64: snprintf(si->architecture, sizeof si->architecture, "ARM64"); break;
#endif
    default: snprintf(si->architecture, sizeof si->architecture, "Other (%u)", (unsigned)sys.wProcessorArchitecture); break;
    }
    si->logical_processors = (int)sys.dwNumberOfProcessors;

    /* OS version via RtlGetVersion (GetVersionEx is affected by manifests) */
    OSVERSIONINFOW vi;
    memset(&vi, 0, sizeof vi);
    vi.dwOSVersionInfoSize = sizeof vi;
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    RtlGetVersionFn rtl = ntdll ? (RtlGetVersionFn)(void (*)(void))GetProcAddress(ntdll, "RtlGetVersion") : NULL;
    char product[128] = "", display[64] = "";
    const wchar_t *cv = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    reg_read_string(HKEY_LOCAL_MACHINE, cv, L"ProductName", product, sizeof product);
    reg_read_string(HKEY_LOCAL_MACHINE, cv, L"DisplayVersion", display, sizeof display);
    if (rtl && rtl(&vi) == 0) {
        const char *name = "Windows";
        if (vi.dwMajorVersion == 10 && vi.dwBuildNumber >= 22000) name = "Windows 11";
        else if (vi.dwMajorVersion == 10) name = "Windows 10";
        /* edition: ProductName without its "Windows 10 " prefix (it says 10 even on 11) */
        const char *edition = product;
        if (strncmp(edition, "Windows 10 ", 11) == 0 || strncmp(edition, "Windows 11 ", 11) == 0) edition += 11;
        else edition = "";
        snprintf(si->os_name, sizeof si->os_name, "%s%s%s%s%s (build %lu)",
                 name, edition[0] ? " " : "", edition, display[0] ? " " : "", display,
                 (unsigned long)vi.dwBuildNumber);
    } else if (product[0]) {
        snprintf(si->os_name, sizeof si->os_name, "%s", product);
    }

    /* Brand string fallback and nominal clock from the registry */
    const wchar_t *cpu0 = L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0";
    if (!si->cpu_brand[0])
        reg_read_string(HKEY_LOCAL_MACHINE, cpu0, L"ProcessorNameString", si->cpu_brand, sizeof si->cpu_brand);
    DWORD mhz = 0;
    if (reg_read_dword(HKEY_LOCAL_MACHINE, cpu0, L"~MHz", &mhz)) si->nominal_mhz = (int)mhz;
}
#endif /* _WIN32 */

/* ------------------------------------------------------------------ */
void sysinfo_collect(SystemInfo *si)
{
    memset(si, 0, sizeof(*si));
#ifdef CPA_X86
    collect_cpuid(si);
#else
    snprintf(si->isa_features, sizeof si->isa_features, "Unavailable (CPUID not supported on this architecture)");
#endif
#ifdef _WIN32
    collect_windows(si);
#else
    snprintf(si->architecture, sizeof si->architecture,
#if defined(__x86_64__)
             "x86-64"
#elif defined(__aarch64__)
             "AArch64"
#else
             "Unknown"
#endif
    );
    snprintf(si->os_name, sizeof si->os_name, "Non-Windows (unit-test build)");
#endif
    if (!si->cpu_brand[0])   snprintf(si->cpu_brand, sizeof si->cpu_brand, "Unavailable");
    if (!si->cpu_vendor[0])  snprintf(si->cpu_vendor, sizeof si->cpu_vendor, "Unavailable");
    if (!si->os_name[0])     snprintf(si->os_name, sizeof si->os_name, "Unavailable");
    snprintf(si->compiler, sizeof si->compiler, "%s", sysinfo_compiler_name());
    snprintf(si->compiler_version, sizeof si->compiler_version, "%s", sysinfo_compiler_version());
    snprintf(si->build_config, sizeof si->build_config, "%s", CPA_BUILD_TYPE);
    snprintf(si->opt_flags, sizeof si->opt_flags, "%s", CPA_OPT_FLAGS);
    si->perf_counter_hz = timer_frequency();
}
