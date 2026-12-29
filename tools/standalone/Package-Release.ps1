#requires -Version 5.1
[CmdletBinding()]
param(
    [Parameter(Mandatory)]
    [string]$Version,
    [Parameter(Mandatory)]
    [string]$CompilerBin,
    [Parameter(Mandatory)]
    [string]$NlohmannIncludeDir,
    [Parameter(Mandatory)]
    [string]$MinHookDir,
    [Parameter(Mandatory)]
    [string]$OutputDir,
    [string]$DotnetExe = 'dotnet'
)

$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..')).Path
$outAbs = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDir)
$stageDir = Join-Path $outAbs 'stage'
if (Test-Path -LiteralPath $stageDir) { Remove-Item -LiteralPath $stageDir -Recurse -Force }
New-Item -ItemType Directory -Path $stageDir -Force | Out-Null

# 1. Build standalone DLL + Host + self-contained WinUI 3 Manager App into clean stage dir
& (Join-Path $PSScriptRoot 'Build-Standalone.ps1') `
    -CompilerBin $CompilerBin `
    -NlohmannIncludeDir $NlohmannIncludeDir `
    -MinHookDir $MinHookDir `
    -OutputDir $stageDir `
    -DotnetExe $DotnetExe | Out-Null

# 2. Copy public docs/licenses and portable helper launchers into stage dir
Copy-Item -LiteralPath (Join-Path $repoRoot 'LICENSE') -Destination (Join-Path $stageDir 'LICENSE') -Force
Copy-Item -LiteralPath (Join-Path $repoRoot 'THIRD_PARTY_NOTICES.md') -Destination (Join-Path $stageDir 'THIRD_PARTY_NOTICES.md') -Force
Copy-Item -LiteralPath (Join-Path $repoRoot 'README.md') -Destination (Join-Path $stageDir 'README.md') -Force

@"
@echo off
start "" "%~dp0TaskbarGroupHost.exe"
"@ | Set-Content -LiteralPath (Join-Path $stageDir 'Start-TaskbarGroupExtension.cmd') -Encoding ASCII

@"
@echo off
"%~dp0TaskbarGroupHost.exe" --stop
"@ | Set-Content -LiteralPath (Join-Path $stageDir 'Stop-TaskbarGroupExtension.cmd') -Encoding ASCII

# Remove any PDBs from release stage (keep release clean & small)
Get-ChildItem -LiteralPath $stageDir -Recurse -Filter '*.pdb' | Remove-Item -Force

# 3. Generate explicit sorted allowlist (P04) and build Portable ZIP strictly from allowlist
$files = Get-ChildItem -LiteralPath $stageDir -Recurse -File | Sort-Object FullName
$allowlistPath = Join-Path $outAbs "TaskbarGroupExtension-v$Version-win-x64-allowlist.txt"
$relPaths = [System.Collections.Generic.List[string]]::new()
foreach ($f in $files) {
    $rel = $f.FullName.Substring($stageDir.Length + 1).Replace('\', '/')
    $relPaths.Add($rel)
}
[IO.File]::WriteAllLines($allowlistPath, $relPaths, [Text.UTF8Encoding]::new($false))

Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
$portableZip = Join-Path $outAbs "TaskbarGroupExtension-v$Version-win-x64-Portable.zip"
if (Test-Path -LiteralPath $portableZip) { Remove-Item -LiteralPath $portableZip -Force }
$zip = [System.IO.Compression.ZipFile]::Open($portableZip, [System.IO.Compression.ZipArchiveMode]::Create)
try {
    foreach ($rel in $relPaths) {
        $srcFile = Join-Path $stageDir ($rel.Replace('/', '\'))
        [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile(
            $zip, $srcFile, $rel, [System.IO.Compression.CompressionLevel]::Optimal)
    }
} finally {
    $zip.Dispose()
}

# 4. Compile non-admin self-extracting TaskbarGroupSetup.exe and append Portable ZIP + 32-byte trailer
$clang = Join-Path (Resolve-Path -LiteralPath $CompilerBin).Path 'clang++.exe'
$setupStub = Join-Path $outAbs '_setup_stub.exe'
& $clang -std=c++23 -O2 -static -mwindows -municode -target x86_64-w64-mingw32 `
    -DUNICODE -D_UNICODE -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNOMINMAX `
    "-ffile-prefix-map=$repoRoot=/src" '-Wl,--strip-all' `
    (Join-Path $repoRoot 'src\standalone\setup_main.cpp') `
    -ladvapi32 -lole32 -lshell32 -luser32 -luuid `
    -o $setupStub
if ($LASTEXITCODE -ne 0) { throw "Setup stub compile failed ($LASTEXITCODE)" }

$setupExe = Join-Path $outAbs "TaskbarGroupExtension-v$Version-win-x64-Setup.exe"
$stubBytes = [IO.File]::ReadAllBytes($setupStub)
$zipBytes = [IO.File]::ReadAllBytes($portableZip)
$fs = [IO.File]::Open($setupExe, [IO.FileMode]::Create, [IO.FileAccess]::Write)
try {
    $fs.Write($stubBytes, 0, $stubBytes.Length)
    $payloadOffset = [uint64]$stubBytes.Length
    $fs.Write($zipBytes, 0, $zipBytes.Length)
    $magic = [Text.Encoding]::ASCII.GetBytes("TGXPAYLOADV1`0`0`0`0")
    $fs.Write($magic, 0, 16)
    $offBytes = [BitConverter]::GetBytes($payloadOffset)
    $lenBytes = [BitConverter]::GetBytes([uint64]$zipBytes.Length)
    $fs.Write($offBytes, 0, 8)
    $fs.Write($lenBytes, 0, 8)
} finally {
    $fs.Dispose()
}
Remove-Item -LiteralPath $setupStub -Force -ErrorAction SilentlyContinue

# 5. Write SHA256SUMS.txt
$hZip = (Get-FileHash -LiteralPath $portableZip -Algorithm SHA256).Hash.ToLowerInvariant()
$hExe = (Get-FileHash -LiteralPath $setupExe -Algorithm SHA256).Hash.ToLowerInvariant()
$sumsPath = Join-Path $outAbs 'SHA256SUMS.txt'
@(
    "$hExe  $([IO.Path]::GetFileName($setupExe))"
    "$hZip  $([IO.Path]::GetFileName($portableZip))"
) | Set-Content -LiteralPath $sumsPath -Encoding ASCII

[ordered]@{
    version = $Version
    allowlistEntries = $relPaths.Count
    portableZip = $portableZip
    portableZipBytes = (Get-Item -LiteralPath $portableZip).Length
    setupExe = $setupExe
    setupExeBytes = (Get-Item -LiteralPath $setupExe).Length
    sha256Zip = $hZip
    sha256Exe = $hExe
} | ConvertTo-Json -Compress
