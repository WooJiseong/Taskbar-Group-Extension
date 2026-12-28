#requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$WindhawkPortable,
    [Parameter(Mandatory)]
    [string]$OutputDll,
    [Parameter(Mandatory)]
    [string]$NlohmannIncludeDir
)

$ErrorActionPreference = 'Stop'
$portable = (Resolve-Path -LiteralPath $WindhawkPortable).Path
$ini = Get-Content -LiteralPath (Join-Path $portable 'windhawk.ini')
if ($ini -notcontains 'Portable=1' -or $ini -notcontains 'EnginePath=Engine\1.7.3' -or
    $ini -notcontains 'CompilerPath=Compiler') {
    throw 'Expected the portable Windhawk 1.7.3 layout.'
}

$jsonInc = (Resolve-Path -LiteralPath $NlohmannIncludeDir).Path
if (!(Test-Path -LiteralPath (Join-Path $jsonInc 'nlohmann\json.hpp'))) {
    throw "Expected nlohmann\json.hpp under $jsonInc."
}

$native = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..\src\native')).Path
$compiler = Join-Path $portable 'Compiler\bin\clang++.exe'
$engineImportLibrary = Join-Path $portable 'Engine\1.7.3\64\windhawk.lib'

$sources = @(
    (Join-Path $native 'adapter\explorer_probe_win32.cpp'),
    (Join-Path $native 'layout\group_projection.cpp'),
    (Join-Path $native 'layout\strip_layout.cpp'),
    (Join-Path $native 'interaction\drag_controller.cpp'),
    (Join-Path $native 'interaction\expansion_controller.cpp'),
    (Join-Path $native 'runtime\group_runtime.cpp'),
    (Join-Path $native 'runtime\recovery_guard.cpp'),
    (Join-Path $native 'settings\settings_snapshot.cpp'),
    (Join-Path $native 'settings\settings_mutator.cpp'),
    (Join-Path $native 'settings\settings_file_win32.cpp'),
    (Join-Path $PSScriptRoot 'taskbar-group-extension.wh.cpp')
)

$compilerArgs = @(
    '-std=c++23', '-O2', '-shared', '-target', 'x86_64-w64-mingw32',
    '-DUNICODE', '-D_UNICODE', '-DWINVER=0x0A00', '-D_WIN32_WINNT=0x0A00',
    '-D_WIN32_IE=0x0A00', '-DNTDDI_VERSION=0x0A000008', '-D__USE_MINGW_ANSI_STDIO=0',
    '-DWH_MOD', '-include', 'windhawk_api.h', '-Wl,--export-all-symbols',
    '-I', $native, '-I', $PSScriptRoot, '-I', $jsonInc
) + $sources + @(
    $engineImportLibrary, '-ladvapi32', '-lgdi32', '-lole32', '-loleaut32', '-lruntimeobject',
    '-lshell32', '-luser32', '-luuid',
    '-o', $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDll)
)

& $compiler @compilerArgs
if ($LASTEXITCODE -ne 0) {
    throw "Windhawk compiler failed: $LASTEXITCODE"
}
