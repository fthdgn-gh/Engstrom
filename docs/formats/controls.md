# Controls (`controls_dx9_*.txt`)

Input actions and their default bindings, as text, in `scripts.dat`:
`controls_dx9_e.txt`, `_f`, `_g`, `_i`, `_s` (one per language, chosen by
the language setting at startup), plus unused
`controls_ps2.txt`, `controls_psp.txt`, `controls_xbox.txt` and a few
development copies.

**Status:** syntax documented; the port reads these files
(`src/input/controls.*`, tested in `tests/input_test.cpp`). **Open:** the
game's own reader (its button and axis queries take an action
index), and the units of
`Attack`/`Decay` (the port reads them as per second).

## Why the original input breaks

The first half of the file uses **DirectInput 8 action mapping**: actions are
bound to *semantics* (`DIAXIS_DRIVINGR_STEER`, `DIBUTTON_ANY(0)`), and
DirectInput's action mapper decides which physical control fits. Microsoft
stopped maintaining that mapper after Windows XP, and XInput gamepads expose
only a limited DirectInput view (both triggers on one axis, no rumble). The
port reads gamepads and wheels through SDL3 instead and keeps the game's
action names (see [../port/architecture.md](../port/architecture.md)).

## Syntax

```
[BeginActionMap]
Name DRIVER1
Device KEYBOARD_MOUSE
[BeginAction]
Name STEERING
Type ANALOGUE
Control KEY_LEFT
Control2 KEY_RIGHT
[EndAction]
...
[EndActionMap]
```

Lines starting with `;` are comments.

Map header:

| Key | Meaning |
|---|---|
| `Name` | Map name: `UI`, `DRIVER1` or `DEBUG` |
| `Device` | `ACTION_MAP` (DirectInput semantics), `KEYBOARD_MOUSE` or `GAME_DEVICE` (direct controls) |
| `GUID` | DirectInput action-map GUID (`ACTION_MAP` sections only) |

The file has an `ACTION_MAP` section for each map, then `KEYBOARD_MOUSE` and
`GAME_DEVICE` sections with the same actions bound to specific controls.

Action keys:

| Key | Meaning |
|---|---|
| `Name` | Action name; the same name may appear several times to bind several controls |
| `Type` | `DIGITAL` (on/off) or `ANALOGUE` |
| `Control` | `ACTION_MAP`: `"SEMANTIC 'label'"`. Direct sections: `KEY_*`, `BUTTON_<n>`, `AXIS_X` ... |
| `Control2` | Second control of an analogue pair, the opposite direction (e.g. `KEY_RIGHT` for steering) |
| `Sign` | `NEGATIVE`: use the negative half of an axis |
| `Deadzone` | Fraction of the axis ignored around centre (e.g. `0.4` in menus) |
| `OneShot` | Fires once per press instead of while held |
| `Attack`, `Decay` | For keys driving an analogue action: how fast the value rises and falls (**Open:** units) |

## Gamepad controls (`controls_xbox.txt`)

The Xbox version's file uses the same syntax with `GAMEPAD_*` controls and
no `Device` lines. The port uses it for every SDL gamepad (Xbox,
PlayStation, Switch and other pads, mapped to one layout):

| Control | Gamepad |
|---|---|
| `GAMEPAD_A`, `_B`, `_X`, `_Y` | South, East, West, North buttons |
| `GAMEPAD_WHITE`, `GAMEPAD_BLACK` | Left, right shoulder (the original Xbox pad's extra buttons) |
| `GAMEPAD_BACK`, `GAMEPAD_START` | Back, Start |
| `GAMEPAD_LEFT_THUMB`, `_RIGHT_THUMB` | Stick clicks |
| `GAMEPAD_DPAD_*` | D-pad |
| `GAMEPAD_LEFT_THUMB_X/Y`, `_RIGHT_THUMB_X/Y` | Sticks (y up) |
| `GAMEPAD_LEFT_TRIGGER`, `_RIGHT_TRIGGER` | Triggers (analogue) |

`DRIVER1` on a gamepad: steering left stick, throttle right trigger, brake
left trigger, handbrake A, reverse X, gear up B / down X, nitro Y, camera
left shoulder, reset right shoulder, rear view right stick down, pause Start.
`DRIVER2` and `DRIVER3` are alternative layouts.

`GAME_DEVICE` bindings (`AXIS_X`, `BUTTON_<n>`) apply to devices SDL does not
know as gamepads: wheels, pedals and other joysticks, axes and buttons in
the device's own order.

### Dead zones

The file Engstrom reads gives `DRIVER1`'s sticks no `Deadzone` (steering,
rear view, camera pan); another Xbox controls file in `scripts.dat` gives
the pan 0.3. The PC game never read either: it took pads through
DirectInput, whose device dead zone hides a stick resting a little off
centre. So the port gives a pad's stick bound with no dead zone of its own
the rest dead zones pads are made for (XInput's: 7849 / 32767 for the left
stick, 8689 / 32767 for the right), cut out and the rest rescaled to the
full range; a binding's own `Deadzone` wins. Without it a resting right
stick turned the in-car view sideways (the glance snaps on any pan).

## Your own bindings (port)

The port reads a bindings file of your own: `controls.toml` in the
settings folder (`inputcheck` prints where it is; on Windows
`%APPDATA%\Engstrom\`), as the CONTROLS page writes it, or the
file given with `--controls <file>` in `viewer` and `inputcheck`. For
every action a map lists, your bindings replace the game's bindings of
that action; other actions keep the game's. The presets of the CONTROLS
page (`config/controls-modern.toml`) are the same kind of file.

It is TOML: a table per action map, and in it, per action, a list of
bindings. A binding's fields:

| Field | Value |
|---|---|
| `control` | the control, named as in the game's files (`KEY_SPACE`, `GAMEPAD_A`, `AXIS_Y`, `BUTTON_3`); required |
| `control2` | the second of a pair: `control` gives −1, `control2` +1 (steering keys) |
| `analogue` | `true`: a value (`Type ANALOGUE`); left out, on / off |
| `sign` | `"negative"` or `"positive"`: only that half of an axis |
| `deadzone` | as the game's `Deadzone` |
| `one_shot` | `true`: fires once per press |
| `attack`, `decay` | keys driving an analogue action: rise and fall per second |

Example: throttle and brake on separate pedals (a wheel's second and
third axes), the handbrake on the keyboard's space bar:

```toml
[DRIVER1]
THROTTLE = [
    { control = "AXIS_Y", analogue = true, sign = "negative" },
]
BRAKE = [
    { control = "AXIS_Z", analogue = true, sign = "negative" },
]
HANDBRAKE = [
    { control = "KEY_SPACE", analogue = true },
]
```

An empty list unbinds an action: `DRIVER_CAMERA_PAN = []` takes away the
game's bindings of it and gives none (the Vita presets do this where the
game's pad bindings would share a control with the preset's own).
`inputcheck <juiced-folder> DRIVER1 --controls <file> --list` prints the
bindings that result, the game's with the file's over them.

A file not named `.toml` is read in the game's syntax (above), so a
`controls.txt` from an older Engstrom still works; the CONTROLS page
writes it again as `controls.toml`, which is read first.

Pedal axes differ between wheels (some report rest as −1, some as +1, some
combine both pedals on one axis); `inputcheck` shows which axis moves.

## Players

Each player reads their own devices: player 1 the keyboard, wheels and
the first gamepad; player 2 the second gamepad (`inputcheck --player 2`).
This is for the game's hidden split-screen mode
([startup.md](startup.md#hidden-split-screen-mode)).

## Actions

`UI` (menus): `LEFT`, `RIGHT`, `UP`, `DOWN`, their `SCROLL_*` variants,
`SELECT`, `SELECT_REPEATING`, `SELECT2`–`SELECT5`, `BACK`, `BACK2`,
`AXIS1_X`, `AXIS1_Y`, `AXIS2_X`, `AXIS2_Y`.

`DRIVER1` (racing), with the direct default bindings:

| Action | Type | Keyboard | Game device |
|---|---|---|---|
| `STEERING` | analogue | Left / Right | `AXIS_X` |
| `THROTTLE` | analogue | Up | `BUTTON_1` |
| `BRAKE` | analogue | Down | `BUTTON_0` |
| `HANDBRAKE` | analogue | Left Ctrl | `BUTTON_3` |
| `REVERSE` | analogue | R | `BUTTON_2` |
| `GEAR_UP` / `GEAR_DOWN` | digital, one-shot | Page Up / Page Down | `BUTTON_5` / `BUTTON_7` |
| `NITRO` | digital | N | `BUTTON_4` |
| `CHANGE_CAMERA` | digital, one-shot | Insert | `BUTTON_4` |
| `REAR_VIEW` | digital | Space | `BUTTON_6` |
| `RESET` | digital, one-shot | End | `BUTTON_4` |
| `PAUSE` | digital, one-shot | Escape | `BUTTON_9` |
| `SELECT` | digital | Delete | `BUTTON_8` |
| `DRIVER_TACTICS_UP/RIGHT/DOWN/LEFT` | digital, one-shot | W / S / Q / A | — |
| `DRIVER_CAMERA_PAN` | analogue | Numpad 1 / Numpad 3 | — |

The `ACTION_MAP` section also lists `NEXTCAR`, `DRIVER_HORN`,
`DRIVER_TACTICS3_UP/DOWN`. Note that on a game device the defaults put
throttle and brake on buttons, not analogue triggers.

`DEBUG`: developer camera and menu controls (`DEBUG_LDPAD_*`, `DEBUG_ZOOM_*`,
`DEBUG_ROTATE*`, `DEBUG_BACK`), keyboard only.
