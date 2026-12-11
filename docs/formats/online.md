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

The original then hangs: an "unavailable" answer at login leaves its login
window waiting for ever. Engstrom shows an error instead (with the
connection failures' text).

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
6. `publicip`: the address the master told us (0 before), its four bytes in
   network order read as one little-endian 32-bit number, signed decimal;
   `publicport`: that port, decimal.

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
| 2 | `gamename` | the game's name again (the original's slip, kept: the list reads it) |
| 8 | `numplayers` | players |
| 10 | `maxplayers` | players + open slots |
| 6 | `gametype` | `Arcade` or `Career` |
| 11 | `gamemode` | `open` or `closed` (private), then `waiting` or `playing` |
| 50 | `key50` | players |
| 51 | `key51` | open slots |
| 52 | `key52` | private: 1, else 0 |
| 53 | `key53` | the session id |
| 54 + id | `key54`.. | the game's attributes (the create window's settings) |

In that order. Numbers are decimal (**Open:** the exact format the original
writes; signed decimal is used). Texts are sent as UTF-8 (**Open:** the
original converts its wide strings; UTF-8 is assumed).

The session id is `rand() + (rand() << 16)` (two draws of the C library's generator).

Attributes: 0 the game's name (text), 1 playing (0, then 1 once the race is
loading), 2 career (0 arcade, 1 career); the rest are the create window's
settings: **Open** until the create windows are ported.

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
| 0 | query: the keys asked for | **Open** (the reply's layout is being decoded) |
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

When the challenge is longer than 12 characters, its last 12 may be our
public address, `%08X%04X` (address then port, hexadecimal). (**Open:** the
original reads them with `sscanf` from a pointer not yet pinned down; the
end of the text is assumed.) A new address is kept for the heartbeats and
told to the game, which then sees itself listed.

**Searcher messages**: the last ten message keys are remembered; a repeat is
acknowledged but not handled again. A message that starts with NAT
negotiation's magic (`FD FC 1E 66 6A B2`) carries a 4-byte big-endian
cookie at offset 6: a searcher wants to negotiate a way in.

## On the game's socket

The LAN transport ([network.md](network.md)) shares its port 8667 with the
online parts:

- datagrams starting `FE FD` (hosting reports) or `FD FC 1E 66 6A B2` (NAT
  negotiation) go, as they came, to those parts, before any unscrambling;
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
"minimal standard" generator (multiplier 16807, modulo 2^31 - 1, seeded
with 0x79707367, "gspy"), modulo 255; then base64 with `[` and `]` for the
last two digits and `_` for padding. (**Open:** the generator's exact steps
and the padding are being checked against the original's code.)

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
