/*
 * main.c - Entry point of CPU Performance Analyzer (COE380 - ALU Capabilities).
 *
 * Native Win32 / GDI application written in C11.
 */
#include "gui/gui.h"
#include "benchmark/timer.h"

#include <stdio.h>
#include <string.h>

#ifndef CPA_ASM_PATH
#define CPA_ASM_PATH ""
#endif

static int file_exists_u8(const char *path)
{
    wchar_t w[520];
    if (!path[0]) return 0;
    u8_to_w(path, w, 520);
    return GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES;
}

/* Locate the generated assembly listing: CMake-provided path first, then
 * "assembly\benchmark_ops.s" next to the executable or one level up. */
static void find_assembly(char *out, size_t n)
{
    wchar_t exe[MAX_PATH];
    char exe8[MAX_PATH * 3], cand[MAX_PATH * 3];
    snprintf(out, n, "%s", CPA_ASM_PATH);
    if (file_exists_u8(out)) return;

    DWORD len = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return;
    WideCharToMultiByte(CP_UTF8, 0, exe, -1, exe8, sizeof exe8, NULL, NULL);
    char *slash = strrchr(exe8, '\\');
    if (!slash) return;
    *slash = '\0';
    snprintf(cand, sizeof cand, "%s\\%s", exe8, CPA_ASM_PATH);
    if (file_exists_u8(cand)) { snprintf(out, n, "%s", cand); return; }
    snprintf(cand, sizeof cand, "%s\\..\\%s", exe8, CPA_ASM_PATH);
    if (file_exists_u8(cand)) { snprintf(out, n, "%s", cand); return; }
    /* keep the CMake path (or empty) so the UI can explain what is missing */
}

static int get_system_dpi(void)
{
    /* System-DPI awareness (Vista+). Loaded dynamically to stay compatible. */
    typedef BOOL (WINAPI *SetDpiAwareFn)(void);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    SetDpiAwareFn fn = user32 ? (SetDpiAwareFn)(void (*)(void))GetProcAddress(user32, "SetProcessDPIAware") : NULL;
    if (fn) fn();
    HDC dc = GetDC(NULL);
    int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSY) : 96;
    if (dc) ReleaseDC(NULL, dc);
    return dpi > 0 ? dpi : 96;
}

int WINAPI WinMain(HINSTANCE hinst, HINSTANCE prev, LPSTR cmd, int show)
{
    (void)prev;
    (void)cmd;

    memset(&g_app, 0, sizeof g_app);
    InitializeCriticalSection(&g_app.lock);
    timer_init();
    theme_init(get_system_dpi());
    theme_set(THEME_DARK);

    sysinfo_collect(&g_app.sys);
    bench_generate_inputs(g_app.default_inputs, BENCH_ARRAY_SIZE);
    find_assembly(g_app.asm_path, sizeof g_app.asm_path);
    asm_analyze_file(g_app.asm_path, &g_app.asmrep);

    if (!gui_create_main(hinst, show)) {
        MessageBoxW(NULL, L"Could not create the main window.", L"CPU Performance Analyzer", MB_ICONERROR);
        return 1;
    }

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    theme_shutdown();
    DeleteCriticalSection(&g_app.lock);
    return (int)msg.wParam;
}
