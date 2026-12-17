# Changes

## 1.0.10

- **XIris 1.0.18 included** (was 1.0.17): see XIris's `CHANGELOG.md` for 1.0.18. Among it:
  - A new settings panel: pages down the left side, a search box and a Home page for the settings you use most. The
    headset's settings are on its **VR** page (`/xiris vr`). Your saved settings carry over.
  - Dawn and dusk fade by the sun's own height, and light shafts glow toward the sun. Spell lights take the colour you
    see.
  - Enhanced Water Rendering (a trial, off at first) reflects in more places and at its right height, with the sun and
    moon in it.
  - Expanded Texture Memory (on at first): 320 MB for the game's textures and models instead of 192.
  - Fast camera turns no longer freeze the game, and the first use of FSR or a lighting mode no longer stops XIris's
    lighting and upscaling.
- In the headset, the panel's pages leave out the settings that do nothing there.
- The headset program has not changed.

## 1.0.9

- **XIris 1.0.17 included** (was 1.0.16): see XIris's `CHANGELOG.md` for 1.0.17. Among it: Ray Tracing with
  reflections no longer switches itself off on some graphics cards; Draw Distance on the Display tab (the zone's land
  out to 2,000 units, with Distant Fog and Distant Lighting); Background FPS at 5 and 10 FPS; video memory given back
  when frame generation or Material Maps are turned off; and a more detailed freeze record in `xiris.log`.
- Material Maps: both eyes now take a newly loaded map in the same frame, from one shared budget.
- The settings panel's last line names the XIris inside (1.0.17).
- The headset program has not changed.

## 1.0.8

- **XIris 1.0.16 included** (was 1.0.15): see XIris's `CHANGELOG.md` for 1.0.16. Among it: the game no longer freezes
  when Tab moves between two targets standing on exactly the same spot (Dynamis statue pops, Home Point crystals);
  Reflection Strength, Surface Roughness, Reflections by Surface and Water Reflections under Ray Tracing; metal, ice,
  ceramic and polished palace floors that reflect sharply; light from job emotes; and a line in `xiris.log` saying
  where the game is stuck when it freezes.
- On the flat screen only, not in the headset: outlines that plugins ask for, and the new way full-screen flashes (such
  as the Magian Moogle's) are drawn.
- The settings panel's last line names the XIris inside (1.0.16). XIris's new update note does not ask GitHub in XIris
  VR's download: it would point to XIris's download, not XIris VR's.
- The headset program has not changed.

## 1.0.7

- **XIris 1.0.15 included** (was 1.0.6): see XIris's `CHANGELOG.md` for 1.0.7 to 1.0.15. Among them: one settings
  panel drawn by the renderer (with its VR tab), shadow maps as an alternative to ray-traced sun and moon shadows, Cave
  Brightness, path tracing in caves with shaded corners, Effect Lighting (light from spells, abilities, weapon glows
  and crafting), reflections by material for scenery and characters, and Water (Trial), off at first on the
  Experimental tab. On the flat screen only: cel shading, DLSS 5 (Trial) and frame generation (the headset has
  Spacewarp).
- **Run One Frame Ahead** (VR tab, on at first): the game may start the next frame while the graphics card still draws
  this one. More frames (8 to 15 % in our tests), each shown one frame later. Switch it off if you feel the delay.
- **Zoom Moves You Closer** (VR tab, on at first): Page Up and Page Down now move your eyes toward your character.
  Before, zooming did nothing in the headset.
- Fixed: with Spacewarp on, a headset whose extra pictures could not be made went blank, and turning Spacewarp off did
  not bring the picture back until XIris VR was restarted. It now comes back. A headset picture that cannot be made is
  no longer tried again 90 times a second.
- Fixed: a spell's light was blocked by its own caster's body in the headset, so the ground at the caster's feet stayed
  dark. It now passes, as on a monitor.
- Fixed: about twice an hour one frame dropped to the flat picture, and the controllers let go for that moment.
- **The download is tidier:** `xiris-helper.exe`, NVIDIA's and AMD's DLLs and the shader cache now go in an `xiris`
  folder beside `d3d8.dll`, and XIris keeps its own files there. Your headset settings (`vr-settings.ini`) move to
  `xiris\settings\` by themselves at the first start.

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
