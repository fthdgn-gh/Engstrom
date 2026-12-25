# Free roam

A whole district to drive alone: all its routes at once, no clock, no laps,
no rivals. The original has none. Engstrom has the rules and offers it only
where a mod's `config/free-roam.toml` says so; EX's Free Roam mod does:

```toml
offered = true
nitrous_wait = 5   # seconds after it was last fired, the nitrous fills again
nitrous_fill = 15  # from empty in this many (0: never)
```

CUSTOM RACE then has FREE ROAM under SOLO: the district (all nine, the Super
Speedway too: `free_roam_districts` in `config/custom-race.toml`), the time
of day, the weather. It is a SOLO run (`RaceSpec::freeRoam`) from the
district's Show Off route, under way at once: no countdown. `viewer drive <car> <track> --route <n>
--free-roam` opens one directly.

## One district from twelve routes

The routes of a track have the same ground, triangle for triangle, and differ
in their walls and in the layers of barriers they draw. West Anderson and
Angel Westside are one ground too, each with its own routes.

`assets::District` joins them (reverse routes left out: they go nowhere new):

1. **What is open.** On a map of 1 m cells, each route's walls are drawn and
   the ground is flooded from its racing lines. A cell some route reaches is open.
2. **The walls.** Each route's wall stays, in pieces of about 2 m, where
   there is open road before it and not all open behind it. Where the ground
   itself ends beside open road, a wall is added.
3. **The roads.** The routes' centre lines: RESET (and a car on its roof)
   goes to the nearest, facing the way it was.

Two tracks can be one place (`config/joined-districts.toml`): West Anderson
and Angel Westside have the same ground and buildings, piece for piece in the
same places. Either opens the routes of both, 179,000 m2 of road, and starts
on its own Show Off route in its own light.

`assetcheck` floods every joined district from its start and fails if a way
out is found.

## What is drawn

The start route as in a race, plus the other routes' own layers (not their
crowds and tyre marks). A track numbers its materials the same in every
route, so a route's table only adds those missing. Of the layers only some
routes have, whatever stands in the way is left out whole: a mesh is taken
apart into its connected pieces (`scene::roadsidePieces`), and a piece over
open road goes, with what stands within its box. A piece over 25 m long (a
guard rail) loses only the part in the way. Faces that several routes repeat
are drawn once.

A joined track's layers come after this one's (`TrackModel::addJoinedTrack`):
its routes' own, and those this one has nothing of (Westside's power lines).
Its material numbers, textures and shadow maps are counted on from this one's.

The boards of glowing arrows that show a race its way, and Show Off's striped
ones, are left out too (`scene::ArrowBoards`). `config/arrow-boards.toml` has
the arrows' material in each track; the rest of a board (frame, trailer,
speakers, sponsors) is found by standing with them in the same layer.

So are the races' spectators, with
the rails they stand behind (the routes' own `crowd` layers; the crowds in
the Speedway's stands stay). What is mostly flat is never taken for an
obstacle: some roads are in some routes' layers only (Downtown's in the park).

MAP (M, the D-pad's up, the touch screen's MAP key) opens the whole map over
the drive, and closes it: `scene::DistrictMap`, all the roads, still, the car
an arrow on them. It takes the HUD's place, and the drive goes on under it.
The binding is Engstrom's own
(`config/controls-engstrom.toml`), under every preset; a `controls.toml` with
a `MAP` of its own replaces it.

The race map is drawn from the routes' centre lines (`District::roadLines`),
ribbons like the map models', seen from higher up than a race's.

## Open

- A few trailer wheels of the removed boards stay on East Angel Island.
- Other cars.

## The whole city

Free roam opens all of Angel City at once: the eight districts where they lie
in it (`config/city.toml`), and between them the city model of the career's
map. The district chosen is where the drive starts, with its sky, weather and
time of day. Small targets have the district alone
(`config/limits/<target>.toml`, `[free-roam] whole-city`): it takes some 2 GB.

- `game::loadCityDistricts` loads the districts, `scene::CityGround` makes
  what is between them, `scene::CityScene` draws it all. Everything is in the
  starting track's own coordinates.
- **The ground** is the model's streets and land, cut away where a district
  has its own, and raised or lowered to meet its edges, less and less away
  from them (`lift`). The streets the model lacks are in `city.toml`; they
  go over the bumps of a district's ground (`raiseOverBumps`).
- **The ways in** are the intersections `city.toml` lists (`[[way]]`), and the
  ends of its added streets. There the model's street leads over a district's
  scenery to its roads (`followScenery`): what stands in it (fences,
  buildings) goes, and so do the walls with ground to drive on behind them.
- **Every other road stays closed**, the model's at a district's edge and the
  ones a district draws but no route drives, with a barrier across it
  (`closeRoads`). They replace the races' rails with red lamps
  (`config/race-rails.toml`: their materials), which a district on its own
  keeps.
- **How far one sees:** a district's ground has no far limit here (a race
  hides its end behind buildings), and what is a few pixels is left out.
- **The outside** has walls; the sea and rivers are not driven on. A car over
  no ground at all for a second is put back on the nearest road.
- **What each district shows far away** (its hills, its copies of the
  skyline) is left out: the city itself is there.
- The land's textures were made to be seen from high up: near the car they
  are blurred.
- Downtown's tunnel has no roof, in the game too: from the land above it one
  sees into it.

`assetcheck` walks the city's collision from Angel North Central in 5 m steps
and fails when a district's roads cannot be reached.

### Where the districts lie

The career's and the race list's city model (`angel_city`) is at the tracks'
own scale, 1 cm to 1 cm. Every race has a ribbon in the city's coordinates
(`ui_<route>_gui`, [game-modes.md](../formats/game-modes.md)); fitting each
route's `CENTRE` line to its ribbon places its track. A track's point is
turned about y by `turn` ((x + iz) times e^(i turn)), then moved:

| Track | turn | x | z | up |
|---|---|---|---|---|
| Angel North Central | 0 | -202351 | -101351 | 9 |
| Campbell Hills | 90 | 401874 | -401169 | -5231 |
| Downtown Angel City | 0 | 86872 | -115531 | 483 |
| East Angel Island | 0 | 107193 | -450423 | -9744 |
| Engstrom District | -90 | 228557 | -289760 | 98 |
| Southside Beach | 0 | -46490 | -280129 | -573 |
| Angel Westside, West Anderson | 0 | -109669 | -207784 | -88 |
| Angel SuperSpeedway | -49.87 | 327727 | -166462 | 15 |

A district's circuits agree on x and z within 11 m. `up` is a median, less
certain where the ribbons do not follow the hills (Campbell Hills' differ by
6 m, Downtown's by 8 m). West Anderson's own ribbons fit poorly (98 m
apart); it is Westside's ground, so it takes Westside's place.

The model's streets (`ab_road`, `1ang_road4`) run between the districts. The
shortest set that joins them all, 9.4 km:

| Link | m | Climb between its ends |
|---|---|---|
| Westside - Southside Beach | 560 | 4 m |
| San Ricardo - East Angel Island | 1190 | 22 m |
| Downtown - Westside | 1230 | 12 m |
| San Ricardo - Campbell Hills | 1360 | 58 m |
| San Ricardo - Super Speedway | 1590 | 1 m |
| San Ricardo - Downtown | 1600 | 2 m |
| Westside - Angel North Central | 1880 | 8 m |

The model has no street for 160 m of the way to Campbell Hills and 580 m of
that to the Speedway.
