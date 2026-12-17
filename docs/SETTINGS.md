# Settings

VR is off unless `xiris.ini`, beside `d3d8.dll`, turns it on:

```ini
native.vr_stereo = 3
```

Without this line, or without the headset program running, the game draws flat. `native.vr_labels = 0` leaves out the names in
the world, and `native.vr_ui = 0` the interface panel.

## In the game

The VR page of XIris's settings panel holds every headset setting: `/xiris vr` or `/xirisvr` opens it there. The panel has it
only where `xiris.ini` turns VR on. `/xirisvr <key> <number>` still sets one directly. What you change is saved in
`vr-settings.ini` in `xiris\settings` beside `d3d8.dll`.

| Key | Range | |
|---|---|---|
| `ui_dist` | 0.5 to 5 | The panel's distance in metres |
| `ui_size` | 20 to 140 | Its width in degrees |
| `ui_down` | -60 to 60 | How far down it sits, in degrees |
| `labelscale`, `cursorscale` | 0.25 to 3 | Size of names, and of the target cursor |
| `level` | 0 or 1 | Keeps the horizon level (off at start) |
| `follow` | 0 or 1 | The game's camera follows your head (off at start) |
| `scale` | 0.25 to 1.5 | Eye picture size; `/xirisvr restart` applies it |
| `menu_width`, `menu_height` | 640 to 7680, 480 to 4320 | The menu's size. Saved here, but your launch profile has to set it: `0037` and `0038` |

`/xirisvr recenter` (or `/xiris recenter`, or the page's Recenter View button) moves the view to where you are, `/xirisvr restart`
restarts the headset program and `/xirisvr save` saves.

The same page has the headset's upscaling mode (DLSS's or FSR's, as the Image Quality page's Upscaler picks), its lens edge
optimization and Spacewarp. In the headset, the other pages leave out what does not apply there (flat's upscaling mode,
V-Sync, Frame Generation).

## The headset program

`scripts\Start-VR.ps1` starts it (`-Action On`, `Off`, `Recenter`, `Stop`). Start it in the same Windows session as the game, with
SteamVR or another OpenXR runtime that supports Direct3D 12. Its logs are in `%LOCALAPPDATA%\XIris\vr-logs`. It may start before
the game, and it ends by itself once the game it showed has closed (not while the game loads a zone, sits at the login screen
or is minimized).
