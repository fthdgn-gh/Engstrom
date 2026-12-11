# The online game (GameSpy services)

The PC game's ONLINE plays over the internet through GameSpy's services: an
account and login, a list of hosted games, a way through home routers, and
stats. Once players have found each other, the game itself is the LAN
game's protocol ([network.md](network.md)) on the same port.

GameSpy's servers are gone, and the community's replacement, OpenSpy, has
closed its public servers too (December 2026). Engstrom therefore speaks the
original's protocols to servers of a **domain the player sets**: any server
that speaks them (a self-hosted OpenSpy, for one) will do, and copies of the
original game pointed at the same servers can play with Engstrom.

This page was read from the game's code; what is not proven is marked
**Open**. It grows as each part is ported.

## The game's name and key

The servers know the game as `juicedpc`, with the secret key `g3J8df2`
(the game builds both at run time; neither is stored as text). The key
enciphers the server list and answers the master server's challenges.

## The servers

Every server name is made from the domain (the original's: `gamespy.com`):

| Service | Name | Port |
|---|---|---|
| availability | `juicedpc.available.<domain>` | 27900 UDP |
| hosting reports (master) | `juicedpc.master.<domain>` | 27900 UDP |
| server list | `juicedpc.ms3.<domain>` | 28910 TCP |
| NAT negotiation | `natneg1.<domain>`, `natneg2.<domain>` | 27901 UDP |
| accounts (GP) | `gpcm.<domain>` | 29900 TCP |
| account search | `gpsp.<domain>` | 29901 TCP (never used by the game) |
| stats | `juicedpc.gamestats.<domain>` | 29920 TCP |
| leaderboards | `gamestats.<domain>` | HTTP |

The list server's number is GameSpy's string hash of the game's name,
modulo 20: `h = lowercase(c) - h * 0x63306ce7` (32 bits) over each
character, which is 3 for `juicedpc`.

## Availability

Before logging in, the game asks whether the service is up. It sends, from
a socket of its own, to the availability server:

| Offset | Size | Meaning |
|---|---|---|
| 0 | 1 | 0x09 |
| 1 | 4 | zeros |
| 5 | n+1 | the game's name and a NUL |

The answer must come from that server and start `FE FD 09`; bytes 3..6 are
a big-endian status. Bit 0 set: unavailable. Otherwise available, bit 1
meaning "temporarily" (**Open:** how this differs to the player).

Without an answer the question is sent again every 2 s, up to eight more
times; 2 s after the last, the service counts as **available**. A name that
does not resolve counts as available at once.

While logged in, the game asks again 10 s after the login and then 2 s after
each answer; a "down" answer stops new searches and stats until an "up" one.

In the original's code, nothing takes the login window on after an
"unavailable" answer, so it seems to wait for ever (**Open:** read from the
code only, not yet seen). Engstrom shows "Failed to connect" instead.

## Hosting reports

A hosted online game is kept on the master server's list by heartbeats
(GameSpy's "QR2"), sent **from the game's own socket** (8667), so the
master, the searchers and the joiners all reach the port the game is played
on. Everything on that port that starts `FE FD` belongs to the reports; the
LAN game's scrambled datagrams never do.

**Instance key**: four random bytes (each 0..254), chosen when hosting
starts, sent with every packet to the master.

### The heartbeat

| Part | Bytes |
|---|---|
| type | 0x03 |
| instance key | 4 |
| fields | NUL-terminated name and value strings, in this order |
| keys | below |

The fields:

1. `localip0` .. `localip<n-1>`: this machine's IPv4 addresses, dotted (up to
   five);
2. `localport`: the game port;
3. `natneg`: `1`;
4. `statechanged`: the heartbeat's kind, only when it is not 0;
5. `gamename`: `juicedpc`;
6. `publicip`: the number the master's challenge gave for our address (0
   before), as it was read, signed decimal; `publicport`: that port,
   decimal.

Kinds: 0 plain, 1 the game changed, 2 shutdown, 3 waiting for the
challenge.

Then, except for the shutdown, the keys: each key's name and value
(NUL-terminated), a 0 byte; then the players' and the teams' lists, each an
empty one (a big-endian count of 0 and a 0 byte: `00 00 00`). The shutdown
has a single 0 byte instead.

### The keys

| Key | Name | Value |
|---|---|---|
| 1 | `hostname` | the game's name (the host's nickname) |
| 2 | `gamename` | the game's name again (the original's slip, kept as it is) |
| 8 | `numplayers` | players |
| 10 | `maxplayers` | players + open slots |
| 6 | `gametype` | `Arcade` or `Career` |
| 11 | `gamemode` | `open` or `closed` (private), then `waiting` or `playing` |
| 50 | `key50` | players |
| 51 | `key51` | open slots |
| 52 | `key52` | private: 1, else 0 |
| 53 | `key53` | the session id |
| 54 + id | `key54`.. | the game's attributes (the create window's settings) |

In that order, then the attributes by id. Numbers are signed decimal
(`%d`); texts are UTF-8.

The session id is `rand() + (rand() << 16)` (two draws of the C library's generator).

Attributes (ids 0..11, all sent): 0 the game's name (text), 1 playing (0,
then 1 once the race is loading), 2 career (0 arcade, 1 career). An arcade
game: 3 the mods allowed (0 none, 1 standard, 2 prototype), 4 the
performance group (0..6 groups G..A, 7 all cars), 11 collision (1 on, 0
off), 5..10 zero. A career game: 3 and 4 zero, 5 pink slip, 6 drivers per
crew (1..3), 7 the lower class, 8 the upper class (indices, 0 the
strongest: 800..1200 bhp, then 100 bhp steps down to 7, 0..199), 9 the
criteria type (0 none, 1 territory, 2 make, 3 model), 10 the criteria, 11
collision. A pink-slip game is listed as 1 player and 1 open place (2 at
most); any other career game as its drivers per crew and 6 minus them.

### Timings

- **Waiting for the challenge**: a heartbeat of kind 3 at once, then every
  10 s; after three without an answer the wait ends (the original records
  error 5, "No challenge value was received from the master server.", and
  shows nothing). Any packet from the master ends the wait.
- **Then**: a change is reported by a kind-1 heartbeat at most every 10 s
  (sooner changes wait); a plain heartbeat every 60 s.
- **Keep-alive**: `08` and the instance key, every 20 s without a heartbeat.
- **Shutdown**: a kind-2 heartbeat.

### Packets from the master (and searchers)

Each is `FE FD`, a type byte, the 4-byte instance key, then data. The reply
starts with the type byte and the same 4 bytes.

| Type | Meaning | Reply |
|---|---|---|
| 0 | query: the keys asked for (below) | the keys' values |
| 1 | challenge: a NUL-terminated text of 1..64 characters | the answer below, NUL-terminated |
| 2 | echo | type 0x05, the data back (at most 32 bytes) |
| 4 | the master refused the game: a code byte and a text | none |
| 6 | a message from a searcher: a 4-byte message key, then the message | type 0x07, the instance key and the message key |
| other | | none |

**The challenge's answer**: the challenge text (without its NUL) enciphered
with the secret key, then base64. The cipher is RC4 (the usual key
schedule over the key's bytes) whose stream step also moves its first index
by the plain byte: for each byte b, `i = i + b + 1`, `j = j + S[i]`, swap
`S[i]` and `S[j]`, out = `b ^ S[S[i] + S[j]]` (all modulo 256). The base64
uses `A-Z a-z 0-9 + /`, writes a short last group as four characters with
zero bytes, and never writes `=`.

When the challenge is longer than 12 characters, 12 of them may be our
public address, `%08X%04X` (two hexadecimal numbers). The original puts the
first into an address as it lies in memory, so the address's four bytes are
the number's, lowest first; the second is the port. (**Open:** which 12
characters: the original reads them with `sscanf` from a pointer not yet
pinned down; the end of the text is assumed.) A new address is kept for the
heartbeats (the number as read) and told to the game, which then sees
itself listed.

**Queries** (a searcher asking a host directly, or the master): after the
header, three lists (server, player, team keys), each a count byte (0 none,
0xff all) and that many key ids. A list that does not fit: the reply is the
header alone. The reply:

- server keys asked by id: each value (NUL-terminated) in the order asked,
  an empty one for a key without a value, nothing more;
- all server keys: each key's name and value, then a 0 byte;
- players, teams: nothing when not asked; asked by id, a big-endian count
  of 0 (`00 00`); all, `00 00 00`.

At most 2048 bytes (a reply cut there ends with a 0 byte).

**Searcher messages**: the last ten message keys are remembered; a repeat is
acknowledged but not handled again. A message that starts with NAT
negotiation's magic (`FD FC 1E 66 6A B2`) carries a 4-byte big-endian
cookie at offset 6: a searcher wants to negotiate a way in.

## On the game's socket

The LAN transport ([network.md](network.md)) shares its port 8667 with the
online parts:

- datagrams starting `FE FD` (hosting reports, while hosting) or
  `FD FC 1E 66 6A B2` (NAT negotiation) go, as they came, to those parts,
  before any unscrambling (no scrambled datagram starts so: they would be
  the types 0xf3 and 0xf0, which do not exist);
- type 0xd2 messages (after unscrambling, from any address, reliable or
  not) belong to the online matchmaking;
- the matchmaking adds the game's machines itself: an online join sends no
  0xdb request, and the host's 15 s give-up covers the whole join.

## Accounts

Online play needs a GameSpy account: the original has no way online without
one. ONLINE asks for a nickname, an e-mail address and a password (or makes
a new account), then connects to the accounts server (`gpcm.<domain>`,
29900/TCP). Every message, both ways, is `\key\value` pairs ending in
`\final\`; the first key names the message.

### Logging in

1. The server speaks first: `\lc\1\challenge\<server challenge>...`.
2. The client sends:

   ```
   \login\\challenge\<cc>\user\<nick>@<email>\response\<r>\firewall\1\port\0
   \productid\0\gamename\juicedpc\namespaceid\0\id\1\final\
   ```

   (one line on the wire). `<cc>` is 32 random characters from
   `A-Z a-z 0-9`; the e-mail is lower-cased.
3. The server answers `\lc\2\sesskey\<k>\userid\<u>\profileid\<p>\proof\<q>...`.
   A wrong proof ends the login (error 0x108, "Could not authenticate
   server.").

With `pw` = the MD5 of the password, in lower-case hex, and `user` =
`<nick>@<email>`:

- response = MD5hex(`pw` + 48 spaces + `user` + `cc` + server challenge + `pw`);
- proof = MD5hex(`pw` + 48 spaces + `user` + server challenge + `cc` + `pw`).

Once logged in, the client sends `\inviteto\\sesskey\<k>\products\10362\final\`
(10362 is Juiced's product id, used only for invites).

### A new account

After the server's challenge, instead of the login:

```
\newuser\\email\<email>\nick\<nick>\passwordenc\<enc>\productid\0
\gamename\juicedpc\namespaceid\0\uniquenick\\id\1\final\
```

The server answers `\nur\\userid\<u>\profileid\<p>...`, and the client then
logs in as above. `<enc>`: each password byte XORed with a draw of a
"minimal standard" generator (r = r x 16807 modulo 2^31 - 1, seeded with
0x79707367, "gspy", afresh for each message; stepped before each byte),
r modulo 255; then base64 with `[` and `]` for the last two digits and `_`
for padding (a short last group zero-filled, one or two `_`). For example
`pass` is `ZpOHgQ__`.

### Afterwards

- **Status**: `\status\<n>\sesskey\<k>\statstring\<s>\locstring\<l>\final\`,
  n 0 offline (`Offline`), 1 online (`Online`), 2 playing (`Playing`). The
  location is empty unless playing; then
  `juicedpc://<ip>:<port>/?session=<session id>` (the game's address, or
  `0.0.0.0:0`). Texts are cut to 255 bytes with `\` made `/`. It is sent
  about 1 s after a change, and **never again while nothing changed**.
- **Logging out**: `\logout\\sesskey\<k>\final\`.
- The server's `\ka\` (keep-alive) needs no answer. A `\bm\102` (a ping from
  another player, `\f\<profile>`) is answered
  `\bm\103\sesskey\<k>\t\<profile>\msg\1\final\`.
- `\error\` carries `\err\<code>`, `\errmsg\<text>` and maybe `\fatal\`. In
  the original **any** error logs the player off.

### Friends

The server sends no friend list as such: what the client learns comes as
buddy messages, `\bm\<type>\f\<profile>\date\<d>\msg\<m>\final\`:

| Type | `msg` | The original |
|---|---|---|
| 1 | a text | dropped (no handler) |
| 2 | `<reason>|signed|<signature>` (32 characters) | a friend request; a stranger's record is made |
| 100 | `|s|<n>|ss|<statstring>|ls|<location>|ip|<ip>|p|<port>` | a friend's status: online (n ≠ 0), playing (n = 2), joinable (playing with a session in the location) |
| 101 | `|p|<product>|l|<location>` | an invite, **only for product 10362** (Juiced) |
| 102 | – | answered 103 (above) |

A profile met for the first time has its nickname asked:
`\getprofile\\sesskey\<k>\profileid\<p>\id\<n>\final\`, answered
`\pi\...\profileid\<p>\nick\<nick>...\id\<n>\final\`. After logging in the
client sends `\inviteto\\sesskey\<k>\products\10362\final\`.

What the player does:

| Action | Sent |
|---|---|
| a friend request | `\addbuddy\\sesskey\<k>\newprofileid\<p>\reason\\final\` (no reason) |
| yes to a request | `\authadd\\sesskey\<k>\fromprofileid\<p>\sig\<signature>\final\` |
| no, or "block" | **nothing** (the request is forgotten; there is no block list) |
| removing a friend (also cancelling a request sent) | `\delbuddy\\sesskey\<k>\delprofileid\<p>\final\` |
| an invite | `\pinvite\\sesskey\<k>\profileid\<p>\productid\10362` + the location + `\final\` |

A stranger's record (made by a request or an invite) goes once that is
answered. The location's part of the invite is not read from the
original's code: Engstrom sends it as `\location\<location>`, the form
servers read. Buddy text messages are never sent.

The port: `net::online::FriendList` over `AccountConnection`.

### Errors shown

| Code | Message (caption) |
|---|---|
| 0x101, 0x107, the connection failing | "Failed to connect" |
| 0x102, 0x201 | "NICKNAME is not valid" |
| 0x103 | "EMAIL is not valid" |
| 4, 0x104, 0x202 | "Invalid password for this email account" |
| 0x105 | "Unknown profile" |
| 0x106 | "Profile has been deleted" |
| 0x108 | "Could not authentication this profile" (sic) |
| 6 (after logging in) | another person signed in with the account |
| 7, anything else after logging in | "Connection to network lost" |

The original's login waits inside one frame, with no time-out, and some
answers (an "unavailable" service among them) leave it waiting for ever.
Engstrom never waits and gives up after 30 s of silence, with "Failed to
connect".

The original keeps the account (password included) in the player's profile
as plain text, written before the login is known to work. **Open** for
Engstrom: where to keep it.

## Stats

Once logged in, the original keeps a connection to the stats server,
`<game>.gamestats.<domain>` on TCP **29920**, connecting again whenever it
is down. Every message either way is XORed with `GameSpy3D` (the key's
bytes in turn from the message's first byte); a message the client sends is
followed by a plain `\final\`.

1. The server's challenge: the client waits for 38 bytes, XORs them and
   reads `\challenge\<c>`.
2. It answers `\auth\\gamename\juicedpc\response\<r>\port\0\id\1`, where
   `h = 0; for each byte b (signed): h = b - h * 0x63306ce7` (32-bit), and
   `r` = MD5 (lower-case hex) of the decimal `h` (signed) followed by the
   secret key.
3. The server's `\sesskey\<n>` is the connection's id.
4. A game: `\newgame\\connid\<id>\sesskey\<g>`, where `g` starts at the
   clock's milliseconds and counts up by one per game; its results:
   `\updgame\\sesskey\<g>\done\1\gamedata\<data>`, every `\` in the data
   made `0x01`.

The connection, its log-in and the challenge each give up after 10 s.
The original also writes results whose send failed to `gstats.dat`, sent
on the next connection; Engstrom does not.

### What is reported

A game's data is buckets, `\<name>_<n>\<value>`, n the player's number in
that game (0, 1 ... as they first appear). Each player first gets
`ctime_<n>` (seconds since the game began), `player_<n>` (the name),
`pid_<n>` (the profile id) and `auth_<n>` = MD5 (hex) of the password
followed by the game's challenge. That challenge is the connection's id XOR
0x38f371e6 as 8 hex digits, each byte raised by its place + 0x11. Then the
keys, by number; a key set twice keeps its last value, and `3_<n>` is the
board of the player's last result:

| Board | Keys | When |
|---|---|---|
| 20 + route: best laps | 6 car id, 7 bhp, 9 best lap (ms), 26 top speed (mph) × 1000, 8 route | a circuit or sprint finished (or abandoned / restarted with a lap) **by a logged-in player, in any race, online or not**; point to point never |
| 10 + district: Show Off | 15 score, 16 car id, 17 district | a Show Off finished with 0 < score ≤ 20,000,000 |
| 1: the world ranking | 36 = 1 | an online race with more than one racer loaded, every local player |
| | 1 name, 36 = 0, 12 wins or 13 losses (totals, a win: first and finished), 2 the new rating when it changed | an online circuit or sprint's end, each local player |
| | 36 = 0, 14 disconnects, 13 losses, 2 rating | the read-back found the server still holding 36 = 1 (a race never finished): a disconnect, a loss and −20 |
| 4: pink slips | 31 = 1 (and 36 = 1 on board 1) | a pink slip raced |
| | 33 pink slips won and 37 the value of the cars won (when 0 < value < 999,999), or 34 lost; then the race's end as above with place 1 or 2 | a pink slip settled |

Online, each machine learns the others' profile ids from their player
info: online, it carries `1` at +0x58 and the account's record from +0x5c,
whose profile id is 4 bytes in (the rest of that record, at most 0x80
bytes, is not decoded; Engstrom sends the id alone). A race "with more than
one racer" starts when the session reaches the race; it ends when the
session leaves it (the host's place order), a circuit or sprint only.

Engstrom reports the best laps of arcade, custom and SOLO circuits and
sprints and every Show Off score while logged in; which of the career's
races the original reports is open. The top speed is the fastest the
player's car went (the original's own record of it for a player's car is
not checked).

Routes are numbered as the route table: 12 per district (district d's are
12(d − 1) + 1 ...: R1..R4, the four reversed, the Show Off route, the
sprint, P2P, P2P reversed); districts 1..9 in the order Angel North
Central, Campbell Hills, Downtown Angel City, East Angel Island, Engstrom
District, Southside Beach, West Anderson, Angel Westside, Angel
SuperSpeedway.

### The rating

A new player has 10000. After a race each machine works out its own
players' ratings only: for each racer in place order (the player too, a
racer with no stats left out), with n the player's place, s = (n − 1) − i
for the racer in place i (0-based); a racer gone before finishing gives
s = −racers, the player gone gives s = +racers (a gone and unfinished
other skipped); s = 0 with n = 2 counts 1. Then the gap d = own − other
(negated when s < 0) picks the step: the first of −3200, −1600, −800,
−400, −150, 150, 400, 800, 1600, 3200 that d is below gives its index
(0..9), none gives 10; s > 0 takes the step off (not below 0), else adds
it. Above 9,999,999 it starts again at 10000. Two players at 10000: the
winner 10010, the other 9990.

The port: `net::online::StatsConnection`, `StatsGame`, `ratingAfterRace`; `OnlineStats` keeps it all while logged in (the connection made again 10 s after it drops, the results kept until it is up, the player's stats read back every 5 s).

## Leaderboards

The scoreboard and the players' own stats are plain HTTP GETs to
`gamestats.<domain>` (port 80), paths under `/<game>/`:

| Asked | Path |
|---|---|
| a table around a player | `leaderboard.asp?leaderboard=<lb>&pid=<profile>&rows=<rows>&v=3` |
| a board's record (one row, no player) | `records.asp?v=2&leaderboard=<lb>` |
| a table with no player | `leaderboard_<lb>.html` |
| players' own stats | `userstats.asp?v=2&ps=1&lb=1` (board 1) or `userstats.asp?lb=<lb>`, then `&pid0=<p>&pid1=<p>...` |

The boards are those of [Stats](#stats). The scoreboard asks 20 rows at a
time, by turns around the player and without one; a board's record asks
`records.asp` (one row).

**The answers** are one field per line (each line ending `\n`), with one
more `\n` at the end:

- a table: the number of rows, a total (shown as an extra row when not 0),
  then each row's fields in a fixed order (keys are never named): best
  laps: rank, name, best lap (ms), car id, bhp, top speed × 1000; Show Off:
  rank, name, score, car id; pink slips: rank, name, won, lost, value won;
  the world ranking: rank, rating, name, wins, losses, disconnects. A name
  must be 1..31 bytes, else it is dropped (and the columns shift). Asked
  around a player whose name is in no row, the original shows a message.
- `records.asp`: `1`, a total, the best lap (ms) or the score.
- `userstats.asp`: no header; per player asked, 9 lines: rating, wins,
  losses, disconnects, race in progress (key 36), rank, pink slips won,
  pink slips lost, value won. An empty line leaves that value as it was.

The original asks every 5 s for up to 6 players' stats in one request.
The players' windows show RATING, RANK ("-" for 0), WON, LOST (wins +
losses, as the original) and DISCONNECTS as a percentage of the races.

The port: `net::online::HttpGet` and the paths beside it, `readUserStats`, `readStatsTable`.

## Getting through routers

Two machines behind home routers cannot simply send to each other. When
the list says a game cannot be reached directly, the joiner and the host
both run GameSpy's NAT negotiation (version 2) with the same 32-bit
**cookie**: each tells the two negotiation servers (`natneg1`, `natneg2`,
27901/UDP) about itself, the servers send each the other's address, and the
two ping each other until both have heard the other. What reaches the other
machine in the end is the **game's own socket**, so the game then plays
through the hole the pings opened.

Every packet starts with a header:

| Offset | Size | Meaning |
|---|---|---|
| 0 | 6 | `FD FC 1E 66 6A B2` |
| 6 | 1 | version, 2 |
| 7 | 1 | type |
| 8 | 4 | the cookie, big-endian |

| Type | Name | Sent by | After the header |
|---|---|---|---|
| 0 | INIT | machine | `[0x0c]` port type, `[0x0d]` client index, `[0x0e]` 1 (the game's socket is used), `[0x0f]` private IPv4 (network order), `[0x13]` port (big-endian), `[0x15]` the game's name and a NUL |
| 1 | INIT_ACK | server | `[0x0c]` the port type acknowledged |
| 2 | ERT_TEST | server | (0x15 bytes) |
| 3 | ERT_ACK | machine | the ERT_TEST's 0x15 bytes with the type changed, back to its sender from the machine's own socket |
| 5 | CONNECT | server | `[0x0c]` the other machine's IPv4, `[0x10]` its port (big-endian), `[0x12]` got-your-data, `[0x13]` finished: 0 go on, 1 or 2 or other an error |
| 6 | CONNECT_ACK | machine | 0x15 bytes, `[0x0d]` client index, the rest zeros (the original's are leftover memory) |
| 7 | PING | machine | `[0x0c]` the other's IPv4, `[0x10]` its port, `[0x12]` got-remote-data, `[0x13]` finished; 20 bytes |

The client index is 0 for the host (or the older of two clients) and 1 for
the machine coming in. The private address is the machine's first in
10/8, 172.16/12 or 192.168/16 (else its last that is not 127.0.0.1).

**INIT** goes three times, by port type: 0 from the game's socket to
natneg1, 1 from the negotiation's own socket to natneg1, 2 from its own
socket to natneg2; each until acknowledged, every 0.5 s, 30 resends at most.
Only type 2 carries the local port (the original learns it after sending
the first two). (**Open:** the original's destination ports for types 0 and
1; 27901 is used.)

**Then**, once all three are acknowledged, up to 60 s for a CONNECT. A
CONNECT (finished 0) gives the other machine's address: it is answered
with CONNECT_ACK (every time it comes), and the machine pings that address
from the game's socket every 0.7 s, 20 resends at most.

**Pings**: a ping received makes its source the other machine's address.
Without got-your-data set, it is answered with a ping. With it set, both
have heard each other: the negotiation is done, the other machine reached
at that ping's source. A machine done still answers pings whose finished
byte is 0.

**Failures**: 1 no CONNECT in 60 s (or a CONNECT with finished 1), 2 the
INIT or PING tries used up (or finished 2), 3 another CONNECT error. The
game itself cancels a negotiation after 20 s.

## Joining

Once a joiner has picked a game from the list, the matchmaking brings the
machines together; the LAN game's session then runs as on a LAN. Its
messages are the LAN transport's type 0xd2, always reliable, sent to
addresses that need not be machines of the game yet:

| Kind | Name | Size | After `D2 C8 2A <kind>` | From, to |
|---|---|---|---|---|
| 0 | JOIN | 0x2c | `[4]` 1 sent directly, 0 after a negotiation; `[8]` the joiner's public address; `[0x18]` its private address; `[0x28]` its players | joiner to host |
| 1 | REFUSED | 4 | | host to joiner: no room |
| 2 | NEGOTIATE | 0x14 | `[4]` cookie, `[8]` the other client's machine id, `[0xc]` its players, `[0x10]` client index | host to two clients |
| 3 | PEER | 0x1c | `[4]` an address, `[0x14]` a machine id, `[0x18]` its players | host to clients |

Numbers are little-endian; addresses are the 16-byte `sockaddr_in` of
[network.md](network.md). The joiner's public address is the one the master
told it, with **its own game port**; its private address, its first local
one with that port.

**The joiner** chooses, from the game's flags in the list:

1. the host has a private address (flag 2) and the same public address as
   ours: JOIN, direct, to the host's private address at **our own** game
   port (the original's choice: both use 8667);
2. else the host is reached directly (flag 1): JOIN, direct, to its public
   address;
3. else a negotiation: a random cookie goes to the host through the master
   (the list server passes it on, the host's reports hear of it), and both
   negotiate, the joiner as index 1. Done, the joiner sends JOIN (not
   direct) to the address reached.

The join counts as the transport's: the host's 15 s give-up covers it all,
and a failed negotiation shows only as that give-up.

**The host**, on a JOIN (one not sent directly is taken only after a
negotiation, from the address it reached):

1. adds the joiner as a machine of the game (a new id), or answers REFUSED
   when its players do not fit;
2. sends it PEER with id 0 (itself, the address all zeros: the joiner takes
   the address it joined) and the host's players;
3. for each client already in: behind the same public address, each gets a
   PEER with the other's private address; otherwise a random cookie and a
   NEGOTIATE to each, index 0 to the older client and 1 to the new one.
   After such a negotiation the two add each other; nothing more is sent.

A PEER with id 0 completes the join; any other adds that machine. The host
answers a negotiation cookie from its reports as index 0; done, it keeps the
address reached for the joiner's JOIN. One negotiation runs at a time (16
more may wait); each is given up after 20 s from its start, the host's
included while it waits for the JOIN.

## Logging in

Going online takes, in order: the availability check (above), then the
accounts connection's login (or new account, then login). Neither name
known, a socket that cannot be opened, or the service saying it is down:
"Failed to connect" (english.txt 770). The original waits for ever on a
"down" answer; Engstrom shows that line.

The account's error codes give the original's texts:

| Code | Line |
|---|---|
| 4, 0x104, 0x202 | 1637 "Invalid password for this email account" |
| 0x102, 0x201 | 765 "NICKNAME is not valid" |
| 0x103 | 766 "EMAIL is not valid" |
| 0x105 | 768 "Unknown profile" |
| 0x106 | 769 "Profile has been deleted" |
| 0x108 | 771 "Could not authentication this profile" (sic) |
| any other (and Engstrom's time-out) | 770 "Failed to connect" |

(The original's login waits for ever after a few of the others, 6 and 7
among them; Engstrom shows 770 for them.) Logged in, the status is set to 1
"Online" with no location; the original sends it about a second later,
Engstrom at once.

## The server list

Searching asks the list server (`juicedpc.ms3.<domain>`, 28910/TCP) for the
hosted games. Its reply comes enciphered.

### The request

`<u16 BE total length> 00 01 03 <00 00 00 00>`, the game's name twice
(each NUL-terminated), an 8-byte challenge, the filter (NUL), the keys
wanted as `\key50\key51...` (NUL), then the options (u32 BE): 0 for a
search; 2 for a connection with no list (only the 6-byte header comes back,
then messages). The challenge: 8 characters `33 + r mod 93`, the 2nd to 8th
made odd or even by a running parity (the original's; any printable
challenge works).

### The list

After the cipher's header everything is deciphered as one stream:

1. 6 bytes: our public address (4, network order) and the default port
   (u16 BE). A port of 0xFFFF: an error text follows, and the search failed.
2. The keys: a count, then for each a type (0 text, 1 byte, 2 u16 BE) and a
   NUL-terminated name. Values come in this order.
3. Popular texts: a count, then NUL-terminated texts.
4. Games until the end marker, a flags byte and `FF FF FF FF`. Each: flags,
   public address (4); its port (2) when flags & 0x10, else the default;
   a private address (4) when & 2; its port (2) when & 0x20, else the
   default; an address for pings (4) when & 8; the key values when & 0x40
   (a text is `FF` and the text, or one byte: the index of a popular text);
   then `key\0value\0` pairs ending with a 0 byte when & 0x80. Flags 1:
   reached directly; 2: has a private address.

The connection is closed once the list is whole (the game asks for that).

### Through the list server

On an open connection, else a new one:

- one game's keys again: `00 09 01 <ip> <port>` (on a connection with no
  list, options 2);
- a message to a game: `<u16 BE length + 9> 02 <ip> <port>` and the
  message (on a connection with a whole list request) - the NAT
  negotiation's cookie, `FD FC 1E 66 6A B2 <cookie BE>`.

The server's messages: `<u16 BE length, the 3 header bytes included>
<type>`: 1 a key list (as above); 2 one game, as a list record but its
texts always inline (no `FF`, no index); 3 keep-alive, sent back as it
came; 4 a game gone (`<ip> <port>`). A length under 3 or over 4096 ends the
connection.

### Searching

The arcade search's filter: `key52 = 0 and key56 = 0 and key50 >= <MIN
PLAYERS>`, then ` and key51 > 0` for a quick match, then ` and key55 =`
STATUS, ` and key58 =` CAR CLASS, ` and key57 =` MODS, ` and key65 =`
COLLISION, each left out when "any" (9999). So only public arcade games are
listed. The keys asked: key50..key53, key54, key55, key56, key58, key57,
key65.

The career search's: `key52 = 0 and key56 = 1 and key50 >= <MIN PLAYERS>`,
` and key51 > 0` for a quick match, ` and key55 =` STATUS unless any, then
always ` and key62 <= <LOWER> and key61 >= <UPPER>` (the class ranges
overlap), ` and key63 =` CRITERIA TYPE, ` and key64 =` CRITERIA (each
unless any), always ` and key59 =` PINK SLIP, then ` and key60 =` TEAM RACE
and ` and key65 =` COLLISION unless any. The keys asked: key50..key56,
key60..key64, key59, key65. (The original also sent key64 while its page
showed CRITERIA as "Any" or "None": Engstrom's page keeps CRITERIA "Any"
then, so the filter matches what is shown.)

Each game listed becomes an entry: valid when its keys came and
0 < key50 < 6 and 0 < key51 < 6; quality 1 - ping x 0.0033 (0..1), and 1 for
a game known from the list only (no ping); its marks: none at quality 0,
else 1 + trunc(5 x quality), at most 5. The same address replaces its entry;
otherwise an entry is added while there are fewer than 25 (5 for a quick
match), else a valid one takes the place of the first valid entry of lower
quality. Best quality first.

The search ends with the list, or after 10 s; until then, each second, the
games without keys are asked for again through the list server. A quick
match takes, 3 s after the first valid game came (or as the search ends),
the first valid game not racing (key55 0), else the first valid one.

### The reply's cipher

The reply starts with a header: `n = (byte 0 XOR 0xEC) + 2` bytes (only the
first and the last are read), the last giving `s = (that byte XOR 0xEA)`,
then `s` bytes of **salt**. Everything after the salt is one enciphered
stream, however the TCP data is split.

The key is our 8-byte list challenge (sent in the request), mixed with the
secret key and the salt: for each salt byte `i`,
`C[(K[i mod len(K)] x i) mod 8] ^= C[i mod 8] ^ salt[i]` (K the secret
key's characters, C the challenge).

The cipher (GameSpy's "GOA"): a 256-byte table S and five indices a, r, p,
q, v.

- **Schedule** from the 8 key bytes: S[i] = i; a running sum (one byte) and
  a key position start at 0. For i from 255 down to 0, swap S[i] with
  S[k(i)], where k(limit) is: 0 for a limit of 0; else a mask, the smallest
  `2^n - 1` not below the limit; then repeatedly `sum = S[sum] + key[pos]`,
  pos + 1 (back to 0 after the 8th, adding 8 to the sum), `u = sum & mask`,
  after the 11th try `u mod limit`, until `u <= limit`. Then a = S[1],
  r = S[3], p = S[5], q = S[7], v = S[sum].
- **Each byte** c: r += S[a]; a += 1; t = S[v]; S[v] = S[r]; S[r] = S[q];
  S[q] = S[a]; S[a] = t; p += S[t]; x = S[S[S[q] + S[r] + S[v]]] XOR
  S[S[p] + S[a]] (indices modulo 256). The plain byte is `x XOR c`; then
  q = the plain byte, v = c.
