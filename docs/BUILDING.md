# Building

You need what XIris needs ([xiris/docs/BUILDING.md](../xiris/docs/BUILDING.md)): Visual Studio 2022 (or its Build Tools) with
C++ and CMake, the Windows SDK 10.0.26100 or newer, Git and PowerShell 7.

```powershell
git clone --recurse-submodules https://github.com/KraturLabs/XIris-VR.git
cd XIris-VR
xiris\scripts\Get-Dlss.ps1   # once: NVIDIA's DLSS SDK into xiris\third_party\dlss
xiris\scripts\Get-Fsr.ps1    # once: AMD's FidelityFX SDK (FSR) into xiris\third_party\fidelityfx
scripts\Build.ps1
```

This builds XIris from the `xiris` folder (`xiris\build\renderer\RelWithDebInfo`) and the headset program
(`build\vr-host\RelWithDebInfo\xiris-vr-host.exe`, with `openxr_loader.dll` beside it). `-HostOnly` builds the headset
program alone.

## Packaging

```powershell
scripts\Package.ps1 -Version 1.0.10
```

This makes the download in `build\package` from the last build and a clean checkout: XIris's own download, the headset
program, the DirectX Shader Compiler from the Windows SDK and `xiris.ini` with VR on. It needs the DLSS SDK and AMD's SDK.

## Tests

`scripts\Test.ps1` builds the headset program and runs its offline tests. The add-on's test needs LuaJIT (`luajit.exe` on the
PATH, or in `%LOCALAPPDATA%\Programs\LuaJIT\bin`). GitHub runs the script on every pull request
(`.github\workflows\tests.yml`); its machine has no headset and no game.

| Path | What |
|---|---|
| `xiris` | XIris, at the exact version this is built with |
| `src/vrhost` | The headset program: OpenXR, the panels, the controllers |
| `src/vr` | What the VR interface's add-on and the headset program share |
| `addons/vrhud` | The VR interface's add-on (not in the download yet) |
