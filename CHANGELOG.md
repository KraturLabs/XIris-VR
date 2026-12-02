# Changes

## Next

- **Controls panel:** set which control of your controller is which gamepad button, stick, *Show or hide panels* or
  *Recenter*, in the headset. Hold *Show or hide panels* (at first the left stick pressed in) to open it. It shows only the
  controls the controller you hold has, splits a trackpad press into its middle and four edges, and has a **Shift**
  button for a second set (on Touch controllers, the left menu button at first). Kept per kind of controller in `%APPDATA%\XIris\vr-controls-<kind>.txt`; the controls
  it starts with are as before ([docs](docs/HUD.md#controllers)).
  - Its rows are the game's actions (*Confirm*, *Cancel*, *Main menu*...), each with the gamepad button that does it, as
    the game's gamepad settings say.
  - Beside them, the controls the controller has, and what Shift does (a modifier: while it is held, other controls do a
    second action). With Shift held, a stick pushed up, down, left or right is a button too; without it, a stick always
    walks or turns the camera.
  - Touch controllers: the D-pad is Shift + the right stick, Start and Back are Shift + A and B (they were stick clicks
    with the stick pushed aside, which also moved you).
  - Until the Controls panel has been opened once with a kind of controller, a glowing card above the hand says which
    control opens it.
  - A real gamepad is not affected: the controllers' presses are added to its own, and the game's gamepad settings are
    only read.
- SteamVR now sees each physical control (trigger, grip, A or X, stick, trackpad...) instead of gamepad meanings: bindings
  changed for XIris VR in SteamVR before should be set back to its default.

## 1.0.6

- XIris 1.0.6 included:
  - Fixed: the game could crash during a zone change, inside `FFXiMain.dll` (seen zoning into San d'Oria): XIris adds a
    safety check missing from the game's own code (KraturLabs/XIris#1).
  - Fixed: in Eastern Adoulin, the walls under the roofs and the winged statue turned black with Ambient Occlusion and
    stayed grey or shaded without it: the zone's simplified stand-ins for far views are now left out of the ray-traced
    light (KraturLabs/XIris#1).

## 1.0.5

- XIris 1.0.5 included, with 1.0.4's changes:
  - **Path tracing with FSR**, in the headset too, so on AMD and Intel graphics cards as well: XIris's own grain filter
    removes path tracing's grain before FSR upscales (with DLSS, NVIDIA Ray Reconstruction as before). **AMD Ray
    Regeneration** (off at first) lets AMD's own grain remover do it on Radeon RX 9000 cards and newer.
  - Fixed: path tracing in the headset could crash the game at its first frame.
  - **Multiboxing** for regular monitor play: several games started from one folder keep their own settings, saved per
    character, and their own logs.
  - Fixed: Nameplate 0.60 stopped at load with error -4 (KraturLabs/XIris#7); under Windower the game could crash inside
    Windower's `Hook.dll` (KraturLabs/XIris#9); in a game started with the sun off, the lamps' settings did nothing.
  - `xiris.log` names the XIris version, a helper from another version, and which thread crashed.
- The download has one more AMD file, the signed `amd_fidelityfx_denoiser_dx12.dll`: it goes beside `d3d8.dll` with the
  others.

## 1.0.3

- XIris 1.0.3 included: **AMD FSR** beside NVIDIA DLSS, on any graphics card, in the headset too: the VR tab's upscaling
  mode is DLSS's or FSR's (Native AA in DLAA's place), as XIris's new **Upscaler** setting on its Upscaling tab (the DLSS
  tab before) picks: Automatic (DLSS where it runs, else FSR), NVIDIA DLSS or AMD FSR. AMD FSR Frame Generation is XIris's,
  flat only; in the headset Spacewarp fills in between frames as before.
- The download has three more files, AMD's signed `amd_fidelityfx_loader_dx12.dll`, `amd_fidelityfx_upscaler_dx12.dll` and
  `amd_fidelityfx_framegeneration_dx12.dll`: they go beside `d3d8.dll` with the others.

## 1.0.2

- XIris 1.0.2 included: the settings panel's **Reset to Defaults** (every setting back to its start value at once; right-click
  a setting, Windower: middle-click, for just that one); plain coloured boxes that add-ons draw show their colours instead
  of black (Windower's Bars); `xiris.log` names a crash's fault and program, long frames, and why a zone's scenery was left
  to the game, and is capped at 10 MB.

## 1.0.1

- Spacewarp works without VR DLSS, so on any graphics card: it keeps XIris's step that makes the eyes' depth and motion
  on by itself.
- XIris 1.0.1 included: on a graphics card that can't run DLSS, no DLSS mode is used (an upscaling mode drew the picture
  smaller and only stretched it back).

## 1.0.0

The first release.

- Final Fantasy XI in a VR headset through OpenXR: the world drawn for each eye, with head tracking, from the game's own
  camera.
- The game's own interface on a floating panel, with nameplates and the target cursor in the world.
- Motion controllers as a gamepad: Valve Index, Oculus Touch, HTC Vive and Windows Mixed Reality.
- Spacewarp, lens edge optimization, a VR render scale and comfort options, on the VR tab of XIris's settings panel.
- XIris included, with its optional lighting, path tracing and DLSS in the headset.

What each of these does is in the [README](README.md); every setting is in [Settings](docs/SETTINGS.md).
