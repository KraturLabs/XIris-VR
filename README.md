# XIris VR

**Play Final Fantasy XI in virtual reality, powered by XIris.**

XIris VR renders FFXI separately for each eye, with head tracking, so you can explore Vana'diel in full stereoscopic 3D rather than on a virtual screen. It runs on [XIris](https://github.com/KraturLabs/XIris), the modern Direct3D 12 graphics engine for FFXI.

It works directly with Ashita and Windower. Start the headset program and launch FFXI as usual, with no custom game client or replacement game launcher.

**[Download XIris VR](https://github.com/KraturLabs/XIris-VR/releases)** (`XIris-VR-<version>.zip`)

The download includes XIris, so it is all you need for both VR and regular monitor play.

## The VR experience

- **Floating interface:** FFXI's existing menus, chat, party list and target information appear on a floating panel. Adjust its distance, size, height and resolution to suit your preference.
- **In-world nameplates and targeting:** Character names and the target cursor appear in the 3D world rather than on the interface panel. Both can be resized.
- **Motion controller support:** Use VR controllers as a gamepad for movement, camera control, targeting and menus. Mappings are included for Valve Index, Oculus Touch, HTC Vive and Windows Mixed Reality, and each can be changed in the headset on the Controls panel, with a Shift button for a second set. A regular gamepad also works. See [controller bindings](docs/HUD.md#controllers).
- **Comfort options:** Keep the horizon level or have the game's camera follow your head (both optional and off by default). Recenter your view at any time.

### Controls and interface development

**FFXI is fully playable in VR today** using the existing interface and gamepad-style controls. Native VR controls are still in development, and a dedicated VR interface with separate panels is not included in this release.

## Graphics and performance

XIris brings smoother movement at higher frame rates without changing game speed, sharper textures, visibility fixes and full-detail scenery into VR. Original FFXI lighting is the default; enhanced lighting is optional.

- **Optional enhanced lighting:** Ray-traced sun and moon shadows, global illumination, dynamic lamp lighting, ambient occlusion and atmospheric effects are available in VR. Path tracing is also available, with either DLSS or FSR, on graphics cards with ray tracing.
- **VR upscaling with DLSS or FSR:** NVIDIA DLSS or AMD FSR upscales the world for better performance; DLAA or FSR's Native AA smooths edges at full resolution. FSR works on any graphics card. VR has its own upscaling mode; the upscaler is chosen on XIris's Upscaling tab.
- **Spacewarp:** On by default, Spacewarp uses head tracking and the world's motion to fill in between rendered frames, keeping movement smoother even when the game runs below the headset's refresh rate. It works on any graphics card, with or without DLSS.
- **Lens edge optimization:** Reduces ray-traced lighting detail near the lens edges to improve performance.
- **Adjustable VR render scale:** Balance headset image resolution and performance independently of your monitor.

See the [XIris README](https://github.com/KraturLabs/XIris) for the renderer's full feature list. VR uses Spacewarp rather than desktop Frame Generation.

## In-game settings

Open the **VR tab** of the XIris settings addon with `/xiris vr` in Ashita or `//xiris vr` in Windower. `/xirisvr` is also a shortcut.

All VR options are available here and saved between sessions. Menu resolution changes apply on the next launch if your launch profile supports them.

See [Settings](docs/SETTINGS.md) for details.

## Requirements

- All [XIris requirements](https://github.com/KraturLabs/XIris#requirements), including Windows 11 and Ashita v4 or Windower 4.
- A VR headset with an OpenXR runtime that supports Direct3D 12, such as SteamVR.
- A graphics card with Direct3D 12 view instancing and Shader Model 6.1. XIris checks both at startup, and `xiris.log` says if your card lacks them.

**Tested so far:** SteamVR with Valve Index controllers, an NVIDIA RTX 5090, Ashita v4 and Windower 4. FSR in the headset has so far been checked only with a simulated headset. Other headsets, controllers and graphics cards have not yet been tested.

## Installation

**Renderer compatibility:** Like XIris, XIris VR replaces dgVoodoo rather than running alongside it, and is not compatible with other graphics wrappers or renderers that replace FFXI's Direct3D 8 renderer. Back up and remove any existing renderer first.

1. Close FFXI and extract the [release archive](https://github.com/KraturLabs/XIris-VR/releases).
2. Copy everything at the top of the archive into the folder containing `pol.exe` or your usual game loader, such as
   `xiloader.exe`:
   - XIris: `d3d8.dll`, `xiris-helper.exe`, `nvngx_dlss.dll`, `nvngx_dlssd.dll`, `nvngx_dlssg.dll`,
     `amd_fidelityfx_loader_dx12.dll`, `amd_fidelityfx_upscaler_dx12.dll`, `amd_fidelityfx_framegeneration_dx12.dll`,
     `amd_fidelityfx_denoiser_dx12.dll`
   - The DirectX Shader Compiler, which drawing for the headset needs: `dxcompiler.dll`, `dxil.dll`
   - The headset program: `xiris-vr-host.exe`, `openxr_loader.dll`, `Start-VR.ps1`
   - `xiris.ini`, which turns VR on. Without it, XIris plays flat.
3. Install XIris's settings addon for Ashita or Windower, as described in XIris's README (`README.md` in the archive).
4. Start SteamVR (or your OpenXR runtime), then `xiris-vr-host.exe`, then the game. The headset program's window shows what it
   is doing. `Start-VR.ps1` starts it without a window instead, with its log in `%LOCALAPPDATA%\XIris\vr-logs`.

**Controllers under Ashita:** Ashita passes the game only the settings your launch profile names. For the controllers to work as a gamepad, enable gamepad support in FFXI and make sure your launch profile includes `padmode000`, `padsin000`, `padexsin000` and `padguid000` under `[ffxi.registry]`.

The headset program closes automatically when FFXI closes. To return to regular monitor play, remove `xiris.ini` or launch FFXI without the headset program running.

## Documentation

- [Settings](docs/SETTINGS.md)
- [Controllers](docs/HUD.md#controllers)
- [Building from source](docs/BUILDING.md)
- [Changelog](CHANGELOG.md)
- [Report an issue](https://github.com/KraturLabs/XIris-VR/issues)

## License and credits

XIris VR is developed by KraturLabs, together with Claude (Anthropic's AI model) in Claude Code, and is free and open-source software under the [GNU General Public License, version 3 or later](LICENSE), with the additional permissions described in [LICENSING.md](LICENSING.md).

**If you use XIris VR in your own project, please credit XIris VR by KraturLabs and link back to this repository.**

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for third-party licenses and notices, including XIris's.

XIris VR contains no game files and is not affiliated with Square Enix, NVIDIA or AMD. Check your server's rules before using it.
