/*
 * monitor.c - Live Monitor: real benchmark progress + the educational CPU
 *             register simulator (PC, MAR, MDR, IR, ACC).
 *
 * Accurate Benchmark Mode: the simulator is idle while the benchmark is
 *   measuring; when the run finishes a trace is prepared automatically.
 * Live Demonstration Mode: the simulator animates the operation currently
 *   being benchmarked (with a warning that this may disturb measurements).
 * In both modes the animation runs on the GUI thread; the timed region of
 * the worker never contains drawing or message handling.
 */
#include "gui.h"
#include "../benchmark/timer.h"
#include "../cpu_simulator/cpu_trace.h"
#include "../results/results.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static HWND g_page;
static HWND g_op[OP_COUNT];
static HWND g_index, g_start, g_pause, g_resume, g_step, g_reset, g_replay, g_slower, g_faster, g_cancel;

static TracePlayer g_player;
static OperationId g_sim_op = OP_ADD;
static int         g_speed = 5;          /* 1 (slow) .. 10 (fast) */
static int         g_timer_on = 0;
static char        g_sim_msg[200];
static int         g_sim_msg_error = 0;

static const char *const k_reg_names[5] = { "PC", "MAR", "MDR", "IR", "ACC" };
static const char *const k_reg_full[5] = {
    "Program Counter", "Memory Address Register", "Memory Data Register",
    "Instruction Register", "Accumulator"
};
static const char *const k_reg_desc[5] = {
    "Virtual address of the next instruction",
    "Virtual address being accessed",
    "Word moved between memory and CPU",
    "Instruction currently being executed",
    "Operand / intermediate / result value"
};
static const unsigned k_reg_bits[5] = { REG_PC, REG_MAR, REG_MDR, REG_IR, REG_ACC };

typedef struct {
    RECT status, sim;
    RECT cancel;
    RECT ops[OP_COUNT];
    RECT index_box, slower, faster, speed_text;
    int  index_label_x, speed_label_x, row1_y;
    RECT btn[6];
    RECT cards[5];
    RECT details, program;
} MonLayout;

static MonLayout g_L;

static MonLayout layout(const RECT *rc)
{
    MonLayout L;
    int p = S(PAD), w = rc->right, h = rc->bottom;
    SetRect(&L.status, p, p, w - p, p + S(180));
    SetRect(&L.cancel, L.status.right - S(14) - S(110), L.status.top + S(10), L.status.right - S(14), L.status.top + S(10) + S(30));
    SetRect(&L.sim, p, L.status.bottom + p, w - p, h - p);
    RECT c = panel_content_rect(&L.sim, 1);

    /* row 1: operation selector, element index, speed */
    int y = c.top;
    L.row1_y = y;
    int x = c.left, segw = S(56), bh = S(32);
    for (int i = 0; i < OP_COUNT; i++) { SetRect(&L.ops[i], x, y, x + segw, y + bh); x += segw + S(4); }
    x += S(18);
    L.index_label_x = x;
    x += S(96);
    SetRect(&L.index_box, x, y, x + S(84), y + bh);
    x = L.index_box.right + S(22);
    L.speed_label_x = x;
    x += S(52);
    SetRect(&L.slower, x, y, x + S(34), y + bh);
    SetRect(&L.speed_text, L.slower.right, y, L.slower.right + S(40), y + bh);
    SetRect(&L.faster, L.speed_text.right, y, L.speed_text.right + S(34), y + bh);

    /* row 2: playback buttons */
    y += bh + S(10);
    x = c.left;
    for (int i = 0; i < 6; i++) { SetRect(&L.btn[i], x, y, x + S(112), y + bh); x += S(112) + S(8); }

    /* register cards */
    y += bh + S(12);
    int ch = S(124), gap = S(10);
    int cw = (c.right - c.left - 4 * gap) / 5;
    for (int i = 0; i < 5; i++) {
        SetRect(&L.cards[i], c.left + i * (cw + gap), y, c.left + i * (cw + gap) + cw, y + ch);
    }
    y += ch + S(12);
    int split = c.left + (c.right - c.left) * 60 / 100;
    SetRect(&L.details, c.left, y, split - S(6), c.bottom);
    SetRect(&L.program, split + S(6), y, c.right, c.bottom);
    return L;
}

/* ------------------------------------------------------------------ */
/* Simulator data source                                               */
/* ------------------------------------------------------------------ */
static void sim_source(const float **inputs, float *exponent)
{
    /* During a run: same deterministic inputs and the exponent of that run. */
    if (gui_is_running()) {
        *inputs = g_app.default_inputs;
        *exponent = g_app.active_cfg.pow_exponent;
        return;
    }
    /* After a run: exactly the data the benchmark used, so results compare. */
    if (g_app.run) {
        *inputs = g_app.run->inputs;
        *exponent = g_app.run->config.pow_exponent;
        return;
    }
    *inputs = g_app.default_inputs;
    BenchConfig cfg;
    char err[160];
    *exponent = benchmark_page_read_config(&cfg, err, sizeof err) ? cfg.pow_exponent : BENCH_DEFAULT_EXPONENT;
}

static int read_index(void)
{
    char buf[32], *end;
    gui_get_text(g_index, buf, sizeof buf);
    long v = strtol(buf, &end, 10);
    if (end == buf || *end != '\0' || v < 0 || v > BENCH_ARRAY_SIZE - 1) {
        snprintf(g_sim_msg, sizeof g_sim_msg, "Sample index must be a whole number from 0 to 999.");
        g_sim_msg_error = 1;
        return -1;
    }
    return (int)v;
}

static void set_timer(int on)
{
    if (on) {
        SetTimer(g_page, TIMER_SIM, (UINT)(1100 - g_speed * 100), NULL);
        g_timer_on = 1;
    } else if (g_timer_on) {
        KillTimer(g_page, TIMER_SIM);
        g_timer_on = 0;
    }
}

static int sim_locked(void)
{
    /* Accurate mode: never animate while the benchmark is measuring. */
    return gui_is_running() && g_app.active_cfg.mode == MODE_ACCURATE;
}

static void select_op(OperationId op)
{
    g_sim_op = op;
    for (int i = 0; i < OP_COUNT; i++) gui_button_set_checked(g_op[i], i == (int)op);
}

static int build_trace(int play)
{
    const float *in;
    float ex;
    int idx = read_index();
    if (idx < 0) { set_timer(0); InvalidateRect(g_page, NULL, FALSE); return 0; }
    sim_source(&in, &ex);
    int ok = play ? player_start(&g_player, g_sim_op, idx, in, BENCH_ARRAY_SIZE, ex)
                  : player_prepare(&g_player, g_sim_op, idx, in, BENCH_ARRAY_SIZE, ex);
    if (!ok) {
        snprintf(g_sim_msg, sizeof g_sim_msg, "%s", g_player.trace.error);
        g_sim_msg_error = 1;
    } else {
        g_sim_msg[0] = '\0';
        g_sim_msg_error = 0;
    }
    set_timer(ok && g_player.playing);
    InvalidateRect(g_page, NULL, FALSE);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Painting                                                            */
/* ------------------------------------------------------------------ */
static void paint_status(HDC dc, const MonLayout *L)
{
    const Theme *t = theme();
    const BenchProgress *pr = &g_app.progress;
    char buf[160], b2[64];
    int running = gui_is_running();
    int have = running || g_app.status != STATUS_IDLE;

    RECT c = draw_panel(dc, &L->status, "Benchmark execution (real measurement on this CPU)");
    if (have && g_app.active_cfg.mode == MODE_LIVE_DEMO) {
        const char *w = "LIVE DEMONSTRATION MODE \xE2\x80\x93 measurements may include visualization interference";
        int bw = text_width(dc, w, FONT_SMALL_BOLD) + S(16);
        draw_badge(dc, L->cancel.left - S(12) - bw, L->status.top + S(13), w,
                   gui_blend(t->panel, t->warning, 60), t->warning);
    }

    int colw = (c.right - c.left) / 3;
    int kw = S(150), y = c.top;
    int x1 = c.left, x2 = c.left + colw, x3 = c.left + 2 * colw;

    y = draw_kv(dc, x1, y, kw, colw - S(10), "Status", gui_status_text(g_app.status), gui_status_color(g_app.status));
    if (have) snprintf(buf, sizeof buf, "%s%s", op_name(pr->op), pr->phase == PHASE_WARMUP && running ? " (warm-up)" : "");
    else snprintf(buf, sizeof buf, "\xE2\x80\x94");
    y = draw_kv(dc, x1, y, kw, colw - S(10), "Current operation", buf, t->text);
    if (have) snprintf(buf, sizeof buf, "%d / %d", pr->trial, g_app.active_cfg.trials);
    else snprintf(buf, sizeof buf, "\xE2\x80\x94");
    y = draw_kv(dc, x1, y, kw, colw - S(10), "Current trial", buf, t->text);
    if (have) snprintf(buf, sizeof buf, "%d / %d", pr->repetition, g_app.active_cfg.repetitions);
    else snprintf(buf, sizeof buf, "\xE2\x80\x94");
    draw_kv(dc, x1, y, kw, colw - S(10), "Current repetition", buf, t->text);

    y = c.top;
    if (have) snprintf(buf, sizeof buf, "%lld / %lld", pr->reps_done, pr->reps_total);
    else snprintf(buf, sizeof buf, "\xE2\x80\x94");
    y = draw_kv(dc, x2, y, kw, colw - S(10), "Completed repetitions", buf, t->text);
    if (have) snprintf(buf, sizeof buf, "%d / %d", pr->ops_completed, pr->op_total);
    else snprintf(buf, sizeof buf, "\xE2\x80\x94");
    y = draw_kv(dc, x2, y, kw, colw - S(10), "Operations completed", buf, t->text);
    y = draw_kv(dc, x2, y, kw, colw - S(10), "Mode", have ? mode_name(g_app.active_cfg.mode) : "\xE2\x80\x94",
                g_app.active_cfg.mode == MODE_LIVE_DEMO && have ? t->warning : t->text);
    draw_kv(dc, x2, y, kw, colw - S(10), "Batch size", "250 passes (timed)", t->text);

    /* big timers */
    y = c.top;
    draw_text_at(dc, x3, y, "SESSION ELAPSED (wall clock)", FONT_SMALL_BOLD, t->text_dim);
    results_format_time(g_app.session_elapsed, b2, sizeof b2);
    draw_text_at(dc, x3, y + S(16), have ? b2 : "\xE2\x80\x94", FONT_VALUE, t->text);
    draw_text_at(dc, x3, y + S(52), "CURRENT OPERATION COMPUTATION TIME", FONT_SMALL_BOLD, t->text_dim);
    results_format_time(pr->op_compute_seconds, b2, sizeof b2);
    draw_text_at(dc, x3, y + S(68), have ? b2 : "\xE2\x80\x94", FONT_VALUE, t->accent);

    /* progress bar */
    double frac = pr->reps_total > 0 ? (double)pr->reps_done / (double)pr->reps_total : 0.0;
    if (g_app.status == STATUS_COMPLETED) frac = 1.0;
    RECT pb = { c.left, c.bottom - S(16), c.right - S(70), c.bottom - S(4) };
    draw_progress(dc, &pb, frac, g_app.status == STATUS_COMPLETED ? t->success : t->accent);
    snprintf(buf, sizeof buf, "%.1f%%", frac * 100.0);
    RECT pt = { pb.right + S(8), c.bottom - S(22), c.right, c.bottom + S(2) };
    draw_text(dc, buf, &pt, DT_RIGHT | DT_VCENTER | DT_SINGLELINE, FONT_BODY_BOLD, t->text);
}

static int mdr_holds_instruction(void)
{
    for (int k = g_player.pos; k >= 1; k--) {
        const CpuStepInfo *s = &g_player.trace.entries[k - 1].info;
        if (s->changed & REG_MDR) return s->stage == STAGE_FETCH;
    }
    return 1;
}

static void reg_value_text(int i, const CpuRegs *r, char *main_txt, size_t n1, char *sub, size_t n2)
{
    char dis[48];
    sub[0] = '\0';
    switch (i) {
    case 0: snprintf(main_txt, n1, "0x%04X", (unsigned)r->pc); break;
    case 1: {
        snprintf(main_txt, n1, "0x%04X", (unsigned)r->mar);
        cpu_describe_address(r->mar, dis, sizeof dis);
        snprintf(sub, n2, "%s", dis);
        break;
    }
    case 2:
        snprintf(main_txt, n1, "0x%08X", (unsigned)r->mdr);
        if (g_player.pos == 0) break;
        if (mdr_holds_instruction()) { cpu_disassemble(r->mdr, dis, sizeof dis); snprintf(sub, n2, "instruction: %s", dis); }
        else snprintf(sub, n2, "as float: %.7g", (double)cpu_bits_to_float(r->mdr));
        break;
    case 3:
        snprintf(main_txt, n1, "0x%08X", (unsigned)r->ir);
        if (g_player.pos > 0 && r->ir) { cpu_disassemble(r->ir, dis, sizeof dis); snprintf(sub, n2, "%s", dis); }
        break;
    default:
        snprintf(main_txt, n1, "%.7g", (double)r->acc);
        snprintf(sub, n2, "bits 0x%08X", (unsigned)cpu_float_to_bits(r->acc));
        break;
    }
}

static void paint_cards(HDC dc, const MonLayout *L)
{
    const Theme *t = theme();
    const TraceEntry *e = player_current(&g_player);
    CpuRegs now, before;
    cpu_trace_regs_at(&g_player.trace, g_player.loaded ? g_player.pos : 0, &now);
    before = e ? e->info.before : now;
    unsigned changed = e ? e->info.changed : 0;

    for (int i = 0; i < 5; i++) {
        const RECT *r = &L->cards[i];
        int hi = (changed & k_reg_bits[i]) != 0;
        draw_round(dc, r, hi ? t->reg_tint[i] : t->panel_alt, hi ? t->reg[i] : t->border, S(10));
        if (hi) {
            RECT inner = *r;
            InflateRect(&inner, -1, -1);
            HBRUSH nb = (HBRUSH)GetStockObject(NULL_BRUSH);
            HPEN pen = CreatePen(PS_SOLID, S(2), t->reg[i]);
            HGDIOBJ ob = SelectObject(dc, nb), op = SelectObject(dc, pen);
            RoundRect(dc, inner.left, inner.top, inner.right, inner.bottom, S(10), S(10));
            SelectObject(dc, ob); SelectObject(dc, op);
            DeleteObject(pen);
        }
        int x = r->left + S(12), y = r->top + S(8);
        draw_text_at(dc, x, y, k_reg_names[i], FONT_SUBHEADING, t->reg[i]);
        int nw = text_width(dc, k_reg_names[i], FONT_SUBHEADING);
        RECT fr = { x + nw + S(8), y + S(2), r->right - S(8), y + S(20) };
        draw_text(dc, k_reg_full[i], &fr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_SMALL, t->text_dim);
        if (hi) {
            const char *u = "UPDATED";
            int uw = text_width(dc, u, FONT_SMALL_BOLD) + S(14);
            draw_badge(dc, r->right - S(8) - uw, r->bottom - S(26), u, t->reg[i], t->on_accent);
        }

        char v[48], sub[64];
        reg_value_text(i, &now, v, sizeof v, sub, sizeof sub);
        draw_text_at(dc, x, y + S(26), v, FONT_MONO_LARGE, t->text);
        RECT sr = { x, y + S(50), r->right - S(8), y + S(66) };
        draw_text(dc, sub, &sr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_SMALL, t->text_dim);

        char pv[96];
        if (hi) {
            char pm[48], ps[64];
            reg_value_text(i, &before, pm, sizeof pm, ps, sizeof ps);
            snprintf(pv, sizeof pv, "Previous: %s", pm);
        } else {
            snprintf(pv, sizeof pv, "%s", g_player.pos > 0 ? "Unchanged this step" : "Reset value");
        }
        RECT pr = { x, y + S(70), r->right - S(8), y + S(86) };
        draw_text(dc, pv, &pr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_SMALL_BOLD, hi ? t->reg[i] : t->text_dim);
        RECT dr = { x, r->bottom - S(24), r->right - S(8) - (hi ? S(76) : 0), r->bottom - S(6) };
        draw_text(dc, k_reg_desc[i], &dr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_SMALL, t->text_dim);
    }
}

static void paint_details(HDC dc, const MonLayout *L)
{
    const Theme *t = theme();
    const TraceEntry *e = player_current(&g_player);
    const CpuTrace *tr = &g_player.trace;
    char buf[200];
    RECT r = L->details;
    draw_round(dc, &r, t->panel_alt, t->border, S(10));
    RECT c = r;
    InflateRect(&c, -S(12), -S(8));

    if (sim_locked()) {
        draw_text(dc, "Accurate Benchmark Mode is measuring.\n\nThe educational simulator is intentionally idle so it "
                      "cannot disturb the measurement. A trace for the selected operation will be prepared "
                      "automatically when the run finishes.",
                  &c, DT_LEFT | DT_WORDBREAK, FONT_BODY, t->text_dim);
        return;
    }
    if (!g_player.loaded) {
        draw_text(dc, g_sim_msg[0] ? g_sim_msg :
                  "Choose an operation and an element index (0\xE2\x80\x93" "999), then press Start Trace or Step Forward "
                  "to follow the simplified fetch \xE2\x86\x92 decode \xE2\x86\x92 operand fetch \xE2\x86\x92 execute "
                  "\xE2\x86\x92 store sequence of the simulated processor.",
                  &c, DT_LEFT | DT_WORDBREAK, FONT_BODY, g_sim_msg_error ? t->danger : t->text_dim);
        return;
    }

    int colw = (c.right - c.left) / 2, kw = S(118), y = c.top;
    snprintf(buf, sizeof buf, "%s (%s)", op_name(tr->op), op_short_name(tr->op));
    y = draw_kv(dc, c.left, y, kw, colw - S(8), "Operation", buf, t->text);
    snprintf(buf, sizeof buf, "%d", tr->index);
    y = draw_kv(dc, c.left, y, kw, colw - S(8), "Sample element", buf, t->text);
    y = draw_kv(dc, c.left, y, kw, colw - S(8), "Instruction", e ? e->instruction : "\xE2\x80\x94", t->text);
    y = draw_kv(dc, c.left, y, kw, colw - S(8), "Phase", e ? cpu_stage_name(e->info.stage) : "RESET", t->accent);

    int x2 = c.left + colw;
    int y2 = c.top;
    y2 = draw_kv(dc, x2, y2, kw, colw, "Micro-operation", e ? e->info.micro_op : "Registers cleared", t->accent);
    if (e && e->info.mem_valid) {
        char where[32];
        cpu_describe_address(e->info.mem_addr, where, sizeof where);
        snprintf(buf, sizeof buf, "0x%04X  (%s)", (unsigned)e->info.mem_addr, where);
    } else snprintf(buf, sizeof buf, "\xE2\x80\x94");
    y2 = draw_kv(dc, x2, y2, kw, colw, "Memory address", buf, t->text);
    snprintf(buf, sizeof buf, "A[%d] = %.7g   @0x%04X", tr->index, (double)tr->input_value,
             (unsigned)(VM_INPUT_BASE + (unsigned)tr->index * 4u));
    y2 = draw_kv(dc, x2, y2, kw, colw, "Input value", buf, t->text);
    if (e && e->output_valid)
        snprintf(buf, sizeof buf, "B[%d] = %.7g   @0x%04X", tr->index, (double)e->output_value,
                 (unsigned)(VM_OUTPUT_BASE + (unsigned)tr->index * 4u));
    else snprintf(buf, sizeof buf, "not stored yet");
    draw_kv(dc, x2, y2, kw, colw, "Output value", buf, e && e->output_valid ? t->success : t->text_dim);

    y += S(4);
    snprintf(buf, sizeof buf, "%s: %d / %d   (educational steps \xE2\x80\x93 not hardware clock cycles)",
             SIM_STEP_COUNTER_LABEL, g_player.pos, tr->count);
    draw_text_at(dc, c.left, y, buf, FONT_SMALL_BOLD, t->text);
    y += S(20);

    /* comparison with the real benchmark */
    const BenchRun *run = g_app.run;
    if (run && run->ops[tr->op].measured && !gui_is_running() && run->config.pow_exponent == tr->exponent) {
        float bv = run->ops[tr->op].outputs[tr->index];
        double scale = fabs((double)bv) > 1.0 ? fabs((double)bv) : 1.0;
        double diff = fabs((double)tr->sim_output - (double)bv) / scale;
        snprintf(buf, sizeof buf, "Benchmark array2[%d] = %.7g  \xE2\x80\x94  simulated result %.7g  \xE2\x80\x94  %s",
                 tr->index, (double)bv, (double)tr->sim_output, diff <= 1e-6 ? "MATCH" : "MISMATCH");
        draw_text_at(dc, c.left, y, buf, FONT_SMALL_BOLD, diff <= 1e-6 ? t->success : t->danger);
    } else {
        snprintf(buf, sizeof buf, "No benchmark output for %s yet \xE2\x80\x94 run the benchmark to compare (simulated result %.7g).",
                 op_name(tr->op), (double)tr->sim_output);
        draw_text_at(dc, c.left, y, buf, FONT_SMALL, t->text_dim);
    }
    y += S(22);
    RECT er = { c.left, y, c.right, c.bottom };
    draw_text(dc, e ? e->info.explanation : "Reset state: PC points to the first instruction at 0x0000; all other registers are zero.",
              &er, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS, FONT_BODY, t->text);
}

static void paint_program(HDC dc, const MonLayout *L)
{
    const Theme *t = theme();
    RECT r = L->program;
    draw_round(dc, &r, t->panel_alt, t->border, S(10));
    RECT c = r;
    InflateRect(&c, -S(12), -S(8));
    const TraceEntry *e = player_current(&g_player);
    char buf[128];

    draw_text_at(dc, c.left, c.top, "VIRTUAL INSTRUCTION MEMORY", FONT_SMALL_BOLD, t->text_dim);
    int y = c.top + S(20);
    int lh = font_height(dc, FONT_MONO) + S(5);
    CpuRegs now;
    cpu_trace_regs_at(&g_player.trace, g_player.pos, &now);
    for (int k = 0; k < 4; k++) {
        uint32_t addr = VM_INSTR_BASE + (uint32_t)k * 4u;
        uint32_t w = g_player.loaded ? g_player.trace.program[k] : 0;
        char dis[48];
        if (g_player.loaded) cpu_disassemble(w, dis, sizeof dis); else snprintf(dis, sizeof dis, "\xE2\x80\x94");
        int executing = e && e->info.instr_addr == addr && e->info.stage != STAGE_FETCH;
        int fetching = e && e->info.instr_addr == addr && e->info.stage == STAGE_FETCH;
        if (executing || fetching) {
            RECT hl = { c.left - S(4), y - S(1), c.right, y + lh - S(2) };
            draw_round(dc, &hl, gui_blend(t->panel_alt, t->accent, 60), t->accent, S(6));
        }
        snprintf(buf, sizeof buf, "0x%04X  %08X  %s", (unsigned)addr, (unsigned)w, dis);
        draw_text_at(dc, c.left, y, buf, FONT_MONO, t->text);
        if (g_player.loaded && now.pc == addr && g_player.pos > 0) {
            int bw = text_width(dc, "PC", FONT_SMALL_BOLD) + S(14);
            draw_badge(dc, c.right - bw, y, "PC", t->reg[0], t->on_accent);
        }
        y += lh;
    }

    /* stage pipeline */
    y += S(8);
    static const CpuStage stages[6] = { STAGE_FETCH, STAGE_DECODE, STAGE_OPERAND, STAGE_EXECUTE, STAGE_STORE, STAGE_COMPLETE };
    static const char *const short_names[6] = { "FETCH", "DECODE", "OPERAND", "EXECUTE", "STORE", "DONE" };
    int x = c.left;
    for (int i = 0; i < 6; i++) {
        int active = e && e->info.stage == stages[i];
        int bw = draw_badge(dc, x, y, short_names[i], active ? t->accent : t->panel, active ? t->on_accent : t->text_dim);
        x += bw + S(4);
    }
    y += S(28);
    RECT mr = { c.left, y, c.right, c.bottom };
    draw_text(dc, "Memory map: instructions 0x0000 \xC2\xB7 input A[] 0x1000 \xC2\xB7 output B[] 0x2000 \xC2\xB7 "
                  "constants 0x3000 (CONSTANT_5) / 0x3004 (EXPONENT). Format: opcode[31:24] | address[23:0].",
              &mr, DT_LEFT | DT_WORDBREAK, FONT_SMALL, t->text_dim);
}

static void paint(HDC dc, const RECT *rc)
{
    const Theme *t = theme();
    MonLayout L = layout(rc);
    char buf[64];
    paint_status(dc, &L);

    draw_panel(dc, &L.sim, "Educational CPU Register Simulator");
    const char *note = "SIMULATED TEACHING PROCESSOR \xE2\x80\x93 not the physical CPU's internal registers";
    int nw = text_width(dc, note, FONT_SMALL_BOLD) + S(16);
    draw_badge(dc, L.sim.right - S(14) - nw, L.sim.top + S(12), note, gui_blend(t->panel, t->reg[0], 60), t->reg[0]);

    int lh = font_height(dc, FONT_BODY);
    int cy = L.row1_y + (S(32) - lh) / 2;
    draw_text_at(dc, L.index_label_x, cy, "Element index", FONT_BODY, t->text_dim);
    gui_draw_input_box(dc, &L.index_box);
    draw_text_at(dc, L.speed_label_x, cy, "Speed", FONT_BODY, t->text_dim);
    snprintf(buf, sizeof buf, "%d", g_speed);
    draw_text(dc, buf, &L.speed_text, DT_CENTER | DT_VCENTER | DT_SINGLELINE, FONT_BODY_BOLD, t->text);

    if (g_sim_msg[0] && g_player.loaded) {
        RECT mr = { L.btn[5].right + S(16), L.btn[5].top, L.sim.right - S(14), L.btn[5].bottom };
        draw_text(dc, g_sim_msg, &mr, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS, FONT_SMALL_BOLD,
                  g_sim_msg_error ? t->danger : t->text_dim);
    } else if (g_player.loaded) {
        RECT mr = { L.btn[5].right + S(16), L.btn[5].top, L.sim.right - S(14), L.btn[5].bottom };
        snprintf(buf, sizeof buf, "%s", g_player.playing ? "Playing\xE2\x80\xA6" : player_finished(&g_player) ? "Finished" : "Paused");
        draw_text(dc, buf, &mr, DT_LEFT | DT_VCENTER | DT_SINGLELINE, FONT_SMALL_BOLD, t->text_dim);
    }

    paint_cards(dc, &L);
    paint_details(dc, &L);
    paint_program(dc, &L);
}

/* ------------------------------------------------------------------ */
static void update_enabled(void)
{
    int lock = sim_locked();
    for (int i = 0; i < OP_COUNT; i++) EnableWindow(g_op[i], !lock);
    EnableWindow(g_index, !lock);
    EnableWindow(g_start, !lock);
    EnableWindow(g_pause, !lock && g_player.playing);
    EnableWindow(g_resume, !lock && g_player.loaded && !g_player.playing && !player_finished(&g_player));
    EnableWindow(g_step, !lock && (!g_player.loaded || !player_finished(&g_player)));
    EnableWindow(g_reset, !lock);
    EnableWindow(g_replay, !lock && g_player.loaded);
    EnableWindow(g_slower, g_speed > 1);
    EnableWindow(g_faster, g_speed < 10);
    EnableWindow(g_cancel, gui_is_running() && g_app.status != STATUS_CANCELLING);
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
        g_L = layout(&rc);
        for (int i = 0; i < OP_COUNT; i++) gui_move(g_op[i], &g_L.ops[i]);
        gui_place_edit(g_index, &g_L.index_box);
        HWND btns[6] = { g_start, g_pause, g_resume, g_step, g_reset, g_replay };
        for (int i = 0; i < 6; i++) gui_move(btns[i], &g_L.btn[i]);
        gui_move(g_slower, &g_L.slower);
        gui_move(g_faster, &g_L.faster);
        gui_move(g_cancel, &g_L.cancel);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_PAINT:
        gui_paint_buffered(h, paint);
        return 0;
    case WM_TIMER:
        if (wp == TIMER_SIM) {
            if (!player_tick(&g_player)) {
                if (gui_is_running() && g_app.active_cfg.mode == MODE_LIVE_DEMO && player_finished(&g_player)) {
                    player_replay(&g_player);           /* loop while the live demo runs */
                } else {
                    set_timer(0);
                }
            }
            update_enabled();
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(wp);
        if (id >= ID_MON_OP_BASE && id < ID_MON_OP_BASE + OP_COUNT) {
            select_op((OperationId)(id - ID_MON_OP_BASE));
            build_trace(0);
        } else if (id == ID_MON_START) {
            build_trace(1);
        } else if (id == ID_MON_PAUSE) {
            player_pause(&g_player); set_timer(0);
        } else if (id == ID_MON_RESUME) {
            player_resume(&g_player); set_timer(g_player.playing);
        } else if (id == ID_MON_STEP) {
            if (!g_player.loaded) build_trace(0);
            player_step(&g_player); set_timer(0);
        } else if (id == ID_MON_RESET) {
            build_trace(0);
        } else if (id == ID_MON_REPLAY) {
            player_replay(&g_player); set_timer(g_player.playing);
        } else if (id == ID_MON_SPEED_DOWN || id == ID_MON_SPEED_UP) {
            g_speed += (id == ID_MON_SPEED_UP) ? 1 : -1;
            if (g_speed < 1) g_speed = 1;
            if (g_speed > 10) g_speed = 10;
            if (g_timer_on) set_timer(1);
        } else if (id == ID_MON_CANCEL) {
            gui_cancel_benchmark();
        } else if (id == ID_MON_INDEX) {
            return 0;
        }
        update_enabled();
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    default:
        break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

HWND monitor_create(HWND parent)
{
    gui_register_page(g_app.hinst, L"CPA_Monitor", proc);
    g_page = gui_create_page(parent, L"CPA_Monitor");
    if (!g_page) return NULL;
    player_init(&g_player);
    for (int i = 0; i < OP_COUNT; i++)
        g_op[i] = gui_button(g_page, ID_MON_OP_BASE + i, op_short_name((OperationId)i), BTN_SEGMENT);
    select_op(OP_ADD);
    g_index = gui_edit(g_page, ID_MON_INDEX, "0", ES_NUMBER);
    g_start = gui_button(g_page, ID_MON_START, "Start Trace", BTN_PRIMARY);
    g_pause = gui_button(g_page, ID_MON_PAUSE, "Pause", BTN_NORMAL);
    g_resume = gui_button(g_page, ID_MON_RESUME, "Resume", BTN_NORMAL);
    g_step = gui_button(g_page, ID_MON_STEP, "Step Forward", BTN_NORMAL);
    g_reset = gui_button(g_page, ID_MON_RESET, "Reset", BTN_NORMAL);
    g_replay = gui_button(g_page, ID_MON_REPLAY, "Replay", BTN_NORMAL);
    g_slower = gui_button(g_page, ID_MON_SPEED_DOWN, "\xE2\x88\x92", BTN_NORMAL);
    g_faster = gui_button(g_page, ID_MON_SPEED_UP, "+", BTN_NORMAL);
    g_cancel = gui_button(g_page, ID_MON_CANCEL, "Cancel run", BTN_DANGER);
    update_enabled();
    return g_page;
}

void monitor_refresh(void)
{
    if (!g_page) return;
    update_enabled();
    InvalidateRect(g_page, NULL, FALSE);
}

void monitor_refresh_status(void)
{
    if (!g_page) return;
    InvalidateRect(g_page, &g_L.status, FALSE);
}

void monitor_on_run_started(void)
{
    g_sim_msg[0] = '\0';
    g_sim_msg_error = 0;
    if (g_app.active_cfg.mode == MODE_ACCURATE) {
        player_pause(&g_player);
        set_timer(0);
    } else {
        /* live demo: animate the first selected operation */
        for (int op = 0; op < OP_COUNT; op++)
            if (g_app.active_cfg.op_mask & OP_MASK(op)) { select_op((OperationId)op); break; }
        build_trace(1);
    }
    update_enabled();
    InvalidateRect(g_page, NULL, FALSE);
}

void monitor_on_progress(void)
{
    if (!g_page) return;
    if (g_app.active_cfg.mode == MODE_LIVE_DEMO && g_app.progress.op != g_sim_op &&
        g_app.progress.phase != PHASE_PREPARING) {
        select_op(g_app.progress.op);    /* follow the operation being measured */
        build_trace(1);
    }
    update_enabled();
    InvalidateRect(g_page, &g_L.status, FALSE);
}

void monitor_on_run_finished(void)
{
    if (!g_page) return;
    set_timer(0);
    if (g_app.run && g_app.run->order_count > 0) {
        if (!g_app.run->ops[g_sim_op].measured)
            select_op((OperationId)g_app.run->order[g_app.run->order_count - 1]);
        if (build_trace(0)) {
            snprintf(g_sim_msg, sizeof g_sim_msg, "Trace prepared automatically for %s \xE2\x80\x94 press Start Trace or Step Forward.",
                     op_name(g_sim_op));
            g_sim_msg_error = 0;
        }
    }
    update_enabled();
    InvalidateRect(g_page, NULL, FALSE);
}
