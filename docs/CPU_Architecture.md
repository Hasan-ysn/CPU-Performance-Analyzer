# CPU Architecture Background – Floating-Point Execution

This document is the theoretical part of the COE380 assignment. It explains *why* the operations are
expected to differ in speed. It intentionally contains **no invented cycle counts**: exact latency and
throughput values depend on the processor model and must be taken from authoritative documentation for
the CPU shown on the application's *CPU Details* page (see section 9).

## 1. Where floating-point work happens on x86-64

* On x86-64, compilers use the **SSE / AVX** register files (`xmm` 128-bit, `ymm` 256-bit, `zmm` 512-bit)
  for `float` arithmetic. The old x87 stack is not used for normal `float` code on Windows x64.
* Instructions come in **scalar** form (`addss`, `mulss`, `divss`, `sqrtss`: one float) and **packed**
  form (`addps`, `mulps`, `divps`, `sqrtps`: 4 floats in `xmm`, 8 in `ymm`). The `v` prefix (`vaddps`)
  marks the VEX (AVX) encoding.
* The core contains several execution ports. Floating-point add, multiply and fused multiply-add are
  handled by pipelined FP units; division and square root are handled by a separate divider unit.

## 2. Addition, subtraction, multiplication

* Implemented directly in hardware and **fully pipelined**: a new independent operation can usually
  start every cycle (often on more than one port), even though each one takes several cycles to finish.
* In this benchmark each element is independent, so the loop is limited by *throughput*, not latency.
* Compilers vectorise these loops (e.g. `addps` with the constant 5.0 broadcast into a register), so one
  instruction processes 4 (SSE) or 8 (AVX) elements. Subtraction of 5.0 may appear as **addition of
  −5.0** in the listing — the same hardware unit.
* At this speed, the loop is often limited by loads/stores and loop overhead rather than the ALU itself.

## 3. Division

* Also a hardware instruction (`divss` / `divps`), but the divider uses an iterative algorithm and is
  **not fully pipelined**: it has a longer latency and accepts new divisions less often than the adder
  or multiplier accepts work.
* Without fast-math the compiler must perform a real division: `x / 5.0f` is not equal to `x * 0.2f` for
  every input, because 0.2 cannot be represented exactly.

## 4. Square root

* Hardware instructions exist (`sqrtss` / `sqrtps`); on most designs they share the divider and have
  similar characteristics (long latency, limited throughput).
* C requires `sqrtf` of a negative number to set `errno`. GCC therefore may emit `sqrtss` **plus a
  compare and a fallback call to the library `sqrtf`**, which keeps the loop scalar. (For example, GCC 13
  at `-O2` produces exactly this pattern; `-fno-math-errno` would allow `sqrtps`.) Check the listing on
  the CPU Details page to see what your compiler did.

## 5. Logarithm

* There is **no SSE/AVX instruction** for logarithms. (The legacy x87 `FYL2X` instruction exists but is
  not used by modern 64-bit math libraries.)
* `logf` is a **library function**: typical implementations split the number into exponent and mantissa,
  use a small table and a polynomial approximation, and handle special cases (0, negative, ∞, NaN).
  That is tens of instructions per element plus the function call.
* The loop normally stays scalar (one `call logf` per element) unless a vector math library is used
  (e.g. MSVC can call `__vdecl_logf4`; GCC only with special options) — visible in the assembly.

## 6. Power

* `powf(x, y)` is also a library function, generally computed as `exp(y · log(x))` with extra care for
  accuracy, integer exponents, negative bases and special values. It usually costs more than `logf`.
* Because the exponent arrives at run time, the compiler cannot replace `powf(x, 2.0f)` with `x * x`.

## 7. Latency, throughput and clock cycles

| Term | Meaning |
|---|---|
| **Latency** | Number of cycles from the start of an instruction until its result can be used by a dependent instruction. |
| **Throughput** | Rate at which independent instructions of that type can be completed (often given as *reciprocal throughput*: cycles between starts). |
| **Actual clock cycles** | What the hardware really spends; depends on the microarchitecture, the instruction mix, dependencies, memory, and the current clock frequency (turbo / power saving). |

A loop of independent element operations is bounded by throughput: e.g. a pipelined unit with a 4-cycle
latency that accepts one instruction per cycle still finishes about one instruction per cycle.
A dependency chain (each result feeding the next) would instead be bounded by latency.

## 8. Arithmetic instructions vs. library functions

| Operation | Typical implementation on x86-64 | Expected cost class |
|---|---|---|
| `+`, `−`, `×` | Single pipelined hardware instruction, usually vectorised | Lowest |
| `/` | Single hardware instruction, divider not fully pipelined | Higher |
| `sqrtf` | Hardware instruction (shares divider), may stay scalar due to `errno` | Higher |
| `logf` | Library routine, many instructions, scalar call per element | Much higher |
| `powf` | Library routine (log + exp + special cases) | Highest (usually) |

This ordering is a **hypothesis** derived from the architecture; the benchmark measures whether it holds
on your processor. The actual implementation depends on the CPU, compiler and runtime library.

## 9. Getting exact numbers for *your* CPU

1. Open the CPU Details page and note the exact CPU model (e.g. "Intel(R) Core(TM) i7-…" or
   "AMD Ryzen …") and identify its microarchitecture from the vendor's product page.
2. Look up the instructions that **actually appear in your assembly listing** in:
   * *Intel® 64 and IA-32 Architectures Optimization Reference Manual* (Intel CPUs), or
   * AMD *Software Optimization Guide* for your processor family (AMD CPUs), and
   * measured tables such as uops.info or Agner Fog's *Instruction Tables* (cross-check).
3. Fill in the table below and cite the source for every value. If a value cannot be found for your
   exact model, write "not documented" instead of estimating.

| Instruction (from your listing) | Latency (cycles) | Reciprocal throughput (cycles) | Source |
|---|---|---|---|
| `addps` / `addss` | | | |
| `mulps` / `mulss` | | | |
| `divps` / `divss` | | | |
| `sqrtps` / `sqrtss` | | | |
| `logf` (library – no single instruction) | n/a | n/a | measured only |
| `powf` (library – no single instruction) | n/a | n/a | measured only |

## 10. Relating measurements to cycles (with care)

An approximate *cycles per element* figure is `ns_per_element × clock_GHz`. The clock frequency during
the run is not fixed (turbo, power management) and the registry value on the CPU Details page is only
the nominal frequency, so state clearly that such a conversion is an estimate. The performance-counter
frequency must **not** be used for this — it is the timer's frequency, not the core clock.
