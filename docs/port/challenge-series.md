# The Challenge Series

Challenges a mod brings (the original has none of this): the main menu's
CHALLENGE SERIES, under ARCADE. Engstrom has the rules and the menus but no
series of its own, so the game stays as it was: without a mod's series the row
is not there. Engstrom eXtended's Challenge Series mod has 75. Choose a kind,
then one of its series, then one of its five challenges. The data is a mod's
`config/challenge-series.toml`, parsed by `assets::loadChallenges`
(`src/assets/frontend/challenge_series.h`).

## The kinds

| Kind | `type` | Passed when | The original's own |
|---|---|---|---|
| Time Trial | `TimedLap` | the lap is done within the target | arcade, career |
| Perfect Lap | `PerfectLap` | the same, touching nothing | arcade, career |
| Speed Challenge | `Speed` | the target speed is reached within 10 s and held for the lap | arcade, career |
| Speed Sprint | `SpeedSprint` | the car crosses a sprint's finish line at the target speed or faster | no: new |
| Showoff | `ShowOff` | three minutes of stunts score more than the target | arcade, career |

All but the Speed Sprint run under the original's rules
([game-modes.md](../formats/game-modes.md)). A speed sprint is a sprint driven
alone, in one run, without heats and with the sprint's manual gears; only the
speed over the line counts, not the time
(`RaceSession::Challenge::FinishSpeed`, `ArcadeRace::finishSpeed`).

## Unlocking

Each kind is a chain of its own, and its first series is open from the start.
Inside a chain the arcade's rule holds: three of a series' five open the next
series, its first four open its fifth (`game::ArcadeProgress` with `chains`).

What is won is kept by name (`speed-sprint-1/3`) in the driver's
`engstrom.dat` ([saves.md](../formats/saves.md#engstromdat)); the locks follow
from it. The game's arcade save is not touched. A win of a series that is not
installed (a mod switched off) is kept.

## The targets

`challengecheck <game folder> --file <challenge-series.toml>` has the AI drive
every challenge in its own car, without graphics, and prints what it did
beside the target: something to set targets from (EX's do, with a script over
it).

A Speed Sprint counts only the speed over the finish line. The HUD says so in
the countdown and when the target is reached before it, and the results show
the speed over the line beside the target (`RaceSession::lineSpeed`). A
Showoff past the route's record becomes it, as in the arcade.

## Pictures

A picture is three layers (`engstrom::SeriesPicture`): a background, the car
of the series' last challenge drawn live from the player's own install
(`play::TurntableView`, as the race list's), and the name's lettering. So a
mod needs nothing of the game's, and a changed car or colour shows by itself.
The car's pose and the camera's are the series' `pose`; a kind's picture is
its `[[kind]]` table's, with the car of the series it names. The car is read
on a job and drives into place; it is let go as a race starts.

The kinds' names and the menus' words are Engstrom's, in every language
(`config/strings.toml`, `challenges.*`).

## In a mod

A mod's `config/challenge-series.toml` adds its series after the mods' before
it, in their kind's chain; one with a known `id` replaces that series. A
series is exactly five challenges of one type. `name` is a text of
`strings.toml` or the name itself; `art` a picture in the mod's
`ui/textures/<art>.png` (none: the arcade's loading picture), `title` one over
it and `pose` the car between them, each if wanted. `target` is seconds, mph
or a score; `route` a route's world (`config/record-routes.toml`; a Showoff's
a `..._cruise01`), `car` a car's id, `mods` its parts as the arcade's (0
stock, 1 Sports, 2 Competition, 3 Prototype, 4 the best), `colour` its paint.

## Testing

On a kind's challenge list, the key script's `challenge:<id>` (such as
`challenge:speed-sprint-1/1`) starts any challenge, locked or not. Unlike
`arcade:<n>` it is judged, and a win is saved: use a test driver.
