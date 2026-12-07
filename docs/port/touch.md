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

## Open

- The race keys: the layouts per race type (tilt steering by default, the
  slide pad and ‹ › buttons as choices; Sprint's GEAR UP under the left
  thumb; Show Off's BURNOUT key), shown while touch is in use and hidden
  when a pad or key is pressed.
- The race's own menus (pause, results) take the same taps.
- Screens that are not menus: the name keyboard, buttons (`button_focus`),
  the colour chart, the dealer's lists.
- Sliders and LEFT / RIGHT options by swiping on the row.
