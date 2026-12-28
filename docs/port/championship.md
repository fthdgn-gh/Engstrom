# Championship

Several races with the same cars, points for each place, and the most points at
the end wins. Engstrom's own; the game has none, so only a mod's
`config/championship.toml` brings it:

```toml
custom_race = true  # CHAMPIONSHIP in CUSTOM RACE's race types, under RACE
career      = 4     # one in this many of the career races that can be one; 0: none
hosting     = true  # a RACE TYPE of the career's HOST
races       = [2, 3, 4, 5]  # the lengths there are, each 2 to 6
prize       = 1.5   # a career one's prizes: the event's x this x its races
points      = [10, 8, 6, 4, 2, 1]  # by place, the winner's first
```

- **Races**: circuits and point-to-points, chosen by the player or drawn in one
  district: a road the other way round only after the other roads, and each once
  before any comes again. The cars, the time of day and the weather stay.
- **Between them**: a race's results, then the standings, with REPLAY and
  CONTINUE; CONTINUE goes on to the next race. There is no RETRY. The places count as
  they are when the standings open. Level on points, the better place in the
  last race is ahead.
- **Leaving** a race with ABANDON RACE ends the championship.

**Custom race**: the number of races, then a district, a route and, on a
circuit, the laps for each (the title says which race), the time, the weather and the number of cars. The pages of
races 2 on start on a route drawn in the first one's district.

**Career**: a rival crew's circuit or point-to-point with one driver a crew,
never an elimination, a pink slip, a host or crew challenge or the first race.
As with eliminations the choice follows from the event's date, district and
route (`career::isChampionship`), and the save holds nothing of it. The event's
own route comes first. Each circuit is about half the event's laps, two at
least. The number of races follows from the event too
(`career::championshipRaces`). The flyer says CHAMPIONSHIP and how many races,
the grid which one is next.

**Prizes** (`career::prizeOf`): the event's own x `prize` x the number of races:
three times for two races, seven and a half times for five.

**Bets**: CONTINUE after the standings opens the grid walk again, so each race
has its own: a side bet with a leader (or a leader's challenge), or a
spectator's stake. The order in that race alone decides them
(`career::settleRaceBets`): the leader's scene pays a side bet before the grid
opens, a box says what a stake came to. The last race's are settled with the
event's results. Leaving the grid between races gives the championship up.

The event is judged once, by the standings: prizes, a part to win and
respect go by the final place (no respect for a gap, and none shown in the
races). Knocks to rival cars count over all the races. The player's car goes
from race to race as it is: damage, wear and nitrous are not put right.
Abandoned, the player's crew comes last.

**HOST**: RACE TYPE offers Championship for a circuit or a point-to-point, one
driver a crew. CREW NUMBER becomes RACES. ROUTE is the first race's, LAPS
likewise. OK then goes through the later races on the same window,
each with its LOCATION (red and refused without that crew's HOST right and
1000 respect, as the meet's own) and ROUTE, which start on drawn ones, and a circuit's LAPS, which
start as the race before's; BACK goes a race back. Each
race costs its location's track (`Hosting::stops`). Their routes and laps are
kept in the bits a parts prize would use (`career::setHostedRoutes`, none:
drawn; `career::setHostedLaps`, none: the first race's). The
event is marked in the number of its parts prize
(`career::kHostedChampionship` + its races), as a hosted elimination is.

`game::Championship` keeps the points; `play::RaceScreen::showStandings` shows
them; `CustomScreens` and `CareerEventScreens` set up each next race.
