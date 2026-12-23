/*
 * results_page.c - Results table, performance charts, individual trial
 *                  measurements, sample data viewer and CSV export.
 */
#include "gui.h"
#include "../graphics/chart.h"
#include "../results/results.h"

#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifndef CPA_RESULTS_DIR
#define CPA_RESULTS_DIR ""
#endif

enum { CH_TIME_PER_ELEMENT = 0, CH_THROUGHPUT, CH_REQUIRED, CH_ALL, CH_FAST_SLOW, CH_COUNT };
static const char *const k_chart_names[CH_COUNT] = {
    "Execution time", "Throughput", "Required ops", "All seven", "Fastest vs slowest"
};

static HWND g_page, g_export, g_log, g_chart_btn[CH_COUNT], g_op_btn[OP_COUNT], g_view_trials, g_view_samples;
static int  g_chart = CH_REQUIRED;
static int  g_detail_op = OP_ADD;

typedef struct {
    RECT toolbar, table, chart, detail;
    RECT export_btn, log_btn, chart_btns[CH_COUNT];
    RECT op_btns[OP_COUNT], view_trials, view_samples, detail_body;
} ResLayout;

static ResLayout layout(const RECT *rc)
{
    ResLayout L;
    int p = S(PAD), w = rc->right, h = rc->bottom;
    SetRect(&L.toolbar, p, p, w - p, p + S(54));
    int x = L.toolbar.left + S(12), y = L.toolbar.top + S(11), bh = S(32);
    SetRect(&L.export_btn, x, y, x + S(110), y + bh); x += S(110) + S(8);
    SetRect(&L.log_btn, x, y, x + S(150), y + bh);    x += S(150) + S(12);
    for (int i = 0; i < CH_COUNT; i++) { SetRect(&L.chart_btns[i], x, y, x + S(116), y + bh); x += S(116) + S(6); }

    int rows = 10;   /* header + 2 group rows + 7 ops */
    SetRect(&L.table, p, L.toolbar.bottom + p, w - p, L.toolbar.bottom + p + S(28) + S(24) + rows * S(22));
    int split = p + (w - 2 * p) * 58 / 100;
    SetRect(&L.chart, p, L.table.bottom + p, split - p / 2, h - p);
    SetRect(&L.detail, split + p / 2, L.table.bottom + p, w - p, h - p);
    RECT c = panel_content_rect(&L.detail, 1);
    int sw = (c.right - c.left - 6 * S(4)) / OP_COUNT;
    for (int i = 0; i < OP_COUNT; i++)
        SetRect(&L.op_btns[i], c.left + i * (sw + S(4)), c.top, c.left + i * (sw + S(4)) + sw, c.top + S(28));
    int vw = (c.right - c.left - S(6)) / 2;
    SetRect(&L.view_trials, c.left, c.top + S(34), c.left + vw, c.top + S(34) + S(28));
    SetRect(&L.view_samples, c.left + vw + S(6), c.top + S(34), c.right, c.top + S(34) + S(28));
    SetRect(&L.detail_body, c.left, c.top + S(70), c.right, c.bottom);
    return L;
}

/* ------------------------------------------------------------------ */
static void paint_table(HDC dc, const RECT *area)
{
    const Theme *t = theme();
    const BenchRun *run = g_app.run;
    char buf[96];
    RECT c = draw_panel(dc, area, "Benchmark results (per complete 1000-element pass)");

    if (run) {
        int bx = area->right - S(14);
        if (run->cancelled) {
            const char *s = "PARTIAL \xE2\x80\x93 run was cancelled";
            bx -= text_width(dc, s, FONT_SMALL_BOLD) + S(16);
            draw_badge(dc, bx, area->top + S(12), s, gui_blend(t->panel, t->warning, 60), t->warning);
            bx -= S(8);
        }
        if (run->config.mode == MODE_LIVE_DEMO) {
            const char *s = "LIVE DEMONSTRATION MODE \xE2\x80\x93 not official measurements";
            bx -= text_width(dc, s, FONT_SMALL_BOLD) + S(16);
            draw_badge(dc, bx, area->top + S(12), s, gui_blend(t->panel, t->warning, 60), t->warning);
        } else {
            snprintf(buf, sizeof buf, "%s  \xC2\xB7  %d passes \xC3\x97 %d trials", run->timestamp,
                     run->config.repetitions, run->config.trials);
            bx -= text_width(dc, buf, FONT_SMALL) ;
            draw_text_at(dc, bx, area->top + S(14), buf, FONT_SMALL, t->text_dim);
        }
    }
    if (!run) {
        draw_text(dc, "No results yet. Run a benchmark from the Dashboard or the Benchmark page \xE2\x80\x94 "
                      "this table only ever shows real measurements.",
                  &c, DT_LEFT | DT_WORDBREAK, FONT_BODY, t->text_dim);
        return;
    }

    static const char *const heads[9] = { "Operation", "Type", "Mean", "Median", "Min trial", "Max trial",
                                          "ns / element", "Throughput", "Valid" };
    static const int pct[9] = { 17, 10, 11, 11, 11, 11, 10, 12, 7 };
    int colx[10];
    int tw = c.right - c.left;
    colx[0] = c.left;
    for (int i = 0; i < 9; i++) colx[i + 1] = colx[i] + tw * pct[i] / 100;

    int rh = S(22), y = c.top;
    RECT hr = { c.left - S(4), y, c.right + S(4), y + S(24) };
    draw_round(dc, &hr, t->panel_alt, t->panel_alt, S(6));
    for (int i = 0; i < 9; i++) {
        RECT cr = { colx[i] + S(4), y, colx[i + 1] - S(4), y + S(24) };
        draw_text(dc, heads[i], &cr, DT_LEFT | DT_VCENTER | DT_SINGLELINE, FONT_SMALL_BOLD, t->text_dim);
    }
    y += S(24);

    int fastest = bench_fastest_op(run), slowest = bench_slowest_op(run);
    for (int group = 0; group < 2; group++) {
        RECT gr = { c.left, y, c.right, y + rh };
        draw_text(dc, group == 0 ? "REQUIRED OPERATIONS \xE2\x80\x94 original assignment"
                                 : "ADDITIONAL EXPERIMENTS \xE2\x80\x94 supplementary",
                  &gr, DT_LEFT | DT_VCENTER | DT_SINGLELINE, FONT_SMALL_BOLD, group == 0 ? t->accent : t->accent2);
        y += rh;
        for (int op = 0; op < OP_COUNT; op++) {
            if (op_is_required((OperationId)op) != (group == 0)) continue;
            const OpResult *r = &run->ops[op];
            if ((op % 2) == 1) {
                RECT sr = { c.left - S(4), y, c.right + S(4), y + rh };
                draw_fill(dc, &sr, t->panel_alt);
            }
            COLORREF nc = op == fastest ? t->success : op == slowest ? t->danger : t->text;
            const char *cells[9];
            char cbuf[9][48];
            snprintf(cbuf[0], 48, "%s", op_name((OperationId)op));
            snprintf(cbuf[1], 48, "%s", op_is_required((OperationId)op) ? "Required" : "Additional");
            if (r->measured) {
                results_format_time(r->mean_pass_s, cbuf[2], 48);
                results_format_time(r->median_pass_s, cbuf[3], 48);
                results_format_time(r->min_pass_s, cbuf[4], 48);
                results_format_time(r->max_pass_s, cbuf[5], 48);
                snprintf(cbuf[6], 48, "%.3f", r->ns_per_element);
                results_format_rate(r->elements_per_second, cbuf[7], 48);
                snprintf(cbuf[8], 48, "%s", results_validation_text(r->validation));
            } else {
                for (int k = 2; k < 9; k++) snprintf(cbuf[k], 48, "%s", k == 2 ? "not run" : "\xE2\x80\x94");
            }
            for (int k = 0; k < 9; k++) cells[k] = cbuf[k];
            for (int k = 0; k < 9; k++) {
                RECT cr = { colx[k] + S(4), y, colx[k + 1] - S(4), y + rh };
                COLORREF col = !r->measured ? t->text_dim : (k == 0 ? nc : t->text);
                FontId f = (k == 0 || k == 3) ? FONT_BODY_BOLD : FONT_BODY;
                if (k == 8 && r->measured) col = r->validation == VALID_OK ? t->success : t->danger;
                draw_text(dc, cells[k], &cr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, f, col);
            }
            y += rh;
        }
    }
}

static void paint_chart(HDC dc, const RECT *area)
{
    const Theme *t = theme();
    const BenchRun *run = g_app.run;
    RECT c = draw_panel(dc, area, NULL);
    ChartSpec sp;
    char title[160];
    memset(&sp, 0, sizeof sp);
    sp.log_scale = gui_button_checked(g_log);
    sp.empty_text = run ? "No measured operations for this chart." : "Charts are drawn from real measurements after a benchmark run.";
    sp.kind = CHART_VALUE_TIME;
    sp.legend_count = 2;
    sp.legend[0] = "Required"; sp.legend_colors[0] = t->accent;
    sp.legend[1] = "Additional"; sp.legend_colors[1] = t->accent2;

    switch (g_chart) {
    case CH_TIME_PER_ELEMENT:
        sp.title = "Execution time comparison \xE2\x80\x93 average time per element";
        sp.axis_label = "Mean time per element (pass time / 1000)";
        break;
    case CH_THROUGHPUT:
        sp.title = "Throughput comparison \xE2\x80\x93 elements processed per second";
        sp.axis_label = "Elements per second (1000 / median pass time)";
        sp.kind = CHART_VALUE_RATE;
        break;
    case CH_REQUIRED:
        sp.title = "Required operations \xE2\x80\x93 median time per 1000-element pass";
        sp.axis_label = "Median pass time";
        sp.legend_count = 0;
        break;
    case CH_ALL:
        sp.title = "All seven operations \xE2\x80\x93 median time per 1000-element pass";
        sp.axis_label = "Median pass time";
        break;
    default:
        sp.title = "Fastest and slowest operations";
        sp.axis_label = "Median pass time";
        sp.legend_count = 2;
        sp.legend[0] = "Fastest"; sp.legend_colors[0] = t->success;
        sp.legend[1] = "Slowest"; sp.legend_colors[1] = t->danger;
        break;
    }

    if (run) {
        if (g_chart == CH_FAST_SLOW) {
            int f = bench_fastest_op(run), s = bench_slowest_op(run);
            if (f >= 0 && s >= 0) {
                sp.labels[0] = op_name((OperationId)f); sp.values[0] = run->ops[f].median_pass_s; sp.colors[0] = t->success;
                sp.labels[1] = op_name((OperationId)s); sp.values[1] = run->ops[s].median_pass_s; sp.colors[1] = t->danger;
                sp.count = (f == s) ? 1 : 2;
                if (run->ops[f].median_pass_s > 0) {
                    snprintf(title, sizeof title, "Fastest vs slowest \xE2\x80\x93 %s is %.1f\xC3\x97 slower than %s",
                             op_name((OperationId)s), run->ops[s].median_pass_s / run->ops[f].median_pass_s,
                             op_name((OperationId)f));
                    sp.title = title;
                }
            }
        } else {
            for (int op = 0; op < OP_COUNT; op++) {
                const OpResult *r = &run->ops[op];
                if (!r->measured) continue;
                if (g_chart == CH_REQUIRED && !op_is_required((OperationId)op)) continue;
                sp.labels[sp.count] = op_name((OperationId)op);
                sp.values[sp.count] = g_chart == CH_TIME_PER_ELEMENT ? r->ns_per_element * 1e-9
                                    : g_chart == CH_THROUGHPUT ? r->elements_per_second
                                    : r->median_pass_s;
                sp.colors[sp.count] = op_is_required((OperationId)op) ? t->accent : t->accent2;
                sp.count++;
            }
        }
    }
    chart_draw_hbar(dc, &c, &sp);
}

static void paint_detail(HDC dc, const ResLayout *L)
{
    const Theme *t = theme();
    const BenchRun *run = g_app.run;
    char buf[128];
    draw_panel(dc, &L->detail, "Trial measurements & sample data");
    RECT b = L->detail_body;
    if (!run || !run->ops[g_detail_op].measured) {
        draw_text(dc, run ? "This operation was not measured in the last run." : "Available after a benchmark run.",
                  &b, DT_LEFT | DT_WORDBREAK, FONT_BODY, t->text_dim);
        return;
    }
    const OpResult *r = &run->ops[g_detail_op];
    int rh = S(21);
    int y = b.top;
    if (gui_button_checked(g_view_trials)) {
        const int cx[4] = { b.left, b.left + (b.right - b.left) * 14 / 100, b.left + (b.right - b.left) * 45 / 100,
                            b.left + (b.right - b.left) * 76 / 100 };
        const char *hd[4] = { "Trial", "Trial total", "Per pass", "vs median" };
        for (int k = 0; k < 4; k++) draw_text_at(dc, cx[k], y, hd[k], FONT_SMALL_BOLD, t->text_dim);
        y += rh;
        int shown = 0;
        for (int i = 0; i < r->trials_done; i++) {
            if (y + rh > b.bottom - rh) break;
            snprintf(buf, sizeof buf, "%d", i + 1);
            draw_text_at(dc, cx[0], y, buf, FONT_MONO, t->text);
            results_format_time(r->trial_seconds[i], buf, sizeof buf);
            draw_text_at(dc, cx[1], y, buf, FONT_MONO, t->text);
            results_format_time(r->trial_pass_seconds[i], buf, sizeof buf);
            draw_text_at(dc, cx[2], y, buf, FONT_MONO, t->text);
            double d = r->median_pass_s > 0 ? (r->trial_pass_seconds[i] / r->median_pass_s - 1.0) * 100.0 : 0.0;
            snprintf(buf, sizeof buf, "%+.1f%%", d);
            draw_text_at(dc, cx[3], y, buf, FONT_MONO, d > 5.0 ? t->warning : t->text_dim);
            y += rh;
            shown++;
        }
        if (shown < r->trials_done) {
            snprintf(buf, sizeof buf, "+ %d more trials (all are included in the CSV export)", r->trials_done - shown);
            draw_text_at(dc, b.left, y, buf, FONT_SMALL, t->text_dim);
        } else {
            snprintf(buf, sizeof buf, "%d passes per trial; median of trial per-pass times is the main metric.", r->repetitions);
            draw_text_at(dc, b.left, y + S(2), buf, FONT_SMALL, t->text_dim);
        }
    } else {
        snprintf(buf, sizeof buf, "%s", op_expression((OperationId)g_detail_op));
        if (g_detail_op == OP_POW) snprintf(buf, sizeof buf, "array2[i] = powf(array1[i], %g)", (double)run->config.pow_exponent);
        draw_text_at(dc, b.left, y, buf, FONT_MONO, t->accent);
        y += rh;
        const int cx[3] = { b.left, b.left + (b.right - b.left) * 14 / 100, b.left + (b.right - b.left) * 55 / 100 };
        draw_text_at(dc, cx[0], y, "i", FONT_SMALL_BOLD, t->text_dim);
        draw_text_at(dc, cx[1], y, "array1[i] (input)", FONT_SMALL_BOLD, t->text_dim);
        draw_text_at(dc, cx[2], y, "array2[i] (output)", FONT_SMALL_BOLD, t->text_dim);
        y += rh;
        for (int i = 0; i < 10 && y + rh <= b.bottom; i++) {
            snprintf(buf, sizeof buf, "%d", i);
            draw_text_at(dc, cx[0], y, buf, FONT_MONO, t->text);
            snprintf(buf, sizeof buf, "%.7g", (double)run->inputs[i]);
            draw_text_at(dc, cx[1], y, buf, FONT_MONO, t->text);
            snprintf(buf, sizeof buf, "%.7g", (double)r->outputs[i]);
            draw_text_at(dc, cx[2], y, buf, FONT_MONO, t->success);
            y += rh;
        }
    }
}

static void paint(HDC dc, const RECT *rc)
{
    ResLayout L = layout(rc);
    draw_panel(dc, &L.toolbar, NULL);
    paint_table(dc, &L.table);
    paint_chart(dc, &L.chart);
    paint_detail(dc, &L);
}

/* ------------------------------------------------------------------ */
static void export_csv(void)
{
    if (!g_app.run) {
        gui_message("Export CSV", "There are no benchmark results to export yet.", MB_ICONINFORMATION);
        return;
    }
    char name[96];
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    if (lt) strftime(name, sizeof name, "benchmark_results_%Y%m%d_%H%M%S.csv", lt);
    else snprintf(name, sizeof name, "benchmark_results.csv");

    wchar_t file[MAX_PATH], dir[MAX_PATH];
    u8_to_w(name, file, MAX_PATH);
    u8_to_w(CPA_RESULTS_DIR, dir, MAX_PATH);
    for (wchar_t *q = dir; *q; q++) if (*q == L'/') *q = L'\\';

    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = g_app.main;
    ofn.lpstrFilter = L"CSV files (*.csv)\0*.csv\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrInitialDir = dir[0] ? dir : NULL;
    ofn.lpstrDefExt = L"csv";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) return;    /* cancelled */

    char *csv = NULL;
    size_t len = 0;
    if (!results_build_csv(g_app.run, &g_app.sys, &csv, &len)) {
        gui_message("Export CSV", "Could not build the CSV data (out of memory).", MB_ICONERROR);
        return;
    }
    HANDLE f = CreateFileW(file, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD written = 0;
    int ok = f != INVALID_HANDLE_VALUE;
    if (ok) {
        static const unsigned char bom[3] = { 0xEF, 0xBB, 0xBF };   /* UTF-8 BOM so Excel shows symbols */
        DWORD w0 = 0;
        ok = WriteFile(f, bom, 3, &w0, NULL) && WriteFile(f, csv, (DWORD)len, &written, NULL) && written == (DWORD)len;
        CloseHandle(f);
    }
    free(csv);
    if (ok) {
        char msg[700], path8[MAX_PATH * 3];
        WideCharToMultiByte(CP_UTF8, 0, file, -1, path8, sizeof path8, NULL, NULL);
        snprintf(msg, sizeof msg, "Results exported to:\n%s", path8);
        gui_message("Export CSV", msg, MB_ICONINFORMATION);
    } else {
        gui_message("Export CSV", "The file could not be written. Check that it is not open in another program.", MB_ICONERROR);
    }
}

static void sync_buttons(void)
{
    for (int i = 0; i < CH_COUNT; i++) gui_button_set_checked(g_chart_btn[i], i == g_chart);
    for (int i = 0; i < OP_COUNT; i++) gui_button_set_checked(g_op_btn[i], i == g_detail_op);
    EnableWindow(g_export, g_app.run != NULL);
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
        ResLayout L = layout(&rc);
        gui_move(g_export, &L.export_btn);
        gui_move(g_log, &L.log_btn);
        for (int i = 0; i < CH_COUNT; i++) gui_move(g_chart_btn[i], &L.chart_btns[i]);
        for (int i = 0; i < OP_COUNT; i++) gui_move(g_op_btn[i], &L.op_btns[i]);
        gui_move(g_view_trials, &L.view_trials);
        gui_move(g_view_samples, &L.view_samples);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_PAINT:
        gui_paint_buffered(h, paint);
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == ID_RES_EXPORT) export_csv();
        else if (id == ID_RES_LOG) gui_button_set_checked(g_log, !gui_button_checked(g_log));
        else if (id >= ID_RES_CHART_BASE && id < ID_RES_CHART_BASE + CH_COUNT) g_chart = id - ID_RES_CHART_BASE;
        else if (id >= ID_RES_OP_BASE && id < ID_RES_OP_BASE + OP_COUNT) g_detail_op = id - ID_RES_OP_BASE;
        else if (id == ID_RES_VIEW_TRIALS || id == ID_RES_VIEW_SAMPLES) {
            gui_button_set_checked(g_view_trials, id == ID_RES_VIEW_TRIALS);
            gui_button_set_checked(g_view_samples, id == ID_RES_VIEW_SAMPLES);
        }
        sync_buttons();
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

HWND results_page_create(HWND parent)
{
    gui_register_page(g_app.hinst, L"CPA_Results", proc);
    g_page = gui_create_page(parent, L"CPA_Results");
    if (!g_page) return NULL;
    g_export = gui_button(g_page, ID_RES_EXPORT, "Export CSV", BTN_PRIMARY);
    g_log = gui_button(g_page, ID_RES_LOG, "Logarithmic axis", BTN_TOGGLE);
    for (int i = 0; i < CH_COUNT; i++)
        g_chart_btn[i] = gui_button(g_page, ID_RES_CHART_BASE + i, k_chart_names[i], BTN_SEGMENT);
    for (int i = 0; i < OP_COUNT; i++)
        g_op_btn[i] = gui_button(g_page, ID_RES_OP_BASE + i, op_short_name((OperationId)i), BTN_SEGMENT);
    g_view_trials = gui_button(g_page, ID_RES_VIEW_TRIALS, "Individual trials", BTN_SEGMENT);
    g_view_samples = gui_button(g_page, ID_RES_VIEW_SAMPLES, "Sample data (first 10)", BTN_SEGMENT);
    gui_button_set_checked(g_view_trials, 1);
    sync_buttons();
    return g_page;
}

void results_page_refresh(void)
{
    if (!g_page) return;
    sync_buttons();
    InvalidateRect(g_page, NULL, FALSE);
}
