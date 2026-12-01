# Changes

## 1.0.0

The first version under the name XIris VR.

- The download (`scripts\Package.ps1`): XIris, the headset program, the DirectX Shader Compiler that XIris's drawing for the
  headset needs, and `xiris.ini` with VR on. The VR interface with panels around you is not in it yet: the game's own interface
  is on the menu panel.

- The VR settings add-on (`xirisvr`) is gone: its settings are the VR tab of XIris's own panel, beside the headset's DLSS
  mode, lens edge and spacewarp. `/xirisvr` opens that tab, and `/xirisvr <key> <number>`, `recenter`, `restart` and `save`
  work as before.
- Spacewarp: the headset program shows every picture moved to the head pose of the moment it is shown, the world carried on
  along its own motion (from each eye's depth and motion, which XIris sends with the eyes), at every refresh, so the world
  moves evenly between the game's frames. The names come apart and are laid over afterwards. XIris's setting (on at start)
  switches it; `--no-warp` shows the frames unmoved. About half a millisecond of the graphics card a refresh at 3824 x 3564
  an eye. Its log reports the warp's time, a self-check (the frame before warped against the next) and how evenly the world
  moves.
- XIris VR is under the GNU GPL, version 3 or later ([LICENSING.md](LICENSING.md)), in place of the MIT licence.
- Oculus Touch, HTC Vive and Windows Mixed Reality controllers have the D-pad, Start and Back too: the left stick or trackpad
  clicked towards an edge is the D-pad, the right one clicked near its top or bottom Start or Back ([docs/HUD.md](docs/HUD.md)).
- The headset program ends by itself, ending its OpenXR session, once the game it showed has closed.
