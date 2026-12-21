# wfcTTL

A modular toolkit for extracting, analyzing, and exporting single-cycle waveforms (SCW) from audio files.

**Platform**: Windows 10/11 only (standalone desktop application)

---

## Features

- **Import**: Load audio files (WAV, AIFF, FLAC, MP3, OGG)
- **Detection**: Automatic cycle detection (Zero Crossing, Autocorrelation, Spectral)
- **Analysis**: Feature extraction (spectral centroid, F0, RMS, odd-even ratio)
- **Selection**: Configurable strategies (Threshold Unique, MaxMin) with similarity controls
- **Cycle Correction**: Adjust detected cycle boundaries with optional snap to zero crossing
- **Library**: Save cycles to a folder you choose, with names, tags, search and audition
- **Preview**: Loop audition with device selection and gain control
- **Export**: Chain files for hardware samplers at 128–2048 samples per frame, optional target-length cycles, from the current analysis and the library in any mix

---

## Quick Start

### Prerequisites

- Windows 10 or 11
- CMake 3.28+
- Visual Studio 2026 (C++20 support)
- Microsoft Edge (optional, for rendering the PDF manual)

### Build

```powershell
cmake -S . -B build
cmake --build build --config Release --target wfcTTL-standalone --parallel
```

Expected output:
- `dist/wfcTTL.exe`
- `dist/LICENSE.md` (copied on every build of the app)

To build the PDF manual (`dist/wfcTTL-manual.pdf`) or the release archive (`dist/wfcTTL-<version>-win64.zip`):

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build_manual.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/package_release.ps1
```

### Diagnostic Log

The application appends diagnostics to `Documents\David303ttl\wfcTTL\logs\wfcTTL.log`; the previous file is `wfcTTL.log.1`. Lines name files without their folders. The Settings tab has an Open Log Folder button.

### Run Tests

```powershell
cmake --build build --config Release --target wfcTTL-tests --parallel
ctest --preset default --output-on-failure --parallel
```

See [Testing Guide](docs/TESTING_GUIDE.md) for all presets and real-audio suites.

---

## Documentation

| Document | Purpose |
|----------|---------|
| [User Manual](docs/manual/manual.html) | End-user quick guide and manual (rendered to PDF by `scripts/build_manual.ps1`) |
| [Architecture Guidelines](docs/ARCHITECTURE_GUIDELINES.md) | Feature classification and architecture safety rules |
| [Testing Guide](docs/TESTING_GUIDE.md) | Writing and running tests |
| [All Documentation](docs/README.md) | Documentation index and navigation |

### For Coding Agents

If you are using a coding agent or LLM, read [AGENTS.md](AGENTS.md) first. It defines:
- Hard constraint: no edits to the submodules under `libs/`
- Windows standalone scope only
- Build directory policy (`build/`)
- Required safety checks before finishing

---

## Architecture

wfcTTL follows a layered architecture:

```
UI Layer → Application Layer → Pipeline Layer → Algorithm Layer → DSP Layer → Core Layer
```

---

## License

This project is released under the GNU General Public License, version 3 or later. See [LICENSE.md](LICENSE.md) for details.

---
