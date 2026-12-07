# UI windows (`.ui`) and their text

What the race HUD writes into its window: [race-hud.md](race-hud.md).

Every menu, HUD and loading screen is a plain-text **Jet UI Window File**
(Jet appears to be the name of Juice Games' engine). They live in `ui.dat`:

| Path in `ui.dat` | Contents |
|---|---|
| `windows\<name>.ui` | Window layouts (208 files) |
| `windows\<language>\<name>.<ext>` | Captions: `english\*.eng`, `french\*.fre`, `german\*.ger`, `italian\*.ita`, `spanish\*.spa` |
| `textures\*.ddt` | UI textures |
| `fonts\*.d8f` | Bitmap fonts, one file per screen width (below) |
| `atmospheres\*.atm` | Lighting and fog for 3D UI elements (text, `[BeginAtmosphere]`) |

The game's window manager opens these folders at startup and
opens a window by name (e.g. `"startup"` at boot, `"disclaimer"` from the front end).

## Syntax

Lines starting with `;;` are comments. A window has a header, then UI
elements between `[BeginUI]` and `[EndUI]` (five windows, such as `blank`,
have none):

```
;; Jet UI Window File
NextStringID 7
[BeginUI]

	BeginBox FRAME_BG 0.000 0.000 1.000 1.000
		 Colour 255 0 0 0
		 Transition FADEIN 0.50 0.00
	EndBox

	BeginText TITLE 0.094 0.129 0.813 0.079
		 Colour 0 0 0 0
		 Caption 000000
		 Font concielian14 255 255 255 255
		 HighFont concielian14 255 164 84 0
		 Align Centre
		 Transition FADEIN 0.50 0.00
	EndText
```

Each element is `Begin<Type> <ID> <x> <y> <width> <height>` … `End<Type>`.
Positions and sizes are fractions of the screen (0–1; values above 1 place
an element off screen, e.g. for slide-in transitions).

`NextStringID` is one past the highest caption number the window's author
allocated.

### Element types

Counts over all 208 windows.

| Element | Count | What |
|---|---|---|
| `Box` | 2,800 | Coloured or textured rectangle |
| `Text` | 1,591 | Text with a caption |
| `Button` | 249 | Selectable item; neighbours via `UpButton`/`DownButton`/`LeftButton`/`RightButton` |
| `Menu` | 138 | List of items (`AddItem <caption> <value> <action> <help>`, e.g. `AddItem 6 0.00 RESTART -1`: the caption line, a number the window's code finds the item by, the action word it acts on, the help text's caption line or -1; `AddTexturedItem` adds two textures first). How menus move, lay out and sound: [front-end.md](front-end.md#menus) |
| `Meter` | 80 | Bar gauge (`MeterType`, `MeterTexture`) |
| `Ticker` | 64 | Scrolling text (`TickerSpeed`) |
| `3d` | 45 | 3D model or map view (`SetModel`, `CameraPosition`, `CameraLookAt`, `Atmosphere`, `MoveMode`) |
| `Movie` | 40 | Bink movie (`Movie <name>`, `Looped`, `PlayFast`) |
| `Dial` | 10 | Needle gauge, e.g. rev counter (`NeedleTexture`, `NeedleData`) |
| `Slider` | 5 | Slider ([below](#slider)) |
| `ColourChart` | 2 | Colour picker ([below](#colourchart)) |

Boxes with `VertexColour TOPLEFT|TOPRIGHT|BOTLEFT|BOTRIGHT a r g b` shade
across their corners, and `UVScroll du dv` drifts their texture (screen
widths of texture a second): the footers' animated stripe (`don_ui_ani`)
fades from transparent on the left. The port blends all four corners
across the box and scrolls u. No window of the game drifts in v: all 325
`UVScroll` lines are `du 0` (du 0.1, 0.6, 0.75, 1 or 2), so the port draws
no v drift. **Open:** the code's rule samples a whole texture width from
`du·T` (wrapped every 16) and ignores the element's `UVs`, where the port
shifts the `UVs` range the other way (by `−du·T`); a capture of a moving
stripe settles the direction (in the 2005 recording the options' scrolling
bands look the same frame to frame, likely a texture that hardly changes
along u).
Language-specific textures (`ui_selecta_e`, the PC key prompts) are found
from the plain name. Each texture is sampled as its `.ddt` says: the HUD panels
(`ui_hud_pan`) are point sampled, so their borders stay crisp when stretched.

### Properties

Most common, with an example value:

| Property | Example | Meaning |
|---|---|---|
| `Colour` | `255 255 255 255` | A R G B (alpha first) |
| `Transition` | `FADEIN 0.40 0.20` | Effect, duration, delay, optional `LOOP`. Effects: `FADEIN`, `SLIDE_RL`, `SLIDE_LR`, `SLIDE_TB`, `GROW`, `GROW_LEFT`, `GROW_RIGHT`, `GROW_UP`, `GROW_VERT`; what each does: [front-end.md](front-end.md#transitions) (the `GROW_*` ones animate nothing) |
| `Texture` | `ui_background_01` | UI texture name |
| `UVs` | `0.00 1.00 0.00 1.00` | Texture coordinates: u0 u1 v0 v1 (ignored with `Animated`) |
| `UVScroll` | `2.000 0.000` | Scrolling texture speed |
| `VertexColour` | `TOPLEFT 50 0 0 255` | Per-corner colour |
| `Font`, `HighFont` | `GOODTIME10 255 0 0 0` | Font name and A R G B; `HighFont` when highlighted |
| `Align` | `Left`, `Centre` | Text alignment |
| `Caption` | `000001` | Line number in the window's language file (below) |
| `Additive` | | Additive blending |
| `Animated` | `4 2 12` | Texture animation: columns, rows, cells a second (below) |
| `HelpText` | `0.000 1.250 1.000 0.050 concielian14 ...` | Help line position and font |

### Slider

The five (the garage's tint, ride height, gears, chip and paint shine
bars) are alike: `SliderType HORIZONTAL` (or `VERTICAL`), `SliderColour
A R G B` (the knob's), `KnobTexture` (default `ui_sliderhandle`),
`SliderTexture` (read, never used). The bar is the element's own box
(`Colour`, `Texture ui_slider_bar`). The knob is a square 0.8 × the bar's
thickness, centred across it, along a track that is the bar less 8 % of
its length at each end, at the value (0..1; a vertical one 0 at the top);
drawn in the knob colour (fading with the bar). The value moves half the
track a second while LEFT or RIGHT (UP or DOWN) is held. **Open:** what
makes a slider inactive (its knob then grey 50, 50, 50 and still); the
port's are always active.

### ColourChart

It draws only its cursor: the palette is the `ui_colourbar` box under it,
a picture that only approximates the chart's own colours. The chart is 23
rows by 49 columns over its box: six hue blocks of seven columns (red to
yellow, yellow to green, green to cyan, cyan to blue, blue to magenta,
magenta to red; column k of a block at t = 255/7 × k), then a grey block.
Row r has the shade s = (11 − r)/11: a hue's channels + 255·s² above the
middle row, × (1 + s) below it, so white at the top and black at the
bottom; the grey block is 0.5 × 255·s + 128 across its seven columns. The
colour chosen is the cell's × 0.75 per channel. Asked to find a colour (one
it gave: × 4/3 first), the cursor goes to the first cell, row by row,
within 7 of it in each channel; it stays put when none is. A held
direction moves the cursor a cell, then waits 0.03 s (LEFT, RIGHT, UP,
DOWN, one a frame). The cursor is `ui_colourselect` over its cell, opaque,
grown by p × the cell's width each side and 4·p × its height (at most 10
pixels) above and below, p rising 0 to 1 in half a second, again.
**Open:** whether the game rounds or truncates the cells' channels (a CPU
flag picks; the port rounds), and what sets the 42-column mode (no grey
block).

### Tickers

A `Ticker` element (`BeginTicker name x y w h`) is one line of text that
scrolls right to left through its rectangle, clipped to it, in its `Font`
and colour (its `Align`, `HighFont`, `Shadowed`, `Multiline` and
`Autoscroll` do nothing), at `TickerSpeed` (0.25). A menu's `HelpText x y w
h font A R G B` makes one of its own at that place (screen fractions, not
the menu's), speed 0.25, showing the selected item's help line (none for
−1), drawn after the menu.

- **A new text** (the code sets one, the menu's selection moves, the
  window opens) starts it again: its loop is the text's width plus the
  rectangle's; the text's end sits clamp(min(loop / 2, 0.95 × the width), 0,
  550) pixels from the right edge, less 2 (so short text starts centred);
  unseen and still.
- **Each frame** (dt capped at 0.1 s): for its first second it only fades in
  (its alpha replaces the colour's); then its speed ramps up over a second
  to speed × 400 pixels a second (0.25: 100), the offset growing by it,
  back to 0 once past the loop (the text comes in again at the right edge;
  one copy, no fade). It scrolls even when it fits. The baseline is the
  rectangle's middle plus 0.3 of a line. While its window's transition
  runs, it stays unseen.
- Speeds are screen pixels, as the game's (not scaled to the layout). The
  port's: where its text is drawn bigger than the game's 800 font files
  (from 1080 lines; the port's 4K scaling), the 400 and the 550 scale by
  the same factor (`overGameText` in `scene/ui/ui_screen.cpp`), so the
  text keeps its pace across its box; the game's own where its 800 files
  or smaller are drawn.

Seen: the career menu's help line (y 0.804), the workshop's and its shops'
(0.808, 0.813); the options pages' and the grid walk's RACEINFO tickers sit
below the screen (y 1.25). **Open:** the start position and the still
second, read live; whether a `Caption`-only ticker keeps its text.

### 3D views

A `Begin3d` element is a 3D view drawn in its rectangle. Its lens is fixed
by the game, not by the rectangle: a horizontal angle of 0.35π × the
view's zoom (0.4..1) and a 4:3 shape; with the game's widescreen option the
angle × 4/3, a 16:9 shape and the vertical angle × 1.15. The picture is
then stretched into the rectangle (`scene::viewLens`; at zoom 0.6 with
widescreen: 50.4° across, 34.1° top to bottom). The race list's car and map
were fitted against the game's video with this rule.

**`Animated <columns> <rows> <fps>`** (a box with a texture): the texture is
a grid of cells, numbered row by row from the top left, and the box shows
cell trunc(fps × T) mod (columns × rows), T the game's running time in
real seconds, which every window shares and nothing resets (so a window
opening does not restart it, and a window below the top keeps animating);
the `UVs` line is not used. The files use only `4 2 12` (the loading
spinner `ANIM` in `arcade_loader_anim`, `loader_anim`, `custom_loader_anim`
and `msgbox`, on `ui_loading`: eight 128 × 128 cells of a ring whose bright
segment steps clockwise, once round in 0.667 s; the parts screens' arrows)
and `4 2 10` (the cheats screen's arrows). The box's corner colours tint it.
Open: the game's blend for these boxes (as other boxes is assumed).

`InactivePos x y` (136 elements) is read and thrown away by the game: it
moves nothing.

## Captions

`Caption N` is line *N* (counting from 0) of
`windows\<language>\<window>.<ext>`. Those files are UTF-16LE text with
CRLF line endings, ending with a line `END`. For `disclaimer`:

```
 WARNING
The vehicle driving depicted in this game may not be entirely realistic, ...
Do not imitate the driving moves shown in this game.
When driving, avoid excessive speeds and always obey local traffic laws.
END
```

This holds for 160 of the 208 windows; the rest have no captions, or (a few
HUD windows such as `hud_sprint`) use caption numbers past the end of the
file. **Open:** how those are filled, presumably at runtime.

## Fonts (`.d8f`)

`fonts\<name>_<width>.d8f`: each font is pre-rendered for screen widths
640, 800, 1024, 1280 and 1600 (26 fonts, 130 files; all parse to the last
byte with `src/assets/d8f_font.*`, checked by `assetcheck`). Little-endian:

| Field | Type | Meaning |
|---|---|---|
| palette | 256 × 4 bytes | B, G, R, A. Two occur: white with alpha i (plain fonts such as `ds_digital`), and black with alpha 2i for i < 128, then opaque grey (2(i − 128)) up to white. The second is used by the fonts drawn with a dark contour (`goodtime11`, `goodtime14_outline`, …): their glyphs are a 255 fill inside a 2-pixel ring of 127, which comes out black. The game builds its font textures through the palette, and the text colour tints only the fill |
| glyph count | uint32 | 9 (`impact_20`) to 162 |
| fallback glyph | uint32 | Index of the glyph drawn for a missing character (the last one, code 65535, in every file) |
| space width | int32 | Pixels a space advances (no glyph is drawn); grows with the size and the screen width (3 for `bitcheese10_640`, 57 for `ds_digital72_1600`) |
| per glyph | 48 bytes | uint16 character (UTF-16; 65535 the fallback glyph), uint16 36 or 65535 (meaning open), int32 width, height, x offset, y offset (negative: above the baseline), advance, 0, float u0, v0, u1, v1 (on its page), uint32 page |
| page count | uint32 | |
| per page | uint32 width, height, then width × height bytes | Palette indices; every page is 128 × 128 |

Character sets: letters, digits and punctuation in a font-specific order,
then accented letters (including Œ, œ and „, past 255); the digital fonts
(`ds_digital48`, `ds_digital72`) have digits only. The fonts seen have no
Czech or Polish letters such as Č, Ř, Ś, Ę or Ł: the game draws the
fallback glyph (a box) for them. The port draws the base letter instead
(Ś as S) when the font has it, and the box otherwise (Cyrillic).

## The highlight's ghosts

A highlighted Text that has a `HighFont` (the title screen's PRESS ENTER;
not a Button, not the Profile Manager's title, which has no HighFont)
draws two faint copies of itself before its own, on a 1.5 s cycle that
restarts when its text is set:

- `s` runs from 1.5 down to 0 at one a second, then starts at 1.5 again;
  while `s` < 1 the copies are drawn, at x ± spread on the same line, with
  spread = (1 − s²) × n × 7 pixels (n: the text's characters, spaces
  counted), so they slide out and slow down, up to 7 pixels a character.
- Character i (0 the first) of a copy has alpha min(i / 200, s / 2, the
  text's own) and is drawn (1 − s) × 10 × (1 − i / 200) pixels larger on
  every side about its own cell.
- The text itself keeps its full colour.

The copies are faint (5 % at most on PRESS ENTER's last letters), but on
the dark title movie the right copy's last letters show past the text,
drifting out and fading. Lengths are pixels at the game's render size; the
port scales them by its height / 1080.

A highlighted **Button** with a `HighFont` pulses instead: its text's
alpha is |p| + 0.25 (0.25 to 1, never above its own), p running from 1
down to −1 at 3 a second and starting at 1 again, so a 2/3 s breath: full
for 1/12 s, fading to a quarter by 1/3 s, back to full by 7/12 s. The
name keyboard's focused key is the most visible case.

## Drawing a window (the port)

`scene::UiScreen` draws a window over the frame: boxes (colour, texture
`textures\<name>.ddt`), text in the bitmap fonts (as the game picks and
sizes them, below), dials and meters,
with `FADEIN` transitions. The viewer's `ui <window>` mode shows any window over
a car or a track. Readings not yet checked against the game:

- text is aligned per `Align`: `Left` 2 px from the left edge, `Right` 2 px
  from the right, `Centre` centred; a text with no `Align` is centred and
  an unknown word means left. Positions are truncated to whole pixels.
  A text is **one line** (a line feed in it is not a break) with its
  baseline at the rectangle's middle plus 0.325 of the font's line height,
  the font's largest glyph ascent plus its largest descent. Some texts the
  window's code makes **Multiline** (the message box's `MSG_DATA`, the
  disclaimer's `BOX01`..`BOX03`, the loading tip `TIP_MSG`, the legal
  lines): split at line feeds and wrapped at the rectangle's width (in
  pixels, no insets) at the last space (no hyphenation; a line with no
  space keeps the character that overflowed), drawn from the top, the
  first baseline one line height below it and each next one line height
  further, each line aligned on its own. `AlignedTop` (65 elements) is not
  a word the game reads: it marks, for the authors, texts the code makes
  Multiline. The port takes the Multiline texts from the flow file
  ([../port/frontend.md](../port/frontend.md)). All of this matches the
  game at 1920×1080 to a pixel;
- the game's text code (measuring and drawing): glyphs are
  looked up by code in a map (Œ/œ also under their Windows-1252 bytes
  0x8C/0x9C: game text is single-byte), a space advances by the header's
  space width and draws nothing, '_' takes no width when measured, and a
  font can be switched to one fixed advance for every character but spaces
  (a per-font setting). The race HUD,
  when its window opens, does that for its digital readouts' font: an advance
  of 12 × the screen width / 640 (the game keeps the screen
  width; read from the running game at 1920×1080: flag 1, advance 36 px).
  Every element using that font shares the one font object, so the speed
  readout is spaced the same. Left
  and right aligned text is inset 2 px from its edge;
- `NeedleData`: start angle and end angle (radians, 0 up, clockwise), the
  pivot's x and y in the dial, the needle's length, width and tail behind
  the pivot, as fractions of the dial's height (the rev counter's: −2.36 to
  0.52, the turbo's −2.36 to 0.79);
- a meter fills its share of the width (`HORIZONTAL`) or height from the
  bottom, shaded from one end's `MeterVertexColour`s to the other's (the
  nitro bar: red to green along its length, as in the game).

The layout is made for 4:3. The game stretches it to wider screens (photos
of 1.1 at 16:9: the round map and rev counter come out oval), and the port
does the same by default. `UiScreen::Layout::Anchored` (viewer:
`--ui-anchored`) keeps the 4:3 proportions instead: elements centred left
of 0.3 keep to the left edge, right of 0.7 to the right edge, the rest stay
centred, and elements wider than 0.9 still stretch (the side by the
element's place in the file, not where code has moved it). Text keeps its size either way (below).

**Text size.** The game picks one set of font files for the screen
when it creates the device: the largest of 640, 800, 1024, 1280
and 1600 whose 4:3 size the screen holds in both directions (800 needs
800×600, 1024 1024×768, 1280 1280×960, 1600 1600×1200; else 640), and
draws them at their own pixel size: the boxes scale with the screen, the
text does not. At 1920×1080 that is the 1280 files, text at 1280/1920 of
the stretched size, which matches photos of the game at 1920×1080. The
port does the same (`UiScreen::TextSize::Native`), except below 720
lines (the PS Vita's 960×544, where the game would draw the 640 files'
12-pixel letters): there it draws the files for twice the screen at half
their size, the same proportions with finer letters. `Scaled` (viewer and
game `--ui-scaled-text`) stretches the files with the layout instead.

The HUD's colour is the car's: the garage offers the `[DialColour]` lines of
`cardefs.txt` (11 in 1.1, `hudcolourmenu` previews them), each a panel colour
and a text colour (`assets::CarDefs::dialColours`). The window files hold
number 2, orange with black text; a car set to number 5 (counting from 0) shows blue panels
with light blue digits (photos of 1.1). The choice is kept in the car's
record, and a new record (every arcade car) holds number 5 with its panel
colour at alpha 200, so arcade races show the blue HUD (read from the
running game; [car-defs.md](car-defs.md#hud-colours)). The port's
default is that; the viewer's `--hud-colour N` picks a garage entry.

Menus are drawn as the game draws them ([front-end.md](front-end.md#how-a-menu-is-drawn)),
and a window's transitions when its owner plays them (`UiScreen::setLooks`).
Corner colours shade boxes with or without a texture.
A text the code makes Multiline with `Autoscroll` (the credits) starts at
its box's bottom and rises 30 pixels a second, clipped to the box, and
starts again once its last line has gone past the top (the port: the 30
scaled as the text is past the game's 800 font files, as tickers).
Lines the window's code draws over it (graphs) are 3-pixel strokes with a
1-pixel shadow 1 right and 3 down; the port scales those pixels the same way.
(3D views, movies, tickers, sliders and colour charts are drawn by their
owners' code or as above.)

## The race map

hud_race's `MAP3D` is a 3D view. When the window opens the
game loads the route's map model `ui_<world>_map` (models.dat, e.g.
`ui_campbell_r1_map.boh`, naming a mesh in mesh.dat such as
`ui_campbell_map01`: routes share map meshes) and one `ui_map_car` model per
car. An option turns the map off. Every route has a map
model except the three cruise routes.

- **Map model:** a ribbon of the road in track space (cm), at y between
  −50 and 0, material `ui_map_white` (alpha blended; its `Disable Fog` is
  FALSE, and whether the view's `default` atmosphere fogs it is not checked). Its vertices
  lie on the racing lines (10 m on average from Campbell R1's FAST points).
- **Markers:** `ui_map_car` is a ball of radius 599 cm whose node scales it
  by 2.65, material colour red, which the game replaces with the car's
  colour (probably the paint). Each frame
  they are placed at the cars' positions, 10 cm up, the player's last. The
  game also writes 3.0 into each marker; as an extra scale the
  markers come out twice the size of those in photos of the game, so the
  port leaves it out.
  Their material, `ui_map_car`, is Coloured Spec ABlend, a lit program:
  the vertex shader sums the ambient and the three lights' diffuse terms
  (saturated), the pixel shader multiplies texture × that × the colour × 2
  (the specular term is 0: Shininess and Specular Highlight are 0). The
  texture is near-blank, so the shading is the ball's lighting. The port
  bakes the track's lights into the markers' vertex colours
  (`RaceMap::setLights`); that the map view uses the track's lights is a
  GUESS.
- **Camera** (same function): a global height H = 12000 cm, clamped to
  8000..200000; the eye 1.75 H behind the player and H up, at
  (px − 1.75 H sin a, H, pz − 1.75 H cos a) where (sin a, cos a) is the
  player's heading; pitched 0.5 rad down (atan(1/1.75) = 0.52: it looks at
  the player) and turned to −a. The 3D element's view is
  0.35 π × zoom wide (zoom eased towards a target, 0.4..1; 1 here: 63°).
  The map code writes the smoothed angles too, so the view turns with the
  car without lag.

- **Round clip:** the view is clipped to the ellipse inscribed in the
  element's rectangle, which is the inside of `ui_map_frame`'s ring. Before
  drawing, the game fills the rectangle's four corners into the stencil
  buffer (for views with flag 0x10; colour
  writes off, stencil pass REPLACE, ref 1). Each corner is a triangle fan
  from the corner to 9 points on a quarter of the ellipse, π/16 apart, so
  the clip is a 32-sided polygon. When the view ends, the game turns the
  stencil off again.

`scene::RaceMap` draws it into the element's rectangle, clipped to that
polygon (`gfx::DrawCall::scissor` and `scissorEllipse`: the port discards
the pixels in the fragment shader instead of using a stencil);
`UiScreen::setView` hands it the rectangle.

