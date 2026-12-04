[CmdletBinding()]
param([string]$OpenXrSource)
# Builds the headset program (scripts\Build.ps1 -HostOnly) and runs the offline tests: the HUD's panels and the HUD add-on
# (LuaJIT). The exit code is the number that failed. XIris's own tests: xiris\scripts\Test.ps1.
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
& (Join-Path $PSScriptRoot 'Build.ps1') -HostOnly -OpenXrSource $OpenXrSource
$luajit = (Get-Command luajit.exe -ErrorAction SilentlyContinue).Source
if (-not $luajit) { $luajit = Join-Path $env:LOCALAPPDATA 'Programs\LuaJIT\bin\luajit.exe' }
$failed = 0
Push-Location $repo
try {
    $ErrorActionPreference = 'Continue'   # a test's own error output is its report, not ours
    foreach ($run in @(, @('build\vr-host\RelWithDebInfo\vr-hud-tests.exe')), @(, @($luajit, 'tests\vrhud-addon-test.lua'))) {
        $command = @($run[0])
        # (without this, a missing LuaJIT printed an error and still counted as passed)
        if (-not (Test-Path -LiteralPath $command[0])) { ++$failed; Write-Host "COULD NOT RUN: missing $($command[0])" -ForegroundColor Red; continue }
        $out = & $command[0] @($command | Select-Object -Skip 1) 2>&1 | ForEach-Object { "$_" }
        if ($LASTEXITCODE) { ++$failed; Write-Host "FAILED $command" -ForegroundColor Red; $out | Select-Object -Last 15 }
        else { Write-Host ("passed {0}" -f ($out | Select-Object -Last 1)) }
    }
} finally { Pop-Location }
exit $failed
