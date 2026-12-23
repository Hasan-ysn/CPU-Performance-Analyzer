/*
 * chart.c - Horizontal bar chart with linear or logarithmic axis.
 */
#include "chart.h"
#include "../benchmark/timer.h"
#include "../results/results.h"

#include <math.h>
#include <stdio.h>

static void format_value(ChartValueKind k, double v, char *buf, size_t n)
{
    if (k == CHART_VALUE_TIME) timer_format_duration(v, buf, n);
    else results_format_rate(v, buf, n);
}

/* "Nice" step for a linear axis (1, 2, 5 x 10^n). */
static double nice_step(double range, int ticks)
{
    double raw = range / ticks;
    double mag = pow(10.0, floor(log10(raw)));
    double f = raw / mag;
    double nf = f <= 1.0 ? 1.0 : f <= 2.0 ? 2.0 : f <= 5.0 ? 5.0 : 10.0;
    return nf * mag;
}

void chart_draw_hbar(HDC dc, const RECT *area, const ChartSpec *sp)
{
    const Theme *t = theme();
    RECT r = *area;
    char buf[64];

    /* title */
    RECT tr = { r.left, r.top, r.right, r.top + S(24) };
    draw_text(dc, sp->title ? sp->title : "", &tr, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS,
              FONT_SUBHEADING, t->text);
    r.top += S(28);

    /* legend (top right) */
    if (sp->legend_count > 0) {
        int x = r.right;
        for (int i = sp->legend_count - 1; i >= 0; i--) {
            int w = text_width(dc, sp->legend[i], FONT_SMALL);
            x -= w;
            draw_text_at(dc, x, tr.top + S(5), sp->legend[i], FONT_SMALL, t->text_dim);
            RECT sw = { x - S(16), tr.top + S(8), x - S(6), tr.top + S(18) };
            draw_round(dc, &sw, sp->legend_colors[i], sp->legend_colors[i], S(3));
            x -= S(28);
        }
    }

    if (sp->count <= 0) {
        draw_text(dc, sp->empty_text ? sp->empty_text : "No data.", &r,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE, FONT_BODY, t->text_dim);
        return;
    }

    /* layout */
    int label_w = 0;
    for (int i = 0; i < sp->count; i++) {
        int w = text_width(dc, sp->labels[i], FONT_BODY);
        if (w > label_w) label_w = w;
    }
    label_w += S(12);
    int axis_h = S(40);
    int value_w = S(96);
    RECT plot = { r.left + label_w, r.top, r.right - value_w, r.bottom - axis_h };
    if (plot.right - plot.left < S(60) || plot.bottom - plot.top < S(30)) return;

    double vmax = 0.0, vmin = 0.0;
    int first = 1;
    for (int i = 0; i < sp->count; i++) {
        double v = sp->values[i];
        if (!(v > 0.0) || !isfinite(v)) continue;
        if (first || v > vmax) vmax = v;
        if (first || v < vmin) vmin = v;
        first = 0;
    }
    if (first) {
        draw_text(dc, "No positive values to plot.", &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE, FONT_BODY, t->text_dim);
        return;
    }

    int pw = plot.right - plot.left;
    double lo, hi, step = 1.0;
    if (sp->log_scale) {
        lo = floor(log10(vmin));
        hi = ceil(log10(vmax));
        if (hi <= lo) hi = lo + 1.0;
    } else {
        step = nice_step(vmax, 5);
        lo = 0.0;
        hi = ceil(vmax / step) * step;
        if (hi <= 0.0) hi = vmax;
    }

    /* grid + tick labels */
    int ty = plot.bottom + S(4);
    if (sp->log_scale) {
        for (double e = lo; e <= hi + 1e-9; e += 1.0) {
            int x = plot.left + (int)((e - lo) / (hi - lo) * pw);
            draw_line(dc, x, plot.top, x, plot.bottom, t->grid, 1);
            format_value(sp->kind, pow(10.0, e), buf, sizeof buf);
            int w = text_width(dc, buf, FONT_SMALL);
            draw_text_at(dc, x - w / 2, ty, buf, FONT_SMALL, t->text_dim);
        }
    } else {
        for (double v = 0.0; v <= hi + step * 0.01; v += step) {
            int x = plot.left + (int)(v / hi * pw);
            draw_line(dc, x, plot.top, x, plot.bottom, t->grid, 1);
            format_value(sp->kind, v, buf, sizeof buf);
            if (v == 0.0) snprintf(buf, sizeof buf, "0");
            int w = text_width(dc, buf, FONT_SMALL);
            draw_text_at(dc, x - w / 2, ty, buf, FONT_SMALL, t->text_dim);
        }
    }
    draw_line(dc, plot.left, plot.bottom, plot.right, plot.bottom, t->border, 1);

    /* axis label */
    if (sp->axis_label) {
        char lab[160];
        snprintf(lab, sizeof lab, "%s%s", sp->axis_label, sp->log_scale ? "  (logarithmic axis)" : "");
        RECT ar = { plot.left, ty + S(16), plot.right, r.bottom };
        draw_text(dc, lab, &ar, DT_CENTER | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_SMALL, t->text_dim);
    }

    /* bars */
    int ph = plot.bottom - plot.top;
    int slot = ph / sp->count;
    int bar_h = slot * 62 / 100;
    if (bar_h > S(30)) bar_h = S(30);
    for (int i = 0; i < sp->count; i++) {
        int cy = plot.top + slot * i + slot / 2;
        RECT lr = { r.left, cy - S(10), plot.left - S(8), cy + S(10) };
        draw_text(dc, sp->labels[i], &lr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_BODY, t->text);

        double v = sp->values[i];
        int w = 0;
        if (v > 0.0 && isfinite(v)) {
            double f = sp->log_scale ? (log10(v) - lo) / (hi - lo) : v / hi;
            if (f < 0.0) f = 0.0;
            if (f > 1.0) f = 1.0;
            w = (int)(f * pw);
            if (w < S(3)) w = S(3);
        }
        RECT br = { plot.left, cy - bar_h / 2, plot.left + w, cy + bar_h / 2 };
        draw_round(dc, &br, sp->colors[i], sp->colors[i], S(6));
        format_value(sp->kind, v, buf, sizeof buf);
        draw_text_at(dc, br.right + S(6), cy - font_height(dc, FONT_SMALL_BOLD) / 2, buf, FONT_SMALL_BOLD, t->text);
    }
}
