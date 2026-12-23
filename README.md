# CPU Performance Analyzer

A native Windows application that measures floating-point array workloads and demonstrates how a teaching processor handles an arithmetic instruction. Developed for a computer organization project by Hasan Yassin, Jawad Srour and Jawad Kourani.

**Status:** Version 1.0 source snapshot. Release build and automated tests verified on Windows using GCC 16.2.0.

![Application dashboard from the academic project presentation](assets/screenshots/dashboard.png)

## What it does

- Benchmarks addition, multiplication, division, natural logarithm, subtraction, square root and power on 1,000-element arrays of 32-bit floats.
- Uses a high-resolution Windows performance counter, optional warm-up, repeated trials and batched measurements. Reports median, mean, spread, throughput and result validation.
- Displays benchmark progress from a worker thread, supports cancellation and exports CSV results.
- Visualizes PC, MAR, MDR, IR and accumulator transfers in a separate educational processor.
- Inspects generated assembly and shows compiler flags, CPU details and detected instruction sets.

| Stack | Role |
| --- | --- |
| C11, Win32 API, GDI | Native application, controls and chart rendering |
| CMake, GCC or MSVC | Build and assembly generation |
| QueryPerformanceCounter | High-resolution elapsed-time measurement |
| CTest | Automated benchmark and virtual CPU checks |

## Architecture

```mermaid
flowchart TD
    A[Win32 GUI] --> B[Benchmark worker]
    B --> C[Seven arithmetic kernels]
    B --> D[Timing, validation and statistics]
    D --> E[Charts and CSV export]
    D --> F[Educational trace controller]
    F --> G[Virtual registers and memory]
    H[Compiler-generated assembly] --> I[Assembly analysis]
    I --> A
```

[Architecture](docs/architecture.md) · [Benchmark methodology](docs/Benchmark_Methodology.md) · [Technical report](docs/technical-report.md)

## Build from source

Windows 10/11 x64 with CMake 3.16+ and a C11 development toolchain is required. The application uses Windows system libraries. For MinGW-w64 with Ninja on the PATH, run:

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
.\build\bin\CPUPerformanceAnalyzer.exe
```

With Visual Studio 2022 and its Desktop development with C++ workload, use a Developer PowerShell:

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\bin\Release\CPUPerformanceAnalyzer.exe
```

The build generates a compiler-specific assembly listing and copies it under the executable's `assembly/` directory. Keep that directory beside the executable for the assembly investigation. Optional `-DCPA_NATIVE_ARCH=ON` enables native-target GCC optimization or AVX2 for MSVC.

## Run an experiment

Choose **Benchmark**, select operations, configure repetitions, trials and exponent, and use Accurate Benchmark Mode. Select **Results** for charts, per-trial details and CSV export. Open **Live Monitor** to step through the educational register model. The **CPU Details** tab provides compiler and assembly context. See the [user guide](docs/user-guide.md).

![Educational register model and actual benchmark progress](assets/screenshots/live-monitor.png)

## Testing and observed results

Both CTest executables passed in a fresh Release build of the portfolio source. An archived Accurate-mode result on an Intel Core i7-7820HQ with MinGW-w64 GCC 16.2.0 (5,000 passes per trial, seven trials, 200 warm-ups) recorded the following medians per complete 1,000-element pass.

| Operation | Median | Validation |
| --- | ---: | --- |
| Addition | 181.3 ns | PASS |
| Multiplication | 176.7 ns | PASS |
| Division | 223.1 ns | PASS |
| Natural logarithm | 28.002 µs | PASS |

![Required-operation comparison captured during the academic project](assets/screenshots/required-chart.png)

These values are from one recorded run. Results depend on compiler vectorization, runtime libraries, CPU state, background load and timing overhead. Refer to the [recorded result table](assets/screenshots/required-results.png) and the [technical report](docs/technical-report.md) for the experimental context and the evidence limitations.

## Repository structure

- `src/benchmark` — array kernels, timer and measurement/statistics engine
- `src/cpu_simulator` — virtual register state and replayable transfer traces
- `src/gui`, `src/graphics` — Win32 pages and GDI rendering
- `src/system`, `src/results` — system information, assembly inspection and export
- `tests` — benchmark and simulation regression programs
- `docs`, `assets/screenshots` — technical explanation and project screenshots

## Limitations

The timer measures a whole array-processing pass. Virtual register-transfer steps illustrate a teaching model. Neither provides direct counts of cycles spent by physical execution units. Live Demonstration Mode can add competing activity, and the assembly classifier relies on a textual heuristic for known compiler formats.

## Contributors

Hasan Yassin, Jawad Srour and Jawad Kourani. The source snapshot preserves the collaborative academic implementation and includes a portability adjustment to the assembly and CSV paths for release packaging.

## Technical report (PDF)

[Download the technical report](docs/technical-report.pdf).

## Windows release

[Download the verified Windows x64 v1.0.0 release](https://github.com/Hasan-ysn/CPU-Performance-Analyzer/releases/tag/v1.0.0). Extract the complete ZIP and keep the generated assembly listing with the executable.

## License

Project-owned source code is available under the [MIT License](LICENSE). Third-party components and dependencies retain their respective licenses.
