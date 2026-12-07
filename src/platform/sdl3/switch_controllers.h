// The Switch's controllers beyond what SDL sees (docs/port/switch2.md,
// "Controllers"): which of SDL's eight pads have a controller attached, a
// Joy-Con pair that can become two players, and arranging them for split
// screen. Only built for the Switch (__SWITCH__).
#pragma once

namespace platform::switch_pads {

// sdl3-nx's pad `slot` (its joystick instance id less one) has a controller
// attached; slot 0 is also the console's own (handheld) Joy-Cons.
bool attached(int slot);

// Pad `slot` is a lone Joy-Con (held sideways).
bool sideways(int slot);

// Exactly one controller attached, and it is a pair of Joy-Cons off the
// console (each could be a player's, held sideways).
bool pairSplittable();

// Controllers for `players`: the system's controller screen (hold a Joy-Con
// sideways, SL + SR), or, where it cannot be shown, a lone pair split in
// two. True when that many are attached after.
bool arrange(int players);

// A pair arrange() split (or two lone Joy-Cons, one of each side) made one
// controller again, player 1's.
void rejoin();

// Logs what each attached pad is when that changes (style and device type).
void logChanges();

} // namespace platform::switch_pads
