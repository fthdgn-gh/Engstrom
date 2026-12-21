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

The first three run under the original's rules
([game-modes.md](../formats/game-modes.md)). A speed sprint is a sprint
driven alone, in one run, without heats and with the sprint's manual gears;
only the speed over the line counts, not the time
(`RaceSession::Challenge::FinishSpeed`, `ArcadeRace::finishSpeed`).

## Unlocking

Three series a kind, of rising difficulty (car mods 1, 2 and 3). Each kind is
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

| Kind | Of the AI's | Series 1 | 2 | 3 |
|---|---|---|---|---|
| Time Trial | lap time | 1.06 | 1.00 | 0.96 |
| Perfect Lap | lap time | 1.08 | 1.04 | 1.00 |
| Speed Challenge | highest speed it could have held all lap | 0.85 | 0.92 | 1.00 |
| Speed Sprint | speed over the line | 0.95 | 0.98 | 1.00 |

Times are whole seconds, speeds whole mph. The shares were set against the
original's own targets, measured the same way: its time trials ask 0.91 to
0.98 of the AI's time, its perfect laps 0.98 to 1.09. Its speed challenges
spread from 0.8 to 1.5 of the AI's, and speed sprints have nothing to compare
with, so those two kinds' shares are the least certain: OPEN until played.

The committed targets are the Windows build's. Another compiler's rounding
sends the AI down a slightly different lap, so `--check` differs elsewhere:
on Linux 7 of the 60 (time trials, perfect laps and sprints by 1; three speed
challenges by 5 to 8 mph, all of them higher there, as one slow corner
decides the speed held), and four perfect laps where it touches something.

## Pictures

`tools/make_challenge_art.py` draws one a series and one a kind into
`data/ui/`, with the series' name from the TOML on it: an original design,
nothing of it from the game or a real car. Run it after renaming a series. The
names on the pictures, and the challenges' own, are English in every language; the kinds' names in the
menus are translated (`config/strings.toml`, `challenges.*`).

## In a mod

A mod's `config/challenge-series.toml` adds its series after Engstrom's, in
their kind's chain; one with a known `id` replaces that series. A series is
exactly five challenges of one type. `name` is a text of `strings.toml` or the
name itself; `art` a picture in the mod's `ui/textures/<art>.png` (none: the
arcade's loading picture). `target` is seconds or mph.

## Testing

On a kind's challenge list, the key script's `challenge:<id>` (such as
`challenge:speed-sprint-1/1`) starts any challenge, locked or not. Unlike
`arcade:<n>` it is judged, and a win is saved: use a test driver.
