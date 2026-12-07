# Controls (`controls_dx9_*.txt`)

Input actions and their default bindings, as text, in `scripts.dat`:
`controls_dx9_e.txt`, `_f`, `_g`, `_i`, `_s` (one per language, chosen by
the language setting at startup), plus unused
`controls_ps2.txt`, `controls_psp.txt`, `controls_xbox.txt` and a few
development copies.

**Status:** syntax documented; the port reads these files
(`src/input/controls.*`, tested in `tests/input_test.cpp`), and its
bindings read as the game's do ([How a binding reads](#how-a-binding-reads)).
**Open:** the units of `Attack`/`Decay` (the game passes the frame time in
seconds down to its devices; the last step to the bindings is not traced,
so the port reads them as per second).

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
| `Sign` | `NEGATIVE`: use the negative half of an axis (default `POSITIVE`) |
| `Deadzone` | Fraction of the axis ignored around centre (default 0.2; `0.4` in menus) |
| `Saturation` | Where the axis reads full (default 1); no shipped file sets it |
| `OneShot` | Fires once per press instead of while held |
| `Attack`, `Decay` | How fast the value rises and falls (default 1000, at once in practice; **Open:** units) |

A float key with no number reads 0. `Type` takes only `DIGITAL` and
`ANALOGUE`, `Sign` only `POSITIVE` and `NEGATIVE`; anything else leaves the
default.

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

## How a binding reads

As the game's reader turns each action into a binding, by the kind of
control and the type:

- **Digital, a button:** pressed while held. `OneShot`: pressed on the
  update the button goes down only.
- **Digital, an axis:** pressed while the axis, times the sign, is past the
  dead zone: `axis × Sign > Deadzone`. Without `Sign` only the positive side
  presses.
- **Analogue, an axis:** 0 inside the dead zone; past it the rest is
  rescaled so `Saturation` reads 1: `(axis − Deadzone) / (Saturation −
  Deadzone)`, clamped to ±1. A `Deadzone` from 0.009 to 0.011 reads as 0.2:
  every shipped file gives its steering axes `Deadzone 0.01`, so steering
  has the same 0.2 dead zone as every axis with none. The value then moves
  towards that target by at most `Attack` (away from 0) or `Decay` (back),
  starting from 0 when the target is on the other side.
- **Analogue, one button:** rises at `Attack` while held, falls at `Decay`,
  0 to 1.
- **Analogue, two buttons** (`Control`, `Control2`; the keyboard's
  steering, `Attack 1.5`, `Decay 3.0`): `Control` drives towards −1,
  `Control2` towards +1, at `Attack`; pressing against the way the value
  leans starts it from 0. With neither held it goes back to 0 at `Decay`.
  With both held it sits just right of centre (one `Attack` step).
- **Analogue, two axes:** `Control2 − Control`, with no dead zone.

An action bound several times is pressed when any binding is, and its
analogue value is the binding with the largest magnitude (the earlier one
on a tie).

The port applies these rules to the Xbox file's pad bindings as well: a
stick or trigger with no `Deadzone` has the 0.2 dead zone, as on a pad the
PC game read through DirectInput.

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
| `hold`, `tap` | a button with two uses (Engstrom's): fires once when held `hold` seconds, or when let go within `tap` seconds of the press (a lone Joy-Con's + / -: tap PAUSE, hold RESET) |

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
([split-screen.md](split-screen.md)).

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
