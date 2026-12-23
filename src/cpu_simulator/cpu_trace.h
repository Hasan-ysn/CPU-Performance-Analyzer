/*
 * cpu_trace.h - Records a complete educational execution trace so the GUI
 *               can play, pause, step, reset and replay it.
 *
 * Position 0 of a trace is the reset state; position k (1..count) is the
 * state after simulated step k.
 */
#ifndef CPU_TRACE_H
#define CPU_TRACE_H

#include "cpu_model.h"

#define TRACE_MAX_STEPS 64

typedef struct {
    int         step_no;          /* 1-based                             */
    CpuStepInfo info;
    char        instruction[48];  /* disassembly of the instruction      */
    float       output_value;     /* B[i] after this step                */
    int         output_valid;     /* 1 once STORE has written B[i]       */
} TraceEntry;

typedef struct {
    int         ok;
    char        error[128];
    OperationId op;
    int         index;
    float       exponent;
    float       input_value;      /* A[i]                                */
    float       sim_output;       /* B[i] after HALT                     */
    int         completed;        /* reached HALT without a fault        */
    uint32_t    program[VM_INSTR_WORDS];
    int         program_len;
    int         count;            /* number of steps                     */
    TraceEntry  entries[TRACE_MAX_STEPS];
} CpuTrace;

/* Label used everywhere for the step counter. These are educational
 * simulation steps, NOT hardware clock cycles. */
#define SIM_STEP_COUNTER_LABEL "Simulated Register-Transfer Steps"

/* Playback controller used by the Live Monitor (pure logic, testable). */
typedef struct {
    CpuTrace trace;
    int      loaded;     /* a valid trace is available            */
    int      pos;        /* 0 = reset state, 1..trace.count        */
    int      playing;    /* animation running                      */
} TracePlayer;

void player_init(TracePlayer *p);
/* Build a new trace and start playing from the reset state. */
int  player_start(TracePlayer *p, OperationId op, int index,
                  const float *inputs, int n, float exponent);
/* Build a new trace but stay paused at the reset state. */
int  player_prepare(TracePlayer *p, OperationId op, int index,
                    const float *inputs, int n, float exponent);
void player_pause(TracePlayer *p);
void player_resume(TracePlayer *p);
int  player_step(TracePlayer *p);    /* pauses, advances one step       */
void player_reset(TracePlayer *p);   /* back to reset state, paused     */
void player_replay(TracePlayer *p);  /* back to reset state, playing    */
int  player_tick(TracePlayer *p);    /* timer tick: advance if playing  */
int  player_finished(const TracePlayer *p);
const TraceEntry *player_current(const TracePlayer *p); /* NULL at pos 0 */

/* Build a full trace for 'op' applied to element 'index' of 'inputs'. */
int  cpu_trace_build(CpuTrace *t, OperationId op, int index,
                     const float *inputs, int n, float exponent);

/* Registers at a given position (0 = reset). */
void cpu_trace_regs_at(const CpuTrace *t, int pos, CpuRegs *out);

#endif /* CPU_TRACE_H */
