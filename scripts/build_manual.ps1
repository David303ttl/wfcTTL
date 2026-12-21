<#
.SYNOPSIS
Renders docs/manual/manual.html to dist/wfcTTL-manual.pdf with headless Microsoft Edge.

.DESCRIPTION
The @VERSION@ placeholder is replaced by the project version from CMakeLists.txt.

.EXAMPLE
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build_manual.ps1
#>
param(
    [string]$Output = "",
    [string]$Edge = ""
)

$ErrorActionPreference = "Stop"
$root = Split-Path $PSScriptRoot -Parent
$sourceDir = Join-Path $root "docs\manual"
if (-not $Output) { $Output = Join-Path $root "dist\wfcTTL-manual.pdf" }
$Output = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Output)

if (-not $Edge) {
    $installs = @(${env:ProgramFiles(x86)}, $env:ProgramFiles) | ForEach-Object {
        Join-Path $_ "Microsoft\Edge\Application\msedge.exe"
        Join-Path $_ "Microsoft\EdgeCore\*\msedge.exe"
    }
    $Edge = Get-Item $installs -ErrorAction SilentlyContinue |
        Sort-Object { [version]$_.VersionInfo.FileVersion } -Descending |
        Select-Object -First 1 -ExpandProperty FullName
}
if (-not $Edge -or -not (Test-Path $Edge)) { throw "Microsoft Edge not found; pass -Edge <path to msedge.exe>" }

$cmake = Get-Content (Join-Path $root "CMakeLists.txt") -Raw
if ($cmake -notmatch 'project\(\s*wfcTTL\s+VERSION\s+([0-9.]+)') { throw "project version not found in CMakeLists.txt" }
$version = $Matches[1]

$html = (Get-Content (Join-Path $sourceDir "manual.html") -Raw -Encoding UTF8).Replace("@VERSION@", $version)
foreach ($image in [regex]::Matches($html, 'src="([^"]+)"')) {
    $path = Join-Path $sourceDir $image.Groups[1].Value
    if (-not (Test-Path $path)) { throw "missing image: $path" }
}

$work = Join-Path ([IO.Path]::GetTempPath()) "wfcTTL-manual-$PID"
New-Item -ItemType Directory -Force -Path $work | Out-Null
try {
    Copy-Item (Join-Path $sourceDir "images") $work -Recurse
    $page = Join-Path $work "manual.html"
    [IO.File]::WriteAllText($page, $html, (New-Object Text.UTF8Encoding($false)))

    New-Item -ItemType Directory -Force -Path (Split-Path $Output) | Out-Null
    if (Test-Path $Output) { Remove-Item $Output }
    $arguments = @(
        "--headless", "--disable-gpu", "--no-pdf-header-footer", "--generate-pdf-document-outline",
        "--user-data-dir=`"$(Join-Path $work 'profile')`"",
        "--print-to-pdf=`"$Output`"",
        ([Uri]$page).AbsoluteUri
    )
    Start-Process -FilePath $Edge -ArgumentList $arguments -Wait -WindowStyle Hidden
    if (-not (Test-Path $Output)) { throw "Edge did not write $Output" }
}
finally {
    Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
}
"written: $Output (version $version)"
