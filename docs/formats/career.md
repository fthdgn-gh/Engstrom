# Career ("CMS")

How the game's career mode works: its data files, what a career holds, how
time passes, how events are made and entered, the car dealer and the car
values, crew mates joining, and the end of the career. The save it lives in
is `CMSGlobal.sav` ([saves.md](saves.md#cmsglobalsav)). Racing an event, its
results, respect, the phone and hosting are described as they are ported.

Random numbers: every draw comes from the game's `rand()` (the C runtime's:
`seed = seed·214013 + 2531011`, value `(seed >> 16) & 32767`). Below, *r*
is a draw divided by 32767, so it lies in [0, 1] with both ends possible;
`rand() % n` and `rand() & m` are as written. The draws are listed in the
order the game makes them. The state of the generator is not saved, and the
game draws from the same sequence for other things (music, model loads,
the race), so the port keeps the rules and their draw order, not the
game's exact numbers.

## Data files (`scripts.dat`)

All four are text with one keyword per line, case-blind; `;` starts a
comment; unknown keywords are skipped. Strings are in double quotes.

| File | Read |
|---|---|
| `cmscrews.txt` | the crews, `[BeginCrew] n` … `[EndCrew]`, n = 0 (the player's crew) to 8 |
| `cmscrewmates.txt` | the crew mates, `[BeginCrewmate] n` … `[EndCrewmate]`, n = 0 (the player) to 3 |
| `cmscrewchallenges.txt` | three challenges per crew, `[BeginCrew] n` … `[EndCrew]` |
| `cmsplayerscrewcollection.txt` | the garage of a new career: `BeginCar <id>` … `EndCar` with `BaseColour`, `MetallicColour`, `PearlescentColour` (as `carcollection.txt`, [car-defs.md](car-defs.md#default-colours)) |

Not read by the game: `cmscareerchallenges.txt`, `_cmscrewmates.txt` and the
18 `cmscrewNNcollection.txt` files (the rival crews draw their cars from one
shared pool, "The rival car pool" below).

### `cmscrews.txt`

| Keyword | Arguments | Meaning |
|---|---|---|
| `CarColours` | base R G B, metallic R G B shine, pearl R G B shine | the crew's car colours |
| `NeonColour`, `Wheels`, `WheelColor` | n | the crew's neon, rims and rim colour |
| `EntranceFee` | n | the fee of the crew's events |
| `PrizeMoney` | a b c | the crew's prizes (see "Prizes") |
| `DriverName` | "name" skill aggression | a member; the first is the leader. At most 4 |
| `ShortDriverName` | "name" | the members' short names, in the same order |
| `WillAttendAt` | "crew" | this crew comes to the events that crew hosts |
| `RespectFactor` | n | ten lines in order: CarCollection, BestCar, Crew, Damage, Circuit, Sprint, Bets, Cruise, Illegal, Host; each n / 100 |
| `Circuit` | "track" "route" km difficulty | a circuit route (8 per crew) |
| `P2P` | "track" "route" km | a point-to-point route (2) |
| `Cruise` | "track" "route" km | a Show Off route (1) |
| `Sprint` | "track" "route" km | a sprint route (1) |
| `Illegal` | "track" "route" km | (1) |
| `ProbP2P`, `ProbCruising`, `ProbSprint` | n | chances (n / 100) of the event types the crew hosts |
| `ProbTerritory`, `ProbMake` | n | chances (n / 100) of a car criterion on its events |
| `ProbMix`, `ProbCircuit`, `ProbModel` | n | read, used by nothing found |
| `CarPref` | word | a country (NONE JAPAN USA EUROPE AUSTRALIA) or a make; for the rivals' car choice |

A route line names the route by its track and route (world) names, matched
in any case against the game's route table (`config/record-routes.toml`:
the record slot is the route's id; the game also matches the track's name,
which every line of the shipped file does). The difficulty column, the
`Illegal` routes and the comment block at the top of the file are not used.

Crew names (for `WillAttendAt`): `Players Crew` 0, `Urban Maulerz` 1,
`Angel West Brotherhood` 2, `Vixens` 3, `The Wild Cats` 4, `Omega Tau` 5,
`Public Chaos` 6, `The Lordz` 7, `Legion` 8 (the last two compared in the
game's protected code, with these numbers). The names
the screens show are the game's own short forms ("Player's crew", "A.W.B",
…; `config/career.toml`).

### `cmscrewmates.txt`

`Name`, `ShortName`, `JoinThreshold` (respect needed), `JoinCrewIdx` (with
which crew), `DrivingAbility` and `Recover` (the mate's skill and
aggression, 0..100), `LearnRate` (skill gained per race), `ForgetRate`
(read, no effect found). `DrivingLimit` and `RecoverLimit` are read and
ignored: both limits are 100. `PhoneNumber` lines all set one shared
number.

### `cmscrewchallenges.txt`

`Challenge <type> <value> <car> <reward> <circuit>`: type `LapTime`,
`PerfectLap`, `Speed` (or `Cruise`, unused), the target (seconds, seconds,
mph, score), the car the challenge must be driven in, the reward, and which
of the host crew's eight circuits it runs on.

## What a career holds

- **The clock**: today's day of the month (0-based), a month counter that
  only grows (month of the year = counter mod 12; 31 28 31 30 31 30 31 31
  30 31 30 31 days, no leap years) and the days since the career began.
  The calendar shows "YEAR n" with n = counter / 12 + 1; nothing else reads
  the year or the weekday.
- **Up to 30 events** (see "Events").
- **The player**: money (never below 0), the counters below, the unlocks per
  car ("Unlocks"), the crew mates hired (up to 4 counting the player), the
  rivals' skill offset in career races (−0.4 at start), the intro flag.
- **The garage**: up to 55 cars (each a full car record: parts, look,
  damage, wear, its money spent and won and its race counts).
- **Nine crews**: for each rival, its respect for the player (an integer;
  Urban Maulerz start at 400, the others at 0), the respect still to apply
  per category, the four rights (ATTEND, RACE, PINK SLIP, HOST), its three
  challenges' state, its Show Off target (1000, doubled each time it is
  beaten, at most 250000) and its side-bet stake (Urban Maulerz 2500, A.W.B
  5000, Vixens 7500, The Wild Cats 15000, Omega Tau 40000, Public Chaos and
  Legion 100000, The Lordz 250000). The player's crew holds the drivers'
  names.
- **Four crew mates** (the player is mate 0): joined or not, their skills,
  races, wins, the month they joined, days since their last race, a day
  counter for their join offer.
- **The phone**: its model, its contacts, the messages waiting.
- **The car dealer's stock**.
- **The history graphs**: the player's money and each rival's respect, 50
  samples in a ring.

Not kept (rebuilt from the data files each time a career is loaded): the
crews' names, routes, prizes, fees, factors and chances, the challenges'
data, the mates' file values that are not in the save, the rival car pool.

**Player counters**: wins by event type, wins by location crew, races
lost, times each crew finished behind, and **races judged** (+1 for each
judged race in which the player's crew placed); the dealer, the unlocks and
the advice read the last one.

## A new career

In this order:

1. The phone is reset, keeping its model (the one chosen as the driver was
   made, or bought since); the first message waits 5 + 10·r seconds (one
   draw).
2. The rival car pool is built (its draws).
3. The garage is filled from `cmsplayerscrewcollection.txt`, each car with
   the file's colours and otherwise the record's defaults; then the first
   car's parts are randomised as a fully random car (every performance
   category uniformly, a random body kit; the game's part randomiser,
   [car-dynamics.md](car-dynamics.md#upgrades)), and each car's power is
   computed. The first car, the Eclipse, is the one the player races in
   the intro (no choice is offered). Its paint is T.K.'s crew's (Urban
   Maulerz): the file's colours are that crew's `CarColours` and the
   default shines equal theirs, so it is their paint by data, not by their
   crew look; its vinyl is the randomiser's (one of the car's first 22),
   not theirs.
4. The crews are read from `cmscrews.txt`, the mates from
   `cmscrewmates.txt`, the challenges from `cmscrewchallenges.txt`.
5. The player: money 40000, last hosted meet type 7, rivals' skill offset
   −0.4, every other counter 0; each car's unlocks start empty and are then
   given nine entries of the unlock table ("Unlocks").
6. The dealer is stocked ("The car dealer").
7. The player joins their own crew as mate 0 (their name in the crew's first
   driver slot).
8. The player's crew gets ATTEND, RACE and HOST and respect 5000; Urban
   Maulerz respect 400, which gives them ATTEND and RACE (≥ 100, ≥ 300).
9. **The intro**: the intro flag is set, and the intro event is made for day
   0 of month 0 ("The intro event").
10. Events are added until 20 are open ("Keeping the list full").
11. The history takes its first sample.

The intro flag stays on until the player first opens the dealership or the
workshop: that empties the garage (the intro cars were lent), and the
career goes on normally. While it is on, no respect is applied.

### The intro event

A circuit hosted by Urban Maulerz on day 0 of month 0, attended by the
player's crew and Urban Maulerz: no fee, no criteria, made by "The race of
an event" and then given 2 laps of `Engstrom_R1`, prizes 5000 / 0 / 0,
time of day 4 and weather 1. Its purse keeps the sum the race step gave it
(plus 5000). Its car class is that of the garage's highest bhp (the lent
cars as just randomised; an empty garage gives 7).

## Time

A day passes only when the player skips a day on the calendar or goes to an
event (the clock then walks day by day to the event's date). Racing,
opening screens or declining calls do not pass time; a race's results pass
none either (read live: the day the same before and after a race).

Each day that passes:

1. The days-since-start count grows by one.
2. An open event dated **today** (the day being left) is closed: an event
   not attended is lost.
3. The date moves one day on (month carry).
4. On a new month: the dealer restocks.
5. The crew mates' daily check ("Crew mates").
6. Events are added until 20 are open.

## Events

An event record holds:

| Field | Meaning |
|---|---|
| used, closed | a free slot; open; or closed (its day passed, it was attended or left) |
| kind | normal, **host challenge** (won: HOST rights with the host crew; no lose-respect choice, no WATCH, no bets), **pink slip** (no prizes; the player's car is staked), **crew challenge** (no prizes; one of the host's three challenges) |
| prototype | triple stakes: fee and prizes ×3; the entrants' cars need prototype parts |
| challenge | which crew challenge (none 0xff) |
| date | day of the month, month counter |
| host crew | 1..8, 0 for an event the player hosts (then no fee for the player) |
| location crew | whose district it is in (the same as the host in every builder) |
| type | 0 crew challenge, 2 Show Off ("cruise"), 3 point-to-point, 4 circuit, 5 sprint |
| fee, purse | the entry fee; the sum of the prizes |
| race | see below |
| attending crews | one flag per crew |
| criteria | the cars allowed: of a country, of a make, a model (0 = any) |
| class | 0..7 by power (≥ 800, 700, 600, 500, 400, 300, 200 bhp, else 7), 8 = any |
| parts prize | a performance part as a prize (fee and prizes ×2): its category and the part |
| time of day, weather | 1..4 and 1..2 for the race |

The race: its type, whether it is a team race (more than one driver per
crew), the most crews it takes (circuit 6, point-to-point 6, sprint 4,
cruise and challenge 1), the crews racing, drivers per crew (1..3), the
cars in all, the route (its id and its place in the host's list), the laps
(127 for a Show Off), its length (laps × the route's km; 1.0 for a Show
Off) and prizes for 1st, 2nd and 3rd.

There is at most one event per date: every builder refuses a date that
already has a used event.

### Keeping the list full

While fewer than 20 events are open: take the date of the latest event
(the latest month, then the latest day; day 0 of month 0 when there is
none), add `(rand() & 3) + 1` days and try to make an event there. A try
that fails tries again from the same latest date, with new draws.

### The calendar's own events

Each time the calendar opens, and the garage is not empty, the game makes
sure there are **6 open events that are not Show Offs and that the player
could enter or bet on** (entry check reasons 4 and 6, "Entering"): up to
102 tries, each at a date 2 + `rand() % 20` days after today; a date that
already has an event is drawn again (the redraws stop after 100 collisions
in a visit). These tries are "from the calendar" (below).

### Making an event

From a date, "from the calendar" or not:

1. A date that has an event: no event.
2. **Host** `(rand() & 7) + 1`; the location crew = the host.
3. **Parts prize** (only when the garage is not empty): one `rand() & 7`;
   on 1, and if the open events with a parts prize are no more than 5 (when
   races judged > 12) or no more than 3 (when races judged is 6..12;
   none below that): a car of the garage is chosen: up to 20 rounds, each
   drawing a class `rand() & 7` and then up to 50 cars `rand() % cars`; the
   first car of that class with any category's unlock at 2 is taken (none
   in 20 rounds: no parts prize). Then a random category `rand() % 10` is
   drawn until the category has parts and the car's unlock for it is 2 (at
   most 51 draws), and a random part of it `rand() % parts`. The event's
   class becomes that car's class. (**Open:** whether a call the game's
   protection makes between the two draws also draws a number.)
4. **Prototype**: with no parts prize, when the host owns cars with more
   than 3 prototype parts: one *r*; prototype when *r* > 0.8.
5. **Type**: circuit by default; *r* < the host's ProbP2P → point-to-point;
   *r* < ProbCruising (and no parts prize, not prototype) → Show Off; *r* <
   ProbSprint → sprint. Three draws always; a later hit wins over an
   earlier one.
6. **Class**: a Show Off: any class (8) and no parts prize. Otherwise,
   with no parts prize: one draw;
   the class comes from the host's cars when the draw `& 3` is 0 or the
   host is crew 4 or above, else from the player's garage ("Picking a
   class").
7. **Attendance**: for each crew in order, "Coming to an event"; then the
   host is marked as coming. Fewer than 3 crews coming before the host is
   marked: no event.
8. **Fee**: the host's EntranceFee, ×2 with a parts prize, ×3 when
   prototype, 0 for a Show Off.
9. **Criteria** (not for a Show Off, prototype or parts-prize event): one
   *r*; *r* < ProbTerritory → the country of a random car of the host's
   (`rand() % cars`), and the class becomes that of the first such car;
   else one *r*; *r* < ProbMake → the make of a random car of the host's,
   the class that of the first car of that make. If no class results, the
   class is 7 and the criteria are dropped. **Open:** the class the game
   takes for a country criterion (hidden code; the port takes the first
   such car's).
10. The race ("The race of an event"), then the conditions ("Time of day
    and weather").
11. **Accept or drop** (races judged = *j*):
    - an empty garage: accepted;
    - a Show Off when more than one Show Off is open: dropped;
    - the entry check fails (the player cannot even watch): dropped, unless
      *j* ≥ 6, not from the calendar, and no open event fails the check;
    - accepted when the intro is on, or the entry reason is not 0, 1 or 7,
      or (not from the calendar, *j* ≥ 4 and fewer than 2 open events have
      reason 0, 1 or 7); else dropped.
    An accepted event takes the first free slot (none free: dropped).

### Picking a class

From a crew's cars (the player's garage, or for a rival the rival car pool):
no cars → `rand() % 7`. While the intro is on: one *r*; 6 if *r* ≤ 0.25,
else 7. Otherwise up to 100 rounds: draw `rand() % 9` until it hits a class
one of the cars has; for a class 1..7, one more `rand() % 5`, and on 1 the
class one faster; stop when the class is at least as fast as the crew's
limit (class ≤ 7, 7, 7, 7, 6, 6, 5, 5, 4 for crews 0..8: Legion's events are
fast ones; the 100th round's class stands).

### Coming to an event

The player's crew never "comes" (it enters). Vixens always come to a Show
Off. Any other crew must own (a rival: in the pool) a car matching each
criterion at the event's class and a car of the class (any class passes
"8"), and a car with more than 3 prototype parts for a prototype event; then
with a parts prize it comes if it attends the host's events; otherwise if
it attends the host's events **and** one *r* > 0.25.

### The race of an event

1. By type:
   - crew challenge: 1 driver, 1 crew, 1 lap, on the host's circuit the
     challenge names (a Show Off challenge: the host's Show Off route, 127
     laps);
   - Show Off: 1 driver, 1 crew, 127 laps, route `rand() % routes`;
   - point-to-point: drivers 1 for a host challenge or pink slip, else
     `rand() % 3 + 1`; up to 6 crews; 1 lap; route `rand() % routes`;
   - circuit: drivers 1 for a host challenge, pink slip or while the intro
     is on, else `rand() % 3 + 1`; up to 6 crews; route `rand() % 8`; laps
     = round(L / km) with L = 16 − class, or when prototype one
     `rand() & 1`: L = 15 on 1, 10 on 0; at least 2 laps;
   - sprint: 1 driver, up to 4 crews, 1 lap, route `rand() % routes`.
2. **Drivers per crew**: 4 or more → 3; more than the player's crew mates
   → one *r*, < 0.5 → as many as the mates; then always one *r*, < 0.25 → 1.
3. **Crews racing**: up to 1000 draws `rand() % 9`: an attending crew not
   yet picked is picked, unless 6 cars are already in or the crew limit is
   reached (then stop). The host is not forced in.
4. **Prizes** from the host's PrizeMoney a, b, c by the crews racing: 2 or
   3 crews → a, 0, 0; 4 → a, **c**, 0; 5 or 6 → a, b, c; a pink slip or
   crew challenge → none. Each × the class factor (3.0, 2.5, 2.0, 1.8, 1.5,
   1.2, 1.1, 1.0, 0.0 for classes 0..8), truncated, ×2 with a parts prize,
   ×3 when prototype. The purse adds them up.

### Time of day and weather

A pink slip: time 3 + `rand() & 1`; weather 2 if `rand() % 5` is 2, else 1.
A Show Off or crew challenge: weather 1, time `rand() % 3 + 1`. Otherwise
weather 1 on `rand() & 1`, else 2; time `(rand() & 3) + 1`. The race loads
the district's atmosphere by them: time 1 morning, 3 evening, 4 night, any
other (2, or a 0 the race start leaves) afternoon; weather 2 wet, any other
dry.

### Entering

The entry check gives a reason; in order:

| Test | Reason | Can the player go? |
|---|---|---|
| closed | 5 | no |
| a Show Off and the garage is empty | 2 | no |
| no ATTEND right with the host, not a crew challenge, and not a Show Off hosted by crews 1..4 | 3 | no |
| more drivers per crew than the player's crew mates | 7 | yes (watch) |
| money below the fee | 4 | yes (watch) |
| no RACE right with the host, not a crew challenge | 0 (with ATTEND and not a Show Off), else 6 | yes |
| the player's crew lacks as many cars as drivers per crew matching each criterion at the class | 1 | yes (watch) |
| (prototype events and the class: hidden code, **Open**) | | |
| otherwise | 6 | yes, race |

Reason 6 = can race (green on the calendar); 0, 1, 4, 7 = can bet but not
race (yellow); 2, 3, 5 = cannot enter (dark red).

## At the event

Going to an event from the calendar walks the clock to its date. The cars
of the garage that may race there are listed, most powerful first: those
fitting its criteria, prototype rule and class, or every car when the
player can only watch (entry reasons 0, 1, 7).

**The meeting** (`cmsAtMeeting`) offers ENTER (ENTER CHALLENGE / SHOWOFF /
SPRINT / RACE by the type, game text 1922..1925) when the player can race
there (as many listed cars and crew members, the player's crew included, as
drivers per crew; the host's RACE right unless a Show Off or crew
challenge; the entry check's reason 4 or 6) and the money covers the fee (or
the player hosts it); and WATCH (1927 / 1928) for a race or sprint that is
not a host challenge or pink slip. Beside the flyer: the host's logo,
leader and name (117 + host; the player's crew name for the player's own),
the district of the location crew's first circuit, the first prize ("
$5,000", " NA" when none) and the route (" 2" for a circuit's second
route, " 1 Reversed" .. " 4 Reversed" for a reversed one, " Point-to-point"
with " Reversed", " Showoff", " Sprint"; the reversed format is 1.0's,
**Open** in 1.1), under "ROUTE:", over the route's map. Opening
the meeting clears its money and race counters (the bets' respect reads
them) and puts the player's crew name in place of "Player's crew".

- **ENTER**: with a fee, "Enter race event? Fee:" (1802) first. The fee is
  paid, the player's crew attends; if the host has pink slips to offer, one
  *r* > 0.75 takes one away. With no crew mates, in a challenge, a Show Off
  or a pink slip the player drives alone and goes to the cars
  (`CMSRaceSetup`); otherwise the drivers are chosen first
  (`CMSCrewRaceSetup`, "SELECT DRIVERS: n").
- **WATCH**: a spectator: no fee; the grid walk, bets on the crews.
- **BACK** asks "Are you sure you want to leave the race event?" (1512)
  with "The event will be closed and you will not be able to return."
  (1997), or for a host challenge, pink slip or crew challenge "Leave event
  and lose respect?" (614); leaving closes the event (and costs respect:
  with the results).

**The cars** (`CMSRaceSetup`): one per driver, from the list. A car with
body damage, worn tyres or brakes, or a nitro tank not full must be
repaired first: "Repair this car for" (462) its repair cost, paid at once.
OK puts the player's crew in the race: in a challenge or Show Off it takes
the place of the first rival crew; otherwise it is added while the cars stay
within 6 (4 in a sprint), else it takes the first rival crew's place. The
prizes stay as the event was made, for the crews racing then (no code found
that works them out again): a race made for 4 crews and joined by the player
pays 4 crews' prizes with 5 racing. One car in all starts the race at
once; otherwise the grid walk. Each time the screen opens the list starts
on its first row (the first car, or the greyed OK when none can race),
sliding there from the row left before; back from CAR SPEC or a message
the row stays.

### The grid

The grid holds the racing crews in crew order, each with as many drivers as
the race takes (6 cars at most). The player's crew drives its chosen cars
with its chosen drivers. A rival crew's first driver is its leader; each
other driver is a member drawn with `rand() & 3` until one not yet on the
grid. A rival's car comes from the rival car pool (during the intro: the
pool's first RX-8 for every rival):

- A target power: when the player drives, 50 below the power of the
  player's most powerful car (and that car's drive); otherwise 50 above the
  lowest power of the event's class (class 1: 700, 2: 600 … 6: 200, 7: 0,
  any class: 0).
- Three passes, each up to 1000 tries of a random pool car (`rand() % cars`
  for the first 700 tries, then each car in turn); in the last pass the
  target falls by 0.1 a try after the 200th. A car is refused when, in the
  first pass, the crew's CarPref country or make is set and differs; it
  misses a criterion; the event is prototype and it is not (more than 3
  prototype parts), or (outside the last pass) it is a prototype and the
  event is not; its class does not fit; it is below the target power; or
  in a sprint it is the 1969 CHARGER R/T or (the player driving) not of the
  player's drive. No car found: the pool's first.

The grid is then ordered by the car's value + 1000 × the crew's number,
highest first (equal keys keep their order). **Open:** that the race puts
grid entry *i* on grid point *i*.

### Odds

Only for a spectator, on each crew's leader: by the laps a base (1 lap 6,
up to 3: 10, 5: 12, 7: 15, 10: 20, 25: 30; more: none), less the slot's
handicap (10, 9, 4, 3, 0.1, 0.05 for slots 0..5), taken up to the first odds
of the game's table (8/13, 8/11, 4/5, 1/1, 6/5, 13/10, 6/4, 8/5, 13/8, 7/4,
15/8, 2/1, 9/4, 5/2, 11/4, 3/1, 7/2, 4/1, 9/2, 5/1, 11/2, 6/1, 13/2, 7/1,
8/1, 9/1, 10/1, 12/1, 14/1, 15/1, 25/1, 33/1, 100/1) at least as long. While
the book (Σ den/(num + den)) is under 1.05, the leaders in turn (from slot
1) get the next shorter odds. A winning stake pays stake × (num/den + 1).

### The grid walk

`CMSGridWalk` ("GRID") shows the grid before the race; with one car in all
the race starts at once instead. A ticker names the race: the type
(140 + type: "Crew challenge", "Pink slip", "Showoff", "Point-to-point",
"Circuit", "Sprint", "Mixed"), three spaces, for a circuit "Laps" (174) and
the count and three spaces, then the format ("SOLO", "2,2,2 TEAM RACE",
"3 ON 3 TEAM RACE", 492..494), with nothing else between.

Six slots, one per grid entry (empty slots hidden), as a two-column grid
(1 2 / 3 4 / 5 6) the focus moves around. Each shows the crew's logo, "short
name - car name", the car's power ("152bhp", no space), and the car on its
own small turntable: still standing at yaw 2.356 rad, turning 0.5 rad/s,
seen from (0, 110, −560) cm at zoom 0.9, with no mirror, disc or neon. A
rival crew's cars wear that crew's look. Each slot is a button on a dark
box; every slot but the player's own shows the driver's SKILL and
COMPOSURE meters (skill and aggression / 100: the crew mate's, or the
rival member's). Under the slots:
the odds and stake (watching) or the agreed side bet's stake (on the rival
leader's slot), "BET" blinking (0.75 s on, 0.25 s off) on each slot that
can take a bet now, START RACE and BET WITH DRIVER (driving) / BET ON CAR
(watching). The bet button is shown, and has the focus, only when some slot
can take a bet; otherwise START RACE alone, moved to x 0.3125. The slots
and the buttons take no input until every car has loaded; the focused
slot's frame pulses (alpha 1 → 0 → 1 every 0.5 s).

- **BET …**: hides START RACE and the bet button, BACK becomes "BACK"
  (1953), the focus goes to slot 1; SELECT on a slot that can take a bet:
  watching, the betting slip (`CMSBet`); driving, the side bet with that
  crew's leader ("Side bets"). No respect or right is needed for a bet the
  player proposes. The slot's test leaves out the money (the BET label's
  has it): a crew whose middle offer is not under the money counts as
  asked for this event and nothing opens.
- **START RACE**: a pink slip goes to the leader's scene first; else, while
  driving with no side bet yet and none offered at this event, a draw
  (`unit() < 0.333`, not for a host challenge) lets a rival leader challenge
  the player: up to 10 tries of a random slot (`rand() % cars`) whose crew
  is a rival not yet asked that gives the player RACE rights, and whose side-bet stake
  ×2 is below the player's money. Otherwise the race starts (the autosave
  first when anything is staked).
- **BACK** on the buttons: "QUIT RACE AND FINISH LAST?" (89) when driving,
  "QUIT RACE AND LOSE BET?" (90) when watching with a stake, else the
  meeting's leave question; YES leaves: the race is judged without the
  player and the event closed (results).

### Side bets

One side bet per race, with one rival crew's leader, in the leader's scene
(`character`): the leader is a Bink clip (`movies/<Leader>/<LEADER>_<KIND>
<n>.bik`; TK, Biggi, Sue, Maria, Jack, Melody, Poppa, Carlos for crews
1..8) played at the SPEECH volume with the music silenced. Each step picks
the next clip and what follows it; the step runs when the clip ends, and
SELECT skips a clip (a 1 s fade from black on each skip). Many clips the
game asks for are missing from the data (every leader's
`COMMENT_CAR_*3`, `YES3`, …): a missing clip whose name ends in a digit
plays take 1 or 2 in its place (in a random order; the shipped data has one
of them for every clip asked for), one with neither is skipped. The scene
shows the leader's crew,
name, SKILL and COMPOSURE, the PREFERRED BET (the crew's side-bet stake,
2000 in the intro) and the player's cash; the two cars (the leader's and the
player's, still, yaw 3.74, zoom 0.82, eye (0, 110, −560), on the
`arcade_shadow` disc with their neon but no reflection; the leader's scene
after the race the same) appear from the car comment on (at once for a
pink slip).

1. **Greeting**: the first side bet with this crew `_GREETING1`
   (`_CHALLENGE_INTRO1` in the intro); after one the crew won
   `_GREETING_WON_LAST1..3`, else `_GREETING_LOST_LAST1..3` (`rand() % 3`).
2. **Car comment** (`rand() % 3`): the player's car more than 20 bhp above
   the leader's `_COMMENT_CAR_NEG`, more than 20 below `_COMMENT_CAR_POS`,
   else `_COMMENT_CAR_NEUTRAL`.
3. **The offer**: an AI challenge `_SUGGEST_BET1/2` (`rand() & 1`); the
   player's own bet `_HOW_MUCH1..3`; a pink slip `_SUGGEST_PINKSLIP1..3`.
4. **The menu**, while idle clips play (9 of `_WAITCYCLE1..3`, `_COUGH1`,
   `_YAWN1`, `_SIGH1` by `rand() % 100`: < 20, < 40, < 60, < 75, < 85, else
   `_SIGH1` (`_COUGH1` in the intro); every 10th an `_IMPATIENT` clip, 2, 1,
   3, 2 … in turn), with no time limit:
   - **AI challenge**: ACCEPT BET, DECLINE BET (not in the intro), LOWER
     BET, RAISE BET, CHECK CAR ($500 × (crew + 2), offered while the money
     is above it: the rival car's stats, then `_OKAY1..3`, and the price is
     paid). RAISE (`_THINKING`, then `rand() % 18 < 2·crew + 4`): accepted
     the stake doubles, respect +10 (" is impressed by your high bet.",
     442); refused +30 (443). LOWER (`rand() % 18 > 2·crew + 4`): accepted
     the stake halves (`_YES1..3`); refused −25 (" laughs at your low
     bet.", 444). One change only: RAISE and LOWER then leave the menu.
     ACCEPT asks "Place Bet?" (1998) / "ARE YOU SURE?" (86).
   - **The player's own bet**: "Back out" (422) and each of the crew's
     seven offers the money is above: (0.4 + 0.2·j) × the crew's stake
     rounded down to 100, j = 0..6 (crew 1: 1000 … 4000), with the
     chances 0.3, 0.6, 0.9, 1, 0.9, 0.6, 0.3. An offer, confirmed (1998 /
     86), is taken iff `rand() / 32767` is below its chance
     (`_ACCEPT_BET1..3`; the stake is paid at once). Refused as too low
     (one of the lower half): only the top three offers remain, respect
     −25; refused as too high: offers 0..3 remain, respect +20 while a try
     is left, else −30. One more try is given (`_DECLINE_BET_LOW1..3` /
     `_DECLINE_BET_HIGH1..3`), after it `_DECLINE_BET1..3` and back to the
     grid.
   - **Pink slip**: YES (105) with the warning (669, 1942), or "Back out".
   - BACK asks "ARE YOU SURE?" (86); in the intro it offers to quit to the
     main menu ("ALL GAME PROGRESS WILL BE LOST.", 1823).
5. **Accepting** (`_PLAYER_ACCEPT_CHALLENGE1..3`): an AI challenge's stake
   (the crew's, ×2 after an accepted raise, ÷2 after an accepted lower) is
   paid now, and respect +20 (" is pleased you accepted the bet.", 441)
   unless it was lowered; a pink slip takes the player's car out of the
   garage and closes the event. Then the autosave (the staked car out), the
   car comes back as the garage's last, and the race starts.
6. **Refusing / backing out** (`_PLAYER_DECLINE_BET1..3`): respect −35
   (" is annoyed at you backing out.", 439) unless the leader turned down a
   raise; back to the grid walk (the crew cannot be asked again at this
   event). A refused pink slip closes the event with no race.

A side bet agreed, the leader's crew drives harder in the race: skill
+0.066 when the stake is under 0.75 × the crew's stake, +0.2 when over 1.25
×, else +0.125 (a pink slip +0.25), clamped to 0..1 with the rest; its
throttle limiter also recovers faster (+1, +3, +2 a second; a pink slip
+4), which by the code changes nothing: that limiter stays at 1
(docs/formats/opponents.md; its one way down is unsettled), so the port has
none.

Respect changes here apply at once (never below 0), each with its popup
(`CMSRespectMsg`). A bet agreed (accepted, or the player's offer taken)
adds the leader to the phone's contacts, "short name (crew)", with "… is
now in your mobile phone contacts list." (471) when new.

**After the race** (`characterPostRace`, after the results' CONTINUE when
a side bet or pink slip was on; the side bet's respect is already in the
results): the leader again, both cars shown, "BET WON" / "BET LOST" /
"PINK SLIP WON" / "PINK SLIP LOST" (425..428), the pot (2 × the stake) and
the cash. A won side bet pays 2 × the stake into the money at once (the
stake was paid when agreed), and each of the player's race cars counts
the stake as won; a lost one pays nothing. Then one clip from the leader's
side: the player won `_LOSES_CASH1..3`, lost `_WINS_CASH1..3` (`rand() %
3`), a pink slip `_LOSES_PINKSLIP1` / `_WIN_PINKSLIP1` (no draw); then idle
clips as before (no impatient ones). After 3 s the pot counts down 5 % a
frame (into the cash shown when won). SELECT, at any time, goes on (the
results' next screen). As it closes, a pink slip changes hands: lost, the
garage's last car (the staked one, put back last before the race) is gone
and the crew's pink slips to offer drop to 0; won with fewer than 55 cars,
a copy of the rival leader's car (its parts, look and livery) joins the
garage, the crew has one more pink slip to offer, and the car's unlocks
rise to what it has fitted: each performance category to its part's level
(so the levels below open too; categories with nothing fitted keep theirs),
each visual slot to its fitted index (slot 3 to every index); won with 55
cars, nothing.

### Watching

WATCH (no fee, nothing else asked) goes to the grid walk with the player a
spectator: the grid has only the rival crews, their cars aimed at the
class's lowest power + 50; the crew leaders have odds ("Odds"); no side
bet, challenge or pink slip.

**The betting slip** (`CMSBet`, "BETTING SLIP"), from a leader's slot
with no stake on that crew yet: UP / RIGHT raise the stake, DOWN / LEFT
lower it, by 1, 10 from 10, 100 from 100, 1000 from 1000, 5000 from 25000;
held, it repeats every 0.2 s, 10 % faster each time. It stays under
500000 and the money ("NO" past either). ODDS "ODDS num:den", CASH "CASH"
and the money, BET "BET" and the stake, WINNINGS "POTENTIAL WIN $" and
stake × num / den. SELECT asks "Place Bet?" (1998) / "ARE YOU SURE?" (86):
YES takes the stake from the money; BACK leaves it.

**The race** runs in full with every car driven by the AI (no rubber band,
no career skill offset). The camera follows the first car of a crew the
player staked on, else the grid's first; NEXT CAR (Page Down) moves to the
car one place ahead, SELECT to the one behind (both wrap), and each change
shows the name tags for 2 s. The HUD shows that car's (none of its own-car
warnings). PAUSE works until every car is in; then "RACE OVER" (82), the
results (REPLAY / CONTINUE, no lap records), and the career's results.

**After it**: only the winning crew's stake pays (stake × (num/den + 1));
other stakes are lost. Nothing counts as raced: no places, wins, unlocks or
crew-mate learning. Leaving the grid (BACK, "QUIT RACE AND LOSE BET?" when
staked) runs no race: every stake is lost and no results show; the pause's
ABANDON RACE asks "QUIT RACE AND LOSE BET?" / "ALL GAME PROGRESS WILL BE
LOST." / "ARE YOU SURE?" and judges the race with the player last (read
live: a loss of 40 respect, the last place the pause's estimate gives).

### The race's settings

The route and laps of the event's race; the time of day and weather of the
event (1..4 morning, afternoon, evening, night; 1 dry, 2 wet), except that
with more than 4 cars a time of 0 or 4 is drawn again (`rand() % 5`) until
it is neither; with more than 2 cars night and wet become dry; with more
than 4 cars wet becomes dry. A crew challenge runs as the arcade's
challenge of its type with its target.

## After the race

**The cars.** The player's crew's cars keep the damage the race left on
them, and the failures it latched ([damage.md](damage.md#between-races)),
their tyre and brake wear ([car-dynamics.md](car-dynamics.md#wear)) and what
is left in their nitro tanks: the race runs on their own records, so all of
it as it stands when the race is left.

**The order.** Finishers are taken in the order they cross the line; a
crew is placed when its last driver finishes (its only one in a
single-driver race), with that driver's time; the first finisher is the
winner. The drivers who did not finish (not in a Show Off) are shuffled:
`a = rand()`, `b = rand()`, then `b % 6 + 2 × (a % laps)` swaps of a
random neighbour pair (`rand() % (n − 1)`). They are timed from the
route's record (180 s when it has none under 10 s, else the record +
`rand() % 15`), at least the slowest placed crew's time, + 3.2 s per place
in that list + 0.1 × `rand() % 20`; the rivals' drivers first, then the
player's (so the player's are always last).

**What the order does**, the player's crew placed *i* of *n* crews:

- races judged +1; every crew's pink slip counter +1; each crew behind the
  player counts it; a win counts by type and location and makes the rivals
  0.04 faster (the career skill offset, up to 0); a loss counts as lost;
- a host challenge sets HOST won or lost with the host;
- respect for every crew by the tables below (a pink slip: Illegal
  instead: won 20 × (host + 1), second −30);
- the winning crew's stake pays stake × (num/den + 1);
- a side bet: whichever of the player's crew and the rival crew comes first
  decides it; the rival's side-bet stake ×0.8 when the player wins, ×1.2
  when the crew does (at least 2500), and the crew remembers the result
  (its next greeting). Unless it was a pink slip, every crew gets the Bets
  respect: won 50, 25 or 10, lost 10, 5 or −20 by the stake as a share of
  the money (over 7.5 %, over 3 %), × the level factor;
- each driver of the player's crew: a race (and a win), and it learns:
  skill and aggression + its LearnRate, up to 100;
- a parts prize won: the part fitted to the crew's cars (Prototype unlocked);
- each car raced: its counters; mods unlocked (4; 10 once races judged
  are over ten; a lost race 8 then): a challenge only when passed, a Show
  Off only when its score beats the Vixens' target, other races out of the
  intro with the player's crew placed.

**The results screen** shows the first three places, each with its time,
drivers, crew logo and the place's prize (whichever crew came there); it
pays the player's crew's prizes for places 1..3 and the stake on the
winner into the money (and the cars' winnings). A crew
challenge pays its reward the first time it is passed, which counts the
challenge as won (+50 respect at once with its crew).

**Leaving the results** closes the event: while the meeting's bet payouts
are ahead of its stakes every crew gets the Bets respect (50, 25 or 10 by
the stake as a share of the money: over 7.5 %, over 3 %); then, out of the
intro, each rival's respect is applied ("Respect").

## Respect

Each rival keeps changes pending in ten categories; each change is
multiplied by the crew's RespectFactor for it, and most by a **level
factor** (0.6 above 700 respect, 0.8 above 400, else 1):

| Category | Who | Change |
|---|---|---|
| CarCollection | Public Chaos | (the garage's capped values summed − the last sum) × 0.001 |
| BestCar | Omega Tau | (the best car's (8 − class) × capped value − the last) × 0.002222 (× 0.000444 when lower) |
| Crew | every crew, team races | the place table × level |
| Damage | every rival | its contact count × −0.3 (set, not added) |
| Circuit | every crew, circuits and point-to-points | (the place table + the gap bonus) (× 0.5 when positive in a point-to-point) × level; except Urban Maulerz, nothing once the crew's respect is 350 or more, and × 0.8 when negative |
| Sprint | every crew, sprints | (the place table + the gap bonus) × level |
| Bets | every crew | see above |
| Cruise | every crew, Show Offs | score over the crew's target: min((score − target) × 0.001, 30 × host + 20) × 2 × level, and the target doubles (up to 250000); under it: −(target − score) × 0.001 |
| Illegal | every crew, pink slips | see above |
| Host | (no rule found) | |

Place tables (places 1..n):

| n | Crew | Circuit | Sprint |
|---|---|---|---|
| 2 | 80, −20 | 80, −20 | 80, −20 |
| 3 | 80, 0, −20 | 80, 0, −20 | 80, 0, −20 |
| 4 | 80, 50, 0, −20 | 80, 50, 0, −20 | 80, 50, 0, −20 |
| 5 | 80, 50, 0, −10, −20 | 80, 50, 0, −8, −20 | 80, 50, 0, −10, −20 |
| 6 | 80, 50, 0, −8, −12, −20 | 80, 60, 0, −8, −15, −20 | 80, 50, 0, −5, −10, −20 |

**Contact**: when a car of the player's crew hits another car that is
ahead of it or level and faster than 5 m/s, that car's crew counts 10 (a
hit over 0.5) or 2.

**Applying**: the pending changes are added (truncated; each of at least 1
is noted for the respect screen); the respect is at least 50 per won
challenge of the crew (Urban Maulerz: 310); ATTEND, RACE and PINK SLIP come
and go at 100, 300, 600 (noted). HOST: at 1000 without it the crew calls
("Host challenge?"); winning the host challenge grants it; losing it takes
it away and the respect falls to 950 at once. The new respect is kept when
the respect screen (`CMSRespectChanges`) closes.

Respect also changes at once: leaving an event −35 (a host challenge:
down to 980); in the leader's scene ("Side bets": its table of changes).

### Respect in the race

In a race the player entered or drives (not one only watched, nor the test
drive), the HUD
estimates the respect being made, worked out afresh every update from how
the race stands (docs/formats/race-hud.md, "Respect"): from 10 s into the
race (a sprint's: 5 s), not in the intro's race. It is the sum over the
eight rivals of each term above, truncated per crew:

- a pink slip: its Illegal term; else by the race: Show Off its Cruise term
  on the live score (the target is not doubled), a sprint its Sprint term,
  any other its Circuit term, at the player's crew's **live place**;
- the Crew term only in a race the player drives without having entered it
  (offline only the intro, where the estimate is not shown);
- the Damage term on the knocks so far;
- a side bet (not a pink slip), with the seventh crew's factor and level
  alone, as the bet stands: the player's crew ahead of the rival crew
  counts as winning (50 / 25 / 10 by the stake, losing 10 / 5 / −20);
- past ±10 the total is rounded towards 0 to a multiple of 5.

The live place: a crew's place is its last car's, counted once every car
has crossed the start (before that the player counts as last); a sprint's
is by its points so far plus 6 / 4 / 2 for the first three now.

**The gap bonus.** The **gap** (m) is how far the player's crew's slowest
car is ahead of the best rival when the crew leads (negative), how far
it is behind the last rival when last (up to 1000), else 0. Its bonus is
−20 per whole 100 m of it in a circuit or point-to-point, −20 per whole 20
m in a sprint: +20 per 100 m of lead, −20 per 100 m behind. It follows the
race until the first car (any car) finishes and then holds, and the
results' Circuit and Sprint terms take that held bonus too. The held value
is the game's for the whole session (not reset, not saved): opening the
pause also recomputes it, so a race where it never started (the intro)
holds the last pause's or an earlier race's (Engstrom: 0; the intro shows
no estimate).

The best car and the car collection join the estimate at the finish
(race-hud.md, "Respect at the finish"); a sprint's as its results close.
The estimate changes nothing: the results judge the race.

## The phone

Messages wait in a queue of ten (a second message of the same kind from the
same caller is not queued; with ten waiting a new one is dropped). They ring
only while the hub, the calendar, the crew or the respect overview screen is
on top, never in a screen's first 2 s, after the wait (5 + 10·*r* s, drawn
anew after each call) and when no call is on; the caller becomes a contact
(not the dealer). The messages:

| Message | When | Text | Answers |
|---|---|---|---|
| a crew mate's offer | "Crew mates" | "Let driver join crew?" (315) | YES: the mate joins; NO |
| a host challenge | a rival reaches 1000 respect without HOST ("Respect") | "Host challenge?" (321), from "<leader> (<crew>)" | YES: a host challenge is booked; NO: the crew's respect falls to 900 at most |
| a pink slip | a crew with PINK SLIP rights, the money over 40000, 2..54 cars, the crew's counter past 17 − its number, fewer than 3 pink slips: the counter restarts | "Pink slip race?" (324) | YES: a pink slip race is booked; NO: −25 respect |
| the dealer's news | "The car dealer" | the player's name + 487..490 | DELETE MESSAGE |

The first message waits 5 + 10·*r* s from a new career.

**Calling**: the contacts are the crews' leaders and crew mates who called
(or were met at a bet). A call rings out 4 + 3·*r* s (SELECT answers at
once); a crew mate who has joined never answers. A crew mate not in the
crew: "Join my crew?" (319) makes them join. A crew leader: TAKE A
CHALLENGE lists the crew's three challenges ("*" before a won one); one
chosen is booked when the garage holds its car, else "YOU NEED TO PURCHASE
THE CORRECT CAR FOR THAT CHALLENGE." (334); RACE FOR PINKS (not offered
without cars) books a pink slip race when the crew gives PINK SLIP rights,
has raced fewer than 3 and the garage is not full ("Let's do it.", 328),
else "No way man." (329).

**Booked events** go on the first free day after today; the phone's close
takes the player there (the days pass up to it). A host challenge or pink
slip with crew *h*: the player's crew and *h* attend, no fee, no criteria,
the class of the garage's highest bhp (as the intro's), a circuit,
or a point-to-point on *r* < ProbP2P, or a sprint on *r* < ProbSprint; the
race and its conditions as any event's ("The race of an event"; a pink slip
pays no prizes). A crew challenge: type 0, its car as the model criterion,
any class, its reward as the first prize unless already won.

A refusal's respect change is shown (`CMSRespectMsg`) and applied at once.

**The screens.** The phone (`CMSMobilePhone`) covers the screen beneath:
the phone model's picture (`ui_moto`, `ui_moto_02`, `ui_sharp_01`,
`ui_sharp_02`, `ui_sony_02`, `ui_sony`), the caller's portrait (a leader's,
`ui_crewmember_NN` for a crew mate, `ui_MrJeff` for the dealer), the caller
line and the call's text (wrapped, centred). The music drops to a quarter
of MUSIC while it is open.

- **Opened by the player** (the hub's MOBILE PHONE): "CONTACTS" (314) and
  the contact list over it (`CMSMobilePhoneContacts`; the names as stored,
  the cursor on the first, the portrait of the leader of crew *value*
  following it, for a crew mate's contact too, as the game codes it). OK
  dials (`Dial`, then "RINGING" (1638) 0.8 s of each second and `RingOut`
  every 2 s from 3 s on; OK while ringing answers at once); CHANGE PHONE
  (the second select) opens `CMSMobileChoose`: the six phones, OK on another
  asks "Buy this phone for " (1824) + 100, 100, 150, 150, 200 or 200, or
  "Cannot buy this phone. Insufficient cash." (1825); BACK hangs up.
- **A call ringing**: the caller's name ("NEW MESSAGE", 336, for the
  dealer), `RingIn` at once and every 2 s; only ANSWER (OK); no BACK.
- **The answers** (`CMSMobilePhoneMenu`), a centred list under the text; a
  crew leader's challenge list shows the highlighted challenge's kind (372
  + type, " (Completed)" when won), its car and its target ("Score n", "n
  MPH" or "n KPH" × 1.6093, "Time m:s:h") over the portrait; a crew mate's
  call shows Skill (1767) and Composure (1769) meters, which stay on the
  reply to "Join my crew?". The first host challenge of a career first shows
  "Host Rights Challenge. ..." (1636).

**Speech.** Each call and each reply says its line once, as its text first
shows: the UI speech bank's (`audio/speech/ui<letter>`) entry (crew − 1) ×
33 + the call's line (ids 0..32: `ldr_<leader>_01..22`, the leaders in the
order T.K., Biggi, Sue Yen, Maria, Jack, Melody, Poppa, Carlos). Crew mates
and the dealer are silent. Closing the phone stops it.

ANSWER has the focus (the window's first button). Under an advice the phone dials by itself (see "Advice").

## Advice

The hub's ADVICE opens `cmsadvice`: one advice, its text (game text 1679 +
the advice), title (1694 + the advice) and tip (1709 + the advice; HOST's
three are one further on, past the unused UPGRADE YOUR CAR texts), the logo
and leader of its crew (the crew challenge's crew; none for EARN MORE CASH,
PROTOTYPE MODS and BUY A CAR), FOLLOW ADVICE and IGNORE ADVICE. The focus
starts on IGNORE; only SELECT answers.

**The advices**, in the game's numbering (`game::career::AdviceKind`), each
with its priority now (0: not offered) and the event it points to:

| # | Advice | Event, and when it is offered | Priority |
|---|---|---|---|
| 0 | IMPRESS URBAN MAULERZ | any Circuit, else any Point to Point | by rights (crew 1): 4 / 4 / 3 / 1 |
| 1 | IMPRESS AWB | while AWB's respect < 350 any Circuit; else (or none) any Sprint | by rights (2): 4 / 3 / 2 / 1 |
| 2 | IMPRESS VIXENS | any Show Off | by rights (3): 4 / 3 / 2 / 0 |
| 3 | IMPRESS WILD CATS | any Circuit, with more than one crew mate | by rights (4): 4 / 3 / 2 / 0 |
| 4 | IMPRESS OMEGA TAU | any event, when the best car reference is at least 5000 above the saved one | by rights (5): *no race* / *no pink* / 2 / 0 |
| 5 | IMPRESS PUBLIC CHAOS | any event, when the collection reference is at least 5000 above the saved one | by rights (6): *no race* / *no pink* / 2 / 0 |
| 6 | IMPRESS LORDZ | any Circuit, else Sprint (both counting events the player can only watch), else Point to Point (watching only if *lordz-third-any*); money at least 15000 | by rights (7): 4 / 3 / 2 / 1 |
| 7 | IMPRESS LEGION | none; three cars or more and a crew whose PINK SLIP right the player has with fewer than 3 pink slips taken (that crew is called) | by rights (8): 4 / 3 / 2 / 1 |
| 8 | EARN MORE CASH | Urban Maulerz's Point to Point, else its Circuit; money under 10000 | 6 |
| 9 | CREW CHALLENGE | none; see below | 5, or *challenge-improved* |
| 10 | PROTOTYPE MODS | the first event with a parts prize the player can race where a garage car of the event's class lacks a prototype (level 3) part in the prize's category | *prototype-mods* |
| 11 | BUY A CAR | none; an empty garage | 6 |
| 12 | HOST YOUR OWN EVENTS | none; never hosted, money over 50000 (5) or 100000 (6) | 5 / 6 |

"Any" event: the first open one in slot order whose race is of that type,
that the player may enter (the entry check allows it and its reason is not
0, 1 or 7, unless watching counts). **By rights**: without the crew's RACE
right the first value, without PINK SLIP the second, without HOST the
third, with all three the last.

**CREW CHALLENGE**: the first crew challenge (crews 1..8, challenges in
order) not yet won, of a crew among the phone's contacts, whose car the
player owns; its power (whole bhp) must be above the power saved for that
challenge, or none saved. Priority 5 when none was saved, else
*challenge-improved*. The power is saved (the save's advice block, 27
16-bit words, crew × 3 + challenge) when the phone offers TAKE A CHALLENGE
for it, or when the advice opens by itself.

**Choosing** (each press of ADVICE): 100 passes over the advices in the
order 8, 12, 9, 0, 1, 2, 10, 3, 4, 5, 6, 7, 11. Each advice takes one
draw of the career's random numbers (always: 1300 draws a choice); it is
taken when the draw mod 10 is 5, its priority is not 0 and above the best
so far, and it is not the advice last followed.

**By itself**: each update of the hub and the calendar (no message up),
when a crew challenge is found as above and the player has more than 3
races judged, the advice opens on its own: the choice runs, then CREW
CHALLENGE replaces it and that challenge's power is saved, so it opens once
for each stronger car. In practice this follows buying, or winning by pink
slip, a challenge's car.

**FOLLOW ADVICE**: CREW CHALLENGE and IMPRESS LEGION open the phone, which
calls the crew's leader at once; for a challenge his call offers TAKE A
CHALLENGE (the advised challenge alone, then END CALL) and END CALL, for
Legion RACE FOR PINKS and END CALL. BUY A CAR opens the dealership; HOST
YOUR OWN EVENTS the calendar and then the host setup for the next free day
(opening the setup saves "hosted", the block's last 4 bytes); the rest the
calendar, focused on the advised event. **IGNORE ADVICE** drops it.

**Remembered**: a meeting opened at the advised event makes that advice the
one last followed (any other meeting: none); closing the phone does it for
CREW CHALLENGE and IMPRESS LEGION. The rest lasts only while the game runs.

**Open** (in `config/career.toml`, `[advice-open]`, the port's guesses): the
values behind the game's protection — *challenge-improved* (5),
*prototype-mods* (4), *no-race* and *no-pink* for OMEGA TAU and PUBLIC
CHAOS (4, 3), *lordz-third-any* (0). The OMEGA TAU and PUBLIC CHAOS gates
compare the best car and collection references with two saved player
values whose meaning is not settled. Also open: whether the calendar keeps
today's weeks in view for the advised event (the port does when it fits;
for HOST it stays on today, as the game's); what the screen shows, and
FOLLOW does, when no advice was chosen (the port: empty texts, nothing);
whether the advised event is marked beyond the focus's blinking box (the
port: the box only).

## Hosting

OK on a free day the calendar offers ("The calendar") opens the meet's
settings (`CMSHostMeetingSetup`, reset each time): type (point-to-point,
circuit, sprint), location (a crew 0..8: its district and routes), a car
criterion (none, a country, a make), class (1..8; RIGHT means faster). It
stops on: no HOST right with the location's crew or its respect under 1000
("...Insufficient respect to host at location", 477), no car of the rival
car pool meeting the criterion at the class (a sprint never counts the 1969
CHARGER R/T: "Cannot Host Event - The other crews have no cars that meet
these criteria.", 1996), the money under the track's cost ("...Insufficient
cash for event", 478). The player's own crew (location 0) holds HOST and
5000 respect from the start.

The race (`CMSHostMeetingSetupRace`): its type (changeable only for a
sprint meet), the route (of the location's list; "Reversed" past the
fourth), a circuit's laps (2..12), drivers per crew (1..3; a sprint 1),
the prize tier (starts at the location's number; 3000/2000/1000 up to
75000/20000/12000, `config/career.toml`). The summary
(`CMSHostMeetingSummary`) asks "Create event. Cost: " + the track's cost
(1000, 2000, 4000, 8000, 10000, 12000, 15000, 20000, 30000 by location) and
stops with fewer than 2 crews coming ("...at least 2 crews in attendance",
480). The prizes are not paid by the player.

**The screens.** UP and DOWN move between the settings (the layout's
buttons, first focused at the start), LEFT and RIGHT change the focused one
with a CLICK each press, changed or not; OK on an error shows its box
(476 + the error, 1996 for no cars), else goes on; BACK asks "Cancel event
setup?" (1827, 86), YES back to the hub. Colours: white, red (`0xffbc381d`),
dark red (`0xffba381d`), grey (`0xff646432`).

- Setup: MEET TYPE (143..145), LOCATION (the crew's name, the player's own
  for theirs, and in brackets the district of its first circuit; red
  without the right to host there), CAR CLASS ("8 (0 - 199bhp)"), CRITERIA
  TYPE (184..186) and CRITERIA ("None" grey, the country 188 + n or the make
  193 + n; with these two and the class dark red when no rival car meets
  them), TRACK COST. The map shows the city.
- Setup race: RACE TYPE, ROUTE ("1", "1 (Reversed)" for a point-to-point;
  else 1..4, then reversed ones counted again; grey for a sprint), LAPS ("5
  (12.5km)", "m" × 0.625 in miles; "1 (…)" grey when not a circuit), CREW
  NUMBER (492..494; a sprint 1, grey), PRIZE MONEY "1st $3,000"…, TOTAL
  COST. The map drops the chosen route in. In the layout only ROUTE, LAPS
  and CREW NUMBER can be reached, so the race type stays the meet's and the
  prize tier the location's.
- Summary: the district, the event type, one row (type, route "1" / "1 R",
  laps or "-", drivers, prizes "$3k"), TOTAL COST, ATTENDANCE (red with
  fewer than 2). FINISH: "Create event. Cost: " (1826) + the cost + "ARE YOU
  SURE?"; YES makes the event and the meeting follows.

The cash and attendance values the setup screens colour red sit off screen
in their layouts (only the summary's attendance shows). **Open:** the setup
map centred on the location's district; whether TYPE and PRIZE can be
focused another way (the mouse).

**Who comes**: crews 1 and 2 always; crews 3..8 with their RACE right, when
they attend the location crew's events and own a car meeting the criterion
at the class; crews 5..8 not to the same meet type as the player's last
hosted one. Nothing more is tested. Which crews come therefore depends on
where the event is hosted (read live at the first location: crews 1 and 2).

**The event**: on the chosen day, hosted by the player (host 0, fee 5000),
the location crew's district; one race of the chosen settings (a sprint
takes 3 crews at most), its prizes from the tier; the crews racing are the
coming ones in an order shuffled by 50 swaps (`rand() % 9` twice each),
taken until the cars reach 6 or the race's crew limit; weather and time as
any race's; the track cost is paid, and the clock walks to the day (the
meeting follows). A hosted race needs as many crew mates as drivers per
crew, and 5000 left to race it.

## The crew panel

In a career race with the player's crew mates in it (driving or watching),
the race HUD (`hud_race`, `hud_sprint`) shows a row per crew mate, up to
three, all race long (no other race shows them): `DPAD1` at the bottom,
`DPAD2`, `DPAD3` above (`goodtime11`, left aligned), each with its key
picture (`DPADCONTROL01..03`: the game's textures show its Q/W, A/S, Z/X
keys whatever the controls; the port shows the keys or pad controls bound
to the row's orders, its own pictures, in the row's colour: the game's
stay white; docs/port/frontend.md, "Prompts"). Row k is the k-th crew mate
in grid order, fixed for the race.

- **Text**: short name, the place with its suffix ("st", "nd", "rd", "th":
  lines 37–40 by the place's last digit) and the driving mode ("Low",
  "Medium", "High": lines 464–466), e.g. "Amber 2nd High".
- **Colour**: red 236, blue 1, green (2 − meter) × 118 (0..236, rounded),
  236 on every other step while the meter is over 1.9.
- **Blink**: when the mate's speech makes one of its checks that blink
  (its mode, its place, a spin, blocked, tailgated, a knock; audio-banks.md,
  "Race speech"), its row blinks: blank while a 0.25 s cycle is in its
  first 0.1 s, 1 s of those blank moments in all.
- **Crew orders**: DRIVER_TACTICS_UP / DOWN move row 1's mate's mode up or
  down, _RIGHT / _LEFT row 2's, DRIVER_TACTICS3_UP / DOWN row 3's (0..2;
  each press once); an order ends a forced ease-off. Crew mates never
  choose a mode themselves, so an order holds for the race (but for a
  forced ease-off: opponents.md, "Driver modes"). No sound but the mate's
  speech line for its new mode. The keys also show the name tags
  (opponents.md, "Name tags").

An order fires once a press (a held key repeats nothing). **Open:** row
3's cap in 1.1 (2 in 1.0).

## A rival crew's look

A rival crew's car is shown and raced in its crew's look (the crew file's
`CarColours`, `Wheels`, `Neon`, `WheelColor`; the game paints the shared
pool with it just before each use):

- the paint: base, metallic and pearl with their shines (alpha 0x80);
- the rim: the `Wheels` part of wheels.txt as the car's wheel part (it
  races on it);
- neon on, its colour entry `Neon` of cardefs.txt's `[NeonColour]` list (the
  first past the list);
- the rim coloured, entry `WheelColor` of `[WheelColour]` (the game does
  not check the range; the port leaves the car's own);
- the vinyl: PROTO on a prototype (4 or more Prototype parts), else the
  car's DECAL list's size less the crew's number in `config/career.toml`
  (`crew-vinyls`: crew 2 CREW_VS1, 3 CREW_VS2, 4 CREW_VS8, 5 CREW_VS5,
  6 CREW_VS6, 7 CREW_VS4, 8 CREW_VS3, crew 1 FANDF_VS10; CREW_VS7 never);
  no decal colour.

Body kits, the other parts, tint, ride height and stickers stay the
car's. A pink slip won keeps the look. The game's pool keeps the last
crew's look between uses, which also changes those cars' values (the
vinyl, neon and rim count in a car's value); the port dresses a copy at
each use instead. Two things read the pool between uses: the grid's order
(each car's value, so the last crew's look moves it) and the results' VIEW
WINNING CAR (the pool car itself: an AI winner shows the look of the last
crew the race's set-up dressed that car for, its own crew's unless another
crew races the same pool car after it); the port shows it in the winner's
crew's look. **Open:** whether the leader
scenes can apply crew 0's look to the garage outside the intro (no path
found; in the intro they pass the host crew, so nothing dresses the
player's car; the race itself never dresses crew 0's).

## The rival car pool

Five passes over the 52 cars of the game's car table: stock (with the
nitro part 1), then the part randomiser at Street, Sports and Competition
level, then the best parts ("max"); 260 cars shared by all rival crews.
Their power and class are computed. It is drawn again at every load.

### Added cars

Cars the modding tools add (docs/port/modding.md, "Cars from the modding
tools") follow the game's 52 in the port's car table: `custom_cars.ini`'s
first, at the numbers J1CustomCars gives them (53 + their order, at most
74), then the other added cars of `cardefs.txt`, in its order. As the
plugin documents its rules:

- the dealer sells an added car only with `CareerUnlockRaces`, its tier
  that number of races / 3 rounded down (as the game's `3 x tier` check
  reads); `default_cars.ini`'s numbers for the game's cars are the game's
  own tiers (all 52 checked equal), so they change nothing unless edited;
- rivals drive an added car only with `UsedByCareerAI true`: its five
  passes come after the game's 260 (a meeting keeps its rivals by place
  in the pool), and a car with 1..9 decals is left out (the random decal
  is drawn from the list less the crews' nine);
- `custom_manufacturers.ini`'s makes follow the game's 17 (their numbers
  18 on); they show their own name, their logo is `ui_<make>`, and a race
  the player hosts offers them after the game's.

A car with J1CustomCars gearbox variants (car-dynamics.md, "Clutch and
gearbox") gets a list on the workshop's GEARBOX item first, on the levels'
page (`performtype`): STOCK (102) and the variants by name, one not bought
with its price, one not yet open with the lock, the fitted one ticked.
Variant n opens once the model's highest performance unlock (categories 0
to 6 and 8; the career opens neither ICE nor the gearbox) reaches n − 1:
Street the first, Sports the second, Competition the third. Buying asks
first (`career_gearbox_buy`: its name, price and line 86) and fits it; a
bought one fits again free. Either way the gear ratios' page follows, and
its back returns to the list. The rivals' and the dealer's cars keep their
own gearbox.

Left out: J1CustomCars' rule that picks rivals within 50 bhp of the
player's car, and `tuning.ini`'s `unlockAllPartsOnLevel3` (both change the
game's own cars). A save's car number this install has no car for (an
added car taken out) drops that dealer car and clears an event's model.

## Car values

- **Value**: the car's VALUE, + 500·(index + 3) for each visual slot fitted
  with a custom part (index > 0 and not "none"), + each performance part's
  COST; at least 199; truncated.
- **Capped value**: the same with each added term capped at 15000.
- **Sell value**: max(0.7·value − 3·repair cost, 0.2·value), truncated.
- **Repair cost**: the body (capped value × body damage × 0.1), brakes
  (when worn over 0.1: 0.3 × the brake part's COST up to 5000, 100 at
  least), tyres (the same with 200 at least), the nitro tank refill (when
  not full and a nitro part is fitted: 0.1 × its COST up to 15000); a total
  above 0 is kept between 500 and 25000.
- **Class**: by the power, truncated (the table under "Events").

## The car dealer

**Restock** (a new career and each new month): the stock is replaced.
For each of the 52 cars whose tier (`config/career.toml`) satisfies 3 ×
tier ≤ races judged: one stock car, then `rand() & 1` → another, then
`rand() & 1` → another. A higher tier than ever offered sends a phone
message from "Mr. Jeffs Motors": the player's name and one of four lines
(`rand() & 3`, game text 487..490). The stock is then sorted by power,
highest first (equal power keeps its order).

**A stock car**, in draw order:

1. price = VALUE + 100 × `rand() % 5`;
2. a car that cardefs lists as NEW: `rand() % 100` > 50 → sold used;
3. mileage: new `rand() % 15`, used `rand() % 50000` + 5000;
4. a NEW car sold used: price = trunc(trunc(price × 0.8) − mileage × 0.1);
5. condition: Good when the mileage is over 20000, else Excellent;
6. a used car: `rand() % 100` > 60 → Poor: `rand() % 3` + 1 = its damage
   pattern (below), price × 0.9;
7. paint: a random palette entry (`rand() % entries`), its base colour for
   all three colours, no shine;
8. its power as stock.

Dealer cars are always stock.

**A Poor car's damage** is drawn each time its purchase screen opens
(`rand()`; bought or not), and the car bought keeps the last drawn: 25
hits, each adding to the damage cell its point bins to (as a dent's,
damage.md), capped at 20. With r a draw, k1 = 1/65534 and k2 = 1/32767
(the game's floats), the coin is r × k2 > 0.5:

- **1, the front:** x = r × k1 × 400 + 70, made negative on the coin;
  y = r % 30 + 40; the point (x, y, 400); 8 a hit.
- **3, the rear:** the same at z = −400.
- **2, one side:** first the coin (+x side if it comes up, else −x); then
  y = r % 100 + 40, z = (r × k2 − 0.5) × 400; the point (±400, y, z); 24
  a hit (so every cell it reaches ends full).

The purchase screen's scrapyard shows the dents, replayed at half as a
saved car's ([damage.md](damage.md)). **Open:** whether the draws share the career's `rand()` sequence (the port's do).

**The dealership** (`CMSCarDealership`, "MR. JEFFS MOTORS"; the DEALERSHIP
of the hub, and after the intro race): the stock as a list, one row per
car, "<car name>" with " (D)" for a Poor car; the cursor comes back to the
row last used. The highlighted car turns on the race list's turntable
(start yaw 2.64, 1 rad/s, zoom 0.7, the disc and the car's reflection, the
make's logo), in its stock paint and undamaged; a new row is loaded on its
second frame, the view fading out (2 a second) and in again. Six values,
hidden while a car loads: STATE ("New" / "Used", 445 + used), CONDITION
(447..449 "Excellent", "Good", "Poor"), BHP (no unit), DRIVE (1830 + drive),
CLASS ("1".."8"), VALUE (the price). OK (hidden with no stock) buys:
**the purchase** (`carbuy`); BACK goes to the hub (saved when the money
changed).

**The purchase** (`carbuy`, "PURCHASE", PRICE and the cash over a
full-screen 3D view): a new car in the showroom (`showroom2`, light
`showroom`) on its plinth, the car, its shadow (`gen_shadow`) and its
reflection turning 0.35 rad/s with the plinth, seen from 425 cm off (0, 50,
0) at pitch −0.2; a used car in the second showroom (`showroom3`, light
`dealer`), a Poor one in the scrapyard (`scrapyard`, with its dents), both
still, seen side on (yaw −1.57, pitch −0.12) with the camera orbiting −0.1
rad/s. The right stick turns the camera (in all these views and the
workshop's): it adds stick × dt × 0.2 a frame to the yaw and pitch speeds,
which are held to ±0.2 and slow × 0.85 a frame; the orbit's own turning
comes back 5 s after the stick is let go (a new car's camera has none,
and its yaw stays within ±0.5); the pitch always stays within −0.628..−0.1.
Under the car the room is mirrored (its floor, plinth and trees
left out of the mirror). The view glides from (0, 70, 0) to the camera, 0.1
of the way a frame. SELECT: "Buy this car for" (460) + the price + "ARE YOU
SURE?" (86), or "INSUFFICIENT CASH" (1884), or with 55 cars "Cannot
purchase car. You have reached the maximum number of cars allowed."
(1613); YES buys ("Car purchased", 458), and SELECT again leaves to the hub
(saved). BACK goes back to the dealership. **Open:** which way the camera
turns; the scrapyard's sun.

## The workshop

**The car collection** (`CMSCarCollection2`, "CAR COLLECTION"; the hub's
WORKSHOP, only with cars in the garage) is the dealership's screen for the
player's own cars, and opening it also ends the intro. One row per garage
car: its name, " (D)" when it has any body damage (worn parts or a used
nitro tank do not count here), then " (P)" for a prototype (four or more
fitted performance parts of Prototype level). The rows are sorted by power,
highest first, and then the damaged ones first; both passes keep the order
of equals, so ties stay in garage order. The six values of a car: STATE "Used",
CONDITION "Good", or "Poor" when damaged, BHP (its power, truncated), DRIVE,
CLASS and VALUE
(its sell value). The turntable shows the car as it is, and OK and CAR SPEC
are hidden when the garage is empty. The cursor comes back to the row last
used.

- **REPAIR CAR** (the third select) is shown while the car on the turntable
  (not the highlighted row) is damaged. It asks "Repair this car for" (462)
  + the repair cost + "ARE YOU SURE?" (86), or says "INSUFFICIENT CASH"
  (1884) when the cost is more than the money. YES charges the cost (added
  to what the car and the player have spent on cars) and repairs the car
  fully. The list is then built again with the cursor on its first row.
- **CAR SPEC** (the second select), once the car is shown: its spec
  (`car_stats2purple`, below).
- **OK** opens the car (`carsel`, below).
- **BACK** goes to the hub, saving when the money changed.

The workshop cannot be opened before the intro ends (the intro goes from
the race to the dealership). **Open:** the dents are not drawn on the
turntable yet.

**A car's menu** (`carsel`, built afresh each time): the car stands still
in the garage (`don_garage1`, light `garage`, its shadow, its neon when
fitted; no mirror), the camera gliding from a point off the car to an
orbit 500 cm from (0, 50, 0) at pitch −0.12, yaw −1.57, turning −0.1 rad/s.
Over it: the money, BHP (truncated, no unit: the game's conversions round
toward zero), CLASS ("1".."8", " (P)" for a
prototype) and its meter, the power within its hundred (at most 999: 243
→ 0.43, 300 → 1.0, 301 → 0.01).

A car **needs repair** when it has body damage, its tyres or brakes are
worn past 0.1, or a fitted nitro's tank is not full. Then REPAIR /
MAINTAIN is the first item, under the cursor, and CUSTOMIZE, TUNING SHOP,
DYNAMOMETER, TEST DRIVE and CREW CAR SCHEME are shut (greyed, skipped). A
car that needs none has no REPAIR item, and the cursor starts on CAR SPEC.
While REPAIR / MAINTAIN is highlighted, PRICE shows its cost.

- **REPAIR / MAINTAIN**: "Repair this car for" (462) + the cost + "ARE YOU
  SURE?" (86), or "INSUFFICIENT CASH" (1884) and the NO sound when the cost
  is more than the money. YES charges and repairs it, and the menu opens
  again on the clean car.
- **SELL CAR**: "Sell this car for" (461) + its sell value + "ARE YOU SURE?";
  YES sells it (even the last car) and goes back to the car collection.
- **LEAVE WORKSHOP** and BACK go back to the car collection.
- Each choice plays CLICK first.

**Saving.** The hub's DEALERSHIP and WORKSHOP mark the money; leaving the
dealership, the workshop or a car's menu saves the career when the money
differs from the mark, and marks it again. The mark is not saved. (A test
drive clears it, so the next leave saves.)

- **CAR SPEC**: the spec (`car_stats2`) on top; the menu, its bars and the
  help bar hide until it closes.

With a car that needs no repair the menu music goes off and the soundtrack
plays instead: with MUSIC on, the playlist's next track if none plays,
easing to MUSIC by 0.12 of the gap each 1/60 s; leaving the workshop eases
it out (stopped once under 0.001) and brings the menu music back (the game
eases that too, 0.06 a tick; the port switches it at once).

The selected item's help line runs on the menu's help ticker (ui-windows.md,
"Tickers"). **Open:**
the first camera pose's exact start (the game takes it from a car model
field); BACK reads "CAREER MENU" when the workshop was reached after a race.

## The tuning shop

The workshop's TUNING SHOP (`modshop`, over a car's menu) sells **packs**,
built afresh at every visit (so the makers, and the rand() stream, change):

1. Every (turbo, exhaust, induction) level triple, each −1 (none) to 3,
   turbo outermost and induction innermost, not all −1, each at most the
   car's unlock for that category and at least its fitted level. For each,
   a part per category: a maker drawn among those with parts of that level
   (`rand() % makers`, file order), its first part of the level. The
   induction goes on when above the fitted level; the exhaust and turbo
   go on when the **induction's** level is above their fitted level (the
   game compares that one; so a fitted exhaust or turbo is only upgraded
   in packs with a higher induction).
2. The power with those parts gives the class; the triple is kept when the
   rounded power is above the car's (truncated) and its class has no pack
   yet or a weaker one. Then extras: nitro, suspension, brakes, tyres at
   min(unlock, the triple's highest level) when above the fitted ones.
3. A category whose level is the fitted one is not in the pack. The price
   is the parts' COST. The meters: ACCELERATION 0.3 × the PHYSICS first
   value of induction, exhaust and turbo; TOP SPEED their second, set to
   0.1 / 0.25 / 0.35 by a nitro of level 0 / 1 / 2; BRAKING 0.4 × brakes'
   and tyres' third; HANDLING 0.4 × suspension's and tyres' fourth; each 0..1
   (a better triple of a class adds to the earlier values).
4. A nitro-only pack in the car's class when the nitro unlock is above the
   fitted nitro and no pack landed there.

The screen: "ASSESSING TUNING UPGRADE AVAILABILIY" for 3 s with three
WARNING beeps (BACK leaves), then "UPGRADE CLASS n" strongest at the top,
the cursor on the weakest; per pack NEW BHP, CLASS and its meter (1.0 above
900 bhp), PRICE, the four meters, and per row (induction, suspension,
exhaust, brakes, tyres, turbo, nitro) its level ("1".."3", "P") and maker's
logo, or a grey icon. OK: bought only with more money than the price
("INSUFFICIENT CASH" and NO otherwise); "BUY UPGRADE CLASS n / $price / ARE
YOU SURE?"; YES fits the parts, the nitro tank is full and wear cleared,
the price is spent on the car, the car's menu shows the new power (and
"Congratulations! This is now a prototype car.", 1542, when it is one now)
and the shop closes. With no pack: "No upgrades available!" and "This car's
performance is maxed" (every unlock at 3) or "Race this car to unlock or
win more mods". **Open:** German puts the pack's name before "BUY".

## The crew and stats screens

- **CREW** (`CMSCrew`): four slots (the player first), each a picture
  (`ui_crewmember_NN`) and short name, "-" when empty; the focused one's
  races, wins, "33.3%" of wins and "N Months" (1821) with the crew; a
  crew mate's SKILL and COMPOSURE bars (ability and recover × 0.01; none
  for the player). With no hired mate three hints cover the stats. Every
  visit starts on the player; the phone rings here.
- **RESPECT** (`CMSRespectOverview`): per crew a vertical bar of its
  respect over 1500 (full from there) with the number, the rights' marks
  100 / 300 / 600 / 1000, the leader and three challenge marks (`ui_yes`
  won, `ui_no` not; one that can be raced now, with the crew a contact
  and its car in the garage, blinks: hidden 0.75..1 of each second), the
  completion bar and "NN% Completed" (338). HELP (the second select): each
  crew's main source of respect, its largest respect factor (damage never
  counted; 297 + the factor), and line 1969. The phone rings here.
- **STATS** (`CMSStatsMenu`): RESPECT GRAPH, CAR COLLECTION (greyed with an
  empty garage), CITY MAP AND CREW INFORMATION.
- **The respect graph** (`CMSStats`): "$" and the eight leaders toggle
  their series (SELECT), the tick under each shown one; Urban Maulerz shown
  at first, the choice kept for the session. Drawn over the box (56..586 ×
  90..350 of 640 × 480): a white frame; with any crew shown the rights'
  lines at respect 100 / 300 / 600 / 1000 in blue and their labels; each
  series as 49 segments, oldest at the left, 0.02 apart: cash over the
  first of 10k / 100k / 1M above its highest sample (else 10M; "$10k" /
  "$5k" labels), respect over 1500. Colours: cash white, then red, green,
  light blue, yellow, magenta, cyan, pink, pale cyan by crew; each line 3
  pixels with a black shadow.
- **Car collection stats** (`CMSStatsCarCollection`): CARS, TOTAL VALUE
  (the sell values' sum, kept as the career's collection value), TOTAL
  SPENT, TOTAL WINNINGS; the cars ("CR-X (152)") and a column by the
  filter (CLASS, VALUE, SPENT, WINNINGS, PROFIT, TOTAL / CIRCUIT / SPRINT
  RACES with wins, SHOWOFFS, PINKSLIP RACES); a new filter changes the
  column, SORT (OK) orders the cars by it, highest first; MOD CAR (the
  second select) opens the car's workshop menu, whose leave comes back here.

- **The city map** (`CMSRespect`, "CITY MAP AND CREW INFORMATION"): the city
  (`Angel_City`, light `respect`) and its nine district overlays
  (`ui_westanderson`, `ui_sanricardo`, `ui_campbellhills`, `ui_downtown`,
  `ui_angelnorth`, `ui_westanderson`, `ui_southside`, `ui_eastangel`,
  `ui_engstrom`) lifted 2000 cm over it (the seventh 4000), each tinted
  ARGB (0x33, 255 − a, a, 0), a = min(respect, 1000) × 0.255 of crew k (red
  at 0, green from 1000; overlay 0 the player's crew): the colour of its
  `Coloured Spec ABlend` material, which the game switches to Additive
  (its specular highlight and shininess set to 0.5), so a district glows
  over the city at alpha 0x33. A strip: OVERVIEW
  (532), then the eight crews (118..125); every visit starts on OVERVIEW,
  all districts shown, the camera orbiting (−0.1 rad/s, pitch held in
  [−1.5, −0.4]) 4 km out; a crew: its district only, the camera gliding
  to it and orbiting 3 km out, DETAILS shown. DETAILS opens the CREW INFO
  panel (leader, location, main respect source, challenge marks, members
  724 + i, experience 732 + i, favourite cars 740 + i, the respect bar and
  number, the crew's logo); BACK closes it, BACK again goes to the stats.
  The music drops to a quarter while it is open.

The city map's narration: 4 s after each view change the UI speech bank's
`narrAC` (overview), `narrSR`, `narrCH`, `narrDT`, `narrANC`, `narrAWS`,
`narrSB`, `narrEAI`, `narrWA` (crews 1..8); a view change stops the line.
**Open:** the game's ducking of the music for it (the port keeps the map's
quarter); the specular values' effect (the port keeps the material's).

## Buying parts

A car's CUSTOMIZE (`custmenu`, over its menu, whose menu hides) offers
STYLING, TUNING and PAINT; BACK closes it. TUNING's screens each replace
the last, the car's menu and its orbiting car staying underneath:

- `tuningmenu`, the categories. Opening it computes the power again and
  shows the car's class, BHP and meter; a car that gains or loses its
  prototype status (4 fitted prototype parts) says so (lines 1542, 1543),
  and one that loses it takes its decal slot from 0 back to none. RIDE
  shows only with a suspension fitted. Once, under $10,000, "remember to
  save some cash" (1549). DETAILS opens the car's stats; BACK goes back to
  CUSTOMIZE. Suspension, induction, exhaust, nitro, turbo, brakes and
  tyres open their levels; RIDE, GEARS and CHIP their sliders (below). RIDE
  is left out without a suspension.
- `performtype`, the levels: STOCK (102) when a part is fitted, then LEVEL
  1, 2, 3, PROTOTYPE (547..550). A level above the car's unlock is locked
  (LOCKED shown, SELECT ignored); the fitted level is ticked. STOCK asks
  REMOVE MOD (with the NEW BHP for exhaust, turbo, wheels, ICE and
  induction), ARE YOU SURE?: yes empties the slot, no refund; a suspension
  also takes the ride height back to 0.
- `performmod`, the makers of that level, as their logos
  (`UI_<MAKER>_OFF` / `_ON`), in file order; the car's PRICE box follows
  the highlighted maker's first part of the level, and the `performance`
  overlay shows that part's four PHYSICS values. SELECT on the fitted part:
  "You already have this mod" (103). Otherwise, with money at least the
  price, NEW MOD PRICE $p, the NEW CLASS when it changes, the NEW BHP (for
  the power categories), ARE YOU SURE?; short of it, INSUFFICIENT CASH
  (1884). Yes pays (the car's investment and the car spending), fits the
  part (a nitro's tank full, new tyres or brakes unworn) and goes back to
  the categories.

The exhaust goes on from its level to its makers (`suppliers`, as the
rims' makers) and then every exhaust of that maker at that level
(`exhaustmenu`), by picture, name (TEXT) and COST, each put on the car as
it is highlighted (BACK puts the one fitted back), with the part's meters;
the box then shows the NEW BHP, and a YES fits it.

The tuning sliders (half the bar a second while LEFT or RIGHT is held):

- **RIDE HEIGHT** (`suspensionmenu`), 0 MM to −60 MM: the body lowers as it
  moves; SELECT asks NEW MOD PRICE $0 (free); BACK puts it back.
- **ENGINE CHIP** (`enginechip`), LOWER to HIGHER: the engine's torque ×
  0.95..1.05 (1 + (slider − 0.5) × 0.1). NEW BHP shows round((1 + x) × the
  power with a neutral chip); SELECT with it equal to the power now
  (truncated) goes back free, else $250 (with the NEW BHP, and NEW CLASS
  when it changes) — so on a car whose power rounds up, an unmoved chip
  is charged, as in the game.
- **GEAR RATIOS** (`gearboxmenu`), SPEED to ACCEL.: every forward gear ×
  0.9..1.1; the meters show TOP SPEED (left of the middle) or ACCELERATION
  (right), (distance from the middle) × 2. SELECT unmoved goes back free;
  else its own box "NEW MOD PRICE $500 / ARE YOU SURE?" (money at least
  $500, else INSUFFICIENT CASH), and YES also fits the gearbox part #1.

A career race's cars race with their record's chip, gear setting and horn.

## Styling

CUSTOMIZE's STYLING (`stylingmenu`) lists, as pictures: front bumper,
bonnet, headlights, mirrors, wheels, side skirts, spoiler, rear bumper,
decal, sponsor decals, tints, neon, dials, ICE, horn. A body-kit slot the
car has no choices for (an empty list, or only a real STANDARD part) is
left out, so HEADLIGHTS and MIRRORS never show with the game's cardefs;
the sponsor decals need a performance part fitted. While an item is
highlighted the car is seen from its part (pitch, yaw: front bumper 0,
3.14; rear bumper 0, 0; bonnet −0.2, 3.28; spoiler −0.35, 4.5; skirts 0,
4.1; headlights 0, 3.14; mirrors 0, 2.14; wheels 0, 3.75; decal 0, 5.0;
neon −0.2, −2.0; dials 0, −2.0; ICE, horn, sponsor 0, −1.57; tints −0.25,
−1.57), the orbit's own turning off until CUSTOMIZE opens again. Once,
under $10,000, "remember to save some cash" (1549; its own, apart from the
tuning list's). BACK goes to CUSTOMIZE.

Every shop below previews the highlighted choice on the car (the record
changed and the car built again), shows its price in the car menu's PRICE
box, puts back what was fitted on BACK, and on SELECT of another choice
asks NEW MOD PRICE $p, ARE YOU SURE? (money at least the price, else
INSUFFICIENT CASH); YES pays (the money, the car's investment, the car
spending) and keeps the choice, NO stays. SELECT on what is fitted: "You
already have this mod" (103). Then back to STYLING.

- **Body kits** (`modmenu`; front and rear bumper, bonnet, spoiler,
  skirts): [None (164) when the car allows none,] STOCK (102), then each
  CUSTOM part by its brand's logo (`UI_<BRAND>_OFF` / `_ON`; a cardefs
  line without a brand draws one as the game loads the file: `rand() %
  3`, 2 NUUK, else AERO; a line whose slot is none of the nine (the
  shipped `WMIR_L` / `WMIR_R`) is dropped before its draw; Open: the
  generator's state then, taken as its first draws). The fitted entry is highlighted (a stock slot counts as
  entry 0). Prices: None $500, the fitted one $0, STOCK $500, entry j
  $500 × (j + 4). Entry j is unlocked when j ≤ the player's unlock for the
  car's slot + 1 (LOCKED shown, SELECT plays NO).
- **Rims** (`suppliers`, `wheelsmenu`): STOCK (when a rim is fitted), then
  the rim makers in wheels.txt order. STOCK puts the car's own rims on and
  asks $0 at once (NO goes back to the makers). A maker lists its rims
  but the fitted one, by their pictures (UIONTEX), with the highlighted
  one's name (TEXT) and its COST; BACK goes to the makers. A rim bought
  clears the rim colour.
- **Vinyls** (`decalmenu`): every entry of the car's DECAL list by its
  picture (`UI_DECAL_<NAME>`), the PROTO decal (entry 0) captioned LOCKED
  (775) on a car that is not a prototype, then None. Prices: None $0, PROTO
  $12,000, 1..14 $1,000, 15..22 $5,000, 23..30 $9,000. PROTO on a car that
  is not a prototype: "Logo for prototype cars only..." (778). On later
  visits the item chosen when it last closed is highlighted.
- **Neon** (`neonmenu`): without one, the colours at once ($1,000); with
  one, REMOVE ($0, still asked) or CHANGE (the colours). Every colour is
  locked while the car's neon unlock is below 0.
- **Dials** (`hudcolourmenu`): the cardefs' dial colours, previewed on the
  dial mock-up only (panels in the first colour, readouts in the second;
  MPH or KPH as the options say); $100.
- **ICE** (`icemenu`): KENWOOD's units then ALPINE's, the highlighted
  one's logo, name and COST; nothing shows on the car.
- **Horns** (`hornmenu`): six; the highlighted one sounds (`carhorn<n>`,
  the last one stopped); $399.

- **Vinyls 1..14** go through the colour chart (DECAL_COLOUR_CHART, its
  X / Y labels) before they are bought: SELECT on one opens the chart
  over the list (the fitted one too: a new colour costs its price again;
  the same colour, "You already have this mod"); BACK closes the chart,
  the colour as it was.
- **Tints** (`tintsmenu`): the slider, light to dark, the glass with it;
  $299; SELECT unmoved goes back free.
- **Sponsor decals** (`sponsordecalmenu`, free): REMOVE and COLOR when
  shown, SHOW when not; SHOW and COLOR go to the colour chart for their
  colour (the cursor on the pearlescent colour), SELECT keeping it and
  going back to STYLING.

The car is rebuilt in the garage for each preview, at most ten times a
second (the port; the chart's cursor moves every 0.03 s). The neon shows
as the garage's `gen_neon` mesh under the car (effects.md, "Car shadow and
neon"). The sponsor decals show on the car as its stickers (car-defs.md,
"Sponsor stickers"). Open: the highlighted dial swatch
(`ui_dial_choose`, not in the game files; the port draws the item's own
picture).

## Paint

CUSTOMIZE's PAINT (`colourmenu`) starts a visit: the colours as they are
kept to go back to, no bill. Its layers: BASE COLOR, METALLIC COLOR,
PEARLESCENT COLOR, and WHEEL COLOR on a custom rim. The PRICE box shows
the bill with the highlighted layer's fee while that layer is not in it
yet (base $1,000, metallic $3,000, pearlescent $5,000), or $1,000 for the
rim colour. Metallic needs the car's paint unlock at 0 or more, pearlescent
1 or more (LOCKED shown, SELECT plays NO). SELECT with less money than the
price: INSUFFICIENT CASH. A layer opens the colour chart (`colourchoose`),
its cursor on the layer's colour; the colour under the cursor goes on the
car: the base also sets the pearlescent colour, and the metallic one to
black until a metallic or pearlescent colour has been chosen this visit.
SELECT on the base adds its fee to the bill (once a visit) and goes back;
on metallic or pearlescent, the shine next (`colourfocus`: INTENSITY, the
slider, metallic shine 0..1, pearlescent 0..0.2), whose SELECT adds that
layer's fee (once) and goes back to the layers — but with no more money
than the price shown it is billed as a base change and the shine is
skipped. BACK on the chart puts the layer (and the shines) back.

With a bill, BUY PAINT (SELECT2) asks "CONFIRM NEW CAR COLOR / $bill /
ARE YOU SURE?" and YES pays it, whatever the money (it stops at 0; the
car's investment and the car spending too), back to CUSTOMIZE. BACK with a
bill asks "LOSE PAINT CHANGES?": YES puts the colours at PAINT back (not
the shines). WHEEL COLOR (`wheelcolourmenu`): the cardefs' rim colours,
each previewed on the rims; $500 (asked; money at least that); BACK puts
back the colour numbered at the open, the third when the rim had none
(coloured, free).

## The crew's scheme

A car's CREW CAR SCHEME (`schememenu`, over its menu): SAVE AS CREW'S
SCHEME keeps the car's look (as it was when the screen opened) as the
crew's, the profile's (`settings.dat`, [saves.md](saves.md)), free: "SAVE
THIS SCHEME. YOUR EXISTING CREW SCHEME WILL BE OVERWRITTEN!" (1916), or
"THIS SCHEME IS ALREADY SAVED" (1919). APPLY SCHEME TO CAR puts the crew's
look on the car while it is highlighted (the PROTO decal only on a
prototype); its SELECT asks "APPLY YOUR CREW'S SCHEME TO THIS CAR." (1917)
with the cost of what differs: base $1,000, metallic $3,000 (a scheme
metallic with all three channels lit), pearlescent $5,000 (one other than
the scheme's base), rim colour $500, tint $299, a rim its price, a decal
$2,000; the dials, sponsor decals, colours, neon and shine are free. It
needs more money than that (else the cost and INSUFFICIENT CASH, NO); YES
pays (not counted in the car's investment) and the car keeps the look.
"THIS SCHEME IS ALREADY APPLIED" (1920) when nothing differs (a crew PROTO
decal matching any). Before either, the scheme's tint and shines within
0.05 of the car's are taken as the car's. BACK puts the car's own look
back. The scheme's other readers (crew races?) are **Open**. A new
profile's scheme: white base and pearl, black metallic, shines 0.5 and
0.1, the rest unset ([saves.md](saves.md#settingsdat)). A profile Engstrom
made before it wrote `settings.dat` keeps it in its `profile.toml`
(`crew-scheme`).

## Dynamometer

A car's DYNAMOMETER (`car_rolling`, a screen of its own; shut while the car
needs repair; free) puts the garage car, as its record has it (parts,
chip, gears), on rollers in `rollingarage` (light `rolling`), the camera
orbiting it as in the garage, the menu music off and the soundtrack at a
quarter of MUSIC (back to MUSIC as it closes). "START DYNO TEST"
(97): the brake on. OK: the live panel (speed, power, torque, rpm and
gear, each with its top) and "INITIALIZING" (98): a second of full
throttle in neutral, three idling; then third gear (WARNING) and
"ANALYZING" (99): full throttle, up a gear the first time the engine
passes 97 % of the torque curve's top, then after 2 s above it in each
gear; 2 s above it in top gear (WARNING) and "RUN COMPLETE" (100): the
brake at 0.512 until below 10 m/s; then the results (WARNING, "EXIT DYNO",
101): MAX POWER at its rpm, MAX TORQUE, MAX SPEED, the car's last run
beside them in salmon ("---" before the first, LAST RUN, 1600), and the
torque and power curves. OK or BACK (BACK at any time) goes back to a fresh
car's menu. The car is held where it stands (its x and z, upright, not
turning) while its speed builds as if it drove; the readouts: speed in
mph (× 2.235) or km/h (× 3.6), torque the engine's × 0.29 lb·ft (× 1.335818
more for N·m) plus a draw of −2..1, power = torque × rad/s × 0.00048103448,
its rpm with a draw of −5..4; the curves sampled in third gear each 74.62
rpm with ASR off (each sample a draw of −3..2 more); the draws are the
game's rand() (the career's sequence). The run's tops become the car's
last run (saved with it, in the units shown). Traction control (ASR) is on
throughout, and the car has no air drag (its DragCoefficient is 0 on the
rollers, against 1.55 in a race; read live): a stock CR-X's run goes 3rd
to 5th in about 30 s (152 bhp at 7498 rpm, 124 lb·ft, 151 mph). Each 1/60 s frame runs one
physics step (the port's tick; the game steps once per drawn frame).
**Open:** a car that never passes 97 % in a gear never ends its run (the
game's rule: BACK leaves); whether a car's airfoils lose their drag on the
rollers too (the CR-X has none); where the game puts the rollers (it takes a
length of the car's dynamics off the wheels' places); which wheel turns
them. The readouts truncate: the game's start sets the main thread's
rounding toward zero, which every float-to-integer conversion there follows.

The engine sounds throughout, as in a race (its bank, the `b` one with an
exhaust fitted; the player's own blend), heard from the dyno's camera at
its full volume, times the SFX option; it stops as the screen is left.
**Open:** the dyno's 3D sound settings (its own listener object), so the
port leaves out the distance and DirectSound's own fade.

The curves (the game's StatGraph): 1-pixel lines in 640 × 480 units from
(130, 342), a sample each 2 across, up by the value × 136 / (the run's top
× 1.2); torque (78, 172, 212), power (255, 255, 0) (not its key's colour);
under each segment whose end is not 0 a black copy (+3, +2); samples never
written are 0, so each curve falls to the baseline after its last. They
unroll one sample a frame. A faint white baseline (alpha 0x80) runs from
(130, 342) to (2 × the sample count, 342) in the screen's own pixels, not
scaled (**Open:** how it shows in the game).

## Test drive

A car's TEST DRIVE (undamaged and serviced: the item is shut otherwise):
alone on Speedway_R1 in Angel SuperSpeedway, morning, dry, laps without end
(99,999), the track's intro first, the solo run's HUD (`hud_solo`); the
pause menu has no RESTART and its ABANDON RACE asks only "QUIT RACE? / ARE
YOU SURE?", the one way out. Nothing is paid, won or recorded (no results,
no respect, no day passes). Then the garage on the same car, BACK reading
CAREER MENU, its leave going to the hub and saving (the money is left
unmarked). The car keeps the drive's tyre wear and the nitro it used;
its brakes do not wear on it ([car-dynamics.md](car-dynamics.md#wear)).
**Open:** damage on the drive; that the drive runs on the garage's own
record (probable).

### The cut scene

Before the drive, `cmscutscene`: "SUPER SPEEDWAY GARAGE", the
`outsidegarage` model (at (0, 52, 0) cm) under the `showroom` atmosphere,
CONTINUE and BACK. It is black as it opens. Three camera shots, each
running down its own timer and ending once it drops below 0:

| Shot | Camera from (cm), moving | Looking at | Length |
|---|---|---|---|
| 1 | (−3800, 150, 3000), x + 450 a second | (0, 0, 0) | 5 s |
| 2 | (600, 70, 250), x − 25 a second | (0, 50, 100) | 5 s |
| 3 | (250, 75, 700), z + 150 a second | (0, 0, 0) | 8 s |

Over a shot's last second (its timer below 1) the screen darkens (the
black at 1 − the time left); otherwise the black clears by the time passed, so each shot comes in
from black over a second. The third starts black. After it (18 s in all)
the drive starts by itself. CONTINUE in the first two shots ends the shot
(and moves every car on to its next pedal state); in the third it starts
the drive at once. BACK goes back to the garage.

**The cars**: as the game's code reads, the garage cars that could enter
the last event travelled to (most powerful first; kept only for the
session; **Open**, as a call in the drive's setup is not read), built as
for a race, in places (0, 1, 400), (825, 1, 400), (825, 1, −200), (0, 1,
−200) cm, all 300 cm further back (−z) when fewer than 3, facing +z. The
scene has room for four, and the game does not cap the list (with five or
more it writes past its room: **Open** what happens; the port shows the
first four). Each car has a timer, its place + 7 s, then a pedal script,
the next state when the timer drops below 0:

| State | Pedals | Length |
|---|---|---|
| 0 | brake | until its timer |
| 1 | brake and full throttle, in neutral | 1 s |
| 2 | brake | 1 s |
| 3 | none, in neutral; its speed ahead set to a ramp from 0 growing 1 m/s a second | 0.4 s |
| 4 | throttle the timer squared (1 from 1 s up), in neutral, the speed as the ramp | 0.2 s |
| 5 | automatic gearbox, throttle 0.25, straight | 1 s |
| 6 | throttle 0.16 | 0.5 s |
| 7 on | full throttle, straight | 10 s, then on |

Each frame, for each car in turn its pedals are set, then every car's
physics is stepped by the frame time kept within 0.016..0.02 s, × 0.75. So
with n cars each car moves n steps a frame: at 60 frames a second, 0.0125 ×
n seconds of motion. The brakes do not wear (as on the drive). The first
car's engine is heard, at full level until it drives off (state 7), then
0.3. The port runs the frames on its 1/60 s steps and does not change the
music (the game lowers the menu music to a quarter, which does not play in
the workshop).

**Open:** which cars it shows when no event has been travelled to since the
career was loaded (the game's list is then empty, and its code reads a car
that is not there; the port shows the car to be driven); the other cars'
engines (the port: the first's alone, not placed in 3D); whether the cars
wear their tyres; the sky (the port draws none).

## Car spec

CAR SPEC (`car_stats2` from a car's menu, `car_stats2purple` elsewhere: the
same screen in green or pink) opens on top of the screen that asked. Its
car: from the car collection, the race's car choice (the highlighted car,
once the turntable shows it; CLICK alone on GO) and a car's menu, the
player's own car; from the grid walk's CHECK CAR the rival leader's car,
and from the results' VIEW WINNING CAR (shown when the race has a winner)
the winner's: another car.

- **Data**: VALUE (the sell value), TOTAL SPENT and TOTAL WINNINGS (what
  the car has cost and won, "NA" (432) when nothing), CAR (its name), BHP
  (truncated), CLASS ("1".."8").
- **Performance mods**, a column each: induction, suspension, exhaust,
  brakes, tyres, turbo, nitro (the wheels sit in the styling row), four
  levels bottom to top. The fitted part's level is MOD APPLIED; the other
  levels are MOD LOCKED, except, for the player's car, those up to the
  car's unlocked level, and for another car all of them: MOD AVAILABLE.
- **Styling mods**, one icon each: front bumper, bonnet, skirts, rear
  bumper, spoiler, neon: applied when a custom part is fitted, else
  available (locked for the player's car without the unlock). A slot the car
  has no choices for (no list, or only its standard part) is greyed and its
  icon hidden. Paint: metallic and pearl, applied when that colour differs
  from the base, locked past the car's paint unlock.
- The available icons pulse for the player's car: alpha (sin t + 1) / 2, t
  rising 8 a second and starting again past 6.282 (it runs on between
  visits).
- **TOGGLE LOGOS** (the second select, the player's car only) lays the
  makers' logos over the styling row (`car_StatsLogos`): each fitted
  performance part's maker (`ui_<maker>_on`), or STOCK. Another car's view
  shows them at once, with no toggle.
- **BACK** closes it (and the logos). CLICK on TOGGLE LOGOS and BACK.

**Open:** the neon's list of choices (taken as there being some). The game
also writes the two paint flags into the car's record as it draws them.

## Unlocks

Per car of the car table, the player holds: each performance category's
highest part level unlocked, each visual slot's highest index unlocked,
the paint unlocked (metallic from 0, pearl from 1), and a place in the
**unlock table** (`config/career.toml`: entries of slot, level and kind:
performance category, visual slot or paint). Giving a car *n* unlocks walks
the table from its place: each entry that raises something counts one
(a visual entry for slot 0 also raises slots 1 and 4 without counting),
until *n* are given or the table ends.

A new career gives every car nine: suspension, exhaust, induction, brakes,
tyres and wheels at Street, neon, metallic and pearl paint, spoilers up to
4.

## Crew mates

Each day, for each mate 1..3 not yet joined, while the player has fewer
than 4: if the respect of the mate's crew is **above** its threshold, the
mate's counter grows; when it passes 5·i + 30 (i the mate's number), the
mate calls ("Let driver join crew?") and every mate's counter restarts at 0.
Counters start at 100, so the first call comes on the first day the
respect is high enough. Joined mates count the days since their last race.

With the shipped file: Vito when Urban Maulerz' respect is over 650, Amber
when A.W.B's is over 350, Chief when the Vixens' is over 400.

Joining: the mate takes the next slot in the player's crew (their short
name in the crew's driver slots); no wage, no share; mates never leave.

## The screens

**CAREER** (the main menu's `CMSHub` action): when the profile's career
has finished its intro, `cmsnewcont` offers CONTINUE GAME (the hub) and NEW
GAME ("CURRENT GAME WILL BE LOST" / "ARE YOU SURE?", game text 42 and 86;
YES starts a new career, then `careerload` and T.K.'s scene, without the
opening below). Otherwise a new career starts with **the opening**, then
`careerload` ("PLEASE WAIT" for three frames) and T.K.'s challenge
(`character`, "Side bets"). A career whose intro is not over (saved after the
intro race, before the first visit to the dealership or the workshop) is
begun again in the same way (the game keys this on the save's first value).

**The opening** (`DemoFlyby`) is not a movie and not a camera path: it is the
race list's city map (`Angel_City`, lit by `atmospheres\map.atm`, no route
on it) seen from 240000 cm out at pitch -0.4 about the Engstrom District's
point (192384, 0, -293442), zoom 1.0, turning by itself at 0.1 radians a
second; no input moves it. Its yaw starts at 0 and goes on from where it was
when the opening is seen again (the game keeps the window). Over the map a
black box covers the screen; then the screen's frames, logo and " ANGEL
CITY" (fading in over 2 s after 1 s). The menu music plays at a fifth of its
level. In order:

1. the black box clears over 1 s;
2. the narrator's line (the UI speech bank's `narrDemo`, 29.0 s in English);
3. when it ends, the box darkens again over 1 s, and the opening is over
   (about 31 s in all).

SELECT ends it at once (CLICK, no fade); BACK does nothing. When the line
cannot play (speech off, not in the bank) the box darkens again at once: the
opening lasts about 2 s. As it ends the narration stops and the music comes
back to its level.

**The hub** (`cmsmainmenu`): GO RACE (the calendar), ADVICE, WORKSHOP (only
with cars in the garage), RESPECT, STATS, CREW, MOBILE PHONE, DEALERSHIP.
Its header shows the money and today's date. As it opens, in order:

1. **The bail-out**: no cars and less than 30000 money → the money is made
   30000 and one of four notices (game text 1955 + `rand() & 3`) is shown.
2. **The free repair** (with cars): a car is *fit* when it has no body
   damage, its tyre and brake wear are at most 0.1 and its nitro tank is full
   (or it has no nitro). A fit car, or one whose repair the money is above,
   stops the check. When no car passes, one of four notices (1960 +
   `rand() & 3`) and every car is repaired for free.

BACK asks "Save and exit career mode?" (1544; "Leave career mode?", 1607,
when autosave is off: the port's is always on); YES saves the career and
goes to the main menu.

**The header** (the hub, the calendar and the other career screens):
`CASH` is the money with thousands separated by `,` (`.` in French and
Italian), `$` first (last in French: "5.000 $"); `DATE` is the day of the
month with its suffix (game text 37..40: st, nd, rd, th; 11..14 th; French
"1er", Italian a suffix on the 1st only, Spanish " de "), a space and the
month (128 + month of the year): "2nd JANUARY".

**The calendar** (`cmscalendar`): five weeks of day buttons `D<c>-<r>`,
column 0 under SUN, starting at the week of today (days since the career
began, rounded down to 7; the view keeps its week between visits). Each
cell's caption is its day of the month (the numbers run on across months);
its text is white in odd months, light blue (`0xfa9bd0e2`) in even ones; its
box `0x329bd0e2`; past days dark grey on black; a cell with an event takes
the event's colour: white when the player's crew attends, else green (can
race), yellow (bet only: entry reasons 0, 1, 4, 7) or dark red (no entry);
today is blue (`0x9b00b4ff`), over any of those. UP on the first row moves
the view a week back (not before today's week), DOWN on the last a week on
(up to 25 days past today); a past day below the first row moves the view a
week on by itself. `MONTH_YEAR` names the focused cell's month and "YEAR n".
The highlight box `SELECT` eases 0.21 of the way to the focused cell each
1/60 s (jumping across the week's edge) and blinks (a triangle wave of 0.5
s).

The focused cell's event shows its **flyer** and its host's **crew
panel**; a free day after today, while the player hosts no open event and no
special event is open, offers HOST ("HOST YOUR OWN CUSTOM EVENT ON THIS
DAY.", 1918). KEY opens the calendar key (`cmscalendarhelp`, closed by
SELECT only); SKIP DAY passes a day, unless today holds an open special
event ("You are trying to skip past a special event in the calendar.",
603); OK on an event the player can go to asks "GO TO EVENT?" (1921), unless
a special event comes before it (603). YES walks the clock to its date and
opens the meeting.

**The flyer**: the picture by the host crew (`ui_flyer_UrbanMaulerz`,
`_AWB`, `_Vixens`, `_WildCats`, `_OmegaTau`, `_UrbanChaos`, `_Lords`,
`_Legion`; the player's own: `ui_flyer_player1..3` by crew logo), replaced
for a parts prize (`ui_flyer_PartSponsor`, with the part's picture), a pink
slip (`ui_flyer_PinkSlip`, "PINK SLIP RACE"), a car criterion
(`ui_flyer_CarSponsor` with the country's flag, the make's logo, or the
model's make and name) and a prototype event (`ui_flyer_Prototype`,
"PROTOTYPE RACE", "Prototype Cars Only"), the last of those winning. Then the
race type (147 + type), the power range of the class ("200-299 bhp"), the
class ("1".."8", "Any"), a team race's line (491 + drivers), the laps and
length ("Laps 3 (12.0km)"; a sprint or point-to-point only the length; a
Show Off "Perform flashy moves and tricks!") and the fee ("Free" or money).
Its texts take the host crew's colour (`cmsflyers.txt` FontColour), grey for
pink slips and challenges, white with a parts prize or criterion, red for a
prototype. When the player can only watch: "ATTEND ONLY" lines (1880 +
reason; money: "INSUFFICIENT CASH  ATTEND ONLY"; no car: what car is
needed, 1966 / 1965 / 1935 + class) in yellow; when they cannot go: the
reason (NO CAR, INSUFFICIENT RESPECT with the host's "IMPROVE YOUR …"
line, EVENT FINISHED) in red.

**The crew panel**: the leader's picture (`ui_leader_*`), the crew's first
short name, its name, its district (the district of its first circuit,
575 + number), what it respects most (its largest RespectFactor, Damage
aside: 297 + category) and its respect on a meter full at 1500.

**Body damage** (the free repair, the repair cost): the mean, over the
car's damaged cells, of their damage × 0.05, at most 1; a saved cell keeps
its damage × 12.75 as a byte. **Open:** which cells count once a car is
read from a save (the port counts the non-zero ones).

### After the results

CONTINUE on the results closes the event; with a side bet or pink slip the
leader's scene after the race comes first. Then, in turn:

1. **The race summary** (`CMSMeetingSummary`, "RACE SUMMARY"), when there
   are awards: one at a time, NEXT for the next (no BACK). A prototype
   part: "WON PROTOTYPE PART" (537), the maker's logo (`UI_<maker>_ON`) and
   the part's kind (`ui_backbox_on`, `ui_nitro_on`, `ui_turbo_on`,
   `ui_wheel_on`, `ui_brake_on`, `ui_tyre_on`, `ui_ice_on`,
   `ui_airfilter_on`, `ui_gears_on`, else `ui_suspension_on`), the make and
   car; mods unlocked: "UNLOCKED NEW MODS" (1788), the make's logo,
   "Unlocked mods for <make> <car>" (1789); a crew challenge won (538, 539,
   the crew's logo and leader); a crew mate's skill up or down (540 / 541,
   the mate's portrait, its name + 307 / 310).
2. **The respect update** (`CMSRespectChanges`, "RESPECT UPDATE"), when
   there are respect notes: every crew's leader photo, meter (respect /
   1500) and value;
   the RESPECT icon blinks for 2 s (SELECT skips it), then each crew's
   changes leave the icon as two chips (its damage decrease, and the rest;
   a chip no note set has no text),
   0.2 s apart by crew and 0.1 s by chip, flying 1 s to the crew, the
   counter running down the total as each leaves. Then each note in turn:
   the other crews dimmed, its kind blinking for 0.75 s ("RESPECT
   INCREASE" green, "RESPECT DECREASE" red, "GAINED PRIVILEGE", "LOST
   PRIVILEGE" with the right's title and threshold blinking), the crew's
   name + the reason (277 + category up, 287 + category down, 269 + right
   gained, 273 + right lost); after 0.5 s (1.5 s for a right) the change
   counts into the crew's value 6 % of the rest a frame. NEXT goes to the
   next note (the crew snaps to its new value), SKIP ALL applies them all.
   The crew's leader speaks as each note shows (the UI speech bank,
   entry (crew − 1) × 33 + b): respect up `_GainRespect` (b 30; a circuit
   only for crew 1), down `_LoseRespect` (31; a circuit only for crew 1),
   damage `_Damage` (32), a right gained `re_<leader>_01..04` (22..25), lost
   `_05..08` (26..29); the last note stops it (**Open:** the player's own
   crew, which the game would read before the bank). The music plays
   at a quarter of its volume on both screens.
3. Then the career is saved (the game's autosave), the money is marked
   ("Saving"), and the next screen is the first of:
   - the intro still running: the dealership;
   - a pink slip lost since the calendar last opened: the hub;
   - the race watched, not entered: the hub;
   - else the garage (`carsel`) on the car raced: the player's car on the
     grid, else the crew's first, else the garage's first.
   Back in the career from a race (until the hub opens), the garage's BACK
   reads CAREER MENU (1970) and leaving goes to the hub. **Open:** a lost
   pink slip with no summary or respect notes, which the game sends to
   the garage on the car it is about to hand over (the port: the hub).

A respect change outside a race (a bet, leaving an event) shows its popup
(`CMSRespectMsg`): "RESPECT INCREASE" / "RESPECT DECREASE" (533 / 534),
the crew's logo and leader, the comment, the meter and value; after 1.5 s
the change counts in, 10 a frame while more than 50 is left, else 0.5,
the change shown running down to 0; 2.5 s later it closes itself (its out
transitions 0.75 s before). SELECT or BACK close it once counted.

## The end of the career

Each time the calendar opens: when every rival's respect is at least 1000
and all 24 crew challenges are won, once: the message "Career 100%
complete" (game text 1939), every car's unlocks raised to 3, and the
Extreme Nitrous arcade series opens (shown, its races 1–4 unlocked; saved
with the arcade progress). The career then goes on; there is no
game over. The progress shown is the sum over the rivals of min(respect,
1000) + 40 per won challenge, divided by 8960 (at most 0.99 until
complete).

**Open** (to be settled by live reads): the rival crews 7 and 8's names in
`WillAttendAt`; the class of a country criterion; the parts-prize car; the
prototype entry tests; the intro event's class; whether a race passes a
day; that a car's country and make (the criteria and CarPref, saved as
numbers) are its cardefs `MANUFACTURER` line's two words looked up in the
game's lists (`config/career.toml`), as the names suggest.
