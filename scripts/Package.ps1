[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Version,
    [string]$Config = 'RelWithDebInfo',
    [string]$ShaderCache,   # XIris's -ShaderCache (a shader-cache.bin filled by playing this build); needed only when XIris's package is made here
    [string]$XIris   # another checkout of XIris at the commit the xiris folder holds, whose build to use (the xiris folder's by default)
)
# Makes the download, build\package\XIris-VR-<Version>.zip, from scripts\Build.ps1's result: XIris's own download (its
# scripts\Package.ps1, made here unless that checkout has it already), the headset program and its OpenXR loader, the DirectX
# Shader Compiler that XIris's drawing for the headset compiles with (the Windows SDK's redistributable copies), xiris.ini with
# VR on, and XIris VR's own notes and licences. The VR interface's add-on is not in it.
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
if (-not $XIris) { $XIris = Join-Path $repo 'xiris' }
$pinned = git -C (Join-Path $repo 'xiris') rev-parse HEAD
if ((git -C $XIris rev-parse HEAD) -ne $pinned) { throw "$XIris is not at the commit the xiris folder holds ($pinned)" }
if (git -C $repo status --porcelain) { throw 'There are uncommitted changes: a package is made from a commit' }
$out = Join-Path $repo "build\package\XIris-VR-$Version"
$zip = "$out.zip"
if (Test-Path $out) { throw "$out is already there" }
if (Test-Path $zip) { throw "$zip is already there" }
$base = Join-Path $XIris "build\package\XIris-$Version"
if (-not (Test-Path $base)) {
    if (-not $ShaderCache) { throw "XIris's package $base is not made yet: give -ShaderCache (XIris's Package.ps1 needs it)" }
    & (Join-Path $XIris 'scripts\Package.ps1') -Version $Version -ShaderCache $ShaderCache -Config $Config | Out-Null
}
if ((Get-FileHash "$base\d3d8.dll").Hash -ne (Get-FileHash (Join-Path $XIris "build\renderer\$Config\d3d8.dll")).Hash) {
    throw "XIris's package $base is not its last build: remove it and make this package again"
}
$built = Join-Path $repo "build\vr-host\$Config"
$redist = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Redist\D3D\x86'   # (32-bit, as d3d8.dll; on the SDK's REDIST list)
foreach ($f in 'dxcompiler.dll', 'dxil.dll') {
    $signature = Get-AuthenticodeSignature -LiteralPath (Join-Path $redist $f)
    if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch 'O=Microsoft Corporation') { throw "Microsoft's signature on $redist\$f is not valid" }
}
$sdkNotices = Get-ChildItem (Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\Licenses') -Recurse -Filter 'sdk_third_party_notices.rtf' |
    Sort-Object FullName -Descending | Select-Object -First 1
if (-not $sdkNotices) { throw 'The Windows SDK has no sdk_third_party_notices.rtf (the shader compiler''s LLVM licence)' }
New-Item -ItemType Directory -Force $out | Out-Null
Copy-Item -Path "$base\*" -Destination $out -Recurse
Copy-Item -LiteralPath "$built\xiris-vr-host.exe", "$built\openxr_loader.dll", "$redist\dxcompiler.dll", "$redist\dxil.dll",
    (Join-Path $repo 'scripts\Start-VR.ps1') -Destination $out
[IO.File]::WriteAllLines("$out\xiris.ini", [string[]]@('native.vr_stereo = 3'))
Copy-Item -LiteralPath (Join-Path $repo 'README.md') -Destination "$out\README-VR.md"
Copy-Item -LiteralPath (Join-Path $repo 'CHANGELOG.md') -Destination "$out\CHANGELOG-VR.md"
Copy-Item -LiteralPath (Join-Path $repo 'LICENSE') -Destination "$out\licenses\XIris-VR.txt"
Copy-Item -LiteralPath (Join-Path $repo 'LICENSING.md') -Destination "$out\licenses\XIris-VR-LICENSING.md"
Copy-Item -LiteralPath (Join-Path $repo 'THIRD_PARTY_NOTICES.md') -Destination "$out\licenses\XIris-VR-THIRD_PARTY_NOTICES.md"
Copy-Item -Path (Join-Path $repo 'licenses\*') -Destination "$out\licenses"
Copy-Item -LiteralPath $sdkNotices.FullName -Destination "$out\licenses\Windows-SDK-third-party-notices.rtf"
Compress-Archive -Path "$out\*" -DestinationPath $zip
Write-Host ('{0} ({1:N1} MB), commit {2}, XIris {3}' -f $zip, ((Get-Item $zip).Length / 1MB), (git -C $repo rev-parse --short HEAD),
    (git -C $XIris rev-parse --short HEAD))
Get-ChildItem -Recurse -File $out | ForEach-Object { '{0}  {1}' -f (Get-FileHash -LiteralPath $_.FullName).Hash, $_.FullName.Substring($out.Length + 1) }
