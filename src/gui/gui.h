/*
 * gui.h - Shared GUI state, control identifiers and helpers.
 *
 * Threading model:
 *   - The main (GUI) thread owns every window and all of AppState except the
 *     fields marked [shared], which are protected by 'lock' or Interlocked*.
 *   - The benchmark runs on a worker thread created with _beginthreadex.
 *     The worker never touches a window: it stores progress in
 *     'shared_progress' and notifies the GUI with PostMessage.
 */
#ifndef GUI_H
#define GUI_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdint.h>

#include "../benchmark/benchmark.h"
#include "../system/cpu_info.h"
#include "../system/assembly_info.h"
#include "../graphics/theme.h"

#define APP_TITLE     "CPU PERFORMANCE ANALYZER"
#define APP_SUBTITLE  "ALU Capabilities \xE2\x80\x93 Floating-Point Performance Benchmark"

/* Custom messages (worker -> GUI) */
#define WM_APP_PROGRESS (WM_APP + 1)
#define WM_APP_DONE     (WM_APP + 2)

/* Timers */
#define TIMER_SESSION   1     /* main window: session clock, 100 ms */
#define TIMER_SIM       2     /* monitor page: register animation    */

/* Layout constants (logical pixels, scaled with S()) */
#define SIDEBAR_W       216
#define HEADER_H        66
#define PAD             16

typedef enum {
    PAGE_DASHBOARD = 0,
    PAGE_BENCHMARK,
    PAGE_MONITOR,
    PAGE_RESULTS,
    PAGE_CPU,
    PAGE_COUNT
} PageId;

typedef enum {
    STATUS_IDLE = 0,
    STATUS_PREPARING,
    STATUS_RUNNING,
    STATUS_CANCELLING,
    STATUS_COMPLETED,
    STATUS_CANCELLED,
    STATUS_FAILED
} BenchStatus;

/* ---- Control IDs ---- */
enum {
    ID_THEME_BTN = 100,

    ID_DASH_RUN_REQ = 200, ID_DASH_RUN_ALL,

    ID_BM_OP_BASE = 300,                                   /* 300..306 */
    ID_BM_REPS = 310, ID_BM_TRIALS, ID_BM_EXP, ID_BM_WARMUP,
    ID_BM_MODE_ACC, ID_BM_MODE_LIVE,
    ID_BM_RUN_REQ = 320, ID_BM_RUN_SEL, ID_BM_RUN_ALL, ID_BM_CANCEL,
    ID_BM_SEL_ALL, ID_BM_SEL_NONE,

    ID_MON_OP_BASE = 400,                                  /* 400..406 */
    ID_MON_INDEX = 410, ID_MON_START, ID_MON_PAUSE, ID_MON_RESUME,
    ID_MON_STEP, ID_MON_RESET, ID_MON_REPLAY, ID_MON_SPEED_DOWN,
    ID_MON_SPEED_UP, ID_MON_CANCEL,

    ID_RES_EXPORT = 500, ID_RES_LOG,
    ID_RES_CHART_BASE = 510,                               /* 510..514 */
    ID_RES_OP_BASE = 520,                                  /* 520..526 */
    ID_RES_VIEW_TRIALS = 530, ID_RES_VIEW_SAMPLES,

    ID_CPU_RELOAD = 600, ID_CPU_OPEN, ID_CPU_BROWSE,
    ID_CPU_OP_BASE = 610,                                  /* 610..616 */
    ID_CPU_ASMTEXT = 620
};

/* Owner-drawn button kinds */
enum { BTN_NORMAL = 0, BTN_PRIMARY, BTN_DANGER, BTN_TOGGLE, BTN_SEGMENT };

typedef struct WorkerJob WorkerJob;

typedef struct {
    HINSTANCE   hinst;
    HWND        main;
    HWND        pages[PAGE_COUNT];
    HWND        theme_btn;
    PageId      page;
    int         hover_nav;          /* -1 = none                         */

    SystemInfo  sys;
    AsmReport   asmrep;
    char        asm_path[520];      /* UTF-8                             */

    BenchRun   *run;                /* last results (owned), may be NULL */
    BenchStatus status;
    BenchConfig active_cfg;         /* config of current / last run      */
    BenchProgress progress;         /* GUI copy of latest progress       */
    uint64_t    session_start;      /* timer ticks                       */
    double      session_elapsed;    /* seconds                           */

    HANDLE      worker;
    WorkerJob  *job;
    volatile LONG cancel_flag;      /* [shared]                          */
    volatile LONG progress_pending; /* [shared] 1 = message in queue     */
    CRITICAL_SECTION lock;          /* protects shared_progress          */
    BenchProgress shared_progress;  /* [shared]                          */

    float       default_inputs[BENCH_ARRAY_SIZE]; /* same values as the benchmark uses */
} AppState;

extern AppState g_app;

/* ---- main window / application ---- */
HWND        gui_create_main(HINSTANCE hinst, int show);
void        gui_navigate(PageId page);
int         gui_start_benchmark(unsigned op_mask_override); /* 0 = use selection */
void        gui_cancel_benchmark(void);
int         gui_is_running(void);
void        gui_refresh_all(void);
const char *gui_status_text(BenchStatus s);
COLORREF    gui_status_color(BenchStatus s);
void        gui_message(const char *title, const char *text, UINT icon);
void        gui_reload_assembly(const char *path_utf8);

/* ---- controls ---- */
HWND gui_button(HWND parent, int id, const char *text_u8, int kind);
void gui_button_set_checked(HWND b, int checked);
int  gui_button_checked(HWND b);
void gui_button_set_text(HWND b, const char *text_u8);
HWND gui_edit(HWND parent, int id, const char *text_u8, DWORD extra_style);
void gui_get_text(HWND h, char *buf, int n);
void gui_set_text(HWND h, const char *text_u8);
void gui_move(HWND h, const RECT *r);
void gui_place_edit(HWND edit, const RECT *box);
void gui_draw_button(const DRAWITEMSTRUCT *di);
void gui_draw_input_box(HDC dc, const RECT *box);
COLORREF gui_blend(COLORREF a, COLORREF b, int alpha_0_255);

/* ---- page plumbing ---- */
ATOM    gui_register_page(HINSTANCE hinst, const wchar_t *cls, WNDPROC proc);
HWND    gui_create_page(HWND parent, const wchar_t *cls);
LRESULT gui_page_common(HWND h, UINT msg, WPARAM wp, LPARAM lp, int *handled);
void    gui_paint_buffered(HWND h, void (*paint)(HDC dc, const RECT *client));

/* ---- pages ---- */
HWND dashboard_create(HWND parent);
void dashboard_refresh(void);

HWND benchmark_page_create(HWND parent);
void benchmark_page_refresh(void);
int  benchmark_page_read_config(BenchConfig *cfg, char *err, int errn);

HWND monitor_create(HWND parent);
void monitor_refresh(void);
void monitor_refresh_status(void);
void monitor_on_run_started(void);
void monitor_on_progress(void);
void monitor_on_run_finished(void);

HWND results_page_create(HWND parent);
void results_page_refresh(void);

HWND cpu_page_create(HWND parent);
void cpu_page_refresh(void);

#endif /* GUI_H */
