/*
 * theme.c - Colour themes, fonts and GDI drawing helpers.
 */
#include "theme.h"
#include <string.h>

static Theme     g_dark, g_light;
static ThemeKind g_kind = THEME_DARK;
static HFONT     g_fonts[FONT_COUNT];
static HBRUSH    g_br_bg, g_br_panel, g_br_input;
static int       g_dpi = 96;

static void build_themes(void)
{
    Theme *d = &g_dark, *l = &g_light;
    d->bg = RGB(14, 19, 30);         l->bg = RGB(242, 244, 248);
    d->sidebar = RGB(10, 14, 23);    l->sidebar = RGB(255, 255, 255);
    d->sidebar_sel = RGB(30, 41, 66);l->sidebar_sel = RGB(228, 237, 255);
    d->panel = RGB(22, 29, 45);      l->panel = RGB(255, 255, 255);
    d->panel_alt = RGB(28, 37, 56);  l->panel_alt = RGB(245, 247, 251);
    d->border = RGB(43, 54, 82);     l->border = RGB(218, 224, 235);
    d->text = RGB(230, 234, 242);    l->text = RGB(27, 35, 51);
    d->text_dim = RGB(139, 150, 173);l->text_dim = RGB(98, 110, 135);
    d->accent = RGB(79, 140, 255);   l->accent = RGB(47, 111, 235);
    d->accent2 = RGB(34, 195, 166);  l->accent2 = RGB(13, 160, 134);
    d->success = RGB(46, 204, 113);  l->success = RGB(24, 150, 80);
    d->warning = RGB(245, 166, 35);  l->warning = RGB(196, 118, 0);
    d->danger = RGB(255, 92, 92);    l->danger = RGB(214, 51, 51);
    d->grid = RGB(36, 46, 70);       l->grid = RGB(230, 234, 242);
    d->input_bg = RGB(15, 21, 36);   l->input_bg = RGB(247, 249, 252);
    d->button = RGB(36, 47, 72);     l->button = RGB(234, 238, 246);
    d->button_pressed = RGB(50, 64, 96); l->button_pressed = RGB(214, 222, 236);
    d->on_accent = RGB(255, 255, 255); l->on_accent = RGB(255, 255, 255);

    const COLORREF regd[5] = { RGB(167, 139, 250), RGB(79, 140, 255), RGB(34, 195, 166), RGB(245, 166, 35), RGB(255, 107, 154) };
    const COLORREF regl[5] = { RGB(124, 77, 230),  RGB(37, 99, 235),  RGB(13, 148, 122), RGB(194, 110, 0),  RGB(219, 39, 119) };
    const COLORREF tintd[5] = { RGB(45, 38, 78), RGB(25, 44, 84), RGB(16, 56, 58), RGB(66, 48, 22), RGB(72, 30, 50) };
    const COLORREF tintl[5] = { RGB(240, 234, 255), RGB(230, 239, 255), RGB(226, 248, 243), RGB(255, 243, 222), RGB(253, 232, 242) };
    for (int i = 0; i < 5; i++) {
        d->reg[i] = regd[i]; l->reg[i] = regl[i];
        d->reg_tint[i] = tintd[i]; l->reg_tint[i] = tintl[i];
    }
}

int S(int px) { return MulDiv(px, g_dpi, 96); }

static HFONT make_font(int pt_px, int weight, const wchar_t *face)
{
    return CreateFontW(-S(pt_px), 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                       DEFAULT_PITCH | FF_DONTCARE, face);
}

static void rebuild_brushes(void)
{
    if (g_br_bg) DeleteObject(g_br_bg);
    if (g_br_panel) DeleteObject(g_br_panel);
    if (g_br_input) DeleteObject(g_br_input);
    g_br_bg = CreateSolidBrush(theme()->bg);
    g_br_panel = CreateSolidBrush(theme()->panel);
    g_br_input = CreateSolidBrush(theme()->input_bg);
}

void theme_init(int dpi)
{
    g_dpi = dpi > 0 ? dpi : 96;
    build_themes();
    g_fonts[FONT_TITLE]       = make_font(22, FW_BOLD, L"Segoe UI");
    g_fonts[FONT_HEADING]     = make_font(17, FW_SEMIBOLD, L"Segoe UI");
    g_fonts[FONT_SUBHEADING]  = make_font(14, FW_SEMIBOLD, L"Segoe UI");
    g_fonts[FONT_BODY]        = make_font(14, FW_NORMAL, L"Segoe UI");
    g_fonts[FONT_BODY_BOLD]   = make_font(14, FW_SEMIBOLD, L"Segoe UI");
    g_fonts[FONT_SMALL]       = make_font(12, FW_NORMAL, L"Segoe UI");
    g_fonts[FONT_SMALL_BOLD]  = make_font(12, FW_SEMIBOLD, L"Segoe UI");
    g_fonts[FONT_MONO]        = make_font(13, FW_NORMAL, L"Consolas");
    g_fonts[FONT_MONO_LARGE]  = make_font(18, FW_BOLD, L"Consolas");
    g_fonts[FONT_VALUE]       = make_font(22, FW_SEMIBOLD, L"Segoe UI");
    rebuild_brushes();
}

void theme_shutdown(void)
{
    for (int i = 0; i < FONT_COUNT; i++) if (g_fonts[i]) { DeleteObject(g_fonts[i]); g_fonts[i] = NULL; }
    if (g_br_bg) DeleteObject(g_br_bg);
    if (g_br_panel) DeleteObject(g_br_panel);
    if (g_br_input) DeleteObject(g_br_input);
    g_br_bg = g_br_panel = g_br_input = NULL;
}

void theme_set(ThemeKind kind)
{
    g_kind = kind;
    rebuild_brushes();
}

ThemeKind    theme_kind(void) { return g_kind; }
const Theme *theme(void) { return g_kind == THEME_DARK ? &g_dark : &g_light; }
HFONT        theme_font(FontId id) { return (id >= 0 && id < FONT_COUNT) ? g_fonts[id] : g_fonts[FONT_BODY]; }
HBRUSH       theme_brush_bg(void) { return g_br_bg; }
HBRUSH       theme_brush_panel(void) { return g_br_panel; }
HBRUSH       theme_brush_input(void) { return g_br_input; }

int u8_to_w(const char *s, wchar_t *out, int outlen)
{
    if (!out || outlen <= 0) return 0;
    out[0] = L'\0';
    if (!s) return 0;
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, out, outlen);
    if (n == 0) {                 /* buffer too small: truncate safely */
        int need = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
        (void)need;
        out[outlen - 1] = L'\0';
        return 0;
    }
    return n - 1;
}

/* ------------------------------------------------------------------ */
void draw_fill(HDC dc, const RECT *r, COLORREF c)
{
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, r, b);
    DeleteObject(b);
}

void draw_round(HDC dc, const RECT *r, COLORREF fill, COLORREF border, int radius)
{
    HBRUSH b = CreateSolidBrush(fill);
    HPEN p = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, r->left, r->top, r->right, r->bottom, radius, radius);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(p);
}

void draw_line(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int width)
{
    HPEN p = CreatePen(PS_SOLID, width, c);
    HGDIOBJ op = SelectObject(dc, p);
    MoveToEx(dc, x1, y1, NULL);
    LineTo(dc, x2, y2);
    SelectObject(dc, op);
    DeleteObject(p);
}

int draw_text(HDC dc, const char *s, RECT *r, UINT fmt, FontId f, COLORREF c)
{
    wchar_t w[2048];
    u8_to_w(s, w, 2048);
    HGDIOBJ of = SelectObject(dc, theme_font(f));
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    int h = DrawTextW(dc, w, -1, r, fmt | DT_NOPREFIX);
    SelectObject(dc, of);
    return h;
}

void draw_text_at(HDC dc, int x, int y, const char *s, FontId f, COLORREF c)
{
    wchar_t w[1024];
    int n = u8_to_w(s, w, 1024);
    HGDIOBJ of = SelectObject(dc, theme_font(f));
    SetTextColor(dc, c);
    SetBkMode(dc, TRANSPARENT);
    TextOutW(dc, x, y, w, n);
    SelectObject(dc, of);
}

int text_width(HDC dc, const char *s, FontId f)
{
    wchar_t w[1024];
    SIZE sz = { 0, 0 };
    int n = u8_to_w(s, w, 1024);
    HGDIOBJ of = SelectObject(dc, theme_font(f));
    GetTextExtentPoint32W(dc, w, n, &sz);
    SelectObject(dc, of);
    return sz.cx;
}

int font_height(HDC dc, FontId f)
{
    TEXTMETRICW tm;
    HGDIOBJ of = SelectObject(dc, theme_font(f));
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, of);
    return tm.tmHeight;
}

RECT panel_content_rect(const RECT *r, int has_title)
{
    RECT c = *r;
    InflateRect(&c, -S(14), -S(12));
    if (has_title) c.top += S(28);
    return c;
}

RECT draw_panel(HDC dc, const RECT *r, const char *title)
{
    const Theme *t = theme();
    draw_round(dc, r, t->panel, t->border, S(12));
    if (title && title[0]) {
        RECT tr = { r->left + S(14), r->top + S(10), r->right - S(14), r->top + S(34) };
        draw_text(dc, title, &tr, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS, FONT_SUBHEADING, t->text);
    }
    return panel_content_rect(r, title && title[0]);
}

void draw_progress(HDC dc, const RECT *r, double frac, COLORREF fill)
{
    const Theme *t = theme();
    int h = r->bottom - r->top;
    draw_round(dc, r, t->panel_alt, t->border, h);
    if (frac < 0.0) frac = 0.0;
    if (frac > 1.0) frac = 1.0;
    int w = (int)((r->right - r->left) * frac + 0.5);
    if (w >= h / 2 && w > 2) {
        RECT f = { r->left, r->top, r->left + w, r->bottom };
        draw_round(dc, &f, fill, fill, h);
    }
}

int draw_kv(HDC dc, int x, int y, int key_w, int total_w, const char *key, const char *value, COLORREF vcolor)
{
    const Theme *t = theme();
    int lh = font_height(dc, FONT_BODY) + S(5);
    RECT kr = { x, y, x + key_w, y + lh };
    RECT vr = { x + key_w, y, x + total_w, y + lh };
    draw_text(dc, key, &kr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_BODY, t->text_dim);
    draw_text(dc, value, &vr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_BODY_BOLD, vcolor);
    return y + lh;
}

int draw_badge(HDC dc, int x, int y, const char *s, COLORREF fill, COLORREF textc)
{
    int w = text_width(dc, s, FONT_SMALL_BOLD) + S(16);
    int h = font_height(dc, FONT_SMALL_BOLD) + S(6);
    RECT r = { x, y, x + w, y + h };
    draw_round(dc, &r, fill, fill, h);
    draw_text(dc, s, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE, FONT_SMALL_BOLD, textc);
    return w;
}
