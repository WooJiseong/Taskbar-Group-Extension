#requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$CompilerBin,
    [Parameter(Mandatory)]
    [string]$NlohmannIncludeDir,
    [Parameter(Mandatory)]
    [string]$MinHookDir,
    [Parameter(Mandatory)]
    [string]$OutputDir,
    [string]$DotnetExe = 'dotnet',
    [switch]$SkipManagerApp
)

$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$srcDir = Join-Path $repoRoot 'src'
$nativeDir = Join-Path $srcDir 'native'
$standaloneDir = Join-Path $srcDir 'standalone'
$windhawkDir = Join-Path $repoRoot 'tools\windhawk'
$jsonInc = (Resolve-Path -LiteralPath $NlohmannIncludeDir).Path
$mhRoot = (Resolve-Path -LiteralPath $MinHookDir).Path
$clang = Join-Path (Resolve-Path -LiteralPath $CompilerBin).Path 'clang++.exe'

if (!(Test-Path -LiteralPath $clang)) { throw "clang++.exe not found at $clang" }
if (!(Test-Path -LiteralPath (Join-Path $mhRoot 'include\MinHook.h'))) { throw "MinHook.h not found under $mhRoot" }

$outAbs = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDir)
New-Item -ItemType Directory -Path $outAbs -Force | Out-Null
$objDir = Join-Path $outAbs '_obj'
New-Item -ItemType Directory -Path $objDir -Force | Out-Null

# 1. Compile MinHook v1.3.3 C objects (x64, BSD-2-Clause)
$mhSources = @(
    'src\buffer.c',
    'src\hook.c',
    'src\trampoline.c',
    'src\hde\hde64.c'
)
$compilerRoot = Split-Path -Parent (Resolve-Path -LiteralPath $CompilerBin).Path
$prefixMaps = @(
    "-ffile-prefix-map=$repoRoot=/src",
    "-ffile-prefix-map=$compilerRoot=/toolchain",
    "-ffile-prefix-map=$mhRoot=/third_party/minhook",
    "-ffile-prefix-map=$jsonInc=/third_party/nlohmann"
)
$mhObjs = @()
foreach ($rel in $mhSources) {
    $srcPath = Join-Path $mhRoot $rel
    $objPath = Join-Path $objDir (([IO.Path]::GetFileNameWithoutExtension($rel)) + '.o')
    & $clang -x c -O2 -target x86_64-w64-mingw32 @prefixMaps -I (Join-Path $mhRoot 'include') -I (Join-Path $mhRoot 'src') -c $srcPath -o $objPath
    if ($LASTEXITCODE -ne 0) { throw "MinHook compile failed: $rel ($LASTEXITCODE)" }
    $mhObjs += $objPath
}

# 2. Build standalone TaskbarGroupExtension.dll (ZERO windhawk.lib / ZERO Windhawk runtime!)
$commonNative = @(
    (Join-Path $nativeDir 'adapter\explorer_probe_win32.cpp'),
    (Join-Path $nativeDir 'layout\group_projection.cpp'),
    (Join-Path $nativeDir 'layout\strip_layout.cpp'),
    (Join-Path $nativeDir 'interaction\drag_controller.cpp'),
    (Join-Path $nativeDir 'interaction\expansion_controller.cpp'),
    (Join-Path $nativeDir 'runtime\group_runtime.cpp'),
    (Join-Path $nativeDir 'runtime\recovery_guard.cpp'),
    (Join-Path $nativeDir 'settings\settings_snapshot.cpp'),
    (Join-Path $nativeDir 'settings\settings_mutator.cpp'),
    (Join-Path $nativeDir 'settings\settings_file_win32.cpp'),
    (Join-Path $standaloneDir 'symbol_resolver.cpp'),
    (Join-Path $standaloneDir 'local_recovery.cpp'),
    (Join-Path $standaloneDir 'standalone_dll_main.cpp')
)

$dllOut = Join-Path $outAbs 'TaskbarGroupExtension.dll'
$dllArgs = @(
    '-std=c++23', '-O2', '-shared', '-static', '-target', 'x86_64-w64-mingw32',
    '-DUNICODE', '-D_UNICODE', '-DWINVER=0x0A00', '-D_WIN32_WINNT=0x0A00',
    '-D_WIN32_IE=0x0A00', '-DNTDDI_VERSION=0x0A000008', '-D__USE_MINGW_ANSI_STDIO=0',
    '-DTGX_STANDALONE=1', '-DNOMINMAX', '-Wl,--strip-all'
) + $prefixMaps + @(
    '-I', $srcDir, '-I', $nativeDir, '-I', $windhawkDir, '-I', $jsonInc, '-I', (Join-Path $mhRoot 'include')
) + $commonNative + $mhObjs + @(
    '-ladvapi32', '-lgdi32', '-lole32', '-loleaut32', '-lruntimeobject',
    '-lshell32', '-luser32', '-luuid', '-lwinhttp',
    '-o', $dllOut
)
& $clang @dllArgs
if ($LASTEXITCODE -ne 0) { throw "TaskbarGroupExtension.dll build failed ($LASTEXITCODE)" }

# 3. Build non-admin per-user bootstrapper TaskbarGroupHost.exe (ZERO Windhawk, ZERO admin service!)
$hostOut = Join-Path $outAbs 'TaskbarGroupHost.exe'
$hostArgs = @(
    '-std=c++23', '-O2', '-static', '-municode', '-target', 'x86_64-w64-mingw32',
    '-DUNICODE', '-D_UNICODE', '-DWINVER=0x0A00', '-D_WIN32_WINNT=0x0A00',
    '-D__USE_MINGW_ANSI_STDIO=0', '-DNOMINMAX', '-Wl,--strip-all'
) + $prefixMaps + @(
    '-I', $srcDir, '-I', $nativeDir, '-I', $jsonInc,
    (Join-Path $standaloneDir 'symbol_resolver.cpp'),
    (Join-Path $standaloneDir 'host_main.cpp'),
    '-ladvapi32', '-lole32', '-lshell32', '-luser32', '-luuid', '-lwinhttp',
    '-o', $hostOut
)
& $clang @hostArgs
if ($LASTEXITCODE -ne 0) { throw "TaskbarGroupHost.exe build failed ($LASTEXITCODE)" }

Remove-Item -LiteralPath $objDir -Recurse -Force -ErrorAction SilentlyContinue

# 4. Optionally publish self-contained WinUI 3 Manager App (TaskbarGroup.Manager.exe)
if (-not $SkipManagerApp) {
    $resolvedDotnet = Get-Command $DotnetExe -ErrorAction Stop
    $mgrProj = Join-Path $srcDir 'manager\TaskbarGroup.Manager.csproj'
    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $pubOut = & $resolvedDotnet.Source publish $mgrProj -c Release -r win-x64 --self-contained true `
        -p:Deterministic=true -p:ContinuousIntegrationBuild=true `
        "-p:PathMap=$repoRoot=/src" -p:DebugType=none -p:DebugSymbols=false `
        -o $outAbs 2>&1
    $rc = $LASTEXITCODE
    $ErrorActionPreference = $prevEap
    if ($rc -ne 0 -or -not (Test-Path -LiteralPath (Join-Path $outAbs 'TaskbarGroup.Manager.exe'))) {
        throw ("TaskbarGroup.Manager publish failed ($rc):`n" + ($pubOut -join "`n"))
    }
}

[ordered]@{
    dll = $dllOut
    dllSize = (Get-Item -LiteralPath $dllOut).Length
    host = $hostOut
    hostSize = (Get-Item -LiteralPath $hostOut).Length
    managerPublished = (-not $SkipManagerApp)
} | ConvertTo-Json -Compress
