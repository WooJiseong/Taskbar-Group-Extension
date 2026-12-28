#requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [ValidateSet('Start', 'Stop')]
    [string]$Action,
    [Parameter(Mandatory)]
    [string]$WindhawkPortable,
    [string]$ExtensionDll,
    [switch]$AllowEmptyStart
)

$ErrorActionPreference = 'Stop'
$portable = (Resolve-Path -LiteralPath $WindhawkPortable).Path
$windhawk = Join-Path $portable 'windhawk.exe'
$engine = Join-Path $portable 'AppData\Engine'
$mod = Join-Path $engine 'Mods\taskbar-group-extension.ini'
$recovery = Join-Path $engine 'ModsWritable\taskbar-group-extension.ini'
$startRecord = Join-Path $portable 'extension-session.json'
$sessionId = (Get-Process -Id $PID).SessionId
$shells = @(Get-Process -Name explorer -ErrorAction SilentlyContinue | Where-Object SessionId -eq $sessionId)
if ($sessionId -eq 0 -or $shells.Count -ne 1) {
    throw 'Run this in the interactive Test-VM QA desktop.'
}
$shellPid = $shells[0].Id
$shellStarted = $shells[0].StartTime.ToFileTimeUtc()

$settings = Get-Content -LiteralPath (Join-Path $portable 'windhawk.ini')
$scope = Get-Content -LiteralPath (Join-Path $engine 'settings.ini')
if ($settings -notcontains 'Portable=1' -or $settings -notcontains 'EnginePath=Engine\1.7.3' -or
    $scope -notcontains 'Include=%SystemRoot%\explorer.exe' -or $scope -notcontains 'Exclude=*') {
    throw 'Expected the Explorer-only portable Windhawk 1.7.3 environment.'
}

Add-Type -AssemblyName UIAutomationClient, UIAutomationTypes
if (!('TaskbarExtWin32' -as [type])) {
    Add-Type @'
using System;
using System.Runtime.InteropServices;

public static class TaskbarExtWin32
{
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr FindWindow(string className, string name);

    [DllImport("user32.dll")]
    public static extern bool SetCursorPos(int x, int y);

    [DllImport("user32.dll")]
    public static extern void mouse_event(uint flags, uint dx, uint dy, uint data, UIntPtr extraInfo);
}
'@
}

function Write-CleanRecoveryMarker {
    $null = New-Item -ItemType Directory -Path (Split-Path -Parent $recovery) -Force
    @(
        '[LocalStorage]',
        'renderPending=0',
        'ownerPid=0',
        'ownerStart=0',
        'autoRecoveries=0',
        'lastRecoveryUtc=0'
    ) | Set-Content -LiteralPath $recovery -Encoding Unicode
}

function Read-RecoveryMarker {
    if (!(Test-Path -LiteralPath $recovery)) {
        return 0
    }
    $lines = Get-Content -LiteralPath $recovery
    $markers = @($lines -match '^\s*renderPending\s*=')
    if ($markers.Count -ne 1 -or $markers[0] -notin 'renderPending=0', 'renderPending=1', 'renderPending=2') {
        throw 'The extension recovery marker is invalid. The extension will stay disabled.'
    }
    $state = [int]($markers[0] -replace '^renderPending=', '')
    if ($state -eq 0) {
        foreach ($key in 'ownerPid', 'ownerStart', 'autoRecoveries', 'lastRecoveryUtc') {
            $entries = @($lines -match "^\s*$key\s*=")
            if ($entries.Count -gt 1 -or ($entries.Count -eq 1 -and $entries[0] -ne "$key=0")) {
                throw 'The extension recovery marker is invalid. The extension will stay disabled.'
            }
        }
    }
    $state
}

function Get-VisibleGroupButtons {
    $hwnd = [TaskbarExtWin32]::FindWindow('Shell_TrayWnd', $null)
    if ($hwnd -eq [IntPtr]::Zero) { throw 'Shell_TrayWnd not found.' }
    $root = [Windows.Automation.AutomationElement]::FromHandle($hwnd)
    $walker = [Windows.Automation.TreeWalker]::RawViewWalker
    $queue = [Collections.Generic.Queue[object]]::new()
    $queue.Enqueue($root)
    $groups = [Collections.Generic.List[string]]::new()
    for ($i = 0; $i -lt 350 -and $queue.Count; $i++) {
        $n = $queue.Dequeue()
        try {
            $c = $n.Current
            if (!$c.IsOffscreen -and $c.BoundingRectangle.Width -gt 0 -and
                $c.AutomationId.StartsWith('TaskbarGroupButton:', [StringComparison]::Ordinal)) {
                $groups.Add($c.AutomationId)
            }
            $ch = $walker.GetFirstChild($n)
            while ($ch -and $queue.Count -lt 350) {
                $queue.Enqueue($ch)
                $ch = $walker.GetNextSibling($ch)
            }
        } catch {}
    }
    @($groups)
}

function Nudge-TaskbarArrange {
    $hwnd = [TaskbarExtWin32]::FindWindow('Shell_TrayWnd', $null)
    if ($hwnd -eq [IntPtr]::Zero) { return }
    $root = [Windows.Automation.AutomationElement]::FromHandle($hwnd)
    $walker = [Windows.Automation.TreeWalker]::RawViewWalker
    $queue = [Collections.Generic.Queue[object]]::new()
    $queue.Enqueue($root)
    $target = $null
    for ($i = 0; $i -lt 300 -and $queue.Count -and !$target; $i++) {
        $n = $queue.Dequeue()
        try {
            $c = $n.Current
            if (!$c.IsOffscreen -and $c.BoundingRectangle.Width -gt 0 -and
                $c.AutomationId.StartsWith('Appid: ', [StringComparison]::Ordinal)) {
                $target = $c.BoundingRectangle
                break
            }
            $ch = $walker.GetFirstChild($n)
            while ($ch -and $queue.Count -lt 300) { $queue.Enqueue($ch); $ch = $walker.GetNextSibling($ch) }
        } catch {}
    }
    if ($target) {
        $cx = [int]($target.Left + $target.Width / 2)
        $cy = [int]($target.Top + $target.Height / 2)
        # Always approach from outside the taskbar so TaskListButton::OnPointerEntered reliably fires.
        [void][TaskbarExtWin32]::SetCursorPos($cx, [int]($target.Top - 160))
        [TaskbarExtWin32]::mouse_event(0x2001, 1, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 80
        [void][TaskbarExtWin32]::SetCursorPos($cx, $cy)
        [TaskbarExtWin32]::mouse_event(0x2001, 1, 0, 0, [UIntPtr]::Zero)
        Start-Sleep -Milliseconds 180
        [void][TaskbarExtWin32]::SetCursorPos($cx, [int]($target.Top - 220))
        [TaskbarExtWin32]::mouse_event(0x2001, 1, 0, 0, [UIntPtr]::Zero)
    }
}

function Wait-ExtensionHooks([string]$DllName) {
    $deadline = [DateTime]::UtcNow.AddSeconds(30)
    $eventName = "Local\TaskbarGroupExtensionReady-$shellPid"
    $seenModule = $false
    $ready = $null
    try {
        do {
            $shell = Get-Process -Id $shellPid -ErrorAction SilentlyContinue
            if (!$shell) { throw 'Explorer exited while extension hooks were starting.' }
            if ($DllName -in $shell.Modules.ModuleName) {
                $seenModule = $true
                if ($ready -or [Threading.EventWaitHandle]::TryOpenExisting(
                        $eventName, [Security.AccessControl.EventWaitHandleRights]::Synchronize, [ref]$ready)) {
                    if ($ready.WaitOne(200)) { return }
                    continue
                }
            } elseif ($seenModule) {
                break
            }
            Start-Sleep -Milliseconds 200
        } while ([DateTime]::UtcNow -lt $deadline)
    } finally {
        if ($ready) { $ready.Dispose() }
    }
    throw 'The extension did not signal that taskbar hooks were ready.'
}

function Stop-ExtensionWindhawk {
    if (Test-Path -LiteralPath $mod) {
        (Get-Content -LiteralPath $mod) -replace '^Disabled=0$', 'Disabled=1' |
            Set-Content -LiteralPath $mod -Encoding Unicode
    }
    $active = @(Get-Process -Name windhawk -ErrorAction SilentlyContinue | Where-Object {
        $_.SessionId -eq $sessionId -and $_.Path -ieq $windhawk
    })
    if ($active) {
        $stop = Start-Process -FilePath $windhawk -ArgumentList '-exit', '-wait', '-timeout', '25000' `
            -WorkingDirectory $portable -PassThru
        if (!$stop.WaitForExit(30000) -or $stop.ExitCode -ne 0) {
            throw 'Windhawk did not report a normal stop.'
        }
        foreach ($process in $active) {
            if (!$process.WaitForExit(8000)) {
                throw 'The portable Windhawk process is still running.'
            }
        }
    }
}

function Confirm-ExtensionStopped {
    Stop-ExtensionWindhawk
    $deadline = [DateTime]::UtcNow.AddSeconds(12)
    do {
        $groups = Get-VisibleGroupButtons
        if ($groups.Count -eq 0) { break }
        Start-Sleep -Milliseconds 250
    } while ([DateTime]::UtcNow -lt $deadline)
    if ((Get-VisibleGroupButtons).Count -ne 0) {
        throw 'Group buttons remained visible after Stop.'
    }
    $shell = Get-Process -Id $shellPid
    if ($shell.StartTime.ToFileTimeUtc() -ne $shellStarted) {
        throw 'Explorer changed during Stop. Run Stop again in the new desktop.'
    }
    if (@($shell.Modules.ModuleName -like 'taskbar-group-extension_*.dll').Count) {
        throw 'The extension DLL is still loaded.'
    }
    $explorerRestarted = $false
    if (Test-Path -LiteralPath $startRecord) {
        $started = Get-Content -LiteralPath $startRecord -Raw | ConvertFrom-Json
        $previous = Get-Process -Id $started.explorerId -ErrorAction SilentlyContinue
        $explorerRestarted = $started.explorerStarted -lt $shellStarted -and
            (!$previous -or $previous.StartTime.ToFileTimeUtc() -ne $started.explorerStarted)
    }
    if ((Read-RecoveryMarker) -ne 0) {
        if (!$explorerRestarted) {
            throw 'Restoration was not confirmed in the original Explorer. Restart Explorer, then run Stop again.'
        }
        Write-CleanRecoveryMarker
    }
    if (Test-Path -LiteralPath $startRecord) {
        Remove-Item -LiteralPath $startRecord
    }
    [ordered]@{
        passed = $true
        explorerId = $shellPid
        explorerRestarted = $explorerRestarted
        visibleGroups = 0
    } | ConvertTo-Json -Compress
}

function Start-Extension {
    if ($ExtensionDll -notmatch 'taskbar-group-extension_(\d+\.\d+)\.dll$') {
        throw 'Supply the built taskbar-group-extension_<version>.dll.'
    }
    $version = $Matches[1]
    $dllPath = (Resolve-Path -LiteralPath $ExtensionDll).Path
    $dllName = Split-Path $dllPath -Leaf
    if (Get-Process -Name windhawk -ErrorAction SilentlyContinue | Where-Object SessionId -eq $sessionId) {
        throw 'Windhawk is already running in this session.'
    }
    foreach ($other in 'taskbar-group-lifecycle-observer.ini', 'taskbar-group-inline-fixture.ini') {
        $otherPath = Join-Path $engine "Mods\$other"
        if ((Test-Path -LiteralPath $otherPath) -and (Get-Content -LiteralPath $otherPath) -notcontains 'Disabled=1') {
            throw "Disable $other before starting taskbar-group-extension."
        }
    }
    if ((Read-RecoveryMarker) -ne 0 -or (Test-Path -LiteralPath $startRecord)) {
        throw 'A previous run was not confirmed restored. Run Stop before starting again.'
    }
    $mods64 = Join-Path $engine 'Mods\64'
    foreach ($runtime in 'libc++.whl', 'libunwind.whl') {
        if (!(Test-Path -LiteralPath (Join-Path $mods64 $runtime))) {
            throw 'The portable Windhawk compiler runtime is missing.'
        }
    }
    $settingsFile = Join-Path $env:LOCALAPPDATA 'TaskbarGroupExtension\settings\settings.json'
    if (!(Test-Path -LiteralPath $settingsFile)) {
        $null = New-Item -ItemType Directory -Path (Split-Path -Parent $settingsFile) -Force
        $initial = [ordered]@{
            schemaVersion = 1
            revision = [Guid]::NewGuid().ToString('N')
            enabled = $true
            interaction = [ordered]@{ clickMode = 'timed'; hoverOpenMs = 200; hoverCloseMs = 350; timedLockMs = 5000; animationMs = 150 }
            labs = [ordered]@{ nestedGroups = $false; groupOverrides = $false }
            apps = @()
            groups = @()
            rootOrder = @()
        } | ConvertTo-Json -Depth 6
        [IO.File]::WriteAllText($settingsFile, $initial, [Text.UTF8Encoding]::new($false))
    }
    try {
        Copy-Item -LiteralPath $dllPath -Destination (Join-Path $mods64 $dllName) -Force
        if (!(Test-Path -LiteralPath $recovery)) {
            Write-CleanRecoveryMarker
        }
        [ordered]@{ explorerId = $shellPid; explorerStarted = $shellStarted } |
            ConvertTo-Json | Set-Content -LiteralPath $startRecord -Encoding UTF8
        @('[Mod]', "LibraryFileName=$dllName", 'Disabled=0', 'Include=%SystemRoot%\explorer.exe',
            'Architecture=amd64', "Version=$version", '[Settings]') |
            Set-Content -LiteralPath $mod -Encoding Unicode
        Start-Process -FilePath $windhawk -ArgumentList '-tray-only' -WorkingDirectory $portable
        Wait-ExtensionHooks $dllName
        Nudge-TaskbarArrange
        $deadline = [DateTime]::UtcNow.AddSeconds(12)
        $groups = @()
        if ($AllowEmptyStart) {
            Start-Sleep -Milliseconds 1800
            $groups = Get-VisibleGroupButtons
        } else {
            $nudges = 1
            $nextNudge = [DateTime]::UtcNow.AddSeconds(2.5)
            do {
                $groups = Get-VisibleGroupButtons
                if ($groups.Count -gt 0) { break }
                if ($nudges -lt 3 -and [DateTime]::UtcNow -ge $nextNudge) {
                    Nudge-TaskbarArrange
                    $nudges++
                    $nextNudge = [DateTime]::UtcNow.AddSeconds(2.5)
                }
                Start-Sleep -Milliseconds 250
            } while ([DateTime]::UtcNow -lt $deadline)
            if ($groups.Count -eq 0) {
                throw 'No configured group buttons became visible on the taskbar.'
            }
        }
        [ordered]@{
            passed = $true
            explorerId = $shellPid
            visibleGroups = $groups.Count
            groupIds = $groups
        } | ConvertTo-Json -Compress
    } catch {
        $failure = $_
        try {
            if (Test-Path -LiteralPath $startRecord) {
                $null = Confirm-ExtensionStopped
            }
        } catch {}
        throw $failure
    }
}

$operationLock = [Threading.Mutex]::new($false, 'Local\TaskbarGroupExtensionControl')
$ownsLock = $false
try {
    try { $ownsLock = $operationLock.WaitOne(0) } catch [Threading.AbandonedMutexException] { $ownsLock = $true }
    if (!$ownsLock) { throw 'Another extension Start or Stop operation is already running.' }
    if ($Action -eq 'Stop') { Confirm-ExtensionStopped } else { Start-Extension }
} finally {
    if ($ownsLock) { $operationLock.ReleaseMutex() }
    $operationLock.Dispose()
}
