# Ghosts

The player's best run of a race driven alone, driven again beside them as a
see-through car. The original has none: Engstrom has the rules, and shows a
ghost only where a mod's `config/ghosts.toml` asks for it. EX's Ghosts mod
does.

## Which run

`game::GhostRun::beats`:

| Race | The better run |
|---|---|
| Time Trial, Perfect Lap (`TimedLap`, `PerfectLap`) | the quicker lap; before one is completed, the run out of time that got further |
| Speed Sprint (`SpeedSprint`) | the faster over the finish line, whether or not it reached the target |

A crash that ends a Perfect Lap keeps nothing. A better run is saved at its
finish and raced from the next start: this race's ghost drives on. The
arcade's own time trials and perfect laps have ghosts too; races with
opponents, split screen, network, career races and replays have none.

## Recording and drawing

The car's place and steering are sampled every 0.05 s of the race's clock and
blended between samples; a move of over 10 m between two is a recovery and is
not blended (`play::GhostCar`). The ghost wears the player's car's look. It has no
physics, sound, shadow or lights, and fades out within 9 m of the player's
car, gone at 2.5 m, so it never hides the road.

A ghost is one file, `ghosts/<race number>.ghost` in Engstrom's copy of the
driver's profile: a header (`GHST`, version, completed, score, the car's id),
the sample count, then the samples deflated. One of another car (a mod
changed the challenge) is not raced. Files are read as the race loads and
written at its finish, never during it.

## In a mod

`config/ghosts.toml`; a later mod's keys go over an earlier one's:

```toml
races   = ["TimedLap", "PerfectLap", "SpeedSprint"]  # any of the three
colour  = [0.5, 0.8, 1.0]                            # red, green, blue, 0 to 1
opacity = 0.6                                        # 0 to 1
```
