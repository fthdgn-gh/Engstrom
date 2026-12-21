# The Challenge Series

Engstrom's own challenges (the original has none of this): the main menu's
CHALLENGE SERIES, under ARCADE. Choose a kind, then one of its series, then
one of its five challenges. The data is
[`config/challenge-series.toml`](../../config/challenge-series.toml); it is
parsed by `assets::loadChallenges` (`src/assets/frontend/challenge_series.h`).

## The kinds

| Kind | `type` | Passed when | The original's own |
|---|---|---|---|
| Time Trial | `TimedLap` | the lap is done within the target | arcade, career |
| Perfect Lap | `PerfectLap` | the same, touching nothing | arcade, career |
| Speed Challenge | `Speed` | the target speed is reached within 10 s and held for the lap | arcade, career |
| Speed Sprint | `SpeedSprint` | the car crosses a sprint's finish line at the target speed or faster | no: new |
| Showoff | `ShowOff` | three minutes of stunts score more than the target | arcade, career |

All but the Speed Sprint run under the original's rules
([game-modes.md](../formats/game-modes.md)). A speed sprint is a sprint
driven alone, in one run, without heats and with the sprint's manual gears;
only the speed over the line counts, not the time
(`RaceSession::Challenge::FinishSpeed`, `ArcadeRace::finishSpeed`).

## Unlocking

Three series a kind: easy, normal and hard (car mods 1, 2 and 3: Sports,
Competition and Prototype parts, as in the arcade; nothing unlocked changes them). Each kind is
a chain of its own, and its first series is open from the start. Inside a
chain the arcade's rule holds: three of a series' five open the next series,
its first four open its fifth (`game::ArcadeProgress` with `chains`).

What is won is kept by name (`speed-sprint-1/3`) in the driver's
`engstrom.dat` ([saves.md](../formats/saves.md#engstromdat)); the locks follow
from it. The game's arcade save is not touched. A win of a series that is not
installed (a mod switched off) is kept.

## The targets

`tools/challenge_targets.py <challengecheck> <game folder>` has the AI drive
every challenge in its own car, without graphics, and writes the targets as a
share of what it did. `--check` only compares. Run it after changing a
challenge or the handling.

| Kind | Easy | Normal | Hard |
|---|---|---|---|
| Time Trial | 1.06 x the AI's time | 0.98 x | 0.92 x |
| Perfect Lap | 1.08 x the AI's time | 1.02 x | 0.96 x |
| Speed Challenge | 0.85 x the speed the AI could have held all lap | that speed | a fifth of the way from it to the lap's average speed, at least 1.04 x |
| Speed Sprint | 0.93 x the AI's speed over the line | halfway from it to the best run | 0.8 of the way |

Times are whole seconds, speeds whole mph. The AI fires its nitrous early in
a sprint; kept for the end it is worth 10 to 40 mph over the line. The best
run is the fastest of the AI's with the nitrous kept for the last 50 m, 75 m,
and so on (`RaceSession::setAutopilotNitroFrom`), so a hard sprint has been
beaten in the simulation by a car driven that way.

The other hard targets are not: they are set by the original's own, measured
the same way. Most of its time trials ask 0.92 to 1.01 of the AI's time (the
hardest 0.77), its perfect laps 1.02 to 1.13, its speed challenges 0.77 to
1.20 of what the AI holds. OPEN until played.

A **Speed Sprint** counts only the speed over the finish line. The HUD says so
in the countdown and when the target is reached before it, and the results show the
speed over the line beside the target (`RaceSession::lineSpeed`).

A **Showoff** is a score to beat in three minutes
([game-modes.md](../formats/game-modes.md#show-off)). The AI does no stunts,
so its targets are set by hand, by what they ask of the driver: the target
over the car's multiplier (1 to 3). The original's three ask 8,300, 26,700 and
87,500; ours rise from about 8,700 to 29,400 (easy), 35,000 to 66,700 (normal)
and 83,300 to 116,700 (hard). OPEN until played. High speed alone scores (the
AI makes up to 200,000 in a fast car), so a target is also at least 1.25 x the
AI's score. The targets tool checks both and never rewrites these. As in the
arcade, a score past the route's record becomes it.

The committed targets are the Windows build's. Another compiler's rounding
sends the AI down a slightly different lap, so `--check` differs elsewhere:
it was 7 of the 60 on Linux with the first targets, most by 1, a few speed
challenges by 5 to 8 mph (one slow corner decides the speed held).

## Pictures

A picture is three layers (`engstrom::SeriesPicture`): a background, the car
of the series' last challenge drawn live from the player's own install
(`play::TurntableView`, as the race list's), and the name's lettering. So
nothing of the game's is in this repository, and a changed car or colour shows
by itself. The car's pose and the camera's are the series' `pose`; a kind's
picture is its `[[kind]]` table's, with the car of the series it names. The
car is read on a job and drives into place; it is let go as a race starts.

`tools/make_challenge_art.py` draws the backgrounds and the lettering into
`data/ui/`, in the manner of the arcade's own pictures but an original design:
a blurred street, its horizon and tilt from the pose, and a font a series
(OFL and Apache, fetched from Google Fonts). Run it after changing a name or a
pose's height, distance, up, tilt or zoom. The names on the pictures, and the
challenges' own, are English in every language; the kinds' names in the menus
are translated (`config/strings.toml`, `challenges.*`).

## In a mod

A mod's `config/challenge-series.toml` adds its series after Engstrom's, in
their kind's chain; one with a known `id` replaces that series. A series is
exactly five challenges of one type. `name` is a text of `strings.toml` or the
name itself; `art` a picture in the mod's
`ui/textures/<art>.png` (none: the arcade's loading picture), `title` one over
it and `pose` the car between them, each if wanted. `target` is seconds or mph.

## Testing

On a kind's challenge list, the key script's `challenge:<id>` (such as
`challenge:speed-sprint-1/1`) starts any challenge, locked or not. Unlike
`arcade:<n>` it is judged, and a win is saved: use a test driver.
