/*
 * cpu_model.h - Simplified EDUCATIONAL processor (accumulator machine).
 *
 * IMPORTANT: this is a simulated teaching processor. Its PC, MAR, MDR, IR
 * and ACC are NOT the registers of the physical CPU running the program.
 * The virtual instruction and data memories are small arrays owned by this
 * module; host memory addresses are never exposed as virtual addresses.
 *
 * Virtual memory map (byte addresses, 4 bytes per word):
 *   0x0000  instruction memory   (VM_INSTR_WORDS words)
 *   0x1000  input array  A[0..999]  (array1 values, float bit patterns)
 *   0x2000  output array B[0..999]
 *   0x3000  constant memory: 0x3000 = CONSTANT_5 (5.0f)
 *                            0x3004 = EXPONENT   (power exponent)
 *
 * 32-bit instruction format:
 *   bits 31..24 : opcode
 *   bits 23..0  : operand address (unused by LOG, SQRT, HALT)
 */
#ifndef CPU_MODEL_H
#define CPU_MODEL_H

#include <stdint.h>
#include <stddef.h>
#include "../benchmark/benchmark.h"   /* OperationId enum only */

#define VM_INSTR_BASE     0x0000u
#define VM_INPUT_BASE     0x1000u
#define VM_OUTPUT_BASE    0x2000u
#define VM_CONST_BASE     0x3000u
#define VM_ADDR_CONST5    (VM_CONST_BASE + 0u)
#define VM_ADDR_EXPONENT  (VM_CONST_BASE + 4u)

#define VM_INSTR_WORDS    16
#define VM_DATA_WORDS     BENCH_ARRAY_SIZE
#define VM_CONST_WORDS    4
#define VM_WORD_BYTES     4u

typedef enum {
    VOP_HALT  = 0x00,
    VOP_LOAD  = 0x01,   /* ACC <- Mem[addr]                 */
    VOP_STORE = 0x02,   /* Mem[addr] <- ACC                 */
    VOP_ADD   = 0x10,   /* ACC <- ACC + Mem[addr]           */
    VOP_SUB   = 0x11,   /* ACC <- ACC - Mem[addr]           */
    VOP_MUL   = 0x12,   /* ACC <- ACC * Mem[addr]           */
    VOP_DIV   = 0x13,   /* ACC <- ACC / Mem[addr]           */
    VOP_POW   = 0x14,   /* ACC <- powf(ACC, Mem[addr])      */
    VOP_LOG   = 0x20,   /* ACC <- logf(ACC)                 */
    VOP_SQRT  = 0x21    /* ACC <- sqrtf(ACC)                */
} VmOpcode;

#define VM_ENCODE(op, addr) ((((uint32_t)(op)) << 24) | (((uint32_t)(addr)) & 0x00FFFFFFu))
#define VM_OPCODE(w)        ((uint32_t)(w) >> 24)
#define VM_OPERAND(w)       ((uint32_t)(w) & 0x00FFFFFFu)

typedef enum {
    STAGE_RESET = 0,
    STAGE_FETCH,
    STAGE_DECODE,
    STAGE_OPERAND,     /* LOAD / OPERAND FETCH */
    STAGE_EXECUTE,
    STAGE_STORE,
    STAGE_COMPLETE,
    STAGE_FAULT
} CpuStage;

/* Bits for CpuStepInfo.changed */
enum { REG_PC = 1, REG_MAR = 2, REG_MDR = 4, REG_IR = 8, REG_ACC = 16, REG_MEM = 32 };

typedef struct {
    uint32_t pc;
    uint32_t mar;
    uint32_t mdr;   /* raw 32-bit word (instruction or float bits) */
    uint32_t ir;    /* raw 32-bit instruction word                 */
    float    acc;
} CpuRegs;

typedef struct {
    CpuRegs  regs;
    uint32_t imem[VM_INSTR_WORDS];
    uint32_t input[VM_DATA_WORDS];
    uint32_t output[VM_DATA_WORDS];
    uint32_t cmem[VM_CONST_WORDS];
    int      upc;            /* micro-step within current instruction    */
    int      halted;
    int      faulted;
    int      steps;          /* simulated register-transfer steps        */
    uint32_t instr_addr;     /* address of the instruction in progress   */
    char     fault_msg[96];
} CpuModel;

/* Description of one simulated step. */
typedef struct {
    CpuStage stage;
    CpuRegs  before;
    CpuRegs  after;
    unsigned changed;        /* REG_* bits                               */
    uint32_t mem_addr;       /* virtual address involved (if mem_valid)  */
    int      mem_valid;
    uint32_t instr_addr;
    char     micro_op[96];   /* e.g. "MAR <- PC"                          */
    char     explanation[192];
} CpuStepInfo;

/* Reset registers/memory and load data. inputs may be NULL (zeros). */
void        cpu_init(CpuModel *cpu, const float *inputs, int n, float exponent);

/* Write the 4-instruction program for 'op' on element 'index'
 * (LOAD A[i]; <OP> [operand]; STORE B[i]; HALT) and reset the registers.
 * Returns the number of instructions, or 0 on bad arguments. */
int         cpu_load_program(CpuModel *cpu, OperationId op, int index);

/* Execute exactly one register-transfer step. Returns 1 if a step was
 * executed, 0 if the processor is already halted. */
int         cpu_step(CpuModel *cpu, CpuStepInfo *info);

/* Virtual memory access (returns 0 / sets *ok=0 for unmapped addresses). */
uint32_t    cpu_mem_read(const CpuModel *cpu, uint32_t addr, int *ok);
int         cpu_mem_write(CpuModel *cpu, uint32_t addr, uint32_t value);

/* Helpers */
uint32_t    cpu_float_to_bits(float f);    /* memcpy-based, no aliasing UB */
float       cpu_bits_to_float(uint32_t u);
const char *cpu_stage_name(CpuStage s);
const char *cpu_mnemonic(uint32_t opcode);
void        cpu_disassemble(uint32_t word, char *buf, size_t n);
void        cpu_describe_address(uint32_t addr, char *buf, size_t n); /* "A[3]" */
VmOpcode    cpu_opcode_for_op(OperationId op);

#endif /* CPU_MODEL_H */
