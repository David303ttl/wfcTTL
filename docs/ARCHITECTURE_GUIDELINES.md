# Architecture Guidelines
## wfcTTL - Feature Planning and Engineering Governance

---

## 1. Purpose

This document defines project-level engineering rules for extending, refactoring, and reviewing the `wfcTTL` codebase.

Use this document before implementation when planning any new user story, feature, expansion, or architectural change.

---

## 2. Core Engineering Goals

- Maintainable growth under continuous feature delivery.
- Explicit execution-context safety (audio, worker, UI, I/O).
- Clear state ownership and lifecycle boundaries.
- Deterministic analysis and export behavior for identical input/configuration.
- Preview/export DSP parity where product requirements imply parity.
- Low coupling between UI, workflow orchestration, analysis, runtime, and persistence.
- Windows standalone scope preservation (no plugin deliverables).

---

## 3. System Mental Model

`wfcTTL` is a Windows standalone audio workflow application focused on:
- source audio inspection
- analysis and cycle extraction
- preview playback
- organization/library workflows
- export packaging

It is not treated as a generic synthesizer product or plugin target.

Primary architecture areas:
- UI layer (`src/ui`)
- Application/workflow orchestration (`src/app`, workflow-facing modules)
- Analysis/detection/selection pipeline (`src/pipeline`, `src/detection`, `src/selection`, `src/processing`)
- Application shell (`src/main.cpp`, `src/ui/main_window.*`, `src/ui/app_editor.*`)
- Preview engine (`src/app/preview_controller.*`, `src/ui/preview_coordinator.*`)
- I/O and persistence (`src/core` storage/json/file utilities and persistence services)
- Core and DSP primitives (`src/core`, `src/dsp`)

---

## 4. Execution Context Rules

Execution context must be explicit before implementation starts.

### 4.1 Audio Thread
- Allowed: realtime-safe signal path work, lock-minimized bounded operations, preallocated buffers.
- Forbidden: filesystem I/O, blocking waits, heap-heavy dynamic work in hot paths, UI calls.
- Contract: no per-sample heap allocation in hot DSP paths.

### 4.2 Worker/Background Context
- Allowed: analysis, heavy computation, preprocessing, non-realtime transforms.
- Forbidden: direct UI mutation without synchronization, assumptions of realtime timing.
- Contract: deterministic output for same input/configuration.

Analysis and import workers build an immutable waveform overview. The overview owns the shared mono samples, and the analysis cache and frame views share the overview. Preview can retain the samples independently.

### 4.3 UI Thread
- Allowed: interaction handling, view updates, workflow orchestration triggers.
- Forbidden: heavy DSP/analysis workloads.
- Contract: UI thread remains responsive and is not the hidden business-logic core.

### 4.4 I/O/Persistence Context
- Allowed: file reads/writes, manifest/session serialization.
- Forbidden: embedding persistence logic inside runtime audio path.
- Contract: a schema change updates every writer and reader in the same change. No migration or legacy readers; an unsupported `schema_version` is rejected with an actionable error ([AGENTS.md](../AGENTS.md) Pre-Release Policy).

The Windows app runs one instance per user to keep settings and recovery writes under one owner. Export and library writes use filesystem coordination for shared destinations.

### 4.5 Context Communication
- Cross-context communication must be explicit and thread-safe.
- A change to boundary ownership is recorded in this document.

---

## 5. State Ownership Rules

State must be assigned to one category and one primary owner.

- **Persistent state**: saved across sessions; requires schema/version discipline.
- **Session/workflow state**: active user workflow truth for current session.
- **Runtime state**: playback/runtime ephemeral state, never used as persistence truth.
- **Derived analysis state**: recomputable results; should remain rebuildable.
- **UI-only state**: view presentation details, not business truth.

Rules:
- UI does not own business truth.
- Derived state must be reproducible from source + configuration.
- Persistent and runtime state must not be mixed casually.
- New feature state must define owner, lifecycle, and synchronization path.

---

## 6. Dependency and Boundary Rules

- UI may depend on workflow/application services.
- Analysis, runtime, and core logic must not depend on UI code.
- Runtime/audio path must not depend on filesystem/serialization layers.
- Core modules should remain dependency-light and reusable.
- Framework-specific adapters stay at system edges.
- Do not modify the submodules under `libs/`; integrate from project-owned code under `src/` and the project CMake files.

---

## 7. Feature Classification Checklist

Before implementation, each feature must answer:

1. Which user workflow does this serve?
2. Which architectural area is primary owner?
3. Which execution context(s) run the core behavior?
4. What new or changed state categories are introduced?
5. Does it affect persistence format/schema?
6. Does it affect preview/export DSP parity expectations?
7. Does it require a new extension point or policy surface?
8. Does it change dependency direction or thread boundaries?
9. What tests verify correctness, determinism, and regressions?

If these cannot be answered clearly, pause feature coding and refine design first.

---

## 8. Refactoring Triggers

Refactor before adding more functionality when one or more are true:

- New feature requires touching unrelated layers with no clear owner.
- Execution/thread boundary becomes ambiguous.
- State categories are mixed or ownership is unclear.
- Preview and export behavior duplicates diverging DSP logic where parity is expected.
- Central coordinator/orchestrator knowledge keeps increasing.
- Existing abstractions block simple extension and force workaround code paths.
- This document no longer matches implementation reality.

---

## 9. Extension-Point Policy

Extension mechanisms are justified only by repeated change pressure, not by speculation.

Preferred extension domains:
- detection methods
- selection strategies
- worker operations
- export policies

For other areas, keep implementation simple until recurring requirements prove extensibility value.
