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
- **Left stick pressed in** (menu button on a Vive wand) hides or shows all panels; **held** for a moment, it opens the
  [Controls panel](#controls).
- `/vrhud level` chooses whether panels stand straight in the game's world or level with your room.

Places and sizes are remembered in `%APPDATA%\XIris\vr-hud.txt`.

## Controllers

The controllers are the game's gamepad. What a gamepad button does is the game's own gamepad setting, so the gamepad must be on
there. A real gamepad keeps working as it was: the controllers' presses are added to its own, and XIris VR never changes the
game's gamepad settings.

### The Controls panel

Which control of your controller is which gamepad button is yours to set, in the headset. Until you have opened the
Controls panel once with a kind of controller, a glowing card above that hand says which control opens it (a tap of that
control hides the card with the panels).


1. **Hold** the control for *Show or hide panels* (at first the left stick pressed in) until the Controls panel opens in
   front of you. It names the controller it sees and lists each game action (*Confirm*, *Cancel*, *Main menu*...) with
   the gamepad button that does it, and the controls that do it now. On the right: the controls that controller has.
2. **Point** at a row and pull the trigger. Then press the button, or click the stick or trackpad, you want for it. A
   trackpad pressed near an edge is its own control (*Left trackpad click up*), apart from one pressed in the middle. A
   stick's click is one control, wherever the stick is held.
3. **Shift** is a modifier, like a keyboard's: while it is held, any other control can do a second action. Give *Shift* a
   control first. Then hold it while you answer a row, and that control does this only while Shift is held. With Shift,
   a stick pushed up, down, left or right counts as a button too (*Shift + Right stick up* for *Menu/target up*, say), so
   without Shift a stick always walks or turns the camera.
4. **×** clears a row, **Defaults** puts back the controls below, **Done** (or holding *Show or hide panels* again)
   closes it.

The action names are the game's gamepad settings (the FFXI Config tool's, with XInput on), or the usual XInput layout's
without them. Under Ashita a launch profile can give the game other settings, which the panel does not read: there, the
gamepad button beside each name is the one that counts.

Each kind of controller keeps its own: `%APPDATA%\XIris\vr-controls-index.txt` (`-touch`, `-vive`, `-wmr`, `-simple`).
Delete the file for the controls below; `vr-controls-seen.txt` lists the kinds the Controls panel was opened with (delete
it to see the card again). *Show or hide panels* always keeps a control, since it opens the panel; *Recenter*
can have one too. If you changed XIris VR's controller bindings in SteamVR before, set them back to SteamVR's default for
it: SteamVR now only passes each control on.

### The controls it starts with

| Gamepad | Valve Index | Oculus Touch | HTC Vive | Windows Mixed Reality |
|---|---|---|---|---|
| Left stick, right stick (walk, camera) | Sticks | Sticks | Trackpads, touched | Sticks |
| A, B | Right A, B | A, B | Right trackpad clicked in the middle (A); no B | Right trackpad clicked in the middle (A), right menu (B) |
| X, Y | Left A, B | X, Y | Left trackpad clicked in the middle (X); no Y | Left trackpad clicked in the middle (X), left menu (Y) |
| Triggers, shoulders | Triggers, grips | Triggers, grips | Triggers, grips | Triggers, grips |
| D-pad | Left trackpad pressed | Shift + right stick pushed that way | Left trackpad clicked near that edge | Left trackpad clicked near that edge |
| Start, Back | Right trackpad pressed: upper half, lower half | Shift + A, Shift + B | Right trackpad clicked near its upper or lower edge | Right trackpad clicked near its upper or lower edge |
| Right stick button | Right stick pressed in | Right stick pressed in | Right menu | Right stick pressed in |
| (Show or hide the panels) | Left stick pressed in | Left stick pressed in | Left menu | Left stick pressed in |
| (Shift) | | Left menu | | |

A trackpad clicked for the D-pad, Start or Back, or a stick pushed for the D-pad, does not walk or turn the camera meanwhile. A simple controller (the
OpenXR fallback) has the trigger, and its menu button as on a Vive. A press that starts on a panel is the panel's, and one that
starts beside them is the game's.

Ashita hands the game only the settings a launch profile names. For the gamepad, a profile needs `padmode000`, `padsin000`,
`padexsin000` and `padguid000` with real values under `[ffxi.registry]`.

## Overhead

[Overhead](https://github.com/KraturLabs/Overhead)'s names and details show in the headset. Turn its `Custom target arrow` off: it
is drawn on the desktop's window.
