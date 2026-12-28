# The LAN game (network)

The PC game's MULTIPLAY plays over the local network: one machine hosts, the
others find it with a broadcast search and join. This page is the wire
protocol, so that Engstrom machines and the original game can race each
other. It was read from the game's code; what is not proven is marked
**Open**. Online play went through GameSpy, whose servers are gone (see
the roadmap).

The first half is the transport (sockets, scrambling, search, join,
reliable delivery, keep-alive); the second, the session carried on it (the
players, the lobby, the cars, the race).

## Sockets

Every machine opens two UDP sockets on all its IPv4 addresses (0.0.0.0),
both non-blocking:

| Port | Use | Broadcast |
|---|---|---|
| 8666 | the LAN search and its reply only | yes |
| 8667 | everything else | no |

So one machine runs one LAN game: the ports are fixed. The game polls both
sockets up to 30 times per frame. There is no IPv6.

## Scrambling

Every datagram on port 8667 is XORed with a key stream, from byte 0 (the
type byte too) to its end. The stream restarts for every datagram:

```
x = 1234
for each byte:  x = x * 0xb275d + 0x269ec3 (mod 2^32);  byte ^= x & 0xff
```

Only the low byte of `x` is used, so the stream can be computed in 8 bits
too. It starts `0d 7c cf f6 21 c0 83 5a 75 44 77 fe 09 08 ab e2`. A
receiver unscrambles the whole datagram before reading anything; the
tables below give the bytes before scrambling.

The search and its reply on port 8666 are **not** scrambled.

## Datagrams on port 8667

There is no common header: no session id, no sender id, no version. Byte 0
is the type. The **sender is known only by the datagram's source address
and port**; a session message from an address that is not one of the
session's machines is dropped.

Types 0xd2 to 0xdf are the transport's own; every other type is a session
message (a later section). Integers are little-endian. "Unused" bytes are
never written by the game (leftover memory); send zeros, ignore them on
receipt.

### Unreliable and reliable

An unreliable message is sent as it is: the datagram is the message. A
reliable one is wrapped:

| Offset | Size | Meaning |
|---|---|---|
| 0 | 1 | 0xd5 |
| 1 | 3 | unused |
| 4 | 4 | sequence number |
| 8 | n | the message (any type, transport or session) |
| 8+n | 3 | unused, counted in the length |

The datagram is `n + 11` bytes, scrambled once as a whole. One message per
datagram, never batched; a message "to everyone" is a separate datagram,
with its own sequence number, to each machine.

- **Sequence numbers**: one counter per machine for everything it sends
  reliably, starting at a random value, plus one per message.
- **Ack** (0xd4, below): sent back for **every** copy received, duplicates
  too, before anything else.
- **Duplicates**: a receiver remembers each (sequence, sender address and
  port) for 10 s and drops a copy it has seen; after 10 s it would deliver
  it again.
- **Resend**: a message not acked is sent again every 2 s, the same bytes;
  after 30 resends (31 sends, about a minute) it is dropped without notice.
  An ack frees every pending message with that sequence number, whoever it
  came from.
- **No ordering**: messages are handled as they arrive.
- When the game's 8 KB send pool is full, it sends the message unreliably
  instead, without notice. (Engstrom keeps no such limit.)

### The transport's packets

| Type | Size | Sent | Meaning |
|---|---|---|---|
| 0xd4 | 8 | unreliable, to the sender of the 0xd5 | ack: `[4]` the sequence number acked |
| 0xd5 | n+11 | | the reliable wrapper (above) |
| 0xd6 | 8 | unreliable, to the sender of the 0xd7 | ping answer: `[4]` the ping's number |
| 0xd7 | 8 | unreliable, to every machine | ping: `[4]` a number, one more each ping |
| 0xd8 | 1 | unreliable, to every machine | keep-alive |
| 0xd9 | 1 | unreliable, to every machine | leaving the game |
| 0xda | 1 | reliable, to the joiner | join refused |
| 0xdb | 8 | reliable, to the host | join request: `[4]` the joining machine's players |
| 0xdf | 0x1c | reliable | a machine of the game: `[4]` its id, `[8]` its players, `[0xc]` its address (below) |

The game writes the ack, the ping answer and one session message (the
start-clock request) already scrambled instead of going through its usual
send; on the wire they are ordinary scrambled datagrams.

**Pings**: a machine sends 0xd7 every 5 s to every machine and keeps the
last four round trips of each. **Open:** nothing in the game was found to
turn pings on, so they may never be sent; a machine must still answer one.

Types 0xd2 and 0xd3 have no use in a LAN game that was found (0xd2 belongs
to the online game's matchmaking). Type 0xde is not a wire packet: the game
uses it internally for "a machine left".

### Addresses inside packets

An address (in 0xdf here, and 0xdc on port 8666) is Winsock's 16-byte IPv4
`sockaddr_in`, whatever the machine:

| Offset | Size | Meaning |
|---|---|---|
| 0 | 2 | 2 (IPv4), little-endian |
| 2 | 2 | port, **big-endian** |
| 4 | 4 | IPv4 address, network order |
| 8 | 8 | zeros |

Only the address and port are ever compared.

## Search (port 8666)

The searcher broadcasts to 255.255.255.255:8666, once a second while the
search window is open, the same random nonce each time:

**0xdd search**, 9 bytes: `[0]` 0xdd, `[1]` 8-byte nonce.

A host answers every search, **broadcasting** its reply to
255.255.255.255:8666 (not sending it to the searcher):

**0xdc reply**, 100 bytes:

| Offset | Size | Meaning |
|---|---|---|
| 0 | 1 | 0xdc |
| 1 | 8 | the search's nonce |
| 9 | 3 | unused (zeros) |
| 0xc | 0x40 | the game's name: UTF-16LE, at most 31 characters, terminated by a 0; what follows the terminator is unspecified |
| 0x4c | 4 | players in the game now |
| 0x50 | 4 | most players (6 in a LAN game) |
| 0x54 | 16 | the host's address, port 8667 |

A searcher keeps the replies carrying its own nonce, one game per host
address (a newer reply updates it), and drops a game not heard from for
4 s. No length is checked and players are not compared with the most, so
a full game is still listed.

**The host's address.** The game fills it with the first address its own
machine name resolves to, and a searcher joins exactly that address: the
reply is read without its source. On a machine with several network
adapters (virtual ones too) the first may not be the one the others reach,
and then joining fails. Engstrom stays compatible but avoids this:

- as a host, it writes the address it would send from to reach the
  searcher (the source of the search tells it which network), and sends
  the reply to the searcher as well as broadcasting it (a broadcast leaves
  by one adapter only);
- as a searcher, it joins the source address of the reply, with the
  port written inside it.

**The PS5** refuses a title the game's two ports, so there Engstrom listens
for searches on 3658 and plays on any free port (the reply names it, and
every machine answers the port it was reached from). Every Engstrom sends its
searches to 3658 as well as 8666. The original game does neither: it and a
PS5 do not see each other's games. An Engstrom from before 0.2.5 does not see
a PS5's either, but a PS5 can join its.

**Open:** whether the game's host stops answering searches once its race
has started (nothing found that stops it).

## Join

1. The joiner sends **0xdb** (reliable) to the host's address, with its
   number of local players. (**Open:** whether the LAN game ever has more
   than one player on a machine.)
2. The host counts players: if its total plus the joiner's would pass the
   most (6), it answers **0xda** (reliable), the only reason to refuse. A
   joiner that hears nothing for 15 s gives up.
3. Otherwise the host gives the joiner an id (from its sequence counter)
   and sends the joiner **0xdf** for itself, id 0, its players and address.
   This 0xdf with id 0 is the acceptance: there is no other.
4. The host then sends each older machine a 0xdf for the new one (with the
   joiner's source address), and the new one a 0xdf for each older machine.
   Every machine talks to every other directly from then on.
5. A machine receiving a 0xdf adds that machine (a machine already known at
   that address is replaced). Nobody checks who sent it.

The host is id 0 to everyone; a machine is never told its own id. There is
no version, name or race-state check at this level.

## Staying in touch

- **Keep-alive**: every machine in a game sends 0xd8 to every other every
  1.5 s. Only 0xd8 counts as hearing from a machine.
- **Gone**: a machine not heard from for 25 s is dropped ("timed out"). A
  machine leaving cleanly sends 0xd9 to all, and is dropped at once.
- When the host is dropped, the game is over for everyone else (the
  session reports "host left" or "host timed out").
- A frame longer than 2 s (loading) does not count towards these silences
  or the search's 4 s: they restart from zero.
- When sending has failed for 3 s in a row, the game reports the network
  as lost.

## Timers

| What | Time |
|---|---|
| search repeated | 1 s |
| a found game dropped | 4 s unheard |
| join given up | 15 s |
| keep-alive | 1.5 s |
| a machine dropped | 25 s unheard |
| reliable resend | 2 s, 30 times |
| duplicates remembered | 10 s |
| ping | 5 s (if on at all, see above) |
| a frame that resets the silences | over 2 s |
| network lost | 3 s of failing sends |

These run on real time, not frames.

# The session

Everything below travels as the transport's session messages: byte 0 is
the id (0x00 to 0x1b), the rest its fields. "Reliable" means sent in the
0xd5 wrapper. Ids 0x0d, 0x16 and 0x1c to 0xd1 are ignored by the game, so
a newer program can add messages there without the original acting on
them (another rewrite already uses 0x30 and 0x31).

## Players

A machine has one or more players. A player is named by **(machine,
index)**: the machine as the receiver knows it (the host is machine 0) and
the player's index on its own machine (0 for the first). A player's state,
kept by every machine for every player:

| Value | Meaning | Kept current by |
|---|---|---|
| name | up to 26 characters | player info (0x01), the roster |
| car | the car block (below) | 0x02, 0x0b, the roster |
| not racing | 1 outside a race, and for those left out of it | the roster (0 for each listed player); 1 again at every stage change |
| ready | the car is chosen | 0x0b |
| grid slot | the start position, 0 first | the roster |
| race distance | how far along the route, rounded (**Open:** its unit) | the car state (0x14) |
| finished, race time, best lap | at the finish | 0x13 |
| place | 1 first | 0x17 (the host, for the receiver's own players only) |
| gone | left during the race | a machine leaving |
| points | the lobby's points, 10/6/4/3/1 a race | 0x1b, and each machine adds them itself at the race's end |
| races | races run | each machine counts; player info (0x01) is the only message that carries it |
| Show Off score | | 0x19 |
| timed out | gone by time-out (1) or cleanly (0) | a machine leaving |

When a machine joins, every machine creates its players (the count is in
the transport's 0xdf) and asks for each one's details: **0x00** to the
player's machine every 2 s until the **0x01** answer comes. The host, on
that answer, sends the newcomer the session's state (**0x0a**), or, when a
race is under way, the roster (**0x0e**) as to a spectator. Every machine
also sends the newcomer **0x02** with its first player's car.

## Messages

| Id | Size | Reliable | Fields | Sent by, when | Effect |
|---|---|---|---|---|---|
| 0x00 | 8 | yes | `[4]` index | anyone, every 2 s, until it has the player's info | answered with 0x01 |
| 0x01 | 0xdc | (**Open**) | player info, below | the player's machine | the player's name and values, taken **once** |
| 0x02 | 0x7c | yes | `[4]` index, `[8]` car block | a player choosing a car, to all; and to a newcomer | the player's car |
| 0x03 | 0x21 | yes | `[1]` district key, 32 bytes | host, setting up | the district |
| 0x04 | 0x21 | yes | `[1]` route key, 32 bytes | host | the route |
| 0x05 | 8 | yes | `[4]` laps | host; also on reaching the car choice with a point-to-point route: 1 | the laps |
| 0x06 | 8 | yes | `[4]` time of day | host | |
| 0x07 | 8 | yes | `[4]` weather (1 clear, 2 wet) | host | |
| 0x08 | 8 | yes | `[4]` the car group (0..7; the game's code calls it the race type, and online it can be one, but on LAN it goes to the car group the car screens list) | host, choosing the group | |
| 0x09 | 8 | yes | `[4]` time limit, minutes (1, 3 or 5) | host | |
| 0x0a | 0x60 | yes | the session state, below | host, at each stage change, to all; to a newcomer | applied only when its sequence is newer than the last one seen |
| 0x0b | 0x80 | yes | `[4]` index, `[8]` ready, `[0xc]` car block | a player turning ready or not, again every 2 s at the car choice | ready; the car when ready; a host player's ready starts the 30 s count |
| 0x0c | 0x10 | | voice (online) | | |
| 0x0e | 0x444 | yes | the roster, below | host, at the launch, to each machine; to a newcomer during a race | the race's players, grid and set-up; loading starts |
| 0x0f | 1 | yes | | a client, on its first race frame, **to the host only** | that machine is loaded |
| 0x10 | 1 | yes | | host, to all | the start clock (stage 11) |
| 0x11 | 8 | no | `[4]` the asker's clock (float) | a client, every 0.4 s in stage 11, to the host | answered with 0x12 |
| 0x12 | 0xc | no | `[4]` the asker's clock, `[8]` the host's | host | clock = ((clock − asker's) × 0.5 + host's + clock) × 0.5 |
| 0x13 | 0x10 | yes | `[4]` index, `[8]` race time, `[0xc]` best lap (floats) | a player finishing, to all | finished; the race-ends count may start |
| 0x14 | 0x4c | no | `[4]` index, `[8]` the sender's race clock, `[0xc]` car state (below) | each racing player, every 0.1 s (4 players: 0.12, 5: 0.16, 6: 0.2) | the remote car |
| 0x15 | 0xc | no | `[4]` index, `[8]` one byte of loose-part bits | every 5 s in the race | which body parts have come off |
| 0x17 | 0xc | yes | `[4]` index, `[8]` place | host, to a player's machine when its place changes | the place |
| 0x18 | 0xc | yes | `[4]` machine, `[8]` byte index: the new leader | host, to each remote player (twice to a machine with two) | the new-leader notice ("NEW LEADER", english.txt 1633) |
| 0x19 | 0xc | | `[4]` index, `[8]` score | Show Off | |
| 0x1a | 0xc | yes | `[4]` index, `[8]` move | Show Off, a special move | its notice |
| 0x1b | 0xc | yes | `[4]` index, `[8]` points total | team races, Show Off | the points |

A machine that leaves is reported to the session by the transport; during
a race its players are marked gone (and timed out or not), otherwise they
are removed; the gone go at the next stage change.

**Open:** whether 0x01 is sent reliably (the game decides through code we
could not read); 0x0c and 0x19's reliability. Engstrom sends 0x01
reliably: the 0x00 retry heals a loss either way.

### Player info (0x01)

| Offset | Size | Meaning |
|---|---|---|
| 0 | 1 | 0x01 |
| 4 | 4 | index |
| 8 | 28 | name, one byte per character (the low byte of each UTF-16 unit), ending in 0 |
| 0x24 | 13 × 4 | not racing, ready, grid slot, race distance, finished, race time, best lap, place, gone, points, races, Show Off score, timed out |
| 0x58 | 4 | 1 with an online account (0 on a LAN) |
| 0x5c | | online account data |

The game copies the name without a length check; Engstrom writes at most
26 characters.

### The car block (0x74 bytes)

What another machine needs to build a player's car: the career's car
record, minus wear, damage, money and counts ([career.md](career.md)).
Colours are 0xAARRGGBB.

| Offset | Size | Meaning | Default |
|---|---|---|---|
| 0 | 24 | car id, as in `cardefs` (without `_STOCK`, which the receiver adds) | |
| 0x18 | 10 × 1 | visual parts: front bumper, rear bumper, bonnet, spoiler, skirts, headlights, rear lights, wing mirrors, decal, neon (0xff none) | 0xff |
| 0x22 | 10 × 1 | performance parts, one per category (0xff stock) | 0xff |
| 0x2c | 4 | neon colour | 0xffffffff |
| 0x30 | 4 | paint: base | 0xffffffff |
| 0x34 | 4 | paint: metallic | 0xffffffff |
| 0x38 | 4 | paint: pearlescent | 0xffffffff |
| 0x3c | 4 | decal colour | 0xffffffff |
| 0x40 | 4 | sponsor stickers' colour | 0xff000000 |
| 0x44 | 4 | sponsor stickers on | 1 |
| 0x48 | float | metallic shine, 0 to 1 | 0.5 |
| 0x4c | float | pearlescent shine | 0.25 |
| 0x50 | 4 | dial colour 1 | 0xc82627c2 |
| 0x54 | 4 | dial colour 2 | 0xc8a9f0ff |
| 0x58 | 4 | rim colour | 0xffffffff |
| 0x5c | 4 | rim colour chosen (1: use 0x58) | 0 |
| 0x60 | float | window tint, 0 to 1 | 0 |
| 0x64 | float | ride height, 0 to 1 | 0 |
| 0x68 | float | gear ratios slider, 0 to 1 | 0.5 |
| 0x6c | float | chip, 0.95 to 1.05 | 1.0 |
| 0x70 | 4 | horn number | 1 |

A car id the receiver does not know becomes its **first** car. The remote
car is built new, without damage. The performance parts, the gear slider
and the chip are its handling; the rest is its look (and horn).

### The session state (0x0a)

| Offset | Size | Meaning |
|---|---|---|
| 4 | 4 | stage (below) |
| 8 | 4 | sequence, one more each time |
| 0xc | 32 | district key |
| 0x2c | 32 | route key |
| 0x4c | 4 | laps |
| 0x50 | 4 | time of day |
| 0x54 | 4 | weather |
| 0x58 | 4 | race type |
| 0x5c | 4 | time limit |

### The roster (0x0e)

| Offset | Size | Meaning |
|---|---|---|
| 1 | 32 | district key |
| 0x21 | 32 | route key |
| 0x44 | 4 | laps |
| 0x48 | 4 | time of day |
| 0x4c | 4 | weather |
| 0x50 | 4 | race type |
| 0x54 | 4 | time limit |
| 0x58 | 4 | 1: the receiver only watches |
| 0x5c | 4 | n racers, at most 6 |

Then six slots of each, the first n used:

| Offset | Size each | Meaning |
|---|---|---|
| 0x60 | 4 | machine, **as the receiver knows it**: the sender's own players 0, the receiver's own −1, others as the sender knows them |
| 0x78 | 4 | index |
| 0x90 | 26 | name, one byte per character |
| 0x12c | 0x74 | car block |
| 0x3e4 | 4 | gone |
| 0x3fc | 4 | race time |
| 0x414 | 4 | best lap |
| 0x42c | 4 | grid slot |

Machine ids are the host's: it numbers each machine as it joins and tells
everyone that number in the transport's 0xdf, so all machines agree, except
that the host is 0 to the others and a machine does not know its own id.
Hence the host's rewriting of the machine column for each receiver.

### The car state (0x40 bytes, in 0x14)

| Offset | Size | Meaning | Scale |
|---|---|---|---|
| 0 | 3 × float | position | metres |
| 0xc | 3 × s16 | velocity, in the car's frame | × 242.72 (1 = 0.00412 m/s) |
| 0x14 | 4 × float | orientation quaternion | |
| 0x24 | 3 × s16 | angular velocity, car's frame | × 3276.75 |
| 0x2a | 4 × s16 | wheel spin (0 for a missing wheel) | × 131.07 |
| 0x32 | s8 | throttle | × 127 |
| 0x33 | u8 | brake | × 255 |
| 0x34 | u8 | handbrake | × 255 |
| 0x35 | s8 | steering, −1 to 1 | × 127 |
| 0x36 | s16 | engine speed, rad/s | × 41.72 |
| 0x38 | float | race distance | |
| 0x3d | 1 | bits 0-2 gear, 3 clutch in use, 4 put back on the track, 5 paused, 6 horn, 7 nitro | |

The throttle and brake sent are the car's own, already shaped from the
pedal (throttle squared and lowered by traction control, brake cubed). The
game's receiver squares and cubes them again, so another machine's car
drives with roughly the fourth power of its throttle and the ninth of its
brake. Engstrom applies them as sent.

The receiver keeps the newest state (an older clock is dropped), moves it
forward by its velocities for the time since it was sent (at most 0.1 s,
× 0.96), and each frame moves the car towards it: position x and z 7 % of
the way (jumping there past 30 m), height 21 % (past 3 m), orientation 7 %
(spherical), velocities 7 %; pedals, steering, engine and the bits at
once. "Put back on the track" or "paused" jumps it there. The blend is per
frame, so at another frame rate it runs at another speed; Engstrom blends
per 1/60 s.

## Stages

The host moves the session through stages and announces each with 0x0a:

| Stage | What |
|---|---|
| 0 | the lobby (`link_lobby`) |
| 1 | the car group (`instant_manu`): the host's SELECT in the lobby, with any number of players |
| 2-7 | the host on a set-up page (`instant_setup`), clients following on the same page: 2 district, 3 time limit (no LAN page), 4 route, 5 laps, 6 time of day, 7 weather; each page sets its stage as it fills |
| 8 | the car choice (`link_selcar`): when a host player is ready, the race launches after 30 s, or as soon as every player is ready |
| 9 | loading: the host picks the racers (the ready players), shuffles the grid, sends each machine the roster |
| 10 | loaded: each client sends 0x0f; when all have (or after 60 s) the host sends 0x10 |
| 11 | the start clock: 3 s, clients keeping their clock with the host's (0x11/0x12) |
| 12 | the race; after the first finish, warnings at 60 and 10 s, back to the lobby at 63 s; or 10 s after every racer has finished or gone |

Every stage change, on every machine, first ends the stage. Leaving stage
12, each finisher gets lobby points by the last place order (10, 6, 4, 3, 1
for the first five) and every racer one more race; the points are skipped
for some race types (**Open:** which; Show Off pays its own through 0x1b).
Then the gone players are dropped, and each player's ready, finished, race
values and place are cleared and they are marked not racing.

The count of a stage is one timer: 30 s to the launch (8), 60 s for the
loading (10, from a machine's own first race frame), 63 s to the race's end
(12, from the first finish, with "Race ends in 60 / 10 seconds"). A client
whose loading wait runs out goes to stage 11 alone. A client starts its
start clock at 0 when 0x10 arrives (Engstrom's reading: the document does not
show where the game zeroes it), then corrects it by each 0x12.

## Places

Every machine sorts the racers once a second: finishers first by race
time; then those still racing before those gone; then by race distance,
further first. Only the host's order counts: it tells each machine its
own players' places (0x17) and, more than 10 s into a race with no one
finished, a new leader (0x18) to everyone. Equal distances never compare
as equal (the game's sort answers "after" for a tie), and the distances are
compared as unsigned numbers. Every 20 s each machine shows
the leader again ("1st: name"). Engstrom keeps a tie in the table's order
(the game's `qsort` with that rule leaves it to the library).
