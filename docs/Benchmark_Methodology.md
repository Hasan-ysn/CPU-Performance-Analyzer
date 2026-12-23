# Benchmark Methodology

This document describes exactly how CPU Performance Analyzer measures floating-point operations, so the
experiment can be reproduced and its limits understood.

## 1. Data

| Item | Value |
|---|---|
| Arrays | `float array1[1000]` (input), `float array2[1000]` (output) — `src/benchmark/benchmark.c` |
| Data type | `float`, 32-bit IEEE-754 single precision |
| Input values | Deterministic LCG, seed 380: `state = state·1664525 + 1013904223`, `x = 0.1 + 9.9·(state>>8)/(2²⁴−1)` |
| Range | 0.1 … 10.0, all finite and > 0 (valid for `logf`, `sqrtf`, `powf`) |
| Reuse | The same `array1` and `array2` are used by every operation; inputs are generated once per run, before timing |

## 2. Operations

| # | Operation | C statement (per element) | Class |
|---|---|---|---|
| 1 | Addition | `array2[i] = array1[i] + 5.0f` | Required |
| 2 | Multiplication | `array2[i] = array1[i] * 5.0f` | Required |
| 3 | Division | `array2[i] = array1[i] / 5.0f` | Required |
| 4 | Logarithm | `array2[i] = logf(array1[i])` (natural log) | Required |
| 5 | Subtraction | `array2[i] = array1[i] - 5.0f` | Additional |
| 6 | Square root | `array2[i] = sqrtf(array1[i])` | Additional |
| 7 | Power | `array2[i] = powf(array1[i], exponent)` (runtime exponent, default 2.0) | Additional |

Each operation is one function in `src/benchmark/benchmark_ops.c` that processes all 1000 elements.

## 3. Keeping the compiler honest

| Risk | Counter-measure |
|---|---|
| Operation inlined into the timing loop and hoisted out of the repetition loop | Operations are in a separate translation unit, called through a function pointer, marked `noinline`; **no LTO** (`CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF`, `-fno-lto`, MSVC without `/GL`). |
| Repeated calls removed as redundant | The callee writes `array2` through a pointer; without seeing its body the caller must execute every call. |
| Results never used | Every operation's output is validated after measurement and copied into the result record. |
| `powf(x, 2.0f)` turned into `x*x` at compile time | The exponent is a runtime function argument. |
| Division replaced by multiplication with 0.2 | No fast-math (`/fp:precise` for MSVC; GCC default IEEE mode). |
| Unrealistic de-optimised code | Normal `-O2` / `/O2`; vectorisation stays enabled; no `volatile` arrays. |

Compiler, version, build type and flags are recorded on the CPU Details page and in every CSV file.

## 4. Timing

* Timer: `QueryPerformanceCounter`; the frequency from `QueryPerformanceFrequency` is read once and cached
  (`src/benchmark/timer.c`). This frequency belongs to the timer, not to the CPU core clock.
* Default configuration: 5000 repetitions per trial, 7 trials, warm-up enabled, exponent 2.0, batch 250.
* For each selected operation (always in the order ADD, MUL, DIV, LOG, SUB, SQRT, POW):
  1. **Warm-up** – 200 untimed passes.
  2. **Trials** – for each trial, `repetitions` passes in batches of up to 250:
     ```c
     t0 = timer_now();
     for (k = 0; k < batch; k++) fn(array1, array2, exponent);
     t1 = timer_now();
     trial_time += seconds(t1 - t0);
     /* progress is published here, after the timed interval */
     ```
  3. **Statistics and validation** – after the last trial, outside any timed interval.
* Never inside a timed interval: input generation, validation, statistics, CSV export, GUI drawing,
  charts, register animation, message handling.
* The benchmark runs on a worker thread (`_beginthreadex`). The worker stores progress in a structure
  protected by a critical section and posts at most one `WM_APP_PROGRESS` message at a time (≈33 per
  second at most). It never touches a window.

## 5. Metrics

For each operation (one *pass* = one complete 1000-element operation):

| Metric | Formula |
|---|---|
| Total measured computation time | Σ over all timed batches |
| Mean time per pass | total measured time / (repetitions × trials) |
| Per-trial time per pass | trial time / repetitions |
| **Median time per pass** (main comparison metric) | median of the per-trial values |
| Minimum / maximum trial | min / max of the per-trial values (per pass) |
| Average time per element | mean time per pass / 1000 |
| Throughput (elements / s) | 1000 / median time per pass (seconds) |
| Validation | every output finite and within 1·10⁻⁵ (relative; absolute when \|ref\| < 1) of a double-precision reference |

## 6. Execution modes

* **Accurate Benchmark Mode** (default) – nothing else is animated while the worker measures; when the
  run ends the register-simulator trace is prepared automatically. Use it for the report.
* **Live Demonstration Mode** – the register simulator animates on the GUI thread during the run. This
  adds system activity, so results are labelled and the CSV contains a warning note.

## 7. Reducing noise on your PC

* Close other programs; plug in a laptop; select the *Best performance* power mode.
* Run the benchmark two or three times and check that the medians agree.
* Larger repetition counts reduce timer granularity effects for the very fast operations.

## 8. Interpreting the numbers

The time per pass includes loads from `array1`, stores to `array2`, loop control, the function call and
whatever instructions the compiler chose (possibly SIMD instructions processing 4 or 8 floats at once).
It is a *throughput-style* measurement of a realistic optimised loop, not the latency of a single
instruction. Use the assembly listing (CPU Details page) to see which instructions were generated
before relating the measurements to instruction latency and throughput.

## 9. Manual GUI test checklist

| Check | Expected |
|---|---|
| Application launches | Dashboard with system information, empty “Last benchmark” state |
| Navigation | All five sidebar entries switch pages; title in the header changes |
| Themes | Theme button switches dark ↔ light on every page, including edit boxes and charts |
| Run Required / Selected / All | Correct operations measured; Run Selected with nothing selected shows an error |
| Input validation | Repetitions 0, trials 101, exponent 5 → error message, run not started |
| Responsiveness | Window can be moved / resized during a run; session timer updates ~10× per second |
| Cancel | Status becomes Cancelling → Cancelled; partial results labelled as partial |
| Results | Table, five charts, log-axis toggle, trials and sample views use the last run |
| CSV export | File opens in Excel; contains configuration, CPU, compiler and all trials |
| Register simulator | Start / Pause / Resume / Step / Reset / Replay; index 0–999; result matches benchmark |
| Live Demonstration Mode | Warning shown; simulator follows the operation being measured |
| Close during a run | Application exits cleanly |
