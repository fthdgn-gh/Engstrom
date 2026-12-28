# Career options

How generous the career is. Engstrom's own: money and respect are the game's
([career.md](../formats/career.md)) unless a mod's
`config/career-options.toml` says otherwise. EX's Career Options mod does.

A later mod's keys (and a mod's later option's) go over an earlier one's. The
values here change nothing:

```toml
prizes       = 1.0  # 0.1 to 10 times the prize money and challenge rewards
prices       = 1.0  # 0.1 to 10 times what things cost and cars sell for
respect-gain = 1.0  # 0.1 to 10 times the respect earned
respect-loss = 1.0  # 0 to 10 times the respect lost
starting-money = 40000  # 5000 to 10000000, a new career's
host-pink-slips = false  # true: HOST offers pink slips; "any": with every crew, whatever its rights
```

- **Prices:** cars, parts, tuning packs, styling, paint, repairs, phones,
  entry fees, hosting a track and a look at a rival's car. Selling follows, so
  buying and selling again earns nothing.
- **Starting money:** only as a new career begins. The game's bail-out (no car
  and less than $30,000 as the hub opens: made $30,000) gives no more than it,
  else a poorer start would be topped up at once.
- **Hosted pink slips:** RACE TYPE on HOST's race page, which the game shows but
  never lets change, offers Pink slip after Standard
  (`game::career::Hosting::Rule`), for any meet type, on the player's own turf
  unless another LOCATION is picked (that crew's HOST right, as for any meet).
  CAR CLASS is both cars'; the criterion (country, make) the rival's car's
  alone, so that the player picks what to race for. CREW NUMBER then
  becomes RIVAL CREW, its leader one-on-one, beside the route and laps. It
  takes what RACE FOR PINKS on the phone does (the crew's PINK SLIP right, fewer
  than three of its cars taken, room in the garage), a car of the class, and
  the track's cost. The event is the crew's, as one booked on the phone, dark,
  without a fee or prizes, and the save's own format holds it; the leader's
  scene, where the player can still back out, and the handover are the game's.
  With `"any"` no right of the crew's is asked for a pink slip, hosted or
  booked.
- **Not changed:** side bets and stakes (the player's own gamble), the
  respect at which a crew gives its rights.
- **Respect:** races, side bets, damage, calls refused and events left, the
  race's own RESPECT readout too. A host challenge lost or refused still sets
  the respect to the game's value. Public Chaos's respect for the garage's
  value counts `respect-gain` both ways: else selling cars and buying them
  back would earn respect.
- **Any time:** the factors apply where an amount is quoted, paid or given
  (`game::career::CareerOptions`, in `CareerData`). Events, the dealer's stock
  and the save keep the game's amounts, so the options work in a career
  already begun (but the starting money), change at once, and leave nothing
  behind when switched off.

`careercheck <folder> --new [seed] [days] --soak N --options <file>` plays a
career by such a file, to compare settings.
