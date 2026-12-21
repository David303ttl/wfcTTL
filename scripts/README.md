# Scripts

This directory contains utility scripts for maintaining and configuring the project codebase.

## `build_manual.ps1`

Renders the user manual `docs/manual/manual.html` to `dist/wfcTTL-manual.pdf` with headless Microsoft Edge. The version on the cover comes from `CMakeLists.txt`. Run it when packaging a release.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build_manual.ps1
```

The screenshots are in `docs/manual/images/`; refresh them when the UI they show changes.

## `package_release.ps1`

Runs a fresh CMake configure, Release build of `wfcTTL-standalone` and `wfcTTL-tests`, CTest (`all` when `input/SCWS-tests.wav` is present, otherwise `default`), renders the PDF manual, verifies the executable version resource, and bundles `dist/wfcTTL-<version>-win64.zip`.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/package_release.ps1
```

## `drive_standalone.ps1`

Runs a UI scenario against the built standalone app on a hidden Windows desktop, so it does not take the mouse, keyboard or focus. Files at the top of the app data folder are restored afterwards, and sessions the scenario creates are moved to the output directory. Subfolders such as `favorites` and `presets` are not restored. Close any running wfcTTL first. A run that prints `ERROR: wfcTTL exited with code` has failed, even if every scenario step passed.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/drive_standalone.ps1 -Scenario scenario.ps1 -OutDir $env:TEMP\wfc-ui
```

A scenario is PowerShell that calls the driver's functions:

```powershell
Invoke-Named "Detect+Analyze" | Out-Null
Invoke-Named "Analyze" | Out-Null
Wait-Idle            # returns the "State: ..." line
Save-Shot "detected"
```

| Function | Purpose |
|---|---|
| `Invoke-Named`, `Test-Enabled` | Press a button by its label, or ask whether it is enabled |
| `Set-Toggle`, `Set-Slider`, `Select-Row`, `Select-Item` | Change a checkbox, a slider or dropdown (by order on the tab) or a list row |
| `Open-File` | Import a file through the file dialog |
| `Click-Row`, `Move-Mouse`, `Move-InShot`, `Set-Text` | Mouse and keyboard input for list rows, the waveform and text boxes. Buttons ignore posted clicks |
| `Get-Matching` | First label whose text matches a regular expression |
| `Wait-Idle` | Wait for the running operation to finish |
| `Save-Shot` | Write a PNG of the window |

Behaviour that does not need the real window belongs in `tests/main_panel_interaction.cpp`, which runs the whole editor in-process in under a second.
