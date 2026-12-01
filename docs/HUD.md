# The VR interface

XIris VR has two ways to show the interface:

- **Basic:** the game's own interface, on a panel in front of you. This is what you get without the `vrhud` add-on, or with
  `/vrhud off`.
- **The VR interface** (add-on `vrhud`): your own plate with the cast bar, party, target and sub-target, chat with tabs, and
  alliance, as panels around you in place of the game's. The game's menus, typing line and help bar stay on the basic panel.

`/vrhud` opens the settings, `/vrhud on` and `/vrhud off` switch, `/vrhud reset` puts the panels back where they start. The
desktop window always shows the game's own interface.

## Moving panels

- **Point** a controller at a panel and **hold the trigger or the grip** to take it. It follows your hand, facing you.
- **Stick up or down** while holding: farther or nearer. **Left or right:** smaller or larger. Let go: it stays.
- **Let go of it at your other hand** (within 20 cm) and it rides on that hand.
- **A short trigger press** is a click, which opens a chat tab. The right stick over the chat scrolls it.
- **Left stick pressed in** (menu button on a Vive wand) hides or shows all panels.
- `/vrhud level` chooses whether panels stand straight in the game's world or level with your room.

Places and sizes are remembered in `%APPDATA%\XIris\vr-hud.txt`.

## Controllers

The controllers are the game's gamepad. What a button does is the game's own gamepad setting, so the gamepad must be on there. A
real gamepad keeps working.

| Gamepad | Valve Index | Oculus Touch | HTC Vive | Windows Mixed Reality |
|---|---|---|---|---|
| Left stick, right stick (walk, camera) | Sticks | Sticks | Trackpads, touched | Sticks |
| A, B | Right A, B | A, B | Right trackpad clicked in the middle (A); no B | Right trackpad clicked in the middle (A), right menu (B) |
| X, Y | Left A, B | X, Y | Left trackpad clicked in the middle (X); no Y | Left trackpad clicked in the middle (X), left menu (Y) |
| Triggers, shoulders | Triggers, grips | Triggers, grips | Triggers, grips | Triggers, grips |
| D-pad | Left trackpad pressed | Left stick pushed that way and pressed in | Left trackpad clicked near that edge | Left trackpad clicked near that edge |
| Start, Back | Right trackpad pressed: upper half, lower half | Right stick pushed up or down and pressed in | Right trackpad clicked near its upper or lower edge | Right trackpad clicked near its upper or lower edge |
| Right stick button | Right stick pressed in | Right stick pressed straight in | Right menu | Right stick pressed in |
| (Show or hide the panels) | Left stick pressed in | Left stick pressed straight in | Left menu | Left stick pressed in |

A stick or trackpad clicked for the D-pad, Start or Back does not walk or turn the camera meanwhile. A simple controller (the
OpenXR fallback) has the trigger, and its menu button as on a Vive. A press that starts on a panel is the panel's, and one that
starts beside them is the game's. SteamVR's controller settings can change these bindings.

Ashita hands the game only the settings a launch profile names. For the gamepad, a profile needs `padmode000`, `padsin000`,
`padexsin000` and `padguid000` with real values under `[ffxi.registry]`.

## Overhead

[Overhead](https://github.com/KraturLabs/Overhead)'s names and details show in the headset. Turn its `Custom target arrow` off: it
is drawn on the desktop's window.
