# Arcade series from mods

More arcade races a mod brings (the original has none of this): five to a
series, on a row of their own under ARCADE. Engstrom has the rules and the
menus but no series of its own: without a mod's the row is not there. EX's
Arcade Remix has 75 races, its Crew Showdown 40. The data is a mod's `config/arcade-series.toml`,
parsed by `assets::loadArcadeSeries` (`src/assets/frontend/challenge_series.h`),
in the same shape as the [Challenge Series](challenge-series.md), whose windows
and pictures it shares.

A mod need not replace `arcaderaces.txt` for new races: that would put its
wins in the places of the game's own in the player's arcade save.

## Rules

The arcade's ([game-modes.md](../formats/game-modes.md), "Series and
progress"): three of a series' five open the next, its first four open its
fifth. With `ladder = true` (Crew Showdown) the races open one at a time
instead, and the next series only when all five are won. A race is won by first
place, a sprint by its points, a challenge by its target. Wins are kept by name
(`remix-night-shift/3`) in the driver's `engstrom.dat`
([saves.md](../formats/saves.md#engstromdat)); the game's arcade save is not
touched, and nothing is unlocked for CUSTOM RACE.

A series with `opens = "bonus"` stays hidden until every normal race is won,
as the arcade's developer series; one with `opens = "final"` until every bonus
race is won too. (The arcade's Extreme Nitrous series opens with the career's
end instead; `extreme_nitrous` here is only the cars' tanks.)

## In a mod

```toml
menu     = "ARCADE REMIX"  # the row's name: a text of strings.toml, or itself
ladder   = false           # true: each race won opens the next one, a series' fifth the next series
all_open = false           # true: every series open from the start, the special ones too

[[series]]
id    = "remix-night-shift"  # kept with the wins: never changed once out
name  = "NIGHT SHIFT"
opens = "in-turn"            # or "bonus", "final"
art   = "..."                # art, title, pose: the Challenge Series' pictures

[[series.race]]              # exactly five
name    = "LIGHTS OUT"       # none: its type's name
type    = "Circuit"          # P2P, Sprint; TimedLap, PerfectLap, Speed,
                             # SpeedSprint, ShowOff (these with a target)
route   = "Downtown_R2"      # config/record-routes.toml
laps    = 4                  # a circuit's, 1 to 20
time    = "Night"            # Morning, Afternoon, Evening, Night
weather = "Dry"              # Wet
car     = "golf"
mods    = 2                  # 0 stock to 4, the best prototype
colour  = [20, 60, 170]
neon    = [0, 120, 255]
skill   = -20                # the opponents', -100 to 100 (the arcade's: -30 to 100)
extreme_nitrous = false      # the Extreme Nitrous series' cars
# elimination = "lap"         # the last car out every lap, or a number: every so many
                             # seconds (docs/port/elimination.md)
crew_colours = false         # true: the rivals in their crews' paint, rims, neon and vinyl
rivals  = [{ crew = 1, member = 2, car = "civicR", mods = 2 }]  # one to five
```

A race needs rivals and has no target; a challenge needs a target and has no
rivals. A rival's `member` is the crew's driver, by name and skill: 1 the leader (also
without it), 2 to 4 the others. With `crew_colours` a driver's car, and the
player's, has the same parts and body kit in every race, and the series'
picture shows its last race's last rival instead of the player's car.

Each `menu` is a row and a list of its own, whose series open one after
another. A mod can add to another's by using its `menu`; a series with a known
`id` there replaces that one. An option's file needs no `menu`: it is for its
own mod's list.

## Testing

`racecheck <game folder> --file <arcade-series.toml> [numbers from 1]` runs
the races with every car driven by the AI. On a series' race list the key
script's `challenge:<id>` starts any race, locked or not; a win is saved, so
use a test driver.
