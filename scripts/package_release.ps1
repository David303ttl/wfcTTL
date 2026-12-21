<#
.SYNOPSIS
Builds, verifies, renders the manual, and packages a wfcTTL release archive.

.DESCRIPTION
Runs a fresh CMake configure and Release build in build/, executes CTest suites,
renders dist/wfcTTL-manual.pdf, verifies executable version metadata, and writes
dist/wfcTTL-<version>-win64.zip containing wfcTTL.exe, LICENSE.md, and
wfcTTL-manual.pdf.

.EXAMPLE
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/package_release.ps1
#>
param(
    [string]$OutDir = "",
    [string]$Edge = "",
    [switch]$FastTestsOnly,
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
if (-not $OutDir) { $OutDir = Join-Path $root "dist" }
$OutDir = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutDir)

function Invoke-Checked {
    param([string]$FilePath, [string[]]$ArgumentList)
    & $FilePath @ArgumentList
    if ($LASTEXITCODE -ne 0) {
        throw "Command failed ($LASTEXITCODE): $FilePath $($ArgumentList -join ' ')"
    }
}

Push-Location $root
try {
    $submoduleStatus = & git submodule foreach --recursive "git status --short"
    if ($LASTEXITCODE -ne 0) { throw "git submodule status check failed" }
    $dirtyLines = $submoduleStatus | Where-Object { $_ -and $_ -notmatch '^Entering ' }
    if ($dirtyLines) {
        throw "Submodules under libs/ have uncommitted changes:`n$($dirtyLines -join "`n")"
    }

    $cmakeText = Get-Content (Join-Path $root "CMakeLists.txt") -Raw
    if ($cmakeText -notmatch 'project\(\s*wfcTTL\s+VERSION\s+([0-9.]+)') {
        throw "project version not found in CMakeLists.txt"
    }
    $version = $Matches[1]

    Invoke-Checked "cmake" @("-S", ".", "-B", "build")
    Invoke-Checked "cmake" @("--build", "build", "--config", "Release", "--target", "wfcTTL-standalone", "wfcTTL-tests", "--parallel")

    if (-not $SkipTests) {
        $hasRealAudio = Test-Path (Join-Path $root "input\SCWS-tests.wav")
        $preset = if ($hasRealAudio -and -not $FastTestsOnly) { "all" } else { "default" }
        Invoke-Checked "ctest" @("--preset", $preset, "--output-on-failure", "--parallel")
    }

    $manualPath = Join-Path $OutDir "wfcTTL-manual.pdf"
    $manualScript = Join-Path $PSScriptRoot "build_manual.ps1"
    $manualArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $manualScript, "-Output", $manualPath)
    if ($Edge) { $manualArgs += @("-Edge", $Edge) }
    Invoke-Checked "powershell" $manualArgs

    $exePath = Join-Path $root "dist\wfcTTL.exe"
    $licensePath = Join-Path $root "dist\LICENSE.md"
    foreach ($required in @($exePath, $licensePath, $manualPath)) {
        if (-not (Test-Path $required)) { throw "Missing release artifact: $required" }
    }

    $exeVersion = (Get-Item $exePath).VersionInfo.ProductVersion
    if ($exeVersion -ne $version) {
        throw "Version mismatch: wfcTTL.exe reports '$exeVersion', expected '$version'"
    }

    New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
    $bundleName = "wfcTTL-$version-win64"
    $zipPath = Join-Path $OutDir "$bundleName.zip"
    if (Test-Path $zipPath) { Remove-Item $zipPath -Force }

    $stageRoot = Join-Path ([IO.Path]::GetTempPath()) "wfcTTL-release-$PID"
    $stageBundle = Join-Path $stageRoot $bundleName
    New-Item -ItemType Directory -Force -Path $stageBundle | Out-Null
    try {
        Copy-Item $exePath (Join-Path $stageBundle "wfcTTL.exe")
        Copy-Item $licensePath (Join-Path $stageBundle "LICENSE.md")
        Copy-Item $manualPath (Join-Path $stageBundle "wfcTTL-manual.pdf")
        Compress-Archive -Path $stageBundle -DestinationPath $zipPath -CompressionLevel Optimal
    }
    finally {
        Remove-Item $stageRoot -Recurse -Force -ErrorAction SilentlyContinue
    }

    $zipSizeMiB = [Math]::Round((Get-Item $zipPath).Length / 1MB, 2)
    "packaged: $zipPath ($zipSizeMiB MiB, version $version)"
}
finally {
    Pop-Location
}
