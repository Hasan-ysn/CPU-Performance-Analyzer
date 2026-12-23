# CPU Performance Analyzer

## Executive summary

CPU Performance Analyzer was developed for a computer organization project by Hasan Yassin, Jawad Srour and Jawad Kourani. The Windows-native C11 application compares seven complete floating-point workloads on a real processor and uses a separate educational register model to make instruction execution visible. Its measurement design includes a monotonic timer, deterministic positive inputs, warm-up, repeated passes, trial statistics and reference validation. An archived project presentation captures a real four-operation experiment and the portfolio source built successfully with its two automated regression programs passing.

## Background and objectives

Different arithmetic expressions can produce different machine instructions, library routines and memory behavior. The objective was to measure complete loop execution, compare four required operations and three supplementary operations, and investigate how compiler output and processor organization affect measured time. The project also demonstrates how a simplified processor transfers instructions and operands through registers. Its three streams of evidence are host measurements, generated assembly and teaching-model state.

## Requirements and technologies

The desktop target is x64 Windows 10 or 11. The application uses C11, the Win32 API and GDI, CMake 3.16 or newer and either MinGW-w64 GCC or an MSVC toolchain supporting C11. No third-party runtime library is required for the application. The reviewed build used GCC 16.2.0, CMake 4.5.1 and Ninja. The original project presentation and Markdown methodological notes were assessed during preparation. Original course material and unreviewed binaries remain outside this snapshot.

## Architecture and technical implementation

The design separates the seven arithmetic kernel functions, benchmark orchestration, educational CPU, native interface, graphics, export and system introspection. The GUI creates a benchmark worker from validated configuration, exchanges progress under a critical section and receives results through messages. Cancellation is observed after timed batches. Result structures retain per-trial times and the output array; the GUI displays the median, mean, range and throughput and can serialize the experiment to CSV.

The benchmark writes into an output array, so the result is externally observable. Kernels reside in their own translation unit, with no inlining into the timing loop and no link-time optimization. CMake uses normal O2-level optimization without fast-math. A separate compiler invocation generates Intel-syntax GCC assembly or MSVC assembly for examination. The parser uses recognized instruction and call patterns to describe compiler-generated scalar, SIMD or library-call code.

The virtual machine encodes an opcode in bits 31–24 and an operand address in bits 23–0. Each element demonstration executes LOAD, the chosen operation, STORE and HALT. The program counter identifies a virtual instruction; MAR selects an address, MDR carries a raw word, IR carries the instruction, and ACC stores an input or intermediate result. The trace controller supports step, pause, resume, replay and reset. Model steps have an educational meaning independent of hardware timing.

## Experimental methodology

Input and output arrays each contain 1,000 single-precision floats. A deterministic linear congruential generator with seed 380 produces inputs in the range 0.1–10.0. The positive input domain allows logarithm, square root and arbitrary supported power exponents. Kernels use x + 5, x × 5, x ÷ 5, natural log, x - 5, square root and x raised to a runtime exponent. The default exponent is 2.0.

The default configuration performs 200 untimed warm-up passes per operation and seven trials of 5,000 measured passes. A batch contains up to 250 complete passes. Time is computed from QueryPerformanceCounter ticks and the cached performance-counter frequency. Input generation, UI activity and result validation are kept outside the timed intervals. Accurate mode delays trace animation until the benchmark finishes. Live demonstration measurements can include interference from animation.

The mean pass time is accumulated measured time divided by all completed passes. The primary comparison is the median of trial-level mean pass times. Mean time per element divides mean pass time by 1,000, and throughput divides 1,000 by the median pass duration in seconds. Validation checks that final results are finite and within the configured tolerance of an independent double-precision reference.

## Historical experimental results

The original academic presentation contains a dashboard and results-table capture dated 16 December 2026, 20:00:06. The dashboard identifies an Intel Core i7-7820HQ, eight logical CPUs, Windows 11 Pro 24H2, MinGW-w64 GCC 16.2.0 with RelWithDebInfo, Accurate Benchmark Mode, 200 warm-ups, 5,000 measured passes per trial and seven trials. The following values are transcribed from the captured results table. Each time is per complete 1,000-element pass.

| Operation | Mean | Median | Min trial | Max trial |
| --- | ---: | ---: | ---: | ---: |
| Addition | 179.5 ns | 181.3 ns | 130.7 ns | 231.8 ns |
| Multiplication | 175.2 ns | 176.7 ns | 153.2 ns | 194.6 ns |
| Division | 227.5 ns | 223.1 ns | 217.8 ns | 246.6 ns |
| Natural logarithm | 27.926 µs | 28.002 µs | 27.288 µs | 28.421 µs |

The captured validation indicators show PASS for all four operations. Logarithm had the highest median, followed by division, addition and multiplication. The small separation between the add and multiply medians sits within the observed trial ranges, so that ranking requires repeated measurements before generalization. The source assembly demonstrates packed arithmetic and a logf library call, which provides a plausible explanation for the larger logarithm cost.

A slide text summary separately gives multiplication 127.9 ns and logarithm 29.108 µs and indicates seven operations passed. Its underlying results table or full CSV was not found, and those numbers differ from the four-operation screenshots. They have been excluded from the main result table. No original raw CSV was found in the project results directory. The chart and recorded table are retained in the repository as evidence.

## Verification and engineering challenges

The staged Windows Release build completed using GCC and Ninja. CTest ran test_benchmark and test_cpu_model with 2/2 passing. The suite tests deterministic inputs, all seven kernels, configuration and cancellation, reference checks, statistics, CSV generation, assembly parsing, instruction encoding, simulated register transfers, trace controls and comparison against real function output. A release candidate executable starts as a responsive Windows process in a hidden launch check. A Win32 window probe confirmed the expected application title and sent a close message. The process exited with code 0. Full interactive GUI behavior was not manually retested during portfolio staging. Historical screenshots are available for the working interface.

A portability adjustment in the portfolio copy avoids machine-specific paths embedded in the executable. The build copies the generated listing beside the executable so it can be distributed with its assembly explanation. The user can export results through a save dialog.

## Limitations and further development

The experiment measures whole loops including function calls, loads, stores and compiler loop structure. It cannot identify the latency of individual floating-point instructions or the processor's physical register values. Scheduling, dynamic frequency, thermal conditions, library versions and vectorization can affect results. The current text parser does not represent a full disassembler. Historical experiment data are available in screenshots with no full raw CSV, so independent repeatability remains a future task.

Further work could capture repeat runs on more than one processor, preserve raw per-trial CSV data, record controlled power conditions and compare inspected compiler outputs. Instruction-level performance claims require measurements or reliable processor-specific references.

## Conclusion

The tool connects a reproducible array workload, an actual timing engine, compiler-code investigation and a visible virtual register model in one native application. Its recorded four-operation experiment and passing source regression suite establish the implemented workflow while retaining the boundaries of the measurement.

## Source references

- Original project presentation, CPU Performance Analyzer (COE380), 16 December 2026, dashboard and required-operation results captures.
- Project source, especially benchmark_ops.c, benchmark.c, timer.c, cpu_model.c, cpu_trace.c, assembly_info.c and CMakeLists.txt.
- Existing project documentation, Benchmark Methodology and CPU Architecture Background.
- For processor-specific follow-up, consult the Intel 64 and IA-32 Architectures Optimization Reference Manual and architecture-specific instruction documentation.

