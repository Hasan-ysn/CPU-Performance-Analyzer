/*
 * benchmark_page.c - Benchmark configuration: operation selection,
 *                    repetitions / trials / exponent, execution mode and
 *                    run / cancel buttons.
 */
#include "gui.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HWND g_page;
static HWND g_op[OP_COUNT];
static HWND g_reps, g_trials, g_exp, g_warmup, g_mode_acc, g_mode_live;
static HWND g_run_req, g_run_sel, g_run_all, g_cancel, g_sel_all, g_sel_none;
static char g_msg[256];
static int  g_msg_error;

typedef struct {
    RECT ops, mode, cfg, run;
    RECT op_rows[OP_COUNT];
    int  req_label_y, add_label_y;
    RECT box_reps, box_trials, box_exp, warm;
    int  cfg_label_x;
    int  info_y;
    RECT seg_acc, seg_live, mode_text;
    RECT b_req, b_sel, b_all, b_cancel, msg;
    RECT sel_all, sel_none;
} BmLayout;

static BmLayout layout(const RECT *rc)
{
    BmLayout L;
    int p = S(PAD), w = rc->right, h = rc->bottom;
    int colw = (w - 3 * p) / 2;
    int lx = p, rx = 2 * p + colw;

    /* operations panel */
    int row_h = S(42), gap = S(6);
    int ops_h = S(28) + S(12) + S(24) + 4 * (row_h + gap) + S(26) + 3 * (row_h + gap) + S(10);
    SetRect(&L.ops, lx, p, lx + colw, p + ops_h);
    RECT c = panel_content_rect(&L.ops, 1);
    int y = c.top;
    L.req_label_y = y;
    y += S(24);
    for (int i = 0; i < 4; i++) { SetRect(&L.op_rows[i], c.left, y, c.right, y + row_h); y += row_h + gap; }
    L.add_label_y = y + S(2);
    y += S(26);
    for (int i = 4; i < OP_COUNT; i++) { SetRect(&L.op_rows[i], c.left, y, c.right, y + row_h); y += row_h + gap; }
    SetRect(&L.sel_none, L.ops.right - S(14) - S(70), L.ops.top + S(9), L.ops.right - S(14), L.ops.top + S(9) + S(26));
    SetRect(&L.sel_all, L.sel_none.left - S(8) - S(84), L.sel_none.top, L.sel_none.left - S(8), L.sel_none.bottom);

    /* mode panel */
    SetRect(&L.mode, lx, L.ops.bottom + p, lx + colw, h - p);
    c = panel_content_rect(&L.mode, 1);
    int sw = (c.right - c.left - S(8)) / 2;
    SetRect(&L.seg_acc, c.left, c.top, c.left + sw, c.top + S(36));
    SetRect(&L.seg_live, c.left + sw + S(8), c.top, c.right, c.top + S(36));
    SetRect(&L.mode_text, c.left, c.top + S(46), c.right, c.bottom);

    /* configuration panel */
    int cfg_h = S(28) + S(24) + 3 * S(46) + S(50) + 4 * S(24) + S(8);
    SetRect(&L.cfg, rx, p, rx + colw, p + cfg_h);
    c = panel_content_rect(&L.cfg, 1);
    L.cfg_label_x = c.left;
    int bx = c.left + S(190);
    SetRect(&L.box_reps,   bx, c.top,             c.right, c.top + S(36));
    SetRect(&L.box_trials, bx, c.top + S(46),     c.right, c.top + S(46) + S(36));
    SetRect(&L.box_exp,    bx, c.top + 2 * S(46), c.right, c.top + 2 * S(46) + S(36));
    SetRect(&L.warm, c.left, c.top + 3 * S(46), c.right, c.top + 3 * S(46) + S(40));
    L.info_y = L.warm.bottom + S(10);

    /* run panel */
    SetRect(&L.run, rx, L.cfg.bottom + p, rx + colw, h - p);
    c = panel_content_rect(&L.run, 1);
    int bw = (c.right - c.left - S(10)) / 2, bh = S(40);
    SetRect(&L.b_req, c.left, c.top, c.left + bw, c.top + bh);
    SetRect(&L.b_sel, c.left + bw + S(10), c.top, c.right, c.top + bh);
    SetRect(&L.b_all, c.left, c.top + bh + S(10), c.left + bw, c.top + 2 * bh + S(10));
    SetRect(&L.b_cancel, c.left + bw + S(10), c.top + bh + S(10), c.right, c.top + 2 * bh + S(10));
    SetRect(&L.msg, c.left, L.b_all.bottom + S(14), c.right, c.bottom);
    return L;
}

/* ---- configuration parsing ---- */
static int parse_int(HWND e, int lo, int hi, int *out)
{
    char buf[64], *end;
    gui_get_text(e, buf, sizeof buf);
    errno = 0;
    long v = strtol(buf, &end, 10);
    while (*end == ' ') end++;
    if (end == buf || *end != '\0' || errno || v < lo || v > hi) return 0;
    *out = (int)v;
    return 1;
}

static int parse_float(HWND e, double lo, double hi, float *out)
{
    char buf[64], *end;
    gui_get_text(e, buf, sizeof buf);
    for (char *q = buf; *q; q++) if (*q == ',') *q = '.';   /* accept 2,5 */
    errno = 0;
    double v = strtod(buf, &end);
    while (*end == ' ') end++;
    if (end == buf || *end != '\0' || errno || !(v >= lo && v <= hi)) return 0;
    *out = (float)v;
    return 1;
}

int benchmark_page_read_config(BenchConfig *cfg, char *err, int errn)
{
    bench_default_config(cfg);
    if (!parse_int(g_reps, BENCH_MIN_REPETITIONS, BENCH_MAX_REPETITIONS, &cfg->repetitions)) {
        snprintf(err, (size_t)errn, "Repetitions per trial must be a whole number between %d and %d.",
                 BENCH_MIN_REPETITIONS, BENCH_MAX_REPETITIONS);
        return 0;
    }
    if (!parse_int(g_trials, BENCH_MIN_TRIALS, BENCH_MAX_TRIALS, &cfg->trials)) {
        snprintf(err, (size_t)errn, "Number of trials must be a whole number between %d and %d.",
                 BENCH_MIN_TRIALS, BENCH_MAX_TRIALS);
        return 0;
    }
    if (!parse_float(g_exp, BENCH_MIN_EXPONENT, BENCH_MAX_EXPONENT, &cfg->pow_exponent)) {
        snprintf(err, (size_t)errn, "Power exponent must be a number between %.1f and %.1f.",
                 BENCH_MIN_EXPONENT, BENCH_MAX_EXPONENT);
        return 0;
    }
    cfg->warmup = gui_button_checked(g_warmup);
    cfg->mode = gui_button_checked(g_mode_live) ? MODE_LIVE_DEMO : MODE_ACCURATE;
    cfg->op_mask = 0;
    for (int i = 0; i < OP_COUNT; i++)
        if (gui_button_checked(g_op[i])) cfg->op_mask |= OP_MASK(i);
    /* an empty selection is reported by the caller ("Run Selected") */
    return 1;
}

static void validate_live(void)
{
    BenchConfig cfg;
    char err[200];
    if (gui_is_running()) return;
    if (!benchmark_page_read_config(&cfg, err, sizeof err)) {
        snprintf(g_msg, sizeof g_msg, "%s", err);
        g_msg_error = 1;
    } else {
        g_msg[0] = '\0';
        g_msg_error = 0;
    }
    InvalidateRect(g_page, NULL, FALSE);
}

static void paint(HDC dc, const RECT *rc)
{
    const Theme *t = theme();
    BmLayout L = layout(rc);
    char buf[256];

    /* operations */
    RECT c = draw_panel(dc, &L.ops, "Operations");
    draw_text_at(dc, c.left, L.req_label_y, "REQUIRED \xE2\x80\x93 ORIGINAL ASSIGNMENT", FONT_SMALL_BOLD, t->accent);
    draw_text_at(dc, c.left, L.add_label_y, "ADDITIONAL \xE2\x80\x93 SUPPLEMENTARY EXPERIMENTS", FONT_SMALL_BOLD, t->accent2);

    /* inputs */
    c = draw_panel(dc, &L.cfg, "Configuration");
    int lh = font_height(dc, FONT_BODY);
    struct { RECT *box; const char *label; const char *hint; } rows[3] = {
        { &L.box_reps,   "Repetitions per trial", "passes of 1000 elements" },
        { &L.box_trials, "Number of trials",      "1 \xE2\x80\x93 100" },
        { &L.box_exp,    "Power exponent",        "\xE2\x88\x92" "4.0 \xE2\x80\x93 4.0" },
    };
    for (int i = 0; i < 3; i++) {
        int cy = (rows[i].box->top + rows[i].box->bottom) / 2;
        draw_text_at(dc, L.cfg_label_x, cy - lh + S(2), rows[i].label, FONT_BODY_BOLD, t->text);
        draw_text_at(dc, L.cfg_label_x, cy + S(1), rows[i].hint, FONT_SMALL, t->text_dim);
        gui_draw_input_box(dc, rows[i].box);
    }
    int y = L.info_y, kw = S(190), tw = c.right - c.left;
    y = draw_kv(dc, c.left, y, kw, tw, "Array size", "1000 floats (fixed by the assignment)", t->text);
    snprintf(buf, sizeof buf, "%d passes per timed batch", BENCH_DEFAULT_BATCH);
    y = draw_kv(dc, c.left, y, kw, tw, "Batching", buf, t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Data type", "float (32-bit IEEE-754)", t->text);
    draw_kv(dc, c.left, y, kw, tw, "Timer", "QueryPerformanceCounter", t->text);

    /* mode */
    draw_panel(dc, &L.mode, "Execution mode");
    RECT mt = L.mode_text;
    if (gui_button_checked(g_mode_live)) {
        draw_text(dc, "Live Demonstration Mode runs additional visualization and simulation activity, which may "
                      "introduce system-load interference into benchmark measurements. Use Accurate Benchmark "
                      "Mode for official performance results.",
                  &mt, DT_LEFT | DT_WORDBREAK, FONT_BODY, t->warning);
    } else {
        draw_text(dc, "Accurate Benchmark Mode (default): the benchmark runs undisturbed on a worker thread. "
                      "The register simulator is not animated during measurement; its trace is prepared "
                      "automatically when the run finishes. Use this mode for the official report.",
                  &mt, DT_LEFT | DT_WORDBREAK, FONT_BODY, t->text_dim);
    }

    /* run */
    draw_panel(dc, &L.run, "Run");
    RECT mr = L.msg;
    if (g_msg[0]) {
        draw_text(dc, g_msg, &mr, DT_LEFT | DT_WORDBREAK, FONT_BODY_BOLD, g_msg_error ? t->danger : t->text);
        mr.top += S(46);
    }
    if (gui_is_running()) {
        snprintf(buf, sizeof buf, "Status: %s. Progress is shown on the Live Monitor page.", gui_status_text(g_app.status));
        draw_text(dc, buf, &mr, DT_LEFT | DT_WORDBREAK, FONT_BODY, gui_status_color(g_app.status));
    } else {
        BenchConfig cfg;
        char err[200];
        if (benchmark_page_read_config(&cfg, err, sizeof err)) {
            int nsel = 0;
            for (int i = 0; i < OP_COUNT; i++) if (cfg.op_mask & OP_MASK(i)) nsel++;
            snprintf(buf, sizeof buf,
                     "Selected workload: %d operation(s) \xC3\x97 %d trials \xC3\x97 %d passes \xC3\x97 1000 elements "
                     "= %.3g element operations (excluding warm-up).",
                     nsel, cfg.trials, cfg.repetitions, (double)nsel * cfg.trials * cfg.repetitions * 1000.0);
            draw_text(dc, buf, &mr, DT_LEFT | DT_WORDBREAK, FONT_SMALL, t->text_dim);
        }
    }
}

static void update_enabled(void)
{
    int run = gui_is_running();
    EnableWindow(g_run_req, !run);
    EnableWindow(g_run_sel, !run);
    EnableWindow(g_run_all, !run);
    EnableWindow(g_cancel, run && g_app.status != STATUS_CANCELLING);
    EnableWindow(g_reps, !run);
    EnableWindow(g_trials, !run);
    EnableWindow(g_exp, !run);
    EnableWindow(g_warmup, !run);
    EnableWindow(g_mode_acc, !run);
    EnableWindow(g_mode_live, !run);
    EnableWindow(g_sel_all, !run);
    EnableWindow(g_sel_none, !run);
    for (int i = 0; i < OP_COUNT; i++) EnableWindow(g_op[i], !run);
}

static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    int handled;
    LRESULT r = gui_page_common(h, msg, wp, lp, &handled);
    if (handled) return r;
    switch (msg) {
    case WM_SIZE: {
        RECT rc;
        GetClientRect(h, &rc);
        BmLayout L = layout(&rc);
        for (int i = 0; i < OP_COUNT; i++) gui_move(g_op[i], &L.op_rows[i]);
        gui_place_edit(g_reps, &L.box_reps);
        gui_place_edit(g_trials, &L.box_trials);
        gui_place_edit(g_exp, &L.box_exp);
        gui_move(g_warmup, &L.warm);
        gui_move(g_mode_acc, &L.seg_acc);
        gui_move(g_mode_live, &L.seg_live);
        gui_move(g_run_req, &L.b_req);
        gui_move(g_run_sel, &L.b_sel);
        gui_move(g_run_all, &L.b_all);
        gui_move(g_cancel, &L.b_cancel);
        gui_move(g_sel_all, &L.sel_all);
        gui_move(g_sel_none, &L.sel_none);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_PAINT:
        gui_paint_buffered(h, paint);
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp), code = HIWORD(wp);
        if (id >= ID_BM_OP_BASE && id < ID_BM_OP_BASE + OP_COUNT) {
            HWND b = g_op[id - ID_BM_OP_BASE];
            gui_button_set_checked(b, !gui_button_checked(b));
            validate_live();
        } else if (id == ID_BM_REPS || id == ID_BM_TRIALS || id == ID_BM_EXP) {
            if (code == EN_CHANGE) validate_live();
        } else if (id == ID_BM_WARMUP) {
            gui_button_set_checked(g_warmup, !gui_button_checked(g_warmup));
        } else if (id == ID_BM_MODE_ACC || id == ID_BM_MODE_LIVE) {
            gui_button_set_checked(g_mode_acc, id == ID_BM_MODE_ACC);
            gui_button_set_checked(g_mode_live, id == ID_BM_MODE_LIVE);
            InvalidateRect(h, NULL, FALSE);
        } else if (id == ID_BM_SEL_ALL || id == ID_BM_SEL_NONE) {
            for (int i = 0; i < OP_COUNT; i++) gui_button_set_checked(g_op[i], id == ID_BM_SEL_ALL);
            validate_live();
        } else if (id == ID_BM_RUN_REQ) {
            gui_start_benchmark(OP_MASK_REQUIRED);
        } else if (id == ID_BM_RUN_ALL) {
            gui_start_benchmark(OP_MASK_ALL);
        } else if (id == ID_BM_RUN_SEL) {
            unsigned mask = 0;
            for (int i = 0; i < OP_COUNT; i++) if (gui_button_checked(g_op[i])) mask |= OP_MASK(i);
            if (!mask) {
                snprintf(g_msg, sizeof g_msg, "Select at least one operation for Run Selected.");
                g_msg_error = 1;
                InvalidateRect(h, NULL, FALSE);
            } else {
                gui_start_benchmark(mask);
            }
        } else if (id == ID_BM_CANCEL) {
            gui_cancel_benchmark();
        }
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

HWND benchmark_page_create(HWND parent)
{
    char label[160];
    gui_register_page(g_app.hinst, L"CPA_Benchmark", proc);
    g_page = gui_create_page(parent, L"CPA_Benchmark");
    if (!g_page) return NULL;
    for (int i = 0; i < OP_COUNT; i++) {
        snprintf(label, sizeof label, "%s\n%s", op_name((OperationId)i), op_expression((OperationId)i));
        g_op[i] = gui_button(g_page, ID_BM_OP_BASE + i, label, BTN_TOGGLE);
        gui_button_set_checked(g_op[i], 1);          /* all seven selected by default */
    }
    g_sel_all = gui_button(g_page, ID_BM_SEL_ALL, "Select all", BTN_NORMAL);
    g_sel_none = gui_button(g_page, ID_BM_SEL_NONE, "None", BTN_NORMAL);

    snprintf(label, sizeof label, "%d", BENCH_DEFAULT_REPETITIONS);
    g_reps = gui_edit(g_page, ID_BM_REPS, label, ES_NUMBER);
    snprintf(label, sizeof label, "%d", BENCH_DEFAULT_TRIALS);
    g_trials = gui_edit(g_page, ID_BM_TRIALS, label, ES_NUMBER);
    g_exp = gui_edit(g_page, ID_BM_EXP, "2.0", 0);
    g_warmup = gui_button(g_page, ID_BM_WARMUP, "Warm-up pass before measuring\nuntimed; not included in results", BTN_TOGGLE);
    gui_button_set_checked(g_warmup, 1);

    g_mode_acc = gui_button(g_page, ID_BM_MODE_ACC, "Accurate Benchmark Mode", BTN_SEGMENT);
    g_mode_live = gui_button(g_page, ID_BM_MODE_LIVE, "Live Demonstration Mode", BTN_SEGMENT);
    gui_button_set_checked(g_mode_acc, 1);

    g_run_req = gui_button(g_page, ID_BM_RUN_REQ, "Run Required Tests", BTN_PRIMARY);
    g_run_sel = gui_button(g_page, ID_BM_RUN_SEL, "Run Selected", BTN_NORMAL);
    g_run_all = gui_button(g_page, ID_BM_RUN_ALL, "Run All", BTN_NORMAL);
    g_cancel = gui_button(g_page, ID_BM_CANCEL, "Cancel", BTN_DANGER);
    update_enabled();
    return g_page;
}

void benchmark_page_refresh(void)
{
    if (!g_page) return;
    update_enabled();
    InvalidateRect(g_page, NULL, FALSE);
}
