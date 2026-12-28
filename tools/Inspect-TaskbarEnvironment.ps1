#requires -Version 5.1

$ErrorActionPreference = 'Stop'
$expectedBuild = '26300.10251'
$expectedEdition = 'Education'
$expectedRelease = '26H2'
$moduleNames = @('explorer.exe', 'taskbar.dll', 'Taskbar.View.dll', 'ExplorerExtensions.dll')

$windows = Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion'
$build = '{0}.{1}' -f $windows.CurrentBuildNumber, $windows.UBR
$architecture = [System.Runtime.InteropServices.RuntimeInformation]::OSArchitecture.ToString().ToLowerInvariant()

$session = (Get-Process -Id $PID).SessionId
$explorerProcesses = @(Get-Process -Name explorer -ErrorAction SilentlyContinue |
    Where-Object { $_.SessionId -eq $session })
$modules = @()
$moduleReadFailed = $false
foreach ($process in $explorerProcesses) {
    try {
        $modules += @($process.Modules | Where-Object {
            $_.ModuleName -in $moduleNames
        } | ForEach-Object {
            [ordered]@{
                name = $_.ModuleName
                version = '{0}.{1}.{2}.{3}' -f $_.FileVersionInfo.FileMajorPart, $_.FileVersionInfo.FileMinorPart,
                    $_.FileVersionInfo.FileBuildPart, $_.FileVersionInfo.FilePrivatePart
            }
        })
    }
    catch {
        $moduleReadFailed = $true
    }
}

[ordered]@{
    edition = $windows.EditionID
    release = $windows.DisplayVersion
    build = $build
    architecture = $architecture
    expectedBaseline = $windows.EditionID -eq $expectedEdition -and $windows.DisplayVersion -eq $expectedRelease -and
        $build -eq $expectedBuild -and $architecture -eq 'x64'
    explorerFoundInSession = $explorerProcesses.Count -gt 0
    moduleReadFailed = $moduleReadFailed
    observedModules = @($modules | Sort-Object -Property { $_.name }, { $_.version } -Unique)
} | ConvertTo-Json -Depth 4
