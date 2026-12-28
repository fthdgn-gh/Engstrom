# Camera views

`CHANGE_CAMERA` steps through the game's three driving views: near chase, far
chase, in-car ([cameras.md](../formats/cameras.md)). A mod's
`config/cameras.toml` adds more and sets the field of view; with none, both
are the game's. EX's Cameras mod does it.

```toml
field-of-view = 1.1            # 0.7 to 1.4, 1 the game's; every driving view

[view.far-chase]               # trails the car
after       = "far"            # its turn on the button: after this view (else last)
place       = [0, 270, -830]   # right, up, ahead of the car, cm
split-place = [0, 220, -980]   # in split screen (else `place`)

[view.bonnet]                  # fixed to the car
on-car    = true
place     = [0, 136, 80]
back      = [0, 90, -85]       # looking back (else `place`)
tilt      = -0.06              # radians, above 0 looks up
shows-car = true               # false: its own car is not drawn

[view.bonnet.cars]             # its place on some cars, by id
viper = [0, 117, 65]
```

- A later mod's view of the same name replaces an earlier one's. `near`,
  `far` and `in-car` are the game's: a race starts and finishes on the near
  chase and the replay uses both, so no mod changes them.
- **Trailing** views follow, zoom and keep in front of walls as the game's
  chase camera does; views **on the car** glance, lean and shake as its in-car view.
  Looking back from one never draws the car, which would be in the way.
- `field-of-view` widens by the same amount at any zoom, up to the game's
  own widest (nitrous). The track intro, the TV shots and the replay's
  director keep theirs.

`game::RaceViews`, read as a race loads; `game::ChaseCamera` drives them.
