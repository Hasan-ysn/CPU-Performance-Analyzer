/*
 * cpu_details_page.c - Processor identification, compiler / build data,
 *                      assembly investigation and theory notes.
 */
#include "gui.h"

#include <commdlg.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HWND g_page, g_reload, g_open, g_browse, g_op_btn[OP_COUNT], g_asm_text;
static int  g_sel_op = OP_ADD;

typedef struct {
    RECT info, theory, asmp;
    RECT reload, open, browse;
    int  table_y;
    RECT ops[OP_COUNT];
    int  class_y;
    RECT text;
    RECT note;
} CpuLayout;

static CpuLayout layout(const RECT *rc)
{
    CpuLayout L;
    int p = S(PAD), w = rc->right, h = rc->bottom;
    int lw = (w - 3 * p) * 42 / 100;
    SetRect(&L.info, p, p, p + lw, p + S(372));
    SetRect(&L.theory, p, L.info.bottom + p, p + lw, h - p);
    SetRect(&L.asmp, 2 * p + lw, p, w - p, h - p);
    RECT c = panel_content_rect(&L.asmp, 1);
    int y = c.top + 3 * S(22) + S(4);
    SetRect(&L.reload, c.left, y, c.left + S(100), y + S(32));
    SetRect(&L.open, L.reload.right + S(8), y, L.reload.right + S(8) + S(170), y + S(32));
    SetRect(&L.browse, L.open.right + S(8), y, L.open.right + S(8) + S(110), y + S(32));
    L.table_y = y + S(44);
    y = L.table_y + 8 * S(20) + S(8);
    int sw = (c.right - c.left - 6 * S(4)) / OP_COUNT;
    for (int i = 0; i < OP_COUNT; i++)
        SetRect(&L.ops[i], c.left + i * (sw + S(4)), y, c.left + i * (sw + S(4)) + sw, y + S(28));
    L.class_y = y + S(36);
    SetRect(&L.note, c.left, c.bottom - S(36), c.right, c.bottom);
    SetRect(&L.text, c.left, L.class_y + S(24), c.right, L.note.top - S(6));
    return L;
}

static void fill_asm_text(void)
{
    char *buf = (char *)malloc(ASM_RELEVANT_MAX + 1024);
    if (!buf) return;
    const AsmReport *rep = &g_app.asmrep;
    if (!rep->loaded) {
        snprintf(buf, ASM_RELEVANT_MAX + 1024,
                 "Assembly listing not available.\n\n%s\n\nExpected file:\n%s\n\n"
                 "Generate it with:\n    cmake --build build --target assembly\n"
                 "(the normal build also generates it), then press Reload.",
                 rep->error[0] ? rep->error : "", g_app.asm_path[0] ? g_app.asm_path : "(unknown)");
    } else {
        const AsmFunctionInfo *f = &rep->funcs[g_sel_op];
        snprintf(buf, ASM_RELEVANT_MAX + 1024,
                 "; %s()  --  %s\n; %d instructions in the function; selected lines below\n"
                 "; (FP arithmetic, calls, vector moves/shuffles, loop branches)\n\n%s",
                 op_c_function_name((OperationId)g_sel_op), op_expression((OperationId)g_sel_op),
                 f->instructions, f->found ? f->relevant : "(function not found in this listing)\n");
    }
    gui_set_text(g_asm_text, buf);
    free(buf);
}

static void paint(HDC dc, const RECT *rc)
{
    const Theme *t = theme();
    CpuLayout L = layout(rc);
    const SystemInfo *si = &g_app.sys;
    char buf[256];

    /* ---- processor & build ---- */
    RECT c = draw_panel(dc, &L.info, "Processor, operating system & build");
    int kw = S(150), tw = c.right - c.left, y = c.top;
    y = draw_kv(dc, c.left, y, kw, tw, "CPU model", si->cpu_brand, t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Vendor", si->cpu_vendor, t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Architecture", si->architecture, t->text);
    if (si->logical_processors > 0) snprintf(buf, sizeof buf, "%d", si->logical_processors);
    else snprintf(buf, sizeof buf, "Unavailable");
    y = draw_kv(dc, c.left, y, kw, tw, "Logical processors", buf, t->text);
    if (si->nominal_mhz > 0) snprintf(buf, sizeof buf, "%d MHz (registry ~MHz, nominal)", si->nominal_mhz);
    else snprintf(buf, sizeof buf, "Unavailable");
    y = draw_kv(dc, c.left, y, kw, tw, "Nominal clock", buf, t->text);
    snprintf(buf, sizeof buf, "%.0f Hz (timer \xE2\x80\x93 NOT the CPU clock)", si->perf_counter_hz);
    y = draw_kv(dc, c.left, y, kw, tw, "QPC frequency", buf, t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Operating system", si->os_name, t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Compiler", si->compiler, t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Compiler version", si->compiler_version, t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Build configuration", si->build_config, t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Benchmark flags", si->opt_flags, t->text);
    y += S(4);
    draw_text_at(dc, c.left, y, "Supported instruction sets (CPUID)", FONT_SMALL_BOLD, t->text_dim);
    RECT ir = { c.left, y + S(18), c.right, c.bottom };
    draw_text(dc, si->isa_features, &ir, DT_LEFT | DT_WORDBREAK, FONT_BODY_BOLD, t->accent);

    /* ---- theory ---- */
    c = draw_panel(dc, &L.theory, "Latency, throughput and what is measured");
    draw_text(dc,
              "Latency = cycles until an instruction's result is available. Throughput = how often independent "
              "instructions of that type can be started. Cycle counts depend on the exact microarchitecture; "
              "see docs/CPU_Architecture.md and the vendor's documentation for this CPU.\n\n"
              "\xE2\x80\xA2 Add, subtract, multiply: pipelined hardware FP units; vectorised loops process 4 (SSE) "
              "or 8 (AVX) floats per instruction.\n"
              "\xE2\x80\xA2 Divide, square root: hardware instructions with longer latency and lower throughput.\n"
              "\xE2\x80\xA2 Logarithm, power: no single x86 instruction \xE2\x80\x93 computed by the C math library "
              "(range reduction + polynomial), many instructions per element.\n\n"
              "Measured times cover the whole loop (loads, stores, loop control, calls), not one instruction.",
              &c, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS, FONT_SMALL, t->text);

    /* ---- assembly ---- */
    c = draw_panel(dc, &L.asmp, "Assembly investigation \xE2\x80\x93 benchmark_ops.c compiled with the benchmark flags");
    const AsmReport *rep = &g_app.asmrep;
    y = c.top;
    kw = S(90);
    tw = c.right - c.left;
    y = draw_kv(dc, c.left, y, kw, tw, "File", g_app.asm_path[0] ? g_app.asm_path : "(not set)", t->text);
    y = draw_kv(dc, c.left, y, kw, tw, "Format", rep->loaded ? rep->format : "\xE2\x80\x94", t->text);
    if (rep->loaded) snprintf(buf, sizeof buf, "Loaded \xE2\x80\x93 %d of 7 functions found (%ld bytes)", rep->functions_found, rep->file_size);
    else snprintf(buf, sizeof buf, "%s", rep->error[0] ? rep->error : "Not loaded");
    draw_kv(dc, c.left, y, kw, tw, "Status", buf, rep->loaded ? t->success : t->warning);

    /* summary table */
    y = L.table_y;
    int cx[4] = { c.left, c.left + tw * 13 / 100, c.left + tw * 66 / 100, c.left + tw * 84 / 100 };
    const char *hd[4] = { "Op", "Compiler output (classification)", "FP instr.", "Calls" };
    for (int k = 0; k < 4; k++) draw_text_at(dc, cx[k], y, hd[k], FONT_SMALL_BOLD, t->text_dim);
    y += S(20);
    for (int op = 0; op < OP_COUNT; op++) {
        const AsmFunctionInfo *f = &rep->funcs[op];
        COLORREF col = op == g_sel_op ? t->accent : t->text;
        draw_text_at(dc, cx[0], y, op_short_name((OperationId)op), FONT_SMALL_BOLD, col);
        RECT r1 = { cx[1], y, cx[2] - S(6), y + S(20) };
        draw_text(dc, rep->loaded ? f->classification : "\xE2\x80\x94", &r1, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_SMALL, col);
        RECT r2 = { cx[2], y, cx[3] - S(6), y + S(20) };
        draw_text(dc, rep->loaded && f->fp_mnemonics[0] ? f->fp_mnemonics : "\xE2\x80\x94", &r2, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_SMALL, col);
        RECT r3 = { cx[3], y, c.right, y + S(20) };
        draw_text(dc, rep->loaded && f->call_targets[0] ? f->call_targets : "\xE2\x80\x94", &r3, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_SMALL, col);
        y += S(20);
    }

    if (rep->loaded) {
        const AsmFunctionInfo *f = &rep->funcs[g_sel_op];
        snprintf(buf, sizeof buf, "%s: %s  \xC2\xB7  scalar FP %d, packed FP %d, calls %d", op_name((OperationId)g_sel_op),
                 f->classification, f->scalar_fp, f->packed_fp, f->calls);
        draw_text_at(dc, c.left, L.class_y, buf, FONT_SMALL_BOLD, t->text);
    }
    RECT tb = L.text;
    InflateRect(&tb, S(2), S(2));
    gui_draw_input_box(dc, &tb);
    draw_text(dc, "Compiler output differs between compilers, versions, target options and processors. One C "
                  "operation is not necessarily one CPU instruction; a packed instruction (\xE2\x80\xA6ps) processes "
                  "several floats at once.",
              &L.note, DT_LEFT | DT_WORDBREAK, FONT_SMALL, t->text_dim);
}

static void open_assembly(void)
{
    wchar_t w[520];
    u8_to_w(g_app.asm_path, w, 520);
    for (wchar_t *q = w; *q; q++) if (*q == L'/') *q = L'\\';
    if (GetFileAttributesW(w) == INVALID_FILE_ATTRIBUTES) {
        gui_message("Open assembly file", "The assembly file does not exist yet. Build the 'assembly' target first.", MB_ICONWARNING);
        return;
    }
    INT_PTR r = (INT_PTR)ShellExecuteW(g_app.main, L"open", w, NULL, NULL, SW_SHOWNORMAL);
    if (r <= 32) {   /* no program associated with .s files: use Notepad */
        wchar_t args[540];
        args[0] = L'"';
        lstrcpynW(args + 1, w, 536);
        lstrcatW(args, L"\"");
        ShellExecuteW(g_app.main, L"open", L"notepad.exe", args, NULL, SW_SHOWNORMAL);
    }
}

static void browse_assembly(void)
{
    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = g_app.main;
    ofn.lpstrFilter = L"Assembly listings (*.s;*.asm;*.cod)\0*.s;*.asm;*.cod\0All files (*.*)\0*.*\0";
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return;
    char path[520 * 3];
    WideCharToMultiByte(CP_UTF8, 0, file, -1, path, sizeof path, NULL, NULL);
    gui_reload_assembly(path);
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
        CpuLayout L = layout(&rc);
        gui_move(g_reload, &L.reload);
        gui_move(g_open, &L.open);
        gui_move(g_browse, &L.browse);
        for (int i = 0; i < OP_COUNT; i++) gui_move(g_op_btn[i], &L.ops[i]);
        gui_move(g_asm_text, &L.text);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_PAINT:
        gui_paint_buffered(h, paint);
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id == ID_CPU_RELOAD) gui_reload_assembly(NULL);
        else if (id == ID_CPU_OPEN) open_assembly();
        else if (id == ID_CPU_BROWSE) browse_assembly();
        else if (id >= ID_CPU_OP_BASE && id < ID_CPU_OP_BASE + OP_COUNT) {
            g_sel_op = id - ID_CPU_OP_BASE;
            cpu_page_refresh();
        }
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

HWND cpu_page_create(HWND parent)
{
    gui_register_page(g_app.hinst, L"CPA_CpuDetails", proc);
    g_page = gui_create_page(parent, L"CPA_CpuDetails");
    if (!g_page) return NULL;
    g_reload = gui_button(g_page, ID_CPU_RELOAD, "Reload", BTN_NORMAL);
    g_open = gui_button(g_page, ID_CPU_OPEN, "Open assembly file", BTN_PRIMARY);
    g_browse = gui_button(g_page, ID_CPU_BROWSE, "Browse\xE2\x80\xA6", BTN_NORMAL);
    for (int i = 0; i < OP_COUNT; i++)
        g_op_btn[i] = gui_button(g_page, ID_CPU_OP_BASE + i, op_short_name((OperationId)i), BTN_SEGMENT);
    g_asm_text = gui_edit(g_page, ID_CPU_ASMTEXT, "",
                          ES_MULTILINE | ES_READONLY | WS_VSCROLL | WS_HSCROLL | ES_AUTOVSCROLL);
    cpu_page_refresh();
    return g_page;
}

void cpu_page_refresh(void)
{
    if (!g_page) return;
    for (int i = 0; i < OP_COUNT; i++) gui_button_set_checked(g_op_btn[i], i == g_sel_op);
    fill_asm_text();
    InvalidateRect(g_page, NULL, FALSE);
}
