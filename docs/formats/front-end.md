# The front end: windows, menus and the flow between them

How the game runs its menus: which windows it opens, how one leads to the
next, how menus react to input, and how windows come and go. The window
files themselves (`.ui`, captions, fonts) are in
[ui-windows.md](ui-windows.md); the port's design is in
[../port/frontend.md](../port/frontend.md).

Sources: the game's code, its data files, and two video captures of
Juiced 1.1 on PC (a boot left alone, and a boot through the options and an
arcade race and back). Points not settled are listed at the end.

## Window managers

The front end, the race HUD and the loading screens each keep their own set
of open windows. Within one:

- **A stack of windows.** Every window in it is drawn every frame, bottom
  to top; only the top one is updated (input, its menus, its timers).
  Windows below keep their 3D views turning and nothing else.
- **An overlay**: one window above the stack, updated with it (the loading
  screens use it).
- **Message boxes** (`msgbox`, `msgbox_critical`, `msgbox_network`): above
  everything, see below.

A window is built once, the first time it opens, and reused afterwards;
reopening it restarts its entrance transitions.

### Moves

A window asks for a move; the move happens at the start of the next frame,
and only the first move asked for in a frame counts.

| Move | Effect |
|---|---|
| switch to *w* | close every window (and the overlay), open *w*; nothing happens if *w* is already the bottom window. Takes one extra frame. Nearly every menu choice in the front end is this move |
| switch after exit | as above, once every element of the top window has finished its exit transition (the main menu leaving) |
| open on top | open *w* above the others |
| close | close the top window; the one below shows as it was, without reopening |
| replace | close, then open *w* |
| overlay | open *w* as the overlay |

When a window closes, the selection of its menus is kept, and restored when
it opens again: the main menu reopens on the row last used.

### Each frame

1. The frame time, capped at 0.1 s.
2. The pending move.
3. Update: a critical or network box alone if one is open; else the message
   box, then (unless the box is modal) the top window: its input, every
   element (transitions, menus), button focus, then the window's own logic.
   Then the overlay.
4. Draw: the stack bottom to top, the top window's extra drawing, the
   overlay, the message box. While a message box is open the windows behind
   draw only their elements whose name contains `FRAME_` (backgrounds,
   bars, the movie), so the page behind is reduced to its frame.
5. A black fade over everything when one is running: it starts at full and
   clears in 1 s (the game starts one entering a race).
6. The critical and network boxes, above the fade.

## Input

The front end reads the controls file's `UI` action map. Each frame it
makes one input code:

| Actions | Code |
|---|---|
| UP, DOWN, LEFT, RIGHT | the direction |
| SELECT, START | select |
| SELECT2 .. SELECT7 | the window's extra buttons (e.g. SELECT2 = PgDn "next car", "audition track") |
| BACK, BACK2 | back |
| SCROLL_UP/DOWN/LEFT/RIGHT | a separate scroll code (no repeat; menus ignore it) |
| AXIS1_X/Y, AXIS2_X/Y | analogue values (turning a car model) |

**Repeat.** Directions repeat while held: the first of LEFT, RIGHT, UP,
DOWN held gives its code, then nothing for 0.25 s if it is a new direction
or 0.075 s if it is the same one as before; letting go of all four resets.
So a held DOWN steps once, waits a quarter second, then steps about 13
times a second (the user's check: the bar keeps stepping).

A button pressed in the same frame as a direction wins.

**Skipping transitions.** Any input code while the window's transitions
are still running completes them all at once, and the code is still acted
on: pressing Enter while the main menu's rows slide in opens the selected
entry straight away.

## Menus

A `Menu` element's items come from `AddItem caption value action help`:
the caption line, a number the window's code can find the item by, the
action word the window's code acts on, and the caption line of a help text
(or -1). `AddTexturedItem` takes two textures first.

- **Direction**: `MenuType VERTICAL` (the default) moves with UP and DOWN,
  `HORIZONTAL` with LEFT and RIGHT. Neither wraps: at the first or last item
  nothing happens (the user's check).
- **Disabled items** are drawn in RGB(41, 69, 82); vertical menus skip them,
  horizontal ones do not.
- **Select and back** are not the menu's: the window's own logic takes the
  selected item's action word when select (or back) comes, and plays
  `CLICK`.
- **A move** plays `SELECT` and refreshes the help text.
- **The highlight** eases toward the selected row: `pos += (selected - pos)
  x dt x 10` each frame; a long list scrolls with it. The main menu's
  orange bar slides from row to row.
- **Slide-in**: when the window opens, rows appear one after another, 8 a
  second, each sliding in from the left of the menu by the width of the
  widest item, with one `SWOOSH` per row.
- **Pulse**: textured items' alpha pulses on a 0.8 s cycle.
- Layout: a vertical menu's row pitch is `ItemHeight` x the screen height
  + 3 pixels; a horizontal `OptionCentered` menu keeps the selected item in
  the middle and steps by the larger of `ItemHeight` x the screen width + 10
  pixels and 1.2 x the widest item; `HighlightItemHeight` opens a gap round
  the selected row of a centred vertical menu; `UnselectedOffset` shifts the
  other rows; `ClipMenu` clips (vertical menus only at top and bottom, so
  rows can slide in from the left); `AutoArrows` puts arrows either side of
  a horizontal menu's item, hiding the one at an end; `SelectItem n` is the
  first selection.

**Buttons** (`Button` elements) move focus by the names in their
`UpButton`/`DownButton`/`LeftButton`/`RightButton` (wrap only if the data
names it), playing `SELECT`; `HighlightButton` sets the first focus.

**Sounds** play from the front end's sound bank at most once every 0.05 s
each: `SELECT` (a move), `SWOOSH` (a row sliding in), `CLICK` (a choice),
`NO` (something not allowed, e.g. a locked series), `WARNING`.

## Transitions

`Transition effect duration delay [LOOP]` (seconds). The delay runs first;
during it the element sits at the effect's start (off screen, or
invisible). Progress p goes from 0 to 1 over the duration:

| Effect | Coming in | Going out |
|---|---|---|
| `SLIDE_LR` | x offset -(1-p) x screen width | -p x screen width |
| `SLIDE_RL` | +(1-p) x screen width | +p x screen width |
| `SLIDE_TB` | y offset -(1-p) x screen height | -p x screen height |
| `SLIDE_BT` | +(1-p) x screen height | +p x screen height |
| `FADEIN` (and any unknown word) | alpha p | alpha 1-p |
| `GROW` | size p about the centre (drawn shrunk by (1-size)^2), alpha p | size 1-p |
| `FALSH` | a white flash over the box fading out | fading in |
| `GROW_HORI`, `GROW_VERT`, `GROW_UP`, `GROW_DOWN`, `GROW_LEFT`, `GROW_RIGHT`, the diagonal slides | nothing: the element shows at once once its delay is over | |

A transition advances only while its element is drawn. `LOOP` restarts it.
Every window plays its entrance transitions each time it opens. Exit
transitions play only where the window's logic asks for them (the main
menu as it leaves); otherwise a window is cut away at once. The videos
agree: the profile manager's highlight row slides in from the left while
its `GROW_UP` line is whole from the first frame.

## Message boxes

A box shows a text and a choice: OK, YES/NO in brackets, or none (a
"please wait"); some are modal (the windows behind stop updating). In a
YES/NO box the answer is whether the selected item's action word is `yes`;
the first selection is NO; back does nothing. Boxes seen: "Load
Successful", "Quit Replay?", "Quit to Windows / ARE YOU SURE?", the warning
about losing unsaved progress (back on the main menu).

## The boot (PC)

| Window | Shows | Ends |
|---|---|---|
| `startup` | "Loading... Please Wait" | while the game loads (about 3 s of black in the video) |
| `disclaimer` | WARNING and three lines; the Juice Games and THQ logos | 3.0 s on screen (the game's 5 s timer starts while it is still loading); cannot be skipped |
| `legals` | the copyright and trademark lines, Bink's logo | 9 s (a 0.8 s cross-fade in from the warning); cannot be skipped |
| `splash` | movie `THQ` | its end, or 0.4 s after a key |
| `juicesplash` | movie `juicegames` (the Juice Games logo, then Intel's "Runs great on Pentium 4") | its end, or a key (a key still held from the THQ movie skips it at once) |
| `skippable` | movie `JuicedCGI_PC`, the intro (99.7 s) | its end, or a fresh key press; the menu music starts as it closes |
| `start` | the looping `hub_01` movie, "PRESS ENTER" | any key (`CLICK`) opens the profile manager; 100 s idle plays an attract demo (`attracts\attract1`, then `attract2`, alternating) |
| `driver` | PROFILE MANAGER: CREATE NEW DRIVER and the profiles | a profile chosen and loaded ("Load Successful") opens the main menu; CREATE NEW DRIVER the name entry (`keyboard`, up to 10 profiles); back returns to `start` |

The front-end music is `audio\ui\music1`, a 9.7 s loop (the video's music
repeats every 9.66 s).

## The main menu (`menu`)

Eight items over the looping `hub_01` movie: CAREER (`CMSHub`), ARCADE
(`instant`), CUSTOM RACE (`custom`), MULTIPLAY (`multi`), ONLINE
(`online`), OPTIONS (`options`), EXTRAS (`extras`), QUIT (`quit`). Each
choice plays `CLICK` and switches to: career, the arcade's series list
(`arcade_championship`), the custom race (`instant_manu`), the LAN search,
online, the options (`opts_bg`), the extras. QUIT asks "Quit to Windows /
ARE YOU SURE?"; YES closes the game at once. Back asks about losing
unsaved progress; YES returns to the title screen, NO stays. The first
time the menu opens it also loads the high scores.

## Open

- The startup screen's real duration, and whether the disclaimer's 5 s
  timer runs during it.
- Which sound file each UI sound name plays (to identify by ear).
- First boot with no profiles: the screens after CREATE NEW DRIVER.
