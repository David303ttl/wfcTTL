<#
.SYNOPSIS
Runs a UI scenario against the standalone app on a hidden Windows desktop.

.DESCRIPTION
The app and the driver run on their own desktop, so they cannot take the mouse, keyboard or
focus of the interactive session. Controls are driven through UI Automation patterns. App data
files are restored afterwards and sessions created by the scenario are moved to the output
directory. Only the files at the top of the data root are restored; favorites, presets and
other subfolders keep what the scenario writes.

Controls without a usable automation pattern (list rows, the waveform, text boxes, the file
dialog) are driven with window messages. Buttons ignore posted clicks; use Invoke-Named.

The scenario is a PowerShell file that calls the functions defined here.

.EXAMPLE
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/drive_standalone.ps1 `
    -Scenario my_scenario.ps1 -OutDir $env:TEMP\wfc-ui
#>
param(
    [Parameter(Mandatory = $true)][string]$Scenario,
    [Parameter(Mandatory = $true)][string]$OutDir,
    [string]$Exe = "",
    [string]$DataRoot = (Join-Path ([Environment]::GetFolderPath('MyDocuments')) "David303ttl\wfcTTL"),
    [switch]$OnPrivateDesktop
)

$ErrorActionPreference = "Stop"
if (-not $Exe) { $Exe = Join-Path $PSScriptRoot "..\dist\wfcTTL.exe" }
Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes, System.Drawing
Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class Native {
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    public struct STARTUPINFO {
        public int cb; public string lpReserved, lpDesktop, lpTitle;
        public int dwX, dwY, dwXSize, dwYSize, dwXCountChars, dwYCountChars, dwFillAttribute, dwFlags;
        public short wShowWindow, cbReserved2; public IntPtr lpReserved2, hStdInput, hStdOutput, hStdError;
    }
    [StructLayout(LayoutKind.Sequential)]
    public struct PROCESS_INFORMATION { public IntPtr hProcess, hThread; public int dwProcessId, dwThreadId; }
    public struct RECT { public int L, T, R, B; }
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern bool CreateProcessW(string app, string cmd, IntPtr pa, IntPtr ta, bool inherit, uint flags,
        IntPtr env, string cwd, ref STARTUPINFO si, out PROCESS_INFORMATION pi);
    [DllImport("user32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    public static extern IntPtr CreateDesktopW(string name, IntPtr device, IntPtr mode, int flags, uint access, IntPtr sa);
    [DllImport("user32.dll")] public static extern bool CloseDesktop(IntPtr desktop);
    [DllImport("kernel32.dll")] public static extern uint WaitForSingleObject(IntPtr h, uint ms);
    [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);

    public struct POINT { public int X, Y; }
    [DllImport("user32.dll")] static extern bool ScreenToClient(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] static extern IntPtr ChildWindowFromPointEx(IntPtr h, POINT p, uint flags);
    [DllImport("user32.dll")] public static extern bool PostMessageW(IntPtr h, uint msg, IntPtr w, IntPtr l);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr SendMessageW(IntPtr h, uint msg, IntPtr w, string l);
    public static IntPtr WindowAt(IntPtr top, int x, int y) {
        IntPtr h = top;
        while (true) {
            POINT p = new POINT(); p.X = x; p.Y = y; ScreenToClient(h, ref p);
            IntPtr child = ChildWindowFromPointEx(h, p, 1);   // CWP_SKIPINVISIBLE
            if (child == IntPtr.Zero || child == h) return h;
            h = child;
        }
    }
    public static void PostMouse(IntPtr h, uint msg, int buttons, int x, int y) {
        POINT p = new POINT(); p.X = x; p.Y = y; ScreenToClient(h, ref p);
        PostMessageW(h, msg, (IntPtr)buttons, (IntPtr)((p.Y << 16) | (p.X & 0xFFFF)));
    }
}
"@
if (-not $OnPrivateDesktop) {
    New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
    $log = Join-Path (Resolve-Path $OutDir).Path "scenario.log"
    $desktopName = "wfcTTL-ui-$PID"
    $desktop = [Native]::CreateDesktopW($desktopName, 0, 0, 0, 0x10000000, 0)   # GENERIC_ALL
    if ($desktop -eq [IntPtr]::Zero) { throw "cannot create a private desktop" }
    try {
        $inner = 'powershell -NoProfile -ExecutionPolicy Bypass -File "{0}" -Scenario "{1}" -OutDir "{2}" -Exe "{3}" -DataRoot "{4}" -OnPrivateDesktop' -f `
            $PSCommandPath, (Resolve-Path $Scenario).Path, (Resolve-Path $OutDir).Path, $Exe, $DataRoot
        $si = New-Object Native+STARTUPINFO
        $si.cb = [Runtime.InteropServices.Marshal]::SizeOf($si)
        $si.lpDesktop = $desktopName
        $pi = New-Object Native+PROCESS_INFORMATION
        $command = 'cmd.exe /s /c "{0} > "{1}" 2>&1"' -f $inner, $log
        # CREATE_NO_WINDOW
        if (-not [Native]::CreateProcessW([NullString]::Value, $command, 0, 0, $false, 0x08000000, 0, [NullString]::Value, [ref]$si, [ref]$pi)) {
            throw "cannot start the driver on the private desktop"
        }
        [Native]::WaitForSingleObject($pi.hProcess, [uint32]::MaxValue) | Out-Null
        [Console]::OutputEncoding = [System.Text.Encoding]::UTF8
        Get-Content $log -Encoding UTF8
    }
    finally {
        [Native]::CloseDesktop($desktop) | Out-Null
    }
    return
}

[Native]::SetProcessDPIAware() | Out-Null
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$script:Process = $null
$script:Launched = @()
$script:Window = $null
$script:Handle = [IntPtr]::Zero

function Start-App {
    $si = New-Object Native+STARTUPINFO
    $si.cb = [Runtime.InteropServices.Marshal]::SizeOf($si)
    $pi = New-Object Native+PROCESS_INFORMATION
    $full = (Resolve-Path $Exe).Path
    if (-not [Native]::CreateProcessW($full, [NullString]::Value, 0, 0, $false, 0, 0, (Split-Path $full), [ref]$si, [ref]$pi)) {
        throw "cannot start $full"
    }
    $deadline = (Get-Date).AddSeconds(20)
    do {
        Start-Sleep -Milliseconds 50
        $script:Process = Get-Process -Id $pi.dwProcessId
        $null = $script:Process.Handle   # keeps the exit code readable after the process ends
    } while ($script:Process.MainWindowHandle -eq 0 -and (Get-Date) -lt $deadline)
    $script:Launched += $script:Process
    $script:Handle = $script:Process.MainWindowHandle
    $script:Window = [System.Windows.Automation.AutomationElement]::FromHandle($script:Handle)
    Start-Sleep -Milliseconds 1500
}

function Get-Elements([string]$Type = "") {
    $condition = if ($Type) {
        New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
            [System.Windows.Automation.ControlType]::$Type)
    } else { [System.Windows.Automation.Condition]::TrueCondition }
    @($script:Window.FindAll([System.Windows.Automation.TreeScope]::Descendants, $condition))
}

function Find-Named([string]$Name) {
    $condition = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::NameProperty, $Name)
    $script:Window.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $condition)
}

function Get-Matching([string]$Pattern) {
    foreach ($e in (Get-Elements "Text")) { if ($e.Current.Name -match $Pattern) { return $e.Current.Name } }
    return ""
}

function Invoke-Named([string]$Name) {
    $e = Find-Named $Name
    if (-not $e) { throw "no element named '$Name'" }
    if (-not $e.Current.IsEnabled) { return $false }
    $e.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    Start-Sleep -Milliseconds 250
    return $true
}

function Test-Enabled([string]$Name) { $e = Find-Named $Name; [bool]($e -and $e.Current.IsEnabled) }

function Set-Toggle([string]$Name, [bool]$On) {
    $p = (Find-Named $Name).GetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern)
    if (($p.Current.ToggleState.ToString() -eq "On") -ne $On) { $p.Toggle(); Start-Sleep -Milliseconds 250 }
}

function Set-Slider([int]$Index, [double]$Value) {
    (Get-Elements "Slider")[$Index].GetCurrentPattern(
        [System.Windows.Automation.RangeValuePattern]::Pattern).SetValue($Value)
    Start-Sleep -Milliseconds 100
}

function Select-Row([int]$List, [int]$Row) {
    $items = @((Get-Elements "List")[$List].FindAll(
        [System.Windows.Automation.TreeScope]::Descendants,
        (New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
            [System.Windows.Automation.ControlType]::ListItem))))
    $p = $null
    if ($items[$Row].TryGetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern, [ref]$p)) {
        $p.Select()
    } else {
        $items[$Row].GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    }
    Start-Sleep -Milliseconds 250
}

# Opens the dropdown at position $Index among the dropdowns of the tab and picks $Item.
function Select-Item([int]$Index, [string]$Item) {
    $combo = (Get-Elements "ComboBox")[$Index]
    $p = $null
    if ($combo.TryGetCurrentPattern([System.Windows.Automation.ExpandCollapsePattern]::Pattern, [ref]$p)) {
        $p.Expand()
    } else {
        $combo.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
    }
    Start-Sleep -Milliseconds 400
    # The popup is a separate top-level window of the app process.
    $owned = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::ProcessIdProperty, $script:Process.Id)
    $named = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::NameProperty, $Item)
    foreach ($top in [System.Windows.Automation.AutomationElement]::RootElement.FindAll(
            [System.Windows.Automation.TreeScope]::Children, $owned)) {
        $entry = $top.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $named)
        if ($entry) {
            $entry.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke()
            Start-Sleep -Milliseconds 400
            return
        }
    }
    throw "no dropdown entry named '$Item'"
}

# Left button down, optional drag, button up, at screen coordinates.
function Move-Mouse([int]$X, [int]$Y, [int]$ToX = $X, [int]$ToY = $Y) {
    $h = [Native]::WindowAt($script:Handle, $X, $Y)
    [Native]::PostMouse($h, 0x200, 0, $X, $Y); Start-Sleep -Milliseconds 80
    [Native]::PostMouse($h, 0x201, 1, $X, $Y); Start-Sleep -Milliseconds 120
    if ($ToX -ne $X -or $ToY -ne $Y) {
        foreach ($i in 1..8) {
            [Native]::PostMouse($h, 0x200, 1, [int]($X + ($ToX - $X) * $i / 8), [int]($Y + ($ToY - $Y) * $i / 8))
            Start-Sleep -Milliseconds 40
        }
    }
    [Native]::PostMouse($h, 0x202, 0, $ToX, $ToY); Start-Sleep -Milliseconds 400
}

# Drags between two points given in the pixel coordinates of Save-Shot images.
function Move-InShot([int]$X, [int]$Y, [int]$ToX = $X, [int]$ToY = $Y) {
    $r = New-Object Native+RECT
    [Native]::GetWindowRect($script:Handle, [ref]$r) | Out-Null
    Move-Mouse ($r.L + $X) ($r.T + $Y) ($r.L + $ToX) ($r.T + $ToY)
}

# Clicks a list row with the mouse, which runs click handlers that Select-Row does not.
function Click-Row([int]$List, [int]$Row) {
    $items = @((Get-Elements "List")[$List].FindAll(
        [System.Windows.Automation.TreeScope]::Descendants,
        (New-Object System.Windows.Automation.PropertyCondition(
            [System.Windows.Automation.AutomationElement]::ControlTypeProperty,
            [System.Windows.Automation.ControlType]::ListItem))))
    $r = $items[$Row].Current.BoundingRectangle
    Move-Mouse ([int]($r.X + 60)) ([int]($r.Y + $r.Height / 2))
}

# Replaces the content of the text box at position $Index among the text boxes of the tab.
function Set-Text([int]$Index, [string]$Text) {
    $r = (Get-Elements "Edit")[$Index].Current.BoundingRectangle
    $x = [int]($r.X + $r.Width - 10); $y = [int]($r.Y + $r.Height / 2)
    Move-Mouse $x $y
    $h = [Native]::WindowAt($script:Handle, $x, $y)
    foreach ($key in @(0x24) + @(0x2E) * 64) {   # Home, then Delete
        [Native]::PostMessageW($h, 0x100, [IntPtr]$key, [IntPtr]0x00010001) | Out-Null
        [Native]::PostMessageW($h, 0x101, [IntPtr]$key, [IntPtr]0xC0010001L) | Out-Null
        Start-Sleep -Milliseconds 10
    }
    foreach ($character in $Text.ToCharArray()) {
        [Native]::PostMessageW($h, 0x102, [IntPtr][int]$character, [IntPtr]1) | Out-Null
        Start-Sleep -Milliseconds 30
    }
    Start-Sleep -Milliseconds 500
}

# Imports a file through "Import Sources..." and its file dialog.
function Open-File([string]$Path) {
    if (-not (Invoke-Named "Import Sources...")) { throw "Import Sources... is disabled" }
    Start-Sleep -Seconds 2
    $owned = New-Object System.Windows.Automation.PropertyCondition(
        [System.Windows.Automation.AutomationElement]::ProcessIdProperty, $script:Process.Id)
    $dialog = $null
    foreach ($top in [System.Windows.Automation.AutomationElement]::RootElement.FindAll(
            [System.Windows.Automation.TreeScope]::Children, $owned)) {
        foreach ($e in @($top) + @($top.FindAll([System.Windows.Automation.TreeScope]::Children,
                    [System.Windows.Automation.Condition]::TrueCondition))) {
            if ($e.Current.ClassName -eq '#32770') { $dialog = $e }
        }
    }
    if (-not $dialog) { throw "no file dialog" }
    $parts = $dialog.FindAll([System.Windows.Automation.TreeScope]::Descendants,
        [System.Windows.Automation.Condition]::TrueCondition)
    $name = $parts | Where-Object { $_.Current.AutomationId -eq '1148' -and $_.Current.ClassName -eq 'Edit' } |
        Select-Object -First 1
    $open = $parts | Where-Object { $_.Current.AutomationId -eq '1' -and $_.Current.ClassName -eq 'Button' } |
        Select-Object -First 1
    $full = (Resolve-Path $Path).Path
    [Native]::SendMessageW([IntPtr]$name.Current.NativeWindowHandle, 0x000C, [IntPtr]::Zero, $full) | Out-Null
    Start-Sleep -Milliseconds 300
    [Native]::PostMessageW([IntPtr]$open.Current.NativeWindowHandle, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero) | Out-Null
    Start-Sleep -Seconds 2
}

function Get-EditorText {
    $out = @()
    foreach ($e in (Get-Elements)) {
        $p = $null
        if ($e.TryGetCurrentPattern([System.Windows.Automation.TextPattern]::Pattern, [ref]$p)) {
            $text = $p.DocumentRange.GetText(-1)
            if ($text) { $out += $text }
        }
    }
    $out
}

function Wait-Idle([int]$Seconds = 120) {
    $deadline = (Get-Date).AddSeconds($Seconds)
    do { Start-Sleep -Milliseconds 200; $state = Get-Matching '^State:' }
    while ($state -match 'RUNNING|CANCEL' -and (Get-Date) -lt $deadline)
    $state
}

function Save-Shot([string]$Name) {
    $r = New-Object Native+RECT
    [Native]::GetWindowRect($script:Handle, [ref]$r) | Out-Null
    $bitmap = New-Object System.Drawing.Bitmap(($r.R - $r.L), ($r.B - $r.T))
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $dc = $graphics.GetHdc()
    [Native]::PrintWindow($script:Handle, $dc, 2) | Out-Null   # PW_RENDERFULLCONTENT
    $graphics.ReleaseHdc($dc)
    $path = Join-Path $OutDir "$Name.png"
    $bitmap.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $graphics.Dispose(); $bitmap.Dispose()
    "shot: $path"
}

if (Get-Process wfcTTL -ErrorAction SilentlyContinue) { throw "wfcTTL is already running; close it first" }

New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$backup = Join-Path $OutDir "app-data-backup"
New-Item -ItemType Directory -Force -Path $backup | Out-Null
$sessions = Join-Path $DataRoot "sessions"
$sessionsBefore = @(Get-ChildItem $sessions -Directory -ErrorAction SilentlyContinue | ForEach-Object Name)
$filesBefore = @(Get-ChildItem $DataRoot -File -ErrorAction SilentlyContinue)
$filesBefore | Copy-Item -Destination $backup -Force

$watch = [Diagnostics.Stopwatch]::StartNew()
try {
    Start-App
    . (Resolve-Path $Scenario).Path
}
finally {
    if ($script:Process -and -not $script:Process.HasExited) {
        try { Invoke-Named "Exit App" | Out-Null } catch { }
        if (-not $script:Process.WaitForExit(10000)) { $script:Process.Kill() }
    }
    foreach ($file in $filesBefore) { Copy-Item (Join-Path $backup $file.Name) $file.FullName -Force }
    $created = @(Get-ChildItem $sessions -Directory -ErrorAction SilentlyContinue |
        Where-Object { $sessionsBefore -notcontains $_.Name })
    foreach ($session in $created) { Move-Item $session.FullName (Join-Path $OutDir $session.Name) -Force }
    "elapsed: {0:N1} s | sessions moved to output: {1}" -f $watch.Elapsed.TotalSeconds, $created.Count
    foreach ($app in $script:Launched) {
        if ($app.ExitCode -ne 0) { "ERROR: wfcTTL exited with code 0x{0:X8}" -f $app.ExitCode }
    }
}
