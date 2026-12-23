/*
 * dashboard.c - Overview page: project description, system summary, last
 *               benchmark summary, fastest / slowest operation, quick-run.
 */
#include "gui.h"
#include "../graphics/chart.h"
#include "../results/results.h"

#include <stdio.h>
#include <string.h>

static HWND g_page, g_btn_req, g_btn_all;

typedef struct { RECT hero, sys, last, fast, slow, chart; } DashLayout;

static DashLayout layout(const RECT *rc)
{
    DashLayout L;
    int p = S(PAD), w = rc->right, h = rc->bottom;
    SetRect(&L.hero, p, p, w - p, p + S(124));
    int y = L.hero.bottom + p;
    int mid = w / 2;
    SetRect(&L.sys, p, y, mid - p / 2, y + S(212));
    SetRect(&L.last, mid + p / 2, y, w - p, y + S(212));
    y = L.sys.bottom + p;
    int cw = S(300);
    int ch = (h - p - y - p) / 2;
    SetRect(&L.fast, p, y, p + cw, y + ch);
    SetRect(&L.slow, p, y + ch + p, p + cw, h - p);
    SetRect(&L.chart, p + cw + p, y, w - p, h - p);
    return L;
}

static void stat_card(HDC dc, const RECT *r, const char *title, int op, COLORREF accent)
{
    const Theme *t = theme();
    RECT c = draw_panel(dc, r, title);
    char buf[96];
    if (op < 0 || !g_app.run) {
        draw_text(dc, "No measurement yet.", &c, DT_LEFT | DT_TOP | DT_SINGLELINE, FONT_BODY, t->text_dim);
        return;
    }
    const OpResult *res = &g_app.run->ops[op];
    RECT bar = { r->left, r->top + S(14), r->left + S(4), r->bottom - S(14) };
    draw_fill(dc, &bar, accent);
    draw_text_at(dc, c.left, c.top, op_name((OperationId)op), FONT_VALUE, accent);
    int y = c.top + S(34);
    int kw = S(118), tw = c.right - c.left;
    results_format_time(res->median_pass_s, buf, sizeof buf);
    y = draw_kv(dc, c.left, y, kw, tw, "Median / pass", buf, t->text);
    snprintf(buf, sizeof buf, "%.3f ns", res->ns_per_element);
    y = draw_kv(dc, c.left, y, kw, tw, "Per element", buf, t->text);
    results_format_rate(res->elements_per_second, buf, sizeof buf);
    draw_kv(dc, c.left, y, kw, tw, "Throughput", buf, t->text);
}

static void paint(HDC dc, const RECT *rc)
{
    const Theme *t = theme();
    DashLayout L = layout(rc);
    char buf[256];

    /* hero */
    draw_round(dc, &L.hero, t->panel, t->border, S(14));
    RECT ab = { L.hero.left, L.hero.top + S(16), L.hero.left + S(5), L.hero.bottom - S(16) };
    draw_fill(dc, &ab, t->accent);
    int x = L.hero.left + S(22);
    draw_text_at(dc, x, L.hero.top + S(14), APP_TITLE, FONT_TITLE, t->text);
    draw_text_at(dc, x, L.hero.top + S(46), APP_SUBTITLE, FONT_SUBHEADING, t->accent);
    RECT dr = { x, L.hero.top + S(72), L.hero.right - S(270), L.hero.bottom - S(8) };
    draw_text(dc,
              "Measures how long this processor needs to apply floating-point operations to two arrays of "
              "exactly 1000 floats, compares addition, multiplication, division and logarithm (plus subtraction, "
              "square root and power), and connects the results to latency, throughput and SIMD execution.",
              &dr, DT_LEFT | DT_WORDBREAK, FONT_SMALL, t->text_dim);

    /* system */
    RECT c = draw_panel(dc, &L.sys, "System");
    int kw = S(130), tw = c.right - c.left, y = c.top;
    y = draw_kv(dc, c.left, y, kw, tw, "CPU model", g_app.sys.cpu_brand, t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Architecture", g_app.sys.architecture, t->text);
    if (g_app.sys.logical_processors > 0) snprintf(buf, sizeof buf, "%d", g_app.sys.logical_processors);
    else snprintf(buf, sizeof buf, "Unavailable");
    y = draw_kv(dc, c.left, y, kw, tw, "Logical CPUs", buf, t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Operating system", g_app.sys.os_name, t->text);
    snprintf(buf, sizeof buf, "%s (%s)", g_app.sys.compiler, g_app.sys.build_config);
    y = draw_kv(dc, c.left, y, kw, tw, "Compiler", buf, t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Version", g_app.sys.compiler_version, t->text);
    draw_kv(dc, c.left, y, kw, tw, "Timer", "QueryPerformanceCounter", t->text);

    /* last benchmark */
    c = draw_panel(dc, &L.last, "Last benchmark");
    y = c.top;
    tw = c.right - c.left;
    if (!g_app.run) {
        RECT er = c;
        draw_text(dc, "No benchmark has been run yet.\n\nUse the quick-run buttons above, or configure a run on the "
                      "Benchmark page. Results shown in this application always come from real measurements.",
                  &er, DT_LEFT | DT_WORDBREAK, FONT_BODY, t->text_dim);
    } else {
        const BenchRun *run = g_app.run;
        int pass = 0, fail = 0;
        for (int i = 0; i < OP_COUNT; i++)
            if (run->ops[i].measured) { if (run->ops[i].validation == VALID_OK) pass++; else fail++; }
        y = draw_kv(dc, c.left, y, kw, tw, "Time", run->timestamp, t->text);
        y = draw_kv(dc, c.left, y, kw, tw, "Mode", mode_name(run->config.mode),
                    run->config.mode == MODE_LIVE_DEMO ? t->warning : t->text);
        buf[0] = '\0';
        for (int i = 0; i < run->order_count; i++) {
            if (i) strcat(buf, ", ");
            strcat(buf, op_short_name((OperationId)run->order[i]));
        }
        y = draw_kv(dc, c.left, y, kw, tw, "Operations", buf, t->text);
        snprintf(buf, sizeof buf, "%d passes \xC3\x97 %d trials, %d warm-up", run->config.repetitions,
                 run->config.trials, run->config.warmup ? BENCH_WARMUP_PASSES : 0);
        y = draw_kv(dc, c.left, y, kw, tw, "Configuration", buf, t->text);
        results_format_time(run->session_seconds, buf, sizeof buf);
        y = draw_kv(dc, c.left, y, kw, tw, "Session time", buf, t->text);
        snprintf(buf, sizeof buf, "%d passed, %d failed", pass, fail);
        y = draw_kv(dc, c.left, y, kw, tw, "Validation", buf, fail ? t->danger : t->success);
        draw_kv(dc, c.left, y, kw, tw, "Status", run->cancelled ? "Cancelled (partial results)" : "Completed",
                run->cancelled ? t->warning : t->success);
    }

    stat_card(dc, &L.fast, "Fastest operation", bench_fastest_op(g_app.run), t->success);
    stat_card(dc, &L.slow, "Slowest operation", bench_slowest_op(g_app.run), t->danger);

    /* chart of the last run */
    RECT cc = draw_panel(dc, &L.chart, NULL);
    ChartSpec sp;
    memset(&sp, 0, sizeof sp);
    sp.title = "Last run \xE2\x80\x93 median time per 1000-element pass";
    sp.axis_label = "Median time per pass";
    sp.kind = CHART_VALUE_TIME;
    sp.empty_text = "Charts appear here after a benchmark has been run.";
    sp.legend_count = 2;
    sp.legend[0] = "Required"; sp.legend_colors[0] = t->accent;
    sp.legend[1] = "Additional"; sp.legend_colors[1] = t->accent2;
    double mn = 0, mx = 0;
    if (g_app.run) {
        for (int op = 0; op < OP_COUNT; op++) {
            const OpResult *r = &g_app.run->ops[op];
            if (!r->measured) continue;
            sp.labels[sp.count] = op_name((OperationId)op);
            sp.values[sp.count] = r->median_pass_s;
            sp.colors[sp.count] = op_is_required((OperationId)op) ? t->accent : t->accent2;
            if (sp.count == 0 || r->median_pass_s < mn) mn = r->median_pass_s;
            if (sp.count == 0 || r->median_pass_s > mx) mx = r->median_pass_s;
            sp.count++;
        }
    }
    sp.log_scale = (mn > 0 && mx / mn > 40.0);
    chart_draw_hbar(dc, &cc, &sp);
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
        DashLayout L = layout(&rc);
        int bw = S(230), bh = S(38);
        RECT b1 = { L.hero.right - S(18) - bw, L.hero.top + S(20), L.hero.right - S(18), L.hero.top + S(20) + bh };
        RECT b2 = { b1.left, b1.bottom + S(10), b1.right, b1.bottom + S(10) + bh };
        gui_move(g_btn_req, &b1);
        gui_move(g_btn_all, &b2);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_PAINT:
        gui_paint_buffered(h, paint);
        return 0;
    case WM_COMMAND:
        if (LOWORD(wp) == ID_DASH_RUN_REQ) gui_start_benchmark(OP_MASK_REQUIRED);
        else if (LOWORD(wp) == ID_DASH_RUN_ALL) gui_start_benchmark(OP_MASK_ALL);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

HWND dashboard_create(HWND parent)
{
    gui_register_page(g_app.hinst, L"CPA_Dashboard", proc);
    g_page = gui_create_page(parent, L"CPA_Dashboard");
    if (!g_page) return NULL;
    g_btn_req = gui_button(g_page, ID_DASH_RUN_REQ, "Quick Run Required Tests", BTN_PRIMARY);
    g_btn_all = gui_button(g_page, ID_DASH_RUN_ALL, "Quick Run All", BTN_NORMAL);
    return g_page;
}

void dashboard_refresh(void)
{
    if (!g_page) return;
    EnableWindow(g_btn_req, !gui_is_running());
    EnableWindow(g_btn_all, !gui_is_running());
    InvalidateRect(g_page, NULL, FALSE);
}
