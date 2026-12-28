# Accessibility

Colours that can be told apart, a bigger race HUD and bigger menu text. Engstrom's own: all of
it is the game's unless a mod's `config/accessibility.toml` says otherwise.
EX's Easy Reading does.

`config/accessibility.toml`; a later mod's keys (and a mod's later option's)
go over an earlier one's. Each key is optional:

```toml
good     = "#40a0ff"  # the game's greens
caution  = "#fff000"  # the driving aid's yellow
bad      = "#e65a00"  # the game's reds
hud-size = 1.25       # 1 to 1.5 times the race HUD
menu-text = 1.3       # 1 to 1.5 times the menus' text, where it has room
mark-lines = true     # the respect graph's lines named by pictures
```

It is read as the game starts and when the mods change
(`game::accessibility()`).

## Colours

Only where a colour says something:

- **Race:** the bend arrow (good, caution, bad by the bend), SLOW DOWN and
  BRAKE NOW!, the split's time, the respect estimate and its messages.
- **After it:** the finish's respect, the career's respect board.
- **Career:** the calendar's days and its KEY page (no entry at half the
  brightness, as the game's red is; today a darker blue once `good` is
  changed), the flyer's notices, the city map's districts by respect (bad
  through caution to good).
- **Menus:** arcade's COMPLETED, what a hosted or an online race refuses, the
  name keyboard's refused keys.

Each keeps its own transparency. Not covered: colours from the game's window
files (a `config/ui.toml` changes those), gauges whose level says the same
(nitro, a car's class), the cars' paint on the race map.

The respect graph tells nine lines apart by colour alone. `mark-lines` puts
each line's leader ("$" for the cash) at its end, right of the plot, framed in
the line's colour.

EX's palettes were chosen by simulating each kind of colour blindness
(Machado et al. 2009, full severity) and comparing the colours in CIELAB. For
red-green, blue, yellow and orange; for blue-yellow, the game's green and red
with the yellow made orange.

## HUD size

`assets::hudPlaces` places every element of the race's window, the game's or
a mod's design:

- Each corner grows from its own outer edges, so the margins stay and what
  belongs together (a needle and its dial) keeps its shape; the middle grows
  about the screen's.
- A side grows only as far as its top and bottom groups keep clear.
- Kept as they are: a bar across the screen with what stands on it (EX's Dash
  Strip), menus, and what the race's code places (the countdown, the triangles
  for cars behind).
- Split screen's halves grow each on their own.
- In the touch form, where the HUD already sits between the touch keys, only
  the messages across the middle grow (`assets::hudMessage`).

## Menu text

`scene::UiScreen::setTextGrowth`, for the menus, the pause menu, the results
and the replay's bar. Each text grows up to `menu-text` as far as its own box
has room, so nothing meets its neighbour: a line by its box's width and
height, a menu's rows all alike, a paragraph as long as it still wraps within
its box. The race's HUD has its own size.
