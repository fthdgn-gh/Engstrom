# Branding

Engstrom's banner and icon. They are the project's own, drawn by
[`tools/make_branding.py`](../../tools/make_branding.py) from rectangles and
diagonals (no font, no picture): nothing in them comes from the game or its
makers, and they carry none of their names or marks. The look borrows only
the mood of a night-time street racer: slanted chrome letters with a speed
cut, light streaks running from cyan-blue into orange-red.

| File | What |
|---|---|
| `banner.svg`, `banner.png` | 1280 x 320, the README's |
| `icon.svg`, `icon.png` | 512 x 512, the "E" |
| `icon.ico` | Windows, 16 to 256 px: in `engstrom.exe` |
| `icon.icns` | macOS, 16 to 1024 px: `Engstrom.app`'s |

`icon.png` is also the window's icon (copied to the game's `data/`).

The PS Vita's, in [`cmake/vita/sce_sys/`](../../cmake/vita/sce_sys/) (8-bit
palette PNGs, the only kind a VPK takes): `icon0.png`, the bubble (128 x 128,
the "E" on a square tile: the system rounds it); `livearea/contents/bg.png`,
the LiveArea's background (840 x 500, the streaks alone);
`livearea/contents/startup.png`, the gate (280 x 158, the word).
`template.xml` beside them puts the two together.

Made again (Pillow needed): `python tools/make_branding.py`. Same licence as
the rest of the project.
