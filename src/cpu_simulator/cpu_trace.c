/*
 * cpu_trace.c - Runs the educational CPU to completion and records every
 *               register-transfer step.
 */
#include "cpu_trace.h"

#include <stdio.h>
#include <string.h>

int cpu_trace_build(CpuTrace *t, OperationId op, int index,
                    const float *inputs, int n, float exponent)
{
    static CpuModel cpu;   /* ~8 KB; static keeps it off the GUI thread stack */
    memset(t, 0, sizeof(*t));
    t->op = op;
    t->index = index;
    t->exponent = exponent;

    if (!inputs || index < 0 || index >= n || index >= VM_DATA_WORDS) {
        snprintf(t->error, sizeof t->error, "Sample index must be between 0 and %d.", VM_DATA_WORDS - 1);
        return 0;
    }
    cpu_init(&cpu, inputs, n, exponent);
    t->program_len = cpu_load_program(&cpu, op, index);
    if (t->program_len == 0) {
        snprintf(t->error, sizeof t->error, "Invalid operation.");
        return 0;
    }
    memcpy(t->program, cpu.imem, sizeof t->program);
    t->input_value = inputs[index];

    uint32_t out_addr = VM_OUTPUT_BASE + (uint32_t)index * 4u;
    int out_valid = 0;
    float out_val = 0.0f;

    while (!cpu.halted && t->count < TRACE_MAX_STEPS) {
        TraceEntry *e = &t->entries[t->count];
        if (!cpu_step(&cpu, &e->info)) break;
        e->step_no = t->count + 1;
        /* the instruction being executed is the word at instr_addr */
        {
            int ok;
            uint32_t w = cpu_mem_read(&cpu, e->info.instr_addr, &ok);
            if (ok) cpu_disassemble(w, e->instruction, sizeof e->instruction);
            else snprintf(e->instruction, sizeof e->instruction, "?");
        }
        if ((e->info.changed & REG_MEM) && e->info.mem_addr == out_addr) {
            int ok;
            out_val = cpu_bits_to_float(cpu_mem_read(&cpu, out_addr, &ok));
            out_valid = 1;
        }
        e->output_value = out_val;
        e->output_valid = out_valid;
        t->count++;
    }

    t->completed = cpu.halted && !cpu.faulted;
    t->sim_output = out_val;
    if (cpu.faulted) {
        snprintf(t->error, sizeof t->error, "Simulation fault: %s", cpu.fault_msg);
        return 0;
    }
    if (!t->completed) {
        snprintf(t->error, sizeof t->error, "Trace exceeded %d steps.", TRACE_MAX_STEPS);
        return 0;
    }
    t->ok = 1;
    return 1;
}

void cpu_trace_regs_at(const CpuTrace *t, int pos, CpuRegs *out)
{
    if (!t || pos <= 0 || t->count == 0) {
        memset(out, 0, sizeof(*out));
        out->pc = VM_INSTR_BASE;
        return;
    }
    if (pos > t->count) pos = t->count;
    *out = t->entries[pos - 1].info.after;
}

/* ------------------------------------------------------------------ */
/* Playback controller                                                 */
/* ------------------------------------------------------------------ */
void player_init(TracePlayer *p)
{
    memset(p, 0, sizeof(*p));
}

int player_prepare(TracePlayer *p, OperationId op, int index,
                   const float *inputs, int n, float exponent)
{
    p->playing = 0;
    p->pos = 0;
    p->loaded = cpu_trace_build(&p->trace, op, index, inputs, n, exponent);
    return p->loaded;
}

int player_start(TracePlayer *p, OperationId op, int index,
                 const float *inputs, int n, float exponent)
{
    if (!player_prepare(p, op, index, inputs, n, exponent)) return 0;
    p->playing = 1;
    return 1;
}

void player_pause(TracePlayer *p) { p->playing = 0; }

void player_resume(TracePlayer *p)
{
    if (p->loaded && p->pos < p->trace.count) p->playing = 1;
}

int player_step(TracePlayer *p)
{
    p->playing = 0;
    if (!p->loaded || p->pos >= p->trace.count) return 0;
    p->pos++;
    return 1;
}

void player_reset(TracePlayer *p)
{
    p->playing = 0;
    p->pos = 0;
}

void player_replay(TracePlayer *p)
{
    p->pos = 0;
    p->playing = p->loaded;
}

int player_tick(TracePlayer *p)
{
    if (!p->playing || !p->loaded) return 0;
    if (p->pos >= p->trace.count) { p->playing = 0; return 0; }
    p->pos++;
    if (p->pos >= p->trace.count) p->playing = 0;
    return 1;
}

int player_finished(const TracePlayer *p)
{
    return p->loaded && p->pos >= p->trace.count;
}

const TraceEntry *player_current(const TracePlayer *p)
{
    if (!p->loaded || p->pos <= 0) return NULL;
    return &p->trace.entries[p->pos - 1];
}
