/*
 * cpu_model.c - Educational accumulator processor: fetch / decode /
 *               operand-fetch / execute / store, one register transfer
 *               per step.
 *
 * This code is deliberately independent of benchmark_ops.c: it performs the
 * arithmetic itself on the simulated accumulator, so its result can be
 * compared with the real benchmark output.
 */
#include "cpu_model.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

/* Micro-step numbering inside one instruction */
enum {
    U_FETCH_MAR = 0,  /* MAR <- PC                */
    U_FETCH_MDR,      /* MDR <- InstrMem[MAR]     */
    U_FETCH_IR,       /* IR  <- MDR               */
    U_FETCH_PC,       /* PC  <- PC + 4            */
    U_DECODE,         /* decode IR                */
    U_EXEC0,          /* first execution micro-op */
    U_EXEC1,
    U_EXEC2
};

uint32_t cpu_float_to_bits(float f) { uint32_t u; memcpy(&u, &f, sizeof u); return u; }
float    cpu_bits_to_float(uint32_t u) { float f; memcpy(&f, &u, sizeof f); return f; }

const char *cpu_stage_name(CpuStage s)
{
    switch (s) {
    case STAGE_RESET:    return "RESET";
    case STAGE_FETCH:    return "FETCH";
    case STAGE_DECODE:   return "DECODE";
    case STAGE_OPERAND:  return "LOAD / OPERAND FETCH";
    case STAGE_EXECUTE:  return "EXECUTE";
    case STAGE_STORE:    return "STORE";
    case STAGE_COMPLETE: return "COMPLETE";
    case STAGE_FAULT:    return "FAULT";
    }
    return "?";
}

const char *cpu_mnemonic(uint32_t opcode)
{
    switch (opcode) {
    case VOP_HALT:  return "HALT";
    case VOP_LOAD:  return "LOAD";
    case VOP_STORE: return "STORE";
    case VOP_ADD:   return "ADD";
    case VOP_SUB:   return "SUB";
    case VOP_MUL:   return "MUL";
    case VOP_DIV:   return "DIV";
    case VOP_POW:   return "POW";
    case VOP_LOG:   return "LOG";
    case VOP_SQRT:  return "SQRT";
    default:        return "???";
    }
}

VmOpcode cpu_opcode_for_op(OperationId op)
{
    switch (op) {
    case OP_ADD:  return VOP_ADD;
    case OP_SUB:  return VOP_SUB;
    case OP_MUL:  return VOP_MUL;
    case OP_DIV:  return VOP_DIV;
    case OP_LOG:  return VOP_LOG;
    case OP_SQRT: return VOP_SQRT;
    case OP_POW:  return VOP_POW;
    default:      return VOP_HALT;
    }
}

static int has_operand(uint32_t opc)
{
    return opc == VOP_LOAD || opc == VOP_STORE || opc == VOP_ADD || opc == VOP_SUB ||
           opc == VOP_MUL || opc == VOP_DIV || opc == VOP_POW;
}

void cpu_describe_address(uint32_t addr, char *buf, size_t n)
{
    if (addr < VM_INSTR_BASE + VM_INSTR_WORDS * VM_WORD_BYTES)
        snprintf(buf, n, "InstrMem[%u]", (unsigned)((addr - VM_INSTR_BASE) / 4));
    else if (addr >= VM_INPUT_BASE && addr < VM_INPUT_BASE + VM_DATA_WORDS * VM_WORD_BYTES)
        snprintf(buf, n, "A[%u]", (unsigned)((addr - VM_INPUT_BASE) / 4));
    else if (addr >= VM_OUTPUT_BASE && addr < VM_OUTPUT_BASE + VM_DATA_WORDS * VM_WORD_BYTES)
        snprintf(buf, n, "B[%u]", (unsigned)((addr - VM_OUTPUT_BASE) / 4));
    else if (addr == VM_ADDR_CONST5)
        snprintf(buf, n, "CONSTANT_5");
    else if (addr == VM_ADDR_EXPONENT)
        snprintf(buf, n, "EXPONENT");
    else
        snprintf(buf, n, "0x%04X", (unsigned)addr);
}

void cpu_disassemble(uint32_t word, char *buf, size_t n)
{
    uint32_t opc = VM_OPCODE(word);
    if (has_operand(opc)) {
        char where[32];
        cpu_describe_address(VM_OPERAND(word), where, sizeof where);
        snprintf(buf, n, "%s %s", cpu_mnemonic(opc), where);
    } else {
        snprintf(buf, n, "%s", cpu_mnemonic(opc));
    }
}

/* ---------------- virtual memory ---------------- */
uint32_t cpu_mem_read(const CpuModel *cpu, uint32_t addr, int *ok)
{
    if (ok) *ok = 1;
    if (addr % 4 == 0) {
        if (addr < VM_INSTR_BASE + VM_INSTR_WORDS * 4u)
            return cpu->imem[(addr - VM_INSTR_BASE) / 4];
        if (addr >= VM_INPUT_BASE && addr < VM_INPUT_BASE + VM_DATA_WORDS * 4u)
            return cpu->input[(addr - VM_INPUT_BASE) / 4];
        if (addr >= VM_OUTPUT_BASE && addr < VM_OUTPUT_BASE + VM_DATA_WORDS * 4u)
            return cpu->output[(addr - VM_OUTPUT_BASE) / 4];
        if (addr >= VM_CONST_BASE && addr < VM_CONST_BASE + VM_CONST_WORDS * 4u)
            return cpu->cmem[(addr - VM_CONST_BASE) / 4];
    }
    if (ok) *ok = 0;
    return 0;
}

int cpu_mem_write(CpuModel *cpu, uint32_t addr, uint32_t value)
{
    /* only the output array is writable by programs */
    if (addr % 4 == 0 && addr >= VM_OUTPUT_BASE && addr < VM_OUTPUT_BASE + VM_DATA_WORDS * 4u) {
        cpu->output[(addr - VM_OUTPUT_BASE) / 4] = value;
        return 1;
    }
    return 0;
}

/* ---------------- setup ---------------- */
void cpu_init(CpuModel *cpu, const float *inputs, int n, float exponent)
{
    memset(cpu, 0, sizeof(*cpu));
    if (n > VM_DATA_WORDS) n = VM_DATA_WORDS;
    for (int i = 0; inputs && i < n; i++)
        cpu->input[i] = cpu_float_to_bits(inputs[i]);
    cpu->cmem[0] = cpu_float_to_bits(BENCH_CONSTANT);  /* CONSTANT_5 at 0x3000 */
    cpu->cmem[1] = cpu_float_to_bits(exponent);        /* EXPONENT   at 0x3004 */
    cpu->regs.pc = VM_INSTR_BASE;
}

int cpu_load_program(CpuModel *cpu, OperationId op, int index)
{
    if (op < 0 || op >= OP_COUNT || index < 0 || index >= VM_DATA_WORDS) return 0;
    uint32_t a_addr = VM_INPUT_BASE + (uint32_t)index * 4u;
    uint32_t b_addr = VM_OUTPUT_BASE + (uint32_t)index * 4u;
    VmOpcode opc = cpu_opcode_for_op(op);
    uint32_t operand = 0;
    if (opc == VOP_POW) operand = VM_ADDR_EXPONENT;
    else if (opc != VOP_LOG && opc != VOP_SQRT) operand = VM_ADDR_CONST5;

    memset(cpu->imem, 0, sizeof cpu->imem);
    cpu->imem[0] = VM_ENCODE(VOP_LOAD, a_addr);     /* 0x0000 LOAD A[i]          */
    cpu->imem[1] = VM_ENCODE(opc, operand);         /* 0x0004 <OP> [operand]     */
    cpu->imem[2] = VM_ENCODE(VOP_STORE, b_addr);    /* 0x0008 STORE B[i]         */
    cpu->imem[3] = VM_ENCODE(VOP_HALT, 0);          /* 0x000C HALT               */

    memset(&cpu->regs, 0, sizeof cpu->regs);
    cpu->regs.pc = VM_INSTR_BASE;
    cpu->upc = 0;
    cpu->halted = cpu->faulted = 0;
    cpu->steps = 0;
    cpu->instr_addr = VM_INSTR_BASE;
    cpu->fault_msg[0] = '\0';
    return 4;
}

/* ---------------- execution ---------------- */
static void fault(CpuModel *cpu, CpuStepInfo *s, const char *msg)
{
    cpu->halted = cpu->faulted = 1;
    snprintf(cpu->fault_msg, sizeof cpu->fault_msg, "%s", msg);
    s->stage = STAGE_FAULT;
    snprintf(s->micro_op, sizeof s->micro_op, "FAULT");
    snprintf(s->explanation, sizeof s->explanation, "%s", msg);
}

static float apply_binary(uint32_t opc, float a, float b)
{
    switch (opc) {
    case VOP_ADD: return a + b;
    case VOP_SUB: return a - b;
    case VOP_MUL: return a * b;
    case VOP_DIV: return a / b;
    case VOP_POW: return powf(a, b);
    default:      return a;
    }
}

static const char *binary_symbol(uint32_t opc)
{
    switch (opc) {
    case VOP_ADD: return "+";
    case VOP_SUB: return "-";
    case VOP_MUL: return "\xC3\x97";  /* UTF-8 multiplication sign */
    case VOP_DIV: return "/";
    default:      return "?";
    }
}

int cpu_step(CpuModel *cpu, CpuStepInfo *s)
{
    CpuStepInfo dummy;
    if (!s) s = &dummy;
    memset(s, 0, sizeof(*s));
    if (cpu->halted) return 0;

    CpuRegs *r = &cpu->regs;
    s->before = *r;
    const uint32_t opc = VM_OPCODE(r->ir);
    const uint32_t operand = VM_OPERAND(r->ir);
    char where[32];
    int ok = 1;

    if (cpu->upc == U_FETCH_MAR) cpu->instr_addr = r->pc;
    s->instr_addr = cpu->instr_addr;

    switch (cpu->upc) {
    /* ------------------------- FETCH ------------------------- */
    case U_FETCH_MAR:
        s->stage = STAGE_FETCH;
        r->mar = r->pc;
        s->changed = REG_MAR; s->mem_addr = r->mar; s->mem_valid = 1;
        snprintf(s->micro_op, sizeof s->micro_op, "MAR \xE2\x86\x90 PC");
        snprintf(s->explanation, sizeof s->explanation,
                 "The address of the next instruction (0x%04X) is copied from PC into MAR.", (unsigned)r->pc);
        cpu->upc++;
        break;
    case U_FETCH_MDR: {
        s->stage = STAGE_FETCH;
        uint32_t w = cpu_mem_read(cpu, r->mar, &ok);
        if (!ok || r->mar >= VM_INSTR_WORDS * 4u) { fault(cpu, s, "Instruction fetch from an unmapped address."); break; }
        r->mdr = w;
        s->changed = REG_MDR; s->mem_addr = r->mar; s->mem_valid = 1;
        snprintf(s->micro_op, sizeof s->micro_op, "MDR \xE2\x86\x90 InstructionMemory[MAR]");
        snprintf(s->explanation, sizeof s->explanation,
                 "Instruction memory at 0x%04X is read; the instruction word 0x%08X is placed in MDR.",
                 (unsigned)r->mar, (unsigned)w);
        cpu->upc++;
        break;
    }
    case U_FETCH_IR:
        s->stage = STAGE_FETCH;
        r->ir = r->mdr;
        s->changed = REG_IR;
        snprintf(s->micro_op, sizeof s->micro_op, "IR \xE2\x86\x90 MDR");
        snprintf(s->explanation, sizeof s->explanation,
                 "The fetched instruction word 0x%08X is copied from MDR into the Instruction Register.", (unsigned)r->ir);
        cpu->upc++;
        break;
    case U_FETCH_PC:
        s->stage = STAGE_FETCH;
        r->pc = r->pc + 4u;
        s->changed = REG_PC;
        snprintf(s->micro_op, sizeof s->micro_op, "PC \xE2\x86\x90 PC + 4");
        snprintf(s->explanation, sizeof s->explanation,
                 "Each instruction occupies 4 bytes, so PC advances to 0x%04X (next instruction).", (unsigned)r->pc);
        cpu->upc++;
        break;

    /* ------------------------- DECODE ------------------------ */
    case U_DECODE: {
        char dis[48];
        s->stage = STAGE_DECODE;
        cpu_disassemble(r->ir, dis, sizeof dis);
        snprintf(s->micro_op, sizeof s->micro_op, "Decode IR: opcode 0x%02X = %s", (unsigned)opc, cpu_mnemonic(opc));
        if (has_operand(opc)) {
            cpu_describe_address(operand, where, sizeof where);
            snprintf(s->explanation, sizeof s->explanation,
                     "The control unit splits IR into opcode 0x%02X (%s) and operand address 0x%04X (%s). Instruction: %s.",
                     (unsigned)opc, cpu_mnemonic(opc), (unsigned)operand, where, dis);
        } else {
            snprintf(s->explanation, sizeof s->explanation,
                     "The control unit decodes opcode 0x%02X (%s). This instruction has no memory operand.",
                     (unsigned)opc, cpu_mnemonic(opc));
        }
        if (strcmp(cpu_mnemonic(opc), "???") == 0) { fault(cpu, s, "Unknown opcode."); break; }
        cpu->upc++;
        break;
    }

    /* ---------------------- EXECUTION ------------------------ */
    default:
        cpu_describe_address(operand, where, sizeof where);
        if (opc == VOP_HALT) {
            s->stage = STAGE_COMPLETE;
            cpu->halted = 1;
            snprintf(s->micro_op, sizeof s->micro_op, "HALT");
            snprintf(s->explanation, sizeof s->explanation,
                     "HALT reached: the selected element has been processed and the program stops.");
            break;
        }
        if (opc == VOP_LOAD || opc == VOP_ADD || opc == VOP_SUB || opc == VOP_MUL ||
            opc == VOP_DIV || opc == VOP_POW) {
            if (cpu->upc == U_EXEC0) {
                s->stage = STAGE_OPERAND;
                r->mar = operand;
                s->changed = REG_MAR; s->mem_addr = operand; s->mem_valid = 1;
                if (opc == VOP_LOAD) {
                    snprintf(s->micro_op, sizeof s->micro_op,
                             "MAR \xE2\x86\x90 INPUT_BASE + (%u \xC3\x97 4) = 0x%04X",
                             (unsigned)((operand - VM_INPUT_BASE) / 4), (unsigned)operand);
                    snprintf(s->explanation, sizeof s->explanation,
                             "The address of input element %s is placed in MAR.", where);
                } else {
                    snprintf(s->micro_op, sizeof s->micro_op, "MAR \xE2\x86\x90 0x%04X (%s)", (unsigned)operand, where);
                    snprintf(s->explanation, sizeof s->explanation,
                             "The second operand (%s) lives in data memory; its address is placed in MAR.", where);
                }
                cpu->upc++;
            } else if (cpu->upc == U_EXEC1) {
                s->stage = STAGE_OPERAND;
                uint32_t w = cpu_mem_read(cpu, r->mar, &ok);
                if (!ok) { fault(cpu, s, "Data read from an unmapped address."); break; }
                r->mdr = w;
                s->changed = REG_MDR; s->mem_addr = r->mar; s->mem_valid = 1;
                snprintf(s->micro_op, sizeof s->micro_op, "MDR \xE2\x86\x90 Memory[MAR]");
                snprintf(s->explanation, sizeof s->explanation,
                         "Data memory at 0x%04X (%s) is read: bits 0x%08X = %.7g are placed in MDR.",
                         (unsigned)r->mar, where, (unsigned)w, (double)cpu_bits_to_float(w));
                cpu->upc++;
            } else {
                float operand_f = cpu_bits_to_float(r->mdr);
                float before = r->acc;
                if (opc == VOP_LOAD) {
                    s->stage = STAGE_OPERAND;
                    r->acc = operand_f;
                    snprintf(s->micro_op, sizeof s->micro_op, "ACC \xE2\x86\x90 FloatFromBits(MDR)");
                    snprintf(s->explanation, sizeof s->explanation,
                             "MDR's 32 bits are interpreted as an IEEE-754 float; ACC now holds the input value %.7g.",
                             (double)r->acc);
                } else {
                    s->stage = STAGE_EXECUTE;
                    r->acc = apply_binary(opc, before, operand_f);
                    if (opc == VOP_POW) {
                        snprintf(s->micro_op, sizeof s->micro_op, "ACC \xE2\x86\x90 powf(ACC, MDR)");
                        snprintf(s->explanation, sizeof s->explanation,
                                 "Execute POW: powf(%.7g, %.7g) = %.7g. Old ACC %.7g is replaced by the result.",
                                 (double)before, (double)operand_f, (double)r->acc, (double)before);
                    } else {
                        snprintf(s->micro_op, sizeof s->micro_op, "ACC \xE2\x86\x90 ACC %s MDR", binary_symbol(opc));
                        snprintf(s->explanation, sizeof s->explanation,
                                 "Execute %s: %.7g %s %.7g = %.7g. The ALU result replaces the old ACC value.",
                                 cpu_mnemonic(opc), (double)before, binary_symbol(opc), (double)operand_f, (double)r->acc);
                    }
                }
                s->changed = REG_ACC;
                cpu->upc = U_FETCH_MAR;   /* instruction finished */
            }
        } else if (opc == VOP_LOG || opc == VOP_SQRT) {
            float before = r->acc;
            s->stage = STAGE_EXECUTE;
            r->acc = (opc == VOP_LOG) ? logf(before) : sqrtf(before);
            s->changed = REG_ACC;
            snprintf(s->micro_op, sizeof s->micro_op, "ACC \xE2\x86\x90 %s(ACC)", opc == VOP_LOG ? "logf" : "sqrtf");
            snprintf(s->explanation, sizeof s->explanation,
                     "Execute %s (unary, operates on ACC only): %s(%.7g) = %.7g.",
                     cpu_mnemonic(opc), opc == VOP_LOG ? "ln" : "sqrt", (double)before, (double)r->acc);
            cpu->upc = U_FETCH_MAR;
        } else if (opc == VOP_STORE) {
            if (cpu->upc == U_EXEC0) {
                s->stage = STAGE_STORE;
                r->mar = operand;
                s->changed = REG_MAR; s->mem_addr = operand; s->mem_valid = 1;
                snprintf(s->micro_op, sizeof s->micro_op,
                         "MAR \xE2\x86\x90 OUTPUT_BASE + (%u \xC3\x97 4) = 0x%04X",
                         (unsigned)((operand - VM_OUTPUT_BASE) / 4), (unsigned)operand);
                snprintf(s->explanation, sizeof s->explanation,
                         "The destination address of output element %s is placed in MAR.", where);
                cpu->upc++;
            } else if (cpu->upc == U_EXEC1) {
                s->stage = STAGE_STORE;
                r->mdr = cpu_float_to_bits(r->acc);
                s->changed = REG_MDR;
                snprintf(s->micro_op, sizeof s->micro_op, "MDR \xE2\x86\x90 FloatToBits(ACC)");
                snprintf(s->explanation, sizeof s->explanation,
                         "The result %.7g in ACC is converted to its 32-bit pattern 0x%08X and placed in MDR.",
                         (double)r->acc, (unsigned)r->mdr);
                cpu->upc++;
            } else {
                s->stage = STAGE_STORE;
                if (!cpu_mem_write(cpu, r->mar, r->mdr)) { fault(cpu, s, "Write to a read-only or unmapped address."); break; }
                s->changed = REG_MEM; s->mem_addr = r->mar; s->mem_valid = 1;
                snprintf(s->micro_op, sizeof s->micro_op, "Memory[MAR] \xE2\x86\x90 MDR");
                snprintf(s->explanation, sizeof s->explanation,
                         "MDR is written to data memory at 0x%04X (%s). Final result = %.7g.",
                         (unsigned)r->mar, where, (double)cpu_bits_to_float(r->mdr));
                cpu->upc = U_FETCH_MAR;
            }
        } else {
            fault(cpu, s, "Unknown opcode.");
        }
        break;
    }

    s->after = *r;
    cpu->steps++;
    return 1;
}
