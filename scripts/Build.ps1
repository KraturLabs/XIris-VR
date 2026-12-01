[CmdletBinding()]
param(
    [ValidateSet('RelWithDebInfo', 'Release', 'Debug')]
    [string]$Config = 'RelWithDebInfo',
    [switch]$Reconfigure,
    [switch]$HostOnly,        # the headset program alone, not XIris's renderer
    [string]$OpenXrSource     # an OpenXR-SDK folder to build with, instead of fetching release 1.1.63
)
# Builds the headset program (build\vr-host\<Config>\xiris-vr-host.exe, its openxr_loader.dll beside it) with its test, and
# XIris's renderer from the xiris folder (xiris\build\renderer\<Config>). Needs what XIris needs (xiris\docs\BUILDING.md).
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
if (-not (Test-Path (Join-Path $repo 'xiris\scripts\Build.ps1'))) { throw 'The xiris folder is empty: git submodule update --init' }
if (-not $HostOnly) { & (Join-Path $repo 'xiris\scripts\Build.ps1') -Config $Config -Reconfigure:$Reconfigure }
[System.Diagnostics.Process]::GetCurrentProcess().PriorityClass = 'BelowNormal'
$buildLock = [Threading.Mutex]::new($false, 'Global\XI12-build')   # one build at a time on this PC, with XIris's
try {
    if (-not $buildLock.WaitOne(0)) { Write-Host 'Another build is running: waiting for it to finish'; [void]$buildLock.WaitOne() }
} catch [Threading.AbandonedMutexException] { }   # (the build that held it ended without letting go: it is ours now)
try {
    $vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -products * -latest -property installationPath
    $cmake = Join-Path $vs 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
    if (-not (Test-Path $cmake)) { throw "CMake not found at $cmake" }
    $build = Join-Path $repo 'build\vr-host'
    if ($Reconfigure -and (Test-Path $build)) { Remove-Item -Recurse -Force $build }
    $source = @(if ($OpenXrSource) { "-DFETCHCONTENT_SOURCE_DIR_OPENXR=$OpenXrSource" })
    # (the Windows SDK 10.0.26100 where it is installed, as XIris's; otherwise CMake's choice, the newest)
    $sdk = @(if (Test-Path "${env:ProgramFiles(x86)}\Windows Kits\10\Include\10.0.26100.0") { '-DCMAKE_SYSTEM_VERSION=10.0.26100.0' })
    & $cmake -S (Join-Path $repo 'src\vrhost') -B $build -G 'Visual Studio 17 2022' -A x64 @sdk @source | Out-Host
    if ($LASTEXITCODE) { throw 'configure failed' }
    & $cmake --build $build --config $Config --target xiris-vr-host vr-hud-tests -- /nologo /v:minimal /nodeReuse:false | Out-Host
    if ($LASTEXITCODE) { throw 'build failed' }
    Write-Host "Built $(Join-Path $build "$Config\xiris-vr-host.exe")"
} finally { $buildLock.ReleaseMutex(); $buildLock.Dispose() }
