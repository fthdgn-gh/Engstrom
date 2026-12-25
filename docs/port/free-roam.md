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
