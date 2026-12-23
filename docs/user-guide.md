# User guide

## Setup

Build with the commands in the [README](../README.md), then start the application. Keep the generated assembly subfolder beside the executable. The program works offline.

## Benchmark

1. Open Benchmark. Select the operations and enter repetitions, number of trials and the exponent for power. Accepted ranges are 1–1,000,000 repetitions, 1–100 trials and -4 to 4 for the exponent.
2. Leave warm-up enabled for the default experiment. Keep Accurate Benchmark Mode selected for recorded experiments.
3. Use Run Required Tests, Run Selected or Run All. The live monitor shows operation, trial and repetition. Cancel ends work after a batch boundary.
4. Open Results to inspect the summary, five chart modes, trial-level samples and output validation.
5. Export CSV to a location you choose. Include CPU, compiler, flags, trial configuration and the actual captured data when reporting measurements.

## Register-level demonstration

In Live Monitor, select an operation and a sample element from 0 to 999. Use Start Trace, Pause, Resume, Step Forward, Reset and Replay. The register cards and virtual instruction listing show how values propagate. Verify the simulated result against the measured result where applicable.

## Generated assembly

Open CPU Details after the build. Its assembly classifier displays relevant scalar, packed or library-call patterns for each kernel. If the assembly listing cannot be located, regenerate it with `cmake --build build --target assembly` and use Browse to select the listing. Expect compiler-dependent output.

The measurements include whole-loop and memory overhead. Repeat comparable configurations on the same system and examine trial spread before drawing conclusions.
