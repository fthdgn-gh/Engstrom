# Elimination

See also [championship.md](championship.md), offered in the same places.

A race type of Engstrom's own; the game has none, so only mods bring it: a race
of their arcade series ([arcade-series.md](arcade-series.md): `elimination`),
or `config/elimination.toml`:

```toml
custom_race = true  # ELIMINATION in CUSTOM RACE's race types, under RACE
career      = 4     # one in this many of the career races that can be one; 0: none
hosting     = true  # HOST offers them too
```

- **Every lap** (`elimination = "lap"`, a circuit): as soon as every other car
  has done the lap, the one still on it is out. A race of six cars is five
  laps, set by the number of cars.
- **On a timer** (`elimination = 20`, a circuit or a point-to-point): each time
  that many seconds have passed since the go, the car in last place is out.
  The last one left wins. Once a car has crossed the finish line nobody else
  goes out: the rest take their places over the line.

In the custom race and the career a circuit goes by the lap, and a
point-to-point on a timer set by its length and the number of cars (at 34 m/s,
no less than 12 s), so that the last car goes out shortly before the finish.

In the career it can be a rival crew's circuit or point-to-point with one
driver a crew; never a pink slip, a host or crew challenge, or the first race.
Which ones follows from the event's date, district and route
(`career::isElimination`): the save, which is the game's own format, holds
nothing of it, and the same event is the same race each time. The flyer and the
grid say ELIMINATION. Prizes, bets and respect go by place, as in any race; the
respect for the gap is taken as the first car goes out.

With `hosting` the player can hold one: HOST's race page, whose RACE TYPE the
game shows but never lets change, offers Elimination after Standard, for a
circuit or a point-to-point. One driver a crew, and the laps set by the crews
coming; everything else is as for any hosted meet. Such an event is marked in
the number of its parts prize, which the game reads only when there is one
(`career::kHostedElimination`); without the mod it is an ordinary race.

A car that is out takes the last place still free. It pulls up, nothing can hit
it, and after three seconds an opponent's is gone; the player's race ends with
ELIMINATED and its place. The HUD tells the rule at the go, who went out and
how many are left, and on a timer warns the player in last place five seconds
before.

`game::RaceSession::setElimination` has the rule, on the simulation's fixed
step like the rest of the race, so that a replay repeats it.
