/*
 * chart.h - Horizontal bar charts drawn with GDI.
 * Only real measured values are ever passed in by the pages.
 */
#ifndef CHART_H
#define CHART_H

#include "theme.h"

#define CHART_MAX_BARS 8

typedef enum { CHART_VALUE_TIME = 0, CHART_VALUE_RATE = 1 } ChartValueKind;

typedef struct {
    const char    *title;
    const char    *axis_label;           /* e.g. "Median time per 1000-element pass" */
    int            count;
    const char    *labels[CHART_MAX_BARS];
    double         values[CHART_MAX_BARS];
    COLORREF       colors[CHART_MAX_BARS];
    ChartValueKind kind;
    int            log_scale;            /* logarithmic value axis              */
    int            legend_count;
    const char    *legend[3];
    COLORREF       legend_colors[3];
    const char    *empty_text;           /* shown when count == 0               */
} ChartSpec;

void chart_draw_hbar(HDC dc, const RECT *area, const ChartSpec *spec);

#endif /* CHART_H */
