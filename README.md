# XIris VR

Final Fantasy XI in a VR headset, with [XIris](https://github.com/KraturLabs/XIris)'s renderer.

**Download:** `XIris-VR-<version>.zip` from [Releases](https://github.com/KraturLabs/XIris-VR/releases). It includes the
matching XIris, so you only need this one. To play flat, leave VR off.

## What it does

- The game's world in stereo, with head tracking, through OpenXR.
- XIris's ray-traced lighting, path tracing and DLSS in the headset.
- The game's own interface on a panel.
- Motion controllers as the game's gamepad ([controllers](docs/HUD.md)).

## Requirements

What [XIris](https://github.com/KraturLabs/XIris) needs, an OpenXR headset and runtime with Direct3D 12 support, and a graphics
card with view instancing and Shader Model 6.1.

**Tested so far:** SteamVR with Valve Index controllers, on an RTX 5090.

## Install

1. Close the game.
2. Copy the files at the top of the download into the folder of the program that starts the game: the one that holds
   `pol.exe`, or your loader (such as `xiloader.exe`). They are XIris (`d3d8.dll`, `xiris-helper.exe`, the three `nvngx_*.dll`
   files), the DirectX Shader Compiler that drawing for the headset needs (`dxcompiler.dll`, `dxil.dll`), the headset program
   (`xiris-vr-host.exe`, `openxr_loader.dll`, `Start-VR.ps1`) and `xiris.ini`, which turns VR on (without it XIris plays flat).
3. XIris's panel, as XIris's own notes say (`README.md` in the download): the `addons\xiris` folder for Ashita, or
   `windower\xiris` for Windower.
4. Start SteamVR (or another OpenXR runtime with Direct3D 12), then `xiris-vr-host.exe`, then the game. The headset program's
   window shows what it is doing, and it ends by itself when the game closes. `Start-VR.ps1` starts it without a window,
   its log in `%LOCALAPPDATA%\XIris\vr-logs`.

The VR settings in the game are the VR tab of XIris's panel (`/xiris vr`).

## Building

```powershell
git clone --recurse-submodules https://github.com/KraturLabs/XIris-VR.git
cd XIris-VR
xiris\scripts\Get-Dlss.ps1
scripts\Build.ps1
```

The tools are the ones XIris needs (`xiris\docs\BUILDING.md`). `scripts\Test.ps1` builds the headset program and runs its offline
tests.

| Path | What |
|---|---|
| `xiris` | XIris, at the exact version this is built with |
| `src/vrhost` | The headset program: OpenXR, the panels, the controllers |
| `src/vr` | What the VR interface's add-on and the headset program share |
| `addons/vrhud` | The VR interface's add-on (not in the download yet) |

`scripts\Package.ps1 -Version 1.0.0` makes the download in `build\package` from a clean checkout and the last build.

## More

- [The VR interface and controllers](docs/HUD.md)
- [Settings](docs/SETTINGS.md)
- [Changes](CHANGELOG.md)

## Credits

XIris VR is by KraturLabs, free software under the [GNU GPL, version 3 or later](LICENSE), with the permissions in
[LICENSING.md](LICENSING.md). **If you use XIris VR in your project, please credit XIris VR by KraturLabs and link here.** The licences of what it is built with are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

XIris VR is not affiliated with Square Enix or NVIDIA and contains no game files. Check your server's rules before you use it.
