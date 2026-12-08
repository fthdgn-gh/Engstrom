# Touch

How Engstrom is played on a phone or a tablet (Android now, iOS later).
The layouts agreed for the races are on the proposal canvas (linked from
the session notes); this page says what is built.

## Pointers

`platform::Devices` lists the fingers on the screen (`pointers`) and this
frame's finger events in order (`pointerEvents`: down, move, up), each at
fractions of the window. The mouse with its left button held is a finger of
its own (`Pointer::kMouse`), so every touch path can be tried on a PC; the
mouse SDL makes of a finger is not counted twice. `engstrom --keys` taps
with `tap:<x>:<y>` (window fractions).

`input::Gestures` turns the events into taps (down and up within 0.04
screen heights and 0.5 s) and swipes (0.08 heights, given once, as soon as
the finger has gone that far; that finger then taps no more).

## Menus

No overlay: the player touches the game's own screens.

- **Rows**: `scene::UiScreen` records where each draw put every menu row in
  view (inside a clipped menu's box, slid in) and every element showing a
  texture (`drawn()`). A tap on a row of the top window chooses it as a
  move would (`Menu::moveTo`: the highlight eases there, SELECT plays, the
  help text follows); a tap on the chosen row is SELECT. A horizontal
  menu's other rows are LEFT or RIGHT. A bar list's rows count as its text
  list's (`WindowMenus::leaderOf`).
- **Arrows and sliders**: an option's ‹ › arrows (`ui_arrows`) and a
  slider's − + (`ui_opts_minus`, `ui_opts_plus`) choose their row and step
  it LEFT or RIGHT, a finger's size at least.
- **Prompts**: a key prompt's texture (`config/prompts.toml`: `ui_selecta`
  SELECT, `ui_back` BACK...) is that key, touched anywhere on its picture or
  the caption to its right (four of its heights), at least 0.09 screen
  heights tall. Prompts are looked for in the top window, then the overlay
  and the windows below it (the footer is often another window's).
- **Message boxes**: an OK box answers a tap anywhere; YES / NO moves to
  the row touched, and the chosen row (or a prompt) answers.
- **Anywhere**: a tap counts as a key pressed and a finger on the screen as
  a key held, so the logo movies, the intro and PRESS START go as they do
  for a key (the THQ logo 0.4 s after, Juice Games' while held).
- **Swipes**: a direction, as the pad's.
- **Back**: Android's Back button is Escape, the game's BACK. iOS has no
  system Back: there the BACK prompts are the way back.

A tap near pictures that finds nothing is logged ("touch: nothing at...",
with the textures at that height), the way to see on a phone what a screen
draws where.

## Races

The race's touch keys (play::TouchKeys over input::TouchDriving) are
player 1's, in a race on one screen:

- **When**: while touch is the device in use. A finger landing (not the
  mouse) makes it touch; a key, a pad's button or a stick pushed past half
  way hides the keys again. A screen that takes fingers with no pad
  connected starts on touch. They show while the player drives: not in the
  intro, the pause, a replay or after the finish.
- **What they give**: their actions, fed to player 1's DRIVER1 actions
  (input::Actions::feed) as one more binding: the strongest value wins, and
  a one-shot action (a gear) fires once a press, as for a pad. Nothing on
  the game's side knows they are touch.
- **Layouts**: config/touch.toml, one per race type: Circuit, point to point
  and the challenges; Sprint (GEAR UP the biggest key under the left thumb);
  Show Off (the handbrake as big as the gas, BURNOUT the gas and the brake
  together). Places are in pixels of a screen 540 tall, anchored to the left
  or right edge (or the middle), moved in by the safe area (a camera
  cutout), clear of the HUD's map and dials.
- **Steering** (settings.toml `[touch] steering`): `tilt` (the default: the
  phone turned like a wheel, 28 degrees full lock, a 2 degree dead zone,
  smoothed over 0.06 s), `pad` (a finger landing in the steering area is the
  centre; sliding steers, `pad-range` pixels a full lock; it keeps its
  finger until let go) or `buttons` (‹ ›). With no accelerometer, `tilt`
  steers by the pad.
- **Reversing**: there is no REVERSE key: while the keys show, the brake
  held at a standstill reverses whatever HOLD BRAKE TO REVERSE says (the
  player's own choice back once a pad or key is used).
- **Looks** (settings.toml `[touch] style`, play::touchLook): each key as
  layers (its plate, rim, glow, picture, label), painted once from shapes
  as the race starts (the pictures play::touchIcon: a pedal for GAS and
  BRAKE, a lever for the handbrake, a bottle for N2O, arrows for the
  gears, a wheel on the pad...), tinted as drawn: the HUD's colours (the
  car's, docs/formats/car-defs.md "HUD colours") come in then, so the keys
  follow the garage's choice.
  - `juiced` (the default): the game's HUD. Slanted panels like its
    readouts' boxes (GAS, BRAKE, the gears), discs like its map (N2O, the
    handbrake, the pad), white keycaps like the menus' key prompts (pause,
    RESET, the cameras); bodies in the HUD's panel colour (lighter at the
    top), rims half way to white, pictures and labels in its text colour.
    N2O wears the HUD's segmented meter, lit as far as the nitrous left
    (none fitted: no meter); a tall panel's label leans with it. Pressed:
    the panel lights up and glows; the accent key (GAS, Sprint's GEAR UP)
    throws the menus' tribal flame as it is pressed, out from behind its
    panel towards the screen's middle, gone within 0.55 s (a held GAS
    leaves the dials clear).
  - `neon`: smoked glass, neon pictures: GAS lime, BRAKE red, the boost
    keys magenta, the rest the HUD's colour at full strength (a grey HUD's
    text colour: the stealth HUD's orange). Pressed: the plate glows.
  - `tuner`: drilled aluminium pedals, alloy shift paddles, carbon buttons
    with anodised rims in the HUD's colour, a suede wheel. Pressed: the
    part sinks and glows.
  Where a finger presses is still the key's box. The OPTIONS list's TOUCH
  row (where the screen takes fingers, in the pause too) sets the look,
  the steering and whether the keys show; a race takes a change at once.
- **Keys hidden**: taps count as the finger lifts, as the menus' do, and
  not when the system took the finger (Android's back gesture). On the
  pause (its menu, yes / no boxes, OPTIONS and their pages) a tap takes a
  row, chooses it if it was taken, steps an option's arrows or presses a
  key prompt; a swipe is a direction. On the results a tap takes or
  chooses a row (a sprint's: OK). Elsewhere (the intro) it is the UI's
  SELECT.
- **Back during the pause**: it closes it, and the same press is no new
  PAUSE (it pauses again only once let go).

## Open

- The race keys: the tilt's sign and feel, the keys' sizes, checked on the
  phone; the edge swipes the system takes (Back, the bars) near the keys.
- 16:9 screens (the Vita, older phones) have no side strips: the steering
  pad and GAS sit over the HUD's map and dials. They need their own places.
- The Vita: the front screen's keys work (tried on a Vita with CI's build,
  2026-12-09). To check: the rear touchpad stays out (SDL's "Back" panel),
  and the keys at 16:9 (above).
- Screens that are not menus: the name keyboard, the colour chart, the
  dealer's lists (the options pages' buttons and arrows take taps).
- Sliders and LEFT / RIGHT options by swiping on the row.
