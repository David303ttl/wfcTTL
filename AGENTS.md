# AGENTS.md

This file defines repo-specific operating rules for coding agents.

## Project Scope

- Target platform: Windows only.
- Deliverable: standalone desktop app only.
- No plugin deliverables (no CLAP/VST3/AU shipping targets).

## Hard Edit Boundaries

- Do not modify the submodules under `libs/` (`libs/JUCE`) or the vendored `libs/catch2`.
- `libs/CMakeLists.txt` is project-owned build wiring and may be edited.
- If a fix would normally require changes in a submodule, implement it from project-owned code under `src/` and wire it from top-level `CMakeLists.txt`.
- Add a dependency only when project code uses it; remove it in the same change that removes its last use.

## Runtime/Architecture Notes

- The app is a plain JUCE application: `src/main.cpp` starts it, `ui::MainWindow` (`src/ui/main_window.*`) owns the top-level window and restores its bounds, and `ui::AppEditor` (`src/ui/app_editor.*`) is the root component.
- JUCE modules are compiled once in the `wfcTTL-juce` target; every other target gets JUCE by linking `wfcTTL-impl`.
- Preview audio uses JUCE audio devices (`src/app/preview_controller.*`).

## UI/Product Direction

- App is not a synthesizer product.
- MIDI is not required for product behavior.
- Keep UI focused on standalone audio playback/handling workflows.
- Dark mode only.

## Pre-Release Policy

- The project is pre-release. No version bumps (documents, schemas, formats) and no backward compatibility.
- `PROJECT_VERSION` in `CMakeLists.txt` is the sole version for wfcTTL and its persisted `schema_version` fields. Project-owned modules, tests, fixtures, and data paths use unversioned names.
- Clean cutover: no migration code, legacy readers or compat aliases. Update all producers and consumers in the same change.
- An unsupported `schema_version` is rejected with an actionable error.
- Never change licensing without an explicit user decision.

## Metadata and Checksums

- Add persisted metadata only when an identified reader uses it for a concrete purpose, such as an app workflow, a test, fixture reproduction, or an external contract. Prefer deriving values from data the project already owns.
- Add SHA-256 or another cryptographic digest only when that consumer needs a cryptographic property and actually verifies the digest. A test that checks exact bytes can compare them directly or use a test-local fingerprint.
- When a field loses its last consumer, remove it from its writers, checked-in data, and docs in the same change.

## Build & Verification

- Use only the `build/` directory for local configure/build steps.
- Do not create alternate build directories (for example `build-*`) unless the user explicitly asks.
- Configure:
  - `cmake -S . -B build`
- Build standalone:
  - `cmake --build build --config Release --target wfcTTL-standalone --parallel`
- Expected output:
  - `dist/wfcTTL.exe`
  - `dist/LICENSE.md`
- Package release (`wfcTTL.exe`, `LICENSE.md`, `wfcTTL-manual.pdf` in `dist/wfcTTL-<version>-win64.zip`):
  - `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/package_release.ps1`

When changing standalone host/audio behavior, always run a fresh configure + standalone build.

**Testing**: See [docs/TESTING_GUIDE.md](docs/TESTING_GUIDE.md) for detailed guidance on writing and running tests.

## Required Safety Checks Before Finishing

1. Confirm no submodule edits:
   - `git submodule foreach --recursive "git status --short"`
   - Must be empty for all submodules under `libs/`.
2. Confirm only intended project-owned files changed.
3. Summarize what was changed and why.

## Preferred Change Locations

- Product/application logic: `src/`
- Application window and startup: `src/main.cpp`, `src/ui/main_window.*`
- Build wiring: top-level `CMakeLists.txt`

## Planning

For a non-trivial feature or architectural change, apply `docs/ARCHITECTURE_GUIDELINES.md` (feature classification, ownership and thread-boundary rules) before coding. Constraints in this file win over the other documents.

## Definition of Done

Checked on the files a change touched and on the code that calls them.

- No dead code, commented-out blocks, debug output, compatibility layers, fallbacks or migration code.
- No duplicate logic: search for existing helpers and reuse or extend them.
- No magic numbers: named constants with units and one owner each.
- Errors are returned through `Result<T>` (`core/result.h`).
- Style follows `.clang-format` and `.clang-tidy` (line length 100, 4-space indent).
- Audio thread: no allocation, locking or blocking I/O; no heavy DSP on the UI thread.
- Same input, settings and seed give the same output; preview renders what export writes.
- All targets build with no warnings (`/W4`, warnings as errors).
- `ctest --preset default` passes.
- Tests are added or changed for the behavior and named by what they check.
- Report what was run and its result. A check that was not run is "not run".

## Git and Commit Policy

- Do not create commits, push, amend, rebase, or otherwise rewrite Git history unless the user explicitly requests that action.
- When the user requests a commit, use the Conventional Commits format (`<type>[(scope)][!]: <description>`).
- Do not add `Co-authored-by`, contributor credits, or other contribution-attribution trailers unless the user explicitly requests them.

## Communication Expectations

- Be explicit about assumptions.
- If a request conflicts with this file (for example, editing `libs/`), explain and propose an equivalent `src/`-only approach.
