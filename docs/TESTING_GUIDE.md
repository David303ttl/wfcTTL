# Testing Guide

How to run and write wfcTTL tests.

## Running Tests

```powershell
# Build tests
cmake --build build --config Release --target wfcTTL-tests --parallel

# Fast suites and the Unicode path source scan
ctest --preset default --output-on-failure --parallel

# Every suite, including the heavy and real-audio ones
ctest --preset all --output-on-failure --parallel

# One suite by label
ctest --test-dir build -C Release -L real-audio --output-on-failure

# One executable, optionally filtered by Catch tag
build/tests/Release/wfcTTL-tests-detection.exe "[detection]"
```

Suites labeled `fast` finish in seconds and need no real audio file. Suites labeled `heavy` (real-audio, performance, stress) read `input/SCWS-tests.wav`, a private file that is not in the repository; without it CTest reports them as disabled.

Debug runs (`ctest --preset debug`) leave out the performance suite, whose budgets apply to optimized builds. Run it in Release before closing work that touches detection.

## Test Targets

| Target | Labels | Scope |
|--------|--------|-------|
| `wfcTTL-tests-unit` | `unit`, `fast`, `core` | Core, DSP, IO, settings and library helpers |
| `wfcTTL-tests-detection` | `detection`, `component`, `fast`, `core` | Detection engine |
| `wfcTTL-tests-selection` | `selection`, `component`, `fast`, `core` | Selection engine |
| `wfcTTL-tests-export` | `export`, `component`, `fast`, `core` | Export packaging and cancellation |
| `wfcTTL-tests-pipeline` | `pipeline`, `integration`, `fast`, `core` | Pipeline integration |
| `wfcTTL-tests-ui` | `ui`, `fast`, `core` | UI workflow, managers and views |
| `wfcTTL-tests-real-audio-integration` | `real-audio`, `integration`, `heavy` | End-to-end real-audio pipeline |
| `wfcTTL-tests-performance` | `real-audio`, `performance`, `heavy`, `timing` | Runtime and memory budgets, Release only |
| `wfcTTL-tests-stress` | `real-audio`, `stress`, `heavy` | Malformed input, soak, cancellation and leaks |

Targets, CTest registrations and labels live in `tests/CMakeLists.txt`. Tests use the vendored Catch2 v2 (`libs/catch2`).

## Writing Tests

### One Case per Subject

Each unit under test or workflow has one `TEST_CASE`, named after the subject. Every behavior it checks is a `SECTION` named after that behavior. Setup that all sections share (detector, config, input signal) lives in the case body before the sections, not in each section.

### One Owner per Property

Add to the section that already owns the property. A second section that asserts a subset of the first costs run time and hides which one is authoritative.

| Property | Owner |
|---|---|
| Detector determinism (repeated runs, parallelism, modes) | `detection_engine.cpp`, the determinism section of "Detector contracts, telemetry and determinism"; on real audio, the default-detection section in `real_audio_pipeline_integration.cpp` |
| Orchestrator determinism | the "Pipeline determinism holds across repeated runs" section in `pipeline_integration.cpp` |
| Real-audio pipeline output, progress contract and byte-identical reruns | the `[rerun]` section in `real_audio_pipeline_integration.cpp` |
| Runtime and memory budgets | `performance_regression.cpp` |
| Repeated-run, cancel and leak behavior | `stress_and_memory.cpp` |
| Behavior of the application's panels | the tab cases in `main_panel_interaction.cpp` |

### Shared Helpers

`tests/test_utils.h` owns the helpers that more than one test needs. Do not define local copies.

| Helper | Purpose |
|--------|---------|
| `uniqueTempRoot(name)` | Empty directory under a per-process root in `build/test-scratch/`, removed on normal exit, including after failed assertions |
| `uniqueNonAsciiTempRoot(suffix)` | The same under a non-ASCII directory name |
| `makeSine(periodSamples, cycles, amplitude)` | Sine with whole periods |
| `makeMonoBuffer(samples, sampleRate)` | `AudioBuffer` from samples |
| `readTextFile(path)` | Reads UTF-8 text and requires success |
| `readJsonFile(path)` | Parses a JSON file into a `juce::var` |

`tests/wav_test_utils.h` provides `writeWavSamples(path, sampleRate, samples)` for tests that need a WAV file.

### Application UI Tests

`tests/main_panel_interaction.cpp` builds the complete editor (`ui::AppEditor`) with `HostAudio::Offline` and a temporary data root. It opens no window, so press buttons through `onClick` and select list rows directly, then assert on component state. Use [`scripts/drive_standalone.ps1`](../scripts/README.md) only for what needs the real window, such as rendering.

### Outputs and Checks

Files a test creates go under `build/test-scratch/` through `uniqueTempRoot`. Tests keep no recorded output snapshots or output hashes: reproducibility is checked by running twice and comparing, and correctness against properties of the output such as length, peak and boundaries. JSON output is checked by parsing it (`readJsonFile`), not by searching its text.

Audio a test needs is generated in test code. `input/SCWS-tests.wav` is the only real-audio fixture and stays private.
