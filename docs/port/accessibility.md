# Accessibility

Colours that can be told apart, and a bigger race HUD. Engstrom's own: all of
it is the game's unless a mod's `config/accessibility.toml` says otherwise.
EX's Easy Reading does.

`config/accessibility.toml`; a later mod's keys (and a mod's later option's)
go over an earlier one's. Each key is optional:

```toml
good     = "#40a0ff"  # the game's greens
caution  = "#fff000"  # the driving aid's yellow
bad      = "#e65a00"  # the game's reds
hud-size = 1.25       # 1 to 1.5 times the race HUD
```

It is read as the game starts and when the mods change
(`game::accessibility()`).

## Colours

Only where a colour says something:

- **Race:** the bend arrow (good, caution, bad by the bend), SLOW DOWN and
  BRAKE NOW!, the split's time, the respect estimate and its messages.
- **After it:** the finish's respect, the career's respect board.
- **Menus:** arcade's COMPLETED, what a hosted or an online race refuses, the
  name keyboard's refused keys.

Each keeps its own transparency. Not covered: colours from the game's window
files (a `config/ui.toml` changes those), the crews' colours on the district
map and the respect graph, the cars' paint on the race map.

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
- Not in the touch form, where the HUD already sits between the touch keys.
