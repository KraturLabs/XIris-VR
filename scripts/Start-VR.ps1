[CmdletBinding()]
param(
    [ValidateSet('Start','On','Off','Recenter','Stop')][string]$Action = 'Start',
    [string]$HostPath,
    [ValidateRange(0.1,2.0)][double]$ResolutionScale = 1.0,
    [ValidateRange(0.01,100.0)][double]$UnitsPerMetre = 1.0,
    [ValidateRange(0.1,20.0)][double]$UiDistance = 1.5,
    [ValidateRange(1.0,160.0)][double]$UiAngle = 70,
    [ValidateRange(-80.0,80.0)][double]$UiDown = 10,
    [switch]$NoUi,
    [switch]$Fake
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
if (!$HostPath) {   # beside this script (the download), else this checkout's build
    $HostPath = Join-Path $PSScriptRoot 'xiris-vr-host.exe'
    if (-not (Test-Path -LiteralPath $HostPath)) { $HostPath = Join-Path $root 'build/vr-host/RelWithDebInfo/xiris-vr-host.exe' }
}
$HostPath = (Resolve-Path -LiteralPath $HostPath).Path
if ($Action -ne 'Start') {
    $control = if ($Action -eq 'Stop') { 'quit' } else { $Action.ToLowerInvariant() }
    & $HostPath --control $control
    if ($LASTEXITCODE) { throw "VR $Action failed. Check that the presenter is running in this desktop session." }
    return
}
$culture = [Globalization.CultureInfo]::InvariantCulture
$options = @('--scale', $ResolutionScale.ToString($culture), '--units-per-metre', $UnitsPerMetre.ToString($culture),
    '--ui-distance', $UiDistance.ToString($culture), '--ui-angle', $UiAngle.ToString($culture), '--ui-down', $UiDown.ToString($culture))
if ($NoUi) { $options += '--no-ui' }
if ($Fake) { $options += '--fake' }
$logs = Join-Path $env:LOCALAPPDATA 'XIris\vr-logs'
New-Item -ItemType Directory -Force $logs | Out-Null
$name = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$output = Join-Path $logs "$name.log"
$errors = Join-Path $logs "$name-errors.log"
$presenter = Start-Process -FilePath $HostPath -ArgumentList $options -WindowStyle Hidden -PassThru -RedirectStandardOutput $output -RedirectStandardError $errors
Start-Sleep -Milliseconds 700
if ($presenter.HasExited) {
    Get-Content -LiteralPath $errors
    throw "VR presenter exited with code $($presenter.ExitCode)."
}
[pscustomobject]@{ ProcessId = $presenter.Id; Mode = if ($Fake) { 'Synthetic' } else { 'OpenXR D3D12' }; Log = $output; Errors = $errors }
