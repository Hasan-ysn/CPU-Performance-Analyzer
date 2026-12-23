/*
 * gui.c - Main window (sidebar + header), navigation, benchmark worker
 *         thread, and owner-drawn control helpers.
 */
#include "gui.h"
#include "../benchmark/timer.h"

#include <process.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

AppState g_app;

struct WorkerJob {
    BenchConfig cfg;
    BenchRun   *run;
    int         result;
};

static const char *const k_page_titles[PAGE_COUNT] = {
    "Dashboard", "Benchmark", "Live Monitor", "Results", "CPU Details"
};
static const char *const k_page_hints[PAGE_COUNT] = {
    "Overview of the system and the last benchmark",
    "Configure and start the floating-point benchmark",
    "Real-time progress and the educational register simulator",
    "Measured statistics, charts, trial data and CSV export",
    "Processor identification, compiler and assembly investigation"
};

/* ================================================================== */
/* Status helpers                                                      */
/* ================================================================== */
const char *gui_status_text(BenchStatus s)
{
    switch (s) {
    case STATUS_IDLE:       return "Idle";
    case STATUS_PREPARING:  return "Preparing";
    case STATUS_RUNNING:    return "Running";
    case STATUS_CANCELLING: return "Cancelling";
    case STATUS_COMPLETED:  return "Completed";
    case STATUS_CANCELLED:  return "Cancelled";
    case STATUS_FAILED:     return "Failed";
    }
    return "?";
}

COLORREF gui_status_color(BenchStatus s)
{
    const Theme *t = theme();
    switch (s) {
    case STATUS_PREPARING:
    case STATUS_RUNNING:    return t->accent;
    case STATUS_CANCELLING: return t->warning;
    case STATUS_COMPLETED:  return t->success;
    case STATUS_CANCELLED:  return t->warning;
    case STATUS_FAILED:     return t->danger;
    default:                return t->text_dim;
    }
}

int gui_is_running(void) { return g_app.worker != NULL; }

void gui_message(const char *title, const char *text, UINT icon)
{
    wchar_t wt[128], wx[1024];
    u8_to_w(title, wt, 128);
    u8_to_w(text, wx, 1024);
    MessageBoxW(g_app.main, wx, wt, MB_OK | icon);
}

/* ================================================================== */
/* Owner-drawn controls                                                */
/* ================================================================== */
COLORREF gui_blend(COLORREF a, COLORREF b, int alpha)
{
    int r = (GetRValue(a) * (255 - alpha) + GetRValue(b) * alpha) / 255;
    int g = (GetGValue(a) * (255 - alpha) + GetGValue(b) * alpha) / 255;
    int bl = (GetBValue(a) * (255 - alpha) + GetBValue(b) * alpha) / 255;
    return RGB(r, g, bl);
}

HWND gui_button(HWND parent, int id, const char *text_u8, int kind)
{
    wchar_t w[256];
    u8_to_w(text_u8, w, 256);
    HWND b = CreateWindowExW(0, L"BUTTON", w, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                             0, 0, 10, 10, parent, (HMENU)(INT_PTR)id, g_app.hinst, NULL);
    SetWindowLongPtrW(b, GWLP_USERDATA, (LONG_PTR)kind);
    SendMessageW(b, WM_SETFONT, (WPARAM)theme_font(FONT_BODY), FALSE);
    return b;
}

void gui_button_set_checked(HWND b, int checked)
{
    LONG_PTR v = GetWindowLongPtrW(b, GWLP_USERDATA);
    v = (v & 0xFF) | (checked ? 0x100 : 0);
    SetWindowLongPtrW(b, GWLP_USERDATA, v);
    InvalidateRect(b, NULL, FALSE);
}

int gui_button_checked(HWND b)
{
    return (GetWindowLongPtrW(b, GWLP_USERDATA) & 0x100) != 0;
}

void gui_button_set_text(HWND b, const char *text_u8)
{
    wchar_t w[256];
    u8_to_w(text_u8, w, 256);
    SetWindowTextW(b, w);
    InvalidateRect(b, NULL, FALSE);
}

HWND gui_edit(HWND parent, int id, const char *text_u8, DWORD extra_style)
{
    wchar_t w[256];
    u8_to_w(text_u8, w, 256);
    HWND e = CreateWindowExW(0, L"EDIT", w, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | extra_style,
                             0, 0, 10, 10, parent, (HMENU)(INT_PTR)id, g_app.hinst, NULL);
    SendMessageW(e, WM_SETFONT, (WPARAM)theme_font((extra_style & ES_MULTILINE) ? FONT_MONO : FONT_BODY), FALSE);
    return e;
}

void gui_get_text(HWND h, char *buf, int n)
{
    wchar_t w[512];
    GetWindowTextW(h, w, 512);
    if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, buf, n, NULL, NULL) && n > 0) buf[0] = '\0';
}

void gui_set_text(HWND h, const char *text_u8)
{
    /* multi-line edits need CRLF; convert '\n' -> "\r\n" */
    size_t len = strlen(text_u8);
    char *tmp = (char *)malloc(len * 2 + 1);
    if (!tmp) return;
    size_t j = 0;
    for (size_t i = 0; i < len; i++) {
        if (text_u8[i] == '\n' && (i == 0 || text_u8[i - 1] != '\r')) tmp[j++] = '\r';
        tmp[j++] = text_u8[i];
    }
    tmp[j] = '\0';
    int wl = MultiByteToWideChar(CP_UTF8, 0, tmp, -1, NULL, 0);
    wchar_t *w = (wchar_t *)malloc(sizeof(wchar_t) * (size_t)(wl > 0 ? wl : 1));
    if (w) {
        if (!MultiByteToWideChar(CP_UTF8, 0, tmp, -1, w, wl)) w[0] = L'\0';
        SetWindowTextW(h, w);
        free(w);
    }
    free(tmp);
}

void gui_move(HWND h, const RECT *r)
{
    MoveWindow(h, r->left, r->top, r->right - r->left, r->bottom - r->top, TRUE);
}

void gui_draw_input_box(HDC dc, const RECT *box)
{
    draw_round(dc, box, theme()->input_bg, theme()->border, S(8));
}

void gui_place_edit(HWND edit, const RECT *box)
{
    HDC dc = GetDC(edit);
    int h = font_height(dc, FONT_BODY) + S(2);
    ReleaseDC(edit, dc);
    int y = box->top + ((box->bottom - box->top) - h) / 2;
    MoveWindow(edit, box->left + S(8), y, (box->right - box->left) - S(16), h, TRUE);
}

void gui_draw_button(const DRAWITEMSTRUCT *di)
{
    const Theme *t = theme();
    HDC dc = di->hDC;
    RECT r = di->rcItem;
    LONG_PTR data = GetWindowLongPtrW(di->hwndItem, GWLP_USERDATA);
    int kind = (int)(data & 0xFF);
    int checked = (data & 0x100) != 0;
    int disabled = (di->itemState & ODS_DISABLED) != 0;
    int pressed = (di->itemState & ODS_SELECTED) != 0;

    wchar_t wtext[256];
    char text[512];
    GetWindowTextW(di->hwndItem, wtext, 256);
    if (!WideCharToMultiByte(CP_UTF8, 0, wtext, -1, text, sizeof text, NULL, NULL)) text[0] = '\0';

    /* corners blend with what is underneath: header background or a panel */
    draw_fill(dc, &r, di->hwndItem == g_app.theme_btn ? t->bg : t->panel);

    COLORREF fill = t->button, fg = t->text, border = t->border;
    switch (kind) {
    case BTN_PRIMARY: fill = t->accent; fg = t->on_accent; border = fill; break;
    case BTN_DANGER:  fill = t->danger; fg = t->on_accent; border = fill; break;
    case BTN_SEGMENT:
        if (checked) { fill = t->accent; fg = t->on_accent; border = fill; }
        break;
    case BTN_TOGGLE:
        fill = checked ? gui_blend(t->panel_alt, t->accent, 40) : t->panel_alt;
        border = checked ? t->accent : t->border;
        break;
    default: break;
    }
    if (disabled) { fill = t->panel_alt; fg = t->text_dim; border = t->border; }
    else if (pressed) fill = gui_blend(fill, kind == BTN_PRIMARY || kind == BTN_DANGER ? RGB(0, 0, 0) : t->text, 40);

    draw_round(dc, &r, fill, border, S(8));

    if (kind == BTN_TOGGLE) {
        int bs = S(16);
        int cy = (r.top + r.bottom) / 2;
        RECT box = { r.left + S(10), cy - bs / 2, r.left + S(10) + bs, cy + bs / 2 };
        draw_round(dc, &box, checked ? t->accent : t->input_bg, checked ? t->accent : t->border, S(4));
        if (checked) {
            COLORREF c = t->on_accent;
            draw_line(dc, box.left + S(3), cy, box.left + S(7), cy + S(4), c, S(2));
            draw_line(dc, box.left + S(7), cy + S(4), box.right - S(3), box.top + S(4), c, S(2));
        }
        RECT tr = { box.right + S(10), r.top + S(4), r.right - S(8), r.bottom - S(4) };
        char *nl = strchr(text, '\n');
        if (nl) {
            *nl = '\0';
            int h1 = font_height(dc, FONT_BODY_BOLD), h2 = font_height(dc, FONT_SMALL);
            int top = (r.top + r.bottom - h1 - h2) / 2;
            RECT a = { tr.left, top, tr.right, top + h1 };
            RECT b = { tr.left, top + h1, tr.right, top + h1 + h2 };
            draw_text(dc, text, &a, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_BODY_BOLD, disabled ? t->text_dim : t->text);
            draw_text(dc, nl + 1, &b, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_SMALL, t->text_dim);
        } else {
            draw_text(dc, text, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_BODY, fg);
        }
        return;
    }
    draw_text(dc, text, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS,
              kind == BTN_SEGMENT ? FONT_SMALL_BOLD : FONT_BODY_BOLD, fg);
}

/* ================================================================== */
/* Page plumbing                                                       */
/* ================================================================== */
ATOM gui_register_page(HINSTANCE hinst, const wchar_t *cls, WNDPROC proc)
{
    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = proc;
    wc.hInstance = hinst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.lpszClassName = cls;
    return RegisterClassExW(&wc);
}

HWND gui_create_page(HWND parent, const wchar_t *cls)
{
    return CreateWindowExW(WS_EX_CONTROLPARENT, cls, L"", WS_CHILD | WS_CLIPCHILDREN,
                           0, 0, 100, 100, parent, NULL, g_app.hinst, NULL);
}

LRESULT gui_page_common(HWND h, UINT msg, WPARAM wp, LPARAM lp, int *handled)
{
    (void)h;
    *handled = 1;
    switch (msg) {
    case WM_ERASEBKGND:
        return 1;
    case WM_DRAWITEM:
        gui_draw_button((const DRAWITEMSTRUCT *)lp);
        return TRUE;
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, theme()->text);
        SetBkColor(dc, theme()->input_bg);
        return (LRESULT)theme_brush_input();
    }
    default:
        break;
    }
    *handled = 0;
    return 0;
}

void gui_paint_buffered(HWND h, void (*paint)(HDC dc, const RECT *client))
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    RECT rc;
    GetClientRect(h, &rc);
    int w = rc.right - rc.left, hh = rc.bottom - rc.top;
    if (w > 0 && hh > 0) {
        HDC mem = CreateCompatibleDC(dc);
        HBITMAP bmp = CreateCompatibleBitmap(dc, w, hh);
        HGDIOBJ old = SelectObject(mem, bmp);
        draw_fill(mem, &rc, theme()->bg);
        paint(mem, &rc);
        BitBlt(dc, 0, 0, w, hh, mem, 0, 0, SRCCOPY);
        SelectObject(mem, old);
        DeleteObject(bmp);
        DeleteDC(mem);
    }
    EndPaint(h, &ps);
}

/* ================================================================== */
/* Benchmark worker                                                    */
/* ================================================================== */

/* Called by bench_run() on the worker thread AFTER each timed batch.  */
static int worker_progress(const BenchProgress *p, void *user)
{
    static uint64_t last_post = 0;
    (void)user;
    EnterCriticalSection(&g_app.lock);
    g_app.shared_progress = *p;
    LeaveCriticalSection(&g_app.lock);

    /* Coalesce notifications: at most one message in the queue, and at most
     * ~33 per second for ordinary batches, so the GUI is never flooded. */
    uint64_t now = timer_now();
    double since = timer_elapsed_seconds(last_post, now);
    int important = p->phase != PHASE_RUNNING;
    if (important || since >= 0.03) {
        if (InterlockedExchange(&g_app.progress_pending, 1) == 0) {
            PostMessageW(g_app.main, WM_APP_PROGRESS, 0, 0);
            last_post = now;
        }
    }
    return InterlockedCompareExchange(&g_app.cancel_flag, 0, 0) != 0;
}

static unsigned __stdcall worker_main(void *arg)
{
    WorkerJob *job = (WorkerJob *)arg;
    job->result = bench_run(&job->cfg, job->run, worker_progress, NULL);
    PostMessageW(g_app.main, WM_APP_DONE, 0, 0);
    return 0;
}

int gui_start_benchmark(unsigned op_mask_override)
{
    BenchConfig cfg;
    char err[200];
    if (gui_is_running()) return 0;

    if (!benchmark_page_read_config(&cfg, err, sizeof err)) {
        gui_message("Invalid benchmark settings", err, MB_ICONWARNING);
        gui_navigate(PAGE_BENCHMARK);
        return 0;
    }
    if (op_mask_override) cfg.op_mask = op_mask_override;
    if (!bench_validate_config(&cfg, err, sizeof err)) {
        gui_message("Invalid benchmark settings", err, MB_ICONWARNING);
        gui_navigate(PAGE_BENCHMARK);
        return 0;
    }

    WorkerJob *job = (WorkerJob *)calloc(1, sizeof *job);
    BenchRun *run = (BenchRun *)calloc(1, sizeof *run);
    if (!job || !run) {
        free(job); free(run);
        g_app.status = STATUS_FAILED;
        gui_message("Benchmark failed", "Not enough memory to start the benchmark.", MB_ICONERROR);
        gui_refresh_all();
        return 0;
    }
    job->cfg = cfg;
    job->run = run;

    g_app.active_cfg = cfg;
    memset(&g_app.progress, 0, sizeof g_app.progress);
    g_app.progress.trials = cfg.trials;
    g_app.progress.repetitions = cfg.repetitions;
    InterlockedExchange(&g_app.cancel_flag, 0);
    InterlockedExchange(&g_app.progress_pending, 0);
    g_app.status = STATUS_PREPARING;
    g_app.session_start = timer_now();
    g_app.session_elapsed = 0.0;
    g_app.job = job;

    uintptr_t th = _beginthreadex(NULL, 0, worker_main, job, 0, NULL);
    if (th == 0) {
        g_app.job = NULL;
        free(job); free(run);
        g_app.status = STATUS_FAILED;
        gui_message("Benchmark failed", "Could not create the benchmark worker thread.", MB_ICONERROR);
        gui_refresh_all();
        return 0;
    }
    g_app.worker = (HANDLE)th;
    SetTimer(g_app.main, TIMER_SESSION, 100, NULL);

    monitor_on_run_started();
    gui_navigate(PAGE_MONITOR);
    gui_refresh_all();
    return 1;
}

void gui_cancel_benchmark(void)
{
    if (!gui_is_running()) return;
    InterlockedExchange(&g_app.cancel_flag, 1);
    g_app.status = STATUS_CANCELLING;
    gui_refresh_all();
}

static void on_progress_message(void)
{
    InterlockedExchange(&g_app.progress_pending, 0);
    if (!gui_is_running()) return;
    EnterCriticalSection(&g_app.lock);
    g_app.progress = g_app.shared_progress;
    LeaveCriticalSection(&g_app.lock);
    if (g_app.status != STATUS_CANCELLING)
        g_app.status = (g_app.progress.phase == PHASE_PREPARING) ? STATUS_PREPARING : STATUS_RUNNING;
    g_app.session_elapsed = timer_elapsed_seconds(g_app.session_start, timer_now());
    monitor_on_progress();
    InvalidateRect(g_app.main, NULL, FALSE);   /* header / sidebar status */
}

/* Join the worker and adopt its results. Safe to call more than once. */
static void on_worker_done(void)
{
    if (!g_app.worker) return;
    WaitForSingleObject(g_app.worker, INFINITE);
    CloseHandle(g_app.worker);
    g_app.worker = NULL;
    KillTimer(g_app.main, TIMER_SESSION);
    g_app.session_elapsed = timer_elapsed_seconds(g_app.session_start, timer_now());

    WorkerJob *job = g_app.job;
    g_app.job = NULL;
    if (!job) return;
    BenchRun *run = job->run;

    EnterCriticalSection(&g_app.lock);
    g_app.progress = g_app.shared_progress;
    LeaveCriticalSection(&g_app.lock);

    if (run->cancelled) {
        g_app.status = STATUS_CANCELLED;
        if (run->ops_completed > 0) { free(g_app.run); g_app.run = run; }  /* partial results, flagged */
        else free(run);
    } else if (job->result) {
        g_app.status = STATUS_COMPLETED;
        free(g_app.run);
        g_app.run = run;
    } else {
        g_app.status = STATUS_FAILED;
        free(run);
    }
    free(job);
    monitor_on_run_finished();
    gui_refresh_all();
}

/* ================================================================== */
/* Main window: sidebar + header                                       */
/* ================================================================== */
static RECT nav_item_rect(int i)
{
    RECT r = { S(12), S(110) + i * S(46), S(SIDEBAR_W) - S(12), S(110) + i * S(46) + S(40) };
    return r;
}

static void paint_main(HDC dc, const RECT *rc)
{
    const Theme *t = theme();
    char buf[160];

    /* sidebar */
    RECT sb = { 0, 0, S(SIDEBAR_W), rc->bottom };
    draw_fill(dc, &sb, t->sidebar);
    draw_line(dc, sb.right - 1, 0, sb.right - 1, rc->bottom, t->border, 1);
    draw_text_at(dc, S(20), S(22), "CPU PERFORMANCE", FONT_SUBHEADING, t->accent);
    draw_text_at(dc, S(20), S(42), "ANALYZER", FONT_SUBHEADING, t->accent);
    draw_text_at(dc, S(20), S(66), "COE380 \xC2\xB7 ALU Capabilities", FONT_SMALL, t->text_dim);

    for (int i = 0; i < PAGE_COUNT; i++) {
        RECT r = nav_item_rect(i);
        int sel = (i == (int)g_app.page);
        if (sel || i == g_app.hover_nav)
            draw_round(dc, &r, sel ? t->sidebar_sel : gui_blend(t->sidebar, t->sidebar_sel, 120),
                       sel ? t->sidebar_sel : t->sidebar, S(10));
        if (sel) {
            RECT bar = { r.left, r.top + S(8), r.left + S(4), r.bottom - S(8) };
            draw_round(dc, &bar, t->accent, t->accent, S(4));
        }
        char num[8];
        snprintf(num, sizeof num, "%d", i + 1);
        RECT nr = { r.left + S(14), r.top, r.left + S(34), r.bottom };
        draw_text(dc, num, &nr, DT_LEFT | DT_VCENTER | DT_SINGLELINE, FONT_SMALL_BOLD, sel ? t->accent : t->text_dim);
        RECT tr = { r.left + S(36), r.top, r.right - S(8), r.bottom };
        draw_text(dc, k_page_titles[i], &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE,
                  sel ? FONT_BODY_BOLD : FONT_BODY, sel ? t->text : t->text_dim);
    }

    /* sidebar footer: benchmark status */
    int fy = rc->bottom - S(92);
    draw_line(dc, S(16), fy, S(SIDEBAR_W) - S(16), fy, t->border, 1);
    draw_text_at(dc, S(20), fy + S(12), "BENCHMARK", FONT_SMALL_BOLD, t->text_dim);
    RECT dot = { S(20), fy + S(38), S(30), fy + S(48) };
    draw_round(dc, &dot, gui_status_color(g_app.status), gui_status_color(g_app.status), S(10));
    if (gui_is_running() && g_app.progress.reps_total > 0)
        snprintf(buf, sizeof buf, "%s  %.0f%%", gui_status_text(g_app.status),
                 100.0 * (double)g_app.progress.reps_done / (double)g_app.progress.reps_total);
    else
        snprintf(buf, sizeof buf, "%s", gui_status_text(g_app.status));
    draw_text_at(dc, S(38), fy + S(33), buf, FONT_BODY_BOLD, t->text);
    draw_text_at(dc, S(20), fy + S(58), g_app.active_cfg.mode == MODE_LIVE_DEMO && gui_is_running()
                 ? "Live Demonstration Mode" : "Accurate Benchmark Mode", FONT_SMALL, t->text_dim);

    /* header */
    RECT hd = { S(SIDEBAR_W), 0, rc->right, S(HEADER_H) };
    draw_fill(dc, &hd, t->bg);
    draw_line(dc, hd.left, hd.bottom - 1, hd.right, hd.bottom - 1, t->border, 1);
    snprintf(buf, sizeof buf, "%s", k_page_titles[g_app.page]);
    draw_text_at(dc, hd.left + S(PAD) + S(4), S(10), buf, FONT_HEADING, t->text);
    snprintf(buf, sizeof buf, "%s  \xC2\xB7  %s", APP_SUBTITLE, k_page_hints[g_app.page]);
    RECT st = { hd.left + S(PAD) + S(4), S(36), hd.right - S(330), S(58) };
    draw_text(dc, buf, &st, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_SMALL, t->text_dim);

    /* status badge left of the theme button */
    const char *s = gui_status_text(g_app.status);
    int bw = text_width(dc, s, FONT_SMALL_BOLD) + S(16);
    int bx = hd.right - S(PAD) - S(132) - S(12) - bw;
    draw_badge(dc, bx, S(22), s, gui_blend(t->bg, gui_status_color(g_app.status), 70), gui_status_color(g_app.status));
}

static void layout_main(void)
{
    RECT rc;
    GetClientRect(g_app.main, &rc);
    RECT pr = { S(SIDEBAR_W), S(HEADER_H), rc.right, rc.bottom };
    for (int i = 0; i < PAGE_COUNT; i++)
        if (g_app.pages[i]) gui_move(g_app.pages[i], &pr);
    RECT tb = { rc.right - S(PAD) - S(132), S(16), rc.right - S(PAD), S(16) + S(34) };
    gui_move(g_app.theme_btn, &tb);
}

void gui_navigate(PageId page)
{
    if (page < 0 || page >= PAGE_COUNT) return;
    g_app.page = page;
    for (int i = 0; i < PAGE_COUNT; i++)
        ShowWindow(g_app.pages[i], i == (int)page ? SW_SHOW : SW_HIDE);
    InvalidateRect(g_app.pages[page], NULL, FALSE);
    InvalidateRect(g_app.main, NULL, FALSE);
}

void gui_refresh_all(void)
{
    dashboard_refresh();
    benchmark_page_refresh();
    monitor_refresh();
    results_page_refresh();
    cpu_page_refresh();
    RedrawWindow(g_app.main, NULL, NULL, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

static void toggle_theme(void)
{
    theme_set(theme_kind() == THEME_DARK ? THEME_LIGHT : THEME_DARK);
    gui_button_set_text(g_app.theme_btn, theme_kind() == THEME_DARK ? "Light theme" : "Dark theme");
    RedrawWindow(g_app.main, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

void gui_reload_assembly(const char *path_utf8)
{
    if (path_utf8 && path_utf8 != g_app.asm_path)
        snprintf(g_app.asm_path, sizeof g_app.asm_path, "%s", path_utf8);
    asm_analyze_file(g_app.asm_path, &g_app.asmrep);
    cpu_page_refresh();
}

static LRESULT CALLBACK main_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        g_app.main = h;
        g_app.theme_btn = gui_button(h, ID_THEME_BTN, "Light theme", BTN_NORMAL);
        g_app.pages[PAGE_DASHBOARD] = dashboard_create(h);
        g_app.pages[PAGE_BENCHMARK] = benchmark_page_create(h);
        g_app.pages[PAGE_MONITOR]   = monitor_create(h);
        g_app.pages[PAGE_RESULTS]   = results_page_create(h);
        g_app.pages[PAGE_CPU]       = cpu_page_create(h);
        for (int i = 0; i < PAGE_COUNT; i++)
            if (!g_app.pages[i]) return -1;
        layout_main();
        gui_navigate(PAGE_DASHBOARD);
        return 0;

    case WM_SIZE:
        layout_main();
        InvalidateRect(h, NULL, FALSE);
        return 0;

    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = S(1180);
        mm->ptMinTrackSize.y = S(780);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT:
        gui_paint_buffered(h, paint_main);
        return 0;

    case WM_DRAWITEM: {
        /* theme button sits on the header background */
        const DRAWITEMSTRUCT *di = (const DRAWITEMSTRUCT *)lp;
        gui_draw_button(di);
        return TRUE;
    }

    case WM_MOUSEMOVE: {
        int x = (short)LOWORD(lp), y = (short)HIWORD(lp), hv = -1;
        for (int i = 0; i < PAGE_COUNT; i++) {
            RECT r = nav_item_rect(i);
            POINT pt = { x, y };
            if (PtInRect(&r, pt)) hv = i;
        }
        if (hv != g_app.hover_nav) {
            TRACKMOUSEEVENT tme = { sizeof tme, TME_LEAVE, h, 0 };
            TrackMouseEvent(&tme);
            g_app.hover_nav = hv;
            RECT sb = { 0, 0, S(SIDEBAR_W), S(110) + PAGE_COUNT * S(46) };
            InvalidateRect(h, &sb, FALSE);
        }
        return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == h && g_app.hover_nav >= 0) {
            SetCursor(LoadCursor(NULL, IDC_HAND));
            return TRUE;
        }
        break;
    case WM_MOUSELEAVE:
        g_app.hover_nav = -1;
        InvalidateRect(h, NULL, FALSE);
        return 0;

    case WM_LBUTTONDOWN: {
        POINT pt = { (short)LOWORD(lp), (short)HIWORD(lp) };
        for (int i = 0; i < PAGE_COUNT; i++) {
            RECT r = nav_item_rect(i);
            if (PtInRect(&r, pt)) { gui_navigate((PageId)i); break; }
        }
        return 0;
    }

    case WM_COMMAND:
        if (LOWORD(wp) == ID_THEME_BTN) toggle_theme();
        return 0;

    case WM_TIMER:
        if (wp == TIMER_SESSION && gui_is_running()) {
            g_app.session_elapsed = timer_elapsed_seconds(g_app.session_start, timer_now());
            monitor_refresh_status();
        }
        return 0;

    case WM_APP_PROGRESS:
        on_progress_message();
        return 0;

    case WM_APP_DONE:
        on_worker_done();
        return 0;

    case WM_CLOSE:
        if (gui_is_running()) {
            /* Ask the worker to stop and wait for it; it never blocks on
             * the GUI thread (it only uses PostMessage), so this is safe. */
            InterlockedExchange(&g_app.cancel_flag, 1);
            g_app.status = STATUS_CANCELLING;
            on_worker_done();
        }
        DestroyWindow(h);
        return 0;

    case WM_DESTROY:
        KillTimer(h, TIMER_SESSION);
        free(g_app.run);
        g_app.run = NULL;
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

HWND gui_create_main(HINSTANCE hinst, int show)
{
    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = main_proc;
    wc.hInstance = hinst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.lpszClassName = L"CPA_MainWindow";
    if (!RegisterClassExW(&wc)) return NULL;

    g_app.hinst = hinst;
    g_app.hover_nav = -1;
    wchar_t title[128];
    u8_to_w(APP_TITLE " \xE2\x80\x93 COE380", title, 128);
    HWND h = CreateWindowExW(0, L"CPA_MainWindow", title,
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT, S(1320), S(860),
                             NULL, NULL, hinst, NULL);
    if (!h) return NULL;
    ShowWindow(h, show);
    UpdateWindow(h);
    return h;
}
