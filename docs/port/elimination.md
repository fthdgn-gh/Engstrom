# Elimination

A race type of Engstrom's own, for a mod's races
([arcade-series.md](arcade-series.md): `elimination`); the game has none.

- **Every lap** (`elimination = "lap"`, a circuit): as soon as every other car
  has done the lap, the one still on it is out. A race of six cars is five
  laps, set by the number of cars.
- **On a timer** (`elimination = 20`, a circuit or a point-to-point): each time
  that many seconds have passed since the go, the car in last place is out.
  The last one left wins. Once a car has crossed the finish line nobody else
  goes out: the rest take their places over the line.

A car that is out takes the last place still free. It pulls up, nothing can hit
it, and after three seconds an opponent's is gone; the player's race ends with
ELIMINATED and its place. The HUD tells the rule at the go, who went out and
how many are left, and on a timer warns the player in last place five seconds
before.

`game::RaceSession::setElimination` has the rule, on the simulation's fixed
step like the rest of the race, so that a replay repeats it.
