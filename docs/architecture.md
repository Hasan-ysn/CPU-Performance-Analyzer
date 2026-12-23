# Application architecture

The native C11 GUI initializes system information and benchmark inputs. The Win32 event loop owns the dashboard, configuration, live monitor, results and CPU-details pages. Drawing and user-interface updates occur outside the timed benchmark batches. The GUI launches a worker through the benchmark engine, reads progress under a critical section and posts progress messages for UI updates.

```mermaid
flowchart LR
    GUI[Win32 message loop] -->|validated configuration| Worker[Benchmark worker]
    Worker --> Kernels[Arithmetic kernels]
    Worker --> QPC[Performance counter]
    Worker --> Report[Trial statistics and validation]
    Report -->|completed data| GUI
    GUI --> CSV[CSV export]
    Report --> Model[Virtual CPU trace]
    Model --> GUI
    Compiler[Compiler] --> Listing[Assembly listing]
    Listing --> Parser[Assembly classifier]
    Parser --> GUI
```

## Responsibilities

| Module | Responsibility |
| --- | --- |
| benchmark_ops.c | Seven independent kernels process 1,000 floats into an output array |
| benchmark.c | Configuration, deterministic inputs, warm-up, batching, cancellation, validation and metrics |
| timer.c | Monotonic Windows performance-counter time |
| cpu_model.c | Virtual instruction/data memory and register-transfer state |
| cpu_trace.c | Trace generation, playback, pause, step, replay and reset |
| gui.c and page modules | Native desktop message loop, thread coordination and input |
| chart.c and theme.c | GDI graphics, charts and light/dark appearance |
| cpu_info.c and assembly_info.c | CPU/OS/compiler details and textual assembly classification |
| results.c | CSV serialization and result formatting |

## Virtual CPU

The model uses a 32-bit instruction word with the highest byte as opcode and the lower 24 bits as a virtual operand address. It loads the selected input, applies the operation, stores the result and halts. Virtual regions are instruction memory at 0x0000, input values at 0x1000, output at 0x2000, and constants at 0x3000 and 0x3004. The model displays PC, MAR, MDR, IR and ACC and compares its final value with the corresponding real benchmark output.

The measured host benchmark and the model have independent state. Model transfers count educational steps.

## Packaging

CMake produces the application and a matching assembly listing. The portfolio copy resolves the listing relative to the executable and copies it next to the application at build time. CSV export uses a user-selectable save location. The core benchmark and tests also have a non-Windows configuration, while the desktop UI requires Windows.

