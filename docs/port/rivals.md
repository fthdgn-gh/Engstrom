# Rivals

How hard the player's opponents drive. Engstrom's own: they drive as the
game's do ([opponents.md](../formats/opponents.md)) unless a mod's
`config/rivals.toml` says otherwise. EX's Rivals mod does.

`config/rivals.toml`; a later mod's keys (and a mod's later option's) go
over an earlier one's. The values here change nothing:

```toml
skill    = 0.0  # -1 to 1, added to each rival's skill
catch-up = 1.0  # 0 to 2 times the skill gained behind the player
ease-off = 1.0  # 0 to 2 times what is given up far ahead of the player
mistakes = 1.0  # 0 to 10 times as many
```

- **Fair:** skill stays within the game's 0 to 1 (1 is what the player's car
  has on autopilot): no more grip or power than the car has. Below 0, `skill`
  takes some throttle too, as the arcade file's `AILevel` does.
- **On top of** A.I. DIFFICULTY and each race's `AILevel`, which stay.
- **Who:** every race against the player, the career's too. Not the
  player's crew mates, races the player is not in, races over a network, the
  attract demo, or a replay file. A race's own REPLAY runs with its rivals.

`game::RivalTuning`, read as a race loads. `racecheck <folder> --rivals
<file>` runs the arcade races by such a file, the player's car on autopilot,
to compare settings.
