# The LAN game (network)

The PC game's MULTIPLAY plays over the local network: one machine hosts, the
others find it with a broadcast search and join. This page is the wire
protocol, so that Engstrom machines and the original game can race each
other. It was read from the game's code; what is not proven is marked
**Open**. Online play went through GameSpy, whose servers are gone (see
the roadmap).

This page covers the transport: sockets, scrambling, search, join,
reliable delivery, keep-alive. The session messages carried on top of it
(the lobby, the cars, the race) come in a later section.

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
  searcher (the source of the search tells it which network);
- as a searcher, it joins the source address of the reply, with the
  port written inside it.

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
