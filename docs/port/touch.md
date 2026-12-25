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

- **One tap**: what a finger (or a click) is on is worked out by
  `frontend::pointerTarget` from where the window last drew its rows,
  buttons and pictures (`scene::UiScreen::drawn()`); the front end, the
  race's pause and the message boxes share it (`FrontEndWindow::tap`). A tap
  on a row takes it as a move would (`Menu::moveTo`: the highlight eases
  there, SELECT plays, the help text follows) and chooses it once the window
  has shown it: one tap, as the keys' move then ENTER. A tap on the taken
  row chooses it at once. A horizontal menu's other item is only taken. A
  bar list's rows count as its text list's (`WindowMenus::leaderOf`).
- **Rows' size**: a menu's rows answer across its widest row and down to
  halfway to the rows next to them (half a finger at most), so a short
  caption is as easy to hit as a long one.
- **Buttons** (`frontend::ButtonFocus`: the options pages, the calendar,
  the keyboard (on a phone, the system's own keyboard instead while touch
  is used: android.md, "Typing"), the grid walk...): a tap asks for the focus
  (`ButtonFocus::request`); the window's next step moves it there and says
  it moved, so the window shows it and plays its sound as for a key. A
  button whose value arrows or slider step (an option) is only taken; any
  other is then chosen, as a row is.
- **Colour charts** (the paint shop's, the vinyls'): a finger down on the
  chart puts the cursor on the cell under it and drags it (as a bar); the
  colour shows at once, as with the keys, and OK keeps it.
- **Cheats** (`ExtrasScreens::pointCheats`): a tap on a letter focuses
  it (ACCEPT stays the prompt's); a tap just above a letter steps it as UP,
  just below as DOWN (where the focused letter's arrows show).
- **Car views** (the dealer's, the workshop's, the dyno's:
  `play::ShowroomView`): a finger (or the left button) down on one where
  no row, button or prompt is turns it as it moves (a screen height about
  half a turn; the turning eases out after, and the view's own orbit comes
  back 5 s later, as after the stick). That finger makes no swipe: the
  screen's other directions are swiped beside the car.
- **The race's pause** by pointer in split screen and replays too (it
  covers the screen and either player's keys work it, so the pointer
  does); a tap during their race is nothing (no touch keys there).
- **Race results** (`RaceScreen::tap`, `hover`): a tap on a row takes it
  and chooses it once shown; on the taken row, chooses it. The mouse over
  a row takes it. A points table (OK only) answers a tap anywhere.
- **Close buttons**: buttons padded to a finger's height overlap where
  they sit close; the one touched on its own box answers, else the nearest.
- **The controls page** keeps its own focus (`ControlsScreen::point`): a
  tap on a cell focuses it and waits for its key or button at once, on the
  preset steps it on, on HOLD BRAKE TO REVERSE flips it; a tap anywhere
  while a cell waits gives up the wait (as ESC). The mouse over a cell
  focuses it.
- **Values**: an option's ‹ › arrows (`ui_arrows`) answer on their whole
  value line: the left half steps the value back, the right half on (its row
  or button taken first, in the same tap). A slider's − + (`ui_opts_minus`,
  `ui_opts_plus`, a finger's size at least) move it while a finger stays
  on them, 0.2 s at least (a tap: 10 %); that finger makes no tap or swipe.
  An option's arrows step once a tap (a finger resting on YES / NO must
  not flip it back and forth).
- **Bars**: a finger (or the left button) down on a slider's bar (a
  `Meter` or `Slider` element; a finger high at least, not over a row's or
  button's own box) sets it there, to its tenths (the pages show ten
  blocks; the move sound once for each block it crosses), and holds it: the value follows the
  finger until it lifts, and that finger makes no tap or swipe. Its row or
  button is taken. The page takes the value as it takes a held key's
  (`FrontEndWindow::takeBarValue`); the pause's pages the same.
- **Prompts**: a key prompt's texture (`config/prompts.toml`: `ui_selecta`
  SELECT, `ui_back` BACK...) is that key, touched anywhere on its picture or
  the caption to its right (four of its heights), at least 0.09 screen
  heights tall. Prompts are looked for in the top window, then the overlay
  and the windows below it (the footer is often another window's).
- **Up/down pictures** (`ui_arrow_mini`, the car select's COLOR): UP on
  the picture's top half, DOWN on its bottom half, UP on its caption.
- **Message boxes**: an OK box answers a tap anywhere; YES / NO answers
  with the row touched (taken, then chosen once shown), or a prompt.
- **Settling**: a tap within 0.25 s of the screen changing (a window, a
  message box, the pause's page) is let go: a quick second tap must not
  choose on the screen the first one opened (logged with --diagnostics).
- **Anywhere**: a tap counts as a key pressed and a finger on the screen as
  a key held, so the logo movies, the intro and PRESS START go as they do
  for a key (the THQ logo 0.4 s after, Juice Games' while held).
- **Swipes**: a direction, as the pad's; a finger that keeps moving gives
  another every 0.06 screen heights along the same axis (back the other
  way: the other direction), so a drag walks the highlight through a long
  list, which scrolls with it as for the keys. The steps are given one a
  step, as moves (not a held key's repeat wait).
- **Back**: Android's Back button is Escape, the game's BACK. iOS has no
  system Back: there the BACK prompts are the way back.

## Mouse

The menus work with the mouse as PC games' do. Moving it (no button held)
takes the row or button under it, with the move's sound
(`FrontEnd::hover`, `PauseMenu::hover`; not while a window slides in), so
a click chooses it at once; the keys and the pad keep the highlight until
the mouse moves again. A left click is a tap of any length. The wheel
moves up and down a notch at a time; the right button and the mouse's
back button are BACK. The cursor shows while the mouse is used and hides
once a key, a pad or a finger is; in a race it shows only on the pause
and the results. `engstrom --keys` moves it with `hover:<x>:<y>` and turns
the wheel with `wheel:<notches>` (a script's run ignores the real mouse).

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
  together). Free roam adds a MAP key (`free-roam = true`). Places are in pixels of a screen 540 tall, anchored to the left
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
  pad and GAS sit over the stock HUD's map and dials. A HUD can now give
  them touch places (docs/port/modding.md, "Menus and HUD"); EX's HUDs are
  to use them, the stock HUD has none yet.
- The Vita: the front screen's keys work (tried on a Vita with CI's build,
  2026-12-09). To check: the rear touchpad stays out (SDL's "Back" panel),
  and the keys at 16:9 (above).
- Swiping on an option's row to step it.
- The pink slip's stake: no pointer way yet. SELECT4..SELECT7 have no prompt to tap.
- Long lists: a drag walks the highlight (above); scrolling the view on
  its own, the selection left where it is, would need the lists' drawing
  to scroll apart from their selection.
- Android: targeting API 36 ends the opt-out from predictive back
  (`enableOnBackInvokedCallback="false"` in the manifest; API 35 now):
  check how SDL3 then gives Back before raising the target.
- The phone check of all of this (live-session-checks).
