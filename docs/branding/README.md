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

Made again (Pillow needed): `python tools/make_branding.py`. Same licence as
the rest of the project.
