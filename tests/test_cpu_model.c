/*
 * test_cpu_model.c - Tests for the educational register simulator.
 *
 * Verifies every register transfer of the fetch / decode / operand-fetch /
 * execute / store sequence, the results of all seven operations against the
 * real benchmark functions, and the playback controls.
 */
#include <string.h>

#include "test_common.h"
#include "../src/cpu_simulator/cpu_model.h"
#include "../src/cpu_simulator/cpu_trace.h"
#include "../src/benchmark/benchmark.h"
#include "../src/benchmark/benchmark_ops.h"

static float inputs[BENCH_ARRAY_SIZE];
static float bench_out[BENCH_ARRAY_SIZE];

static void test_encoding(void)
{
    printf("[encoding] instruction format\n");
    uint32_t w = VM_ENCODE(VOP_LOAD, 0x100C);
    CHECK(w == 0x0100100Cu, "LOAD 0x100C encodes to 0x0100100C (got 0x%08X)", (unsigned)w);
    CHECK(VM_OPCODE(w) == VOP_LOAD && VM_OPERAND(w) == 0x100C, "decode fields");
    char buf[48];
    cpu_disassemble(w, buf, sizeof buf);
    CHECK(strcmp(buf, "LOAD A[3]") == 0, "disassembly '%s'", buf);
    cpu_disassemble(VM_ENCODE(VOP_ADD, VM_ADDR_CONST5), buf, sizeof buf);
    CHECK(strcmp(buf, "ADD CONSTANT_5") == 0, "disassembly '%s'", buf);
    cpu_disassemble(VM_ENCODE(VOP_POW, VM_ADDR_EXPONENT), buf, sizeof buf);
    CHECK(strcmp(buf, "POW EXPONENT") == 0, "disassembly '%s'", buf);
    float f = 3.5f;
    CHECK(cpu_float_to_bits(f) == 0x40600000u, "3.5f bits");
    CHECK(cpu_bits_to_float(0x40A00000u) == 5.0f, "5.0f from bits");
}

static void test_register_transfers(void)
{
    static CpuModel cpu;
    CpuStepInfo s;
    const int idx = 3;
    printf("[registers] step-by-step transfers for ADD on A[3]\n");

    cpu_init(&cpu, inputs, BENCH_ARRAY_SIZE, 2.0f);
    CHECK(cpu_load_program(&cpu, OP_ADD, idx) == 4, "program has 4 instructions");
    CHECK(cpu.regs.pc == 0x0000, "1. PC starts at instruction base 0x0000");

    /* FETCH of instruction 0 */
    cpu_step(&cpu, &s);
    CHECK(s.stage == STAGE_FETCH && s.changed == REG_MAR && cpu.regs.mar == 0x0000, "MAR <- PC");
    cpu_step(&cpu, &s);
    CHECK(s.changed == REG_MDR && cpu.regs.mdr == VM_ENCODE(VOP_LOAD, 0x1000 + idx * 4),
          "4. MDR holds raw instruction word 0x%08X", (unsigned)cpu.regs.mdr);
    cpu_step(&cpu, &s);
    CHECK(s.changed == REG_IR && cpu.regs.ir == cpu.regs.mdr, "5. IR <- MDR");
    cpu_step(&cpu, &s);
    CHECK(s.changed == REG_PC && cpu.regs.pc == 0x0004, "2. PC advances by 4");
    cpu_step(&cpu, &s);
    CHECK(s.stage == STAGE_DECODE && s.changed == 0 && strstr(s.micro_op, "LOAD"), "5. decode LOAD");

    /* LOAD A[3] */
    cpu_step(&cpu, &s);
    CHECK(s.stage == STAGE_OPERAND && cpu.regs.mar == 0x1000 + idx * 4, "3. MAR = INPUT_BASE + 3*4 = 0x100C");
    cpu_step(&cpu, &s);
    CHECK(cpu.regs.mdr == cpu_float_to_bits(inputs[idx]), "4. MDR holds raw input bits");
    cpu_step(&cpu, &s);
    CHECK(s.changed == REG_ACC && cpu.regs.acc == inputs[idx], "6. ACC receives input %g", (double)inputs[idx]);

    /* FETCH + DECODE of ADD */
    for (int k = 0; k < 4; k++) cpu_step(&cpu, &s);
    CHECK(cpu.regs.pc == 0x0008 && VM_OPCODE(cpu.regs.ir) == VOP_ADD, "ADD fetched, PC = 0x0008");
    cpu_step(&cpu, &s);
    CHECK(s.stage == STAGE_DECODE, "decode ADD");
    cpu_step(&cpu, &s);
    CHECK(cpu.regs.mar == VM_ADDR_CONST5, "MAR <- CONSTANT_5 address 0x3000");
    cpu_step(&cpu, &s);
    CHECK(cpu_bits_to_float(cpu.regs.mdr) == 5.0f, "MDR <- 5.0f from data memory");
    cpu_step(&cpu, &s);
    CHECK(s.stage == STAGE_EXECUTE && cpu.regs.acc == inputs[idx] + 5.0f && s.before.acc == inputs[idx],
          "ACC <- ACC + operand (previous ACC kept in step info)");

    /* FETCH + DECODE of STORE */
    for (int k = 0; k < 5; k++) cpu_step(&cpu, &s);
    cpu_step(&cpu, &s);
    CHECK(s.stage == STAGE_STORE && cpu.regs.mar == 0x2000 + idx * 4, "MAR <- OUTPUT_BASE + 3*4 = 0x200C");
    cpu_step(&cpu, &s);
    CHECK(cpu.regs.mdr == cpu_float_to_bits(cpu.regs.acc), "MDR <- FloatToBits(ACC)");
    cpu_step(&cpu, &s);
    int ok;
    CHECK(s.changed == REG_MEM && cpu_mem_read(&cpu, 0x2000 + idx * 4, &ok) == cpu_float_to_bits(inputs[idx] + 5.0f),
          "8. STORE writes result to virtual output memory");

    /* HALT */
    for (int k = 0; k < 5; k++) cpu_step(&cpu, &s);
    cpu_step(&cpu, &s);
    CHECK(s.stage == STAGE_COMPLETE && cpu.halted, "HALT completes");
    CHECK(cpu_step(&cpu, &s) == 0, "no steps after HALT");
    CHECK(cpu.steps == 30, "30 simulated steps for ADD (got %d)", cpu.steps);
}

static void test_all_ops_match_benchmark(void)
{
    static CpuTrace t;
    const int samples[] = { 0, 1, 3, 499, 998, 999 };
    const float exps[] = { 2.0f, -4.0f, 0.5f, 4.0f };
    printf("[simulator] 7. & 9. all seven operations vs real benchmark output\n");
    for (int op = 0; op < OP_COUNT; op++) {
        for (int e = 0; e < 4; e++) {
            float ex = exps[e];
            if (op != OP_POW && e > 0) break;
            op_function((OperationId)op)(inputs, bench_out, ex);
            for (unsigned k = 0; k < sizeof samples / sizeof samples[0]; k++) {
                int i = samples[k];
                int ok = cpu_trace_build(&t, (OperationId)op, i, inputs, BENCH_ARRAY_SIZE, ex);
                CHECK(ok && t.completed, "%s trace builds (%s)", op_name(op), t.error);
                double scale = fabs(bench_out[i]) > 1.0 ? fabs(bench_out[i]) : 1.0;
                CHECK(fabs((double)t.sim_output - (double)bench_out[i]) / scale <= 1e-6,
                      "%s[%d] exp %g: sim %.9g vs bench %.9g", op_name(op), i, (double)ex,
                      (double)t.sim_output, (double)bench_out[i]);
            }
        }
    }
    /* unary ops need fewer steps than binary ops */
    cpu_trace_build(&t, OP_LOG, 0, inputs, BENCH_ARRAY_SIZE, 2.0f);
    CHECK(t.count == 28, "LOG trace has 28 steps (got %d)", t.count);
    cpu_trace_build(&t, OP_POW, 0, inputs, BENCH_ARRAY_SIZE, 2.0f);
    CHECK(t.count == 30, "POW trace has 30 steps (got %d)", t.count);
    CHECK(VM_OPERAND(t.program[1]) == VM_ADDR_EXPONENT, "POW reads exponent from virtual data memory");
    CHECK(!cpu_trace_build(&t, OP_ADD, 1000, inputs, BENCH_ARRAY_SIZE, 2.0f), "index 1000 rejected");
    CHECK(!cpu_trace_build(&t, OP_ADD, -1, inputs, BENCH_ARRAY_SIZE, 2.0f), "index -1 rejected");
}

static void test_change_masks(void)
{
    static CpuTrace t;
    printf("[simulator] 14. change masks used for highlighting\n");
    cpu_trace_build(&t, OP_DIV, 42, inputs, BENCH_ARRAY_SIZE, 2.0f);
    int consistent = 1;
    for (int k = 0; k < t.count; k++) {
        const CpuStepInfo *s = &t.entries[k].info;
        unsigned diff = 0;
        if (s->before.pc != s->after.pc) diff |= REG_PC;
        if (s->before.mar != s->after.mar) diff |= REG_MAR;
        if (s->before.mdr != s->after.mdr) diff |= REG_MDR;
        if (s->before.ir != s->after.ir) diff |= REG_IR;
        if (memcmp(&s->before.acc, &s->after.acc, sizeof(float)) != 0) diff |= REG_ACC;
        /* a register may be re-written with the same value; it must be flagged though */
        if ((diff & ~s->changed) != 0) consistent = 0;
    }
    CHECK(consistent, "every value change is flagged in the change mask");
}

static void test_player(void)
{
    static TracePlayer p;
    printf("[player] 10-13. step / pause / resume / reset / replay\n");
    player_init(&p);
    CHECK(!player_step(&p), "step without trace does nothing");
    CHECK(player_prepare(&p, OP_MUL, 7, inputs, BENCH_ARRAY_SIZE, 2.0f) && p.pos == 0 && !p.playing, "prepare paused at reset");
    CHECK(player_current(&p) == NULL, "no current entry at reset");
    CHECK(player_step(&p) && p.pos == 1 && !p.playing, "10. Step Forward advances one step");
    CHECK(strstr(player_current(&p)->info.micro_op, "MAR") != NULL, "first step is MAR <- PC");
    player_resume(&p);
    CHECK(p.playing, "11. Resume starts playback");
    CHECK(player_tick(&p) && p.pos == 2, "tick advances while playing");
    player_pause(&p);
    CHECK(!p.playing && !player_tick(&p) && p.pos == 2, "11. Pause stops playback");
    player_resume(&p);
    while (player_tick(&p)) {}
    CHECK(player_finished(&p) && !p.playing && p.pos == p.trace.count, "playback stops at end");
    player_resume(&p);
    CHECK(!p.playing, "resume at end does nothing");
    player_reset(&p);
    CHECK(p.pos == 0 && !p.playing, "12. Reset returns to reset state");
    CpuRegs r;
    cpu_trace_regs_at(&p.trace, 0, &r);
    CHECK(r.pc == 0 && r.mar == 0 && r.mdr == 0 && r.ir == 0 && r.acc == 0.0f, "reset registers are zero");
    player_replay(&p);
    CHECK(p.pos == 0 && p.playing, "13. Replay restarts from reset and plays");
    int n = 0;
    while (player_tick(&p)) n++;
    CHECK(n == p.trace.count, "replay visits every step (%d)", n);
    CHECK(fabs((double)p.trace.sim_output - (double)(inputs[7] * 5.0f)) < 1e-6, "replayed result correct");
    CHECK(player_start(&p, OP_SQRT, 999, inputs, BENCH_ARRAY_SIZE, 2.0f) && p.playing && p.pos == 0, "Start Trace plays from reset");
}

static void test_label(void)
{
    printf("[label] 15. step counter is not called clock cycles\n");
    CHECK(strstr(SIM_STEP_COUNTER_LABEL, "cycle") == NULL && strstr(SIM_STEP_COUNTER_LABEL, "Cycle") == NULL,
          "label '%s'", SIM_STEP_COUNTER_LABEL);
}

int main(void)
{
    bench_generate_inputs(inputs, BENCH_ARRAY_SIZE);
    test_encoding();
    test_register_transfers();
    test_all_ops_match_benchmark();
    test_change_masks();
    test_player();
    test_label();
    return TEST_SUMMARY("test_cpu_model");
}
