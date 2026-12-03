# Recorded races

Arcade races recorded as replays (`game::Replay`, `.jrp`), each with a
baseline of what the race looked like (`.baseline.txt`). Replaying one runs
the same race again: the physics and the AI are deterministic. So a change
to the physics, AI, collision, damage, wear or race code shows up as a
difference to the baseline (which keeps each car's finish, laps, contacts,
tyre and brake wear and its position every few seconds), and a rendering
change can be compared on the very same run.

The six here are on **autopilot**: the AI drives the player's car too
(replay version 3, its autopilot flag), from the go until every car has
finished, plus 5 s. They need no one at the wheel, so they can be made again
at any time, and a change to the AI or the physics changes the player's
drive with the rest instead of leaving recorded input that no longer fits
the car.

| File | Race | What it covers |
|---|---|---|
| `race75.jrp` | 75, Downtown r3, 6 GT-Rs, 2 laps, morning | City walls, close pack, the road that had rainbow shadow maps |
| `race13.jrp` | 13, Speedway r1 reverse, MX-5s, 3 laps | Fast oval, grass and soft surfaces |
| `race45.jrp` | 45, East Angel point-to-point, mixed cars | Different cars hitting each other, the finish point |
| `race03.jrp` | 3, Engstrom sprint, 4 mixed cars | A drag: ~440 m straight to the finish point, launch and top gears |
| `race26.jrp` | 26, East Angel r1, 6 MR2s, 3 laps | A long race; gaps opening between AI cars |
| `race14.jrp` | 14, Engstrom Show Off, a Clio alone, 3 minutes | Show Off scoring: the baseline keeps the final score, combo and bonus zones done |

## Recording one

On autopilot, without graphics (the race as the viewer sets it up after
its track intro, 4 s to the go):

```sh
build/<preset>/src/apps/replaycheck/replaycheck <juiced-folder> --autopilot 75 tests/replays/race75.jrp
build/<preset>/src/apps/replaycheck/replaycheck <juiced-folder> tests/replays/race75.jrp --update
```

Or drive it yourself in the viewer with `--record-input` (add `--autopilot`
to watch the AI drive it); the file is written when the viewer closes. A bit
of everything helps: clean laps, a wall hit, a bump with another car, a
reset (End). Quitting after a lap is fine: baselines keep every car's lap
times, so a short recording still compares timing. The recording starts
when the chase camera takes over, with 4 s to the go.

```sh
build/<preset>/src/apps/viewer/viewer race 75 --record-input tests/replays/race75.jrp
build/<preset>/src/apps/replaycheck/replaycheck <juiced-folder> tests/replays/race75.jrp --update
```

## Checking

```sh
# Every replay against its baseline: positions every 5 s, finish times and
# order, contact counts. Exit code 1 when anything changed.
build/<preset>/src/apps/replaycheck/replaycheck <juiced-folder> tests/replays

# After a change you mean (the diff of the .baseline.txt files shows what it did):
build/<preset>/src/apps/replaycheck/replaycheck <juiced-folder> tests/replays --update

# Watch a run again, or film it (the viewer quits when the replay ends):
build/<preset>/src/apps/viewer/viewer replay tests/replays/race75.jrp
build/<preset>/src/apps/viewer/viewer replay tests/replays/race75.jrp --record out/race75 --record-fps 30
# Only seconds 115 to 123 (simulated without drawing up to 115):
build/<preset>/src/apps/viewer/viewer replay tests/replays/race45.jrp --from 115 --duration 8
```

A baseline matches exactly on the build and machine that wrote it. Another
compiler or CPU (the Linux and macOS ports) can round floats differently,
and the runs drift apart late in a race; compare such runs by their finish
times and order. A change to the replay format or to how the viewer sets up
a race (grid order, `game::arcadeEntries`) means recording again.
