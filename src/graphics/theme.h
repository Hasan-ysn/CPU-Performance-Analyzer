/*
 * theme.h - Dark / light colour themes, fonts, DPI scaling and GDI drawing
 *           helpers shared by every page.
 *
 * All strings passed to the drawing helpers are UTF-8; they are converted to
 * UTF-16 internally for the Win32 "W" API.
 */
#ifndef THEME_H
#define THEME_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

typedef enum { THEME_DARK = 0, THEME_LIGHT = 1 } ThemeKind;

typedef struct {
    COLORREF bg;          /* window background             */
    COLORREF sidebar;
    COLORREF sidebar_sel;
    COLORREF panel;
    COLORREF panel_alt;   /* table stripes, inner boxes    */
    COLORREF border;
    COLORREF text;
    COLORREF text_dim;
    COLORREF accent;      /* required operations, primary  */
    COLORREF accent2;     /* additional operations         */
    COLORREF success;
    COLORREF warning;
    COLORREF danger;
    COLORREF grid;
    COLORREF input_bg;
    COLORREF button;
    COLORREF button_pressed;
    COLORREF on_accent;   /* text drawn on accent fill     */
    COLORREF reg[5];      /* PC, MAR, MDR, IR, ACC         */
    COLORREF reg_tint[5]; /* highlighted card background   */
} Theme;

typedef enum {
    FONT_TITLE = 0,   /* large app title          */
    FONT_HEADING,     /* page / panel headings    */
    FONT_SUBHEADING,
    FONT_BODY,
    FONT_BODY_BOLD,
    FONT_SMALL,
    FONT_SMALL_BOLD,
    FONT_MONO,
    FONT_MONO_LARGE,
    FONT_VALUE,       /* big numbers              */
    FONT_COUNT
} FontId;

void        theme_init(int dpi);
void        theme_shutdown(void);
void        theme_set(ThemeKind kind);
ThemeKind   theme_kind(void);
const Theme *theme(void);
HFONT       theme_font(FontId id);
HBRUSH      theme_brush_bg(void);
HBRUSH      theme_brush_panel(void);
HBRUSH      theme_brush_input(void);

/* DPI scaling: S(16) = 16 logical pixels at the current DPI. */
int         S(int px);

/* UTF-8 -> UTF-16 into a caller buffer (always terminated). */
int         u8_to_w(const char *s, wchar_t *out, int outlen);

/* ---- drawing helpers ---- */
void draw_fill(HDC dc, const RECT *r, COLORREF c);
void draw_round(HDC dc, const RECT *r, COLORREF fill, COLORREF border, int radius);
void draw_line(HDC dc, int x1, int y1, int x2, int y2, COLORREF c, int width);
/* DrawText wrapper; fmt = DT_* flags. Returns text height. */
int  draw_text(HDC dc, const char *s, RECT *r, UINT fmt, FontId f, COLORREF c);
void draw_text_at(HDC dc, int x, int y, const char *s, FontId f, COLORREF c);
int  text_width(HDC dc, const char *s, FontId f);
int  font_height(HDC dc, FontId f);
/* Panel: rounded card with optional title. Returns the content rect. */
RECT draw_panel(HDC dc, const RECT *r, const char *title);
RECT panel_content_rect(const RECT *r, int has_title);
/* Horizontal progress bar (frac 0..1). */
void draw_progress(HDC dc, const RECT *r, double frac, COLORREF fill);
/* "Key ......... Value" row; returns next y. */
int  draw_kv(HDC dc, int x, int y, int key_w, int total_w, const char *key, const char *value, COLORREF vcolor);
/* Small rounded badge with text; returns badge width. */
int  draw_badge(HDC dc, int x, int y, const char *s, COLORREF fill, COLORREF textc);

#endif /* THEME_H */
