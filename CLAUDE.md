# Working on Engstrom

A native reimplementation of the PC game Juiced (2005) that reads the user's
own copy. This file holds the working rules; the facts live in `docs/`.

Read first:

- `docs/CONVENTIONS.md`: code style, how to refer to the original, writing docs
- `docs/port/architecture.md`: the layers, and where a new file goes
- `docs/ROADMAP.md`: what is done; update it in the same commit as the work
- `docs/formats/` (how the game behaves), `docs/port/` (how Engstrom does it)

## Never

- Commit game data, the original executables or decompiler output.
- Cite addresses or in-memory offsets of the original, or name its
  functions, in code, docs or commit messages. Offsets in file formats are fine.
- Copy code from other Juiced projects, or translate decompiled code. Write
  the behaviour up in `docs/formats/`, then implement it in our own structure.
- Write to the game's own SAVE folder: only to Engstrom's copy of a profile.

## Priorities

1. Fidelity, handling above all. A change to physics or race rules needs
   evidence (`docs/port/fidelity.md`), not only a feeling.
2. Prove it or mark it **Open:**. No guess written as a fact.
3. Small targets give up resolution and effects, never cars, rules or physics.
4. The base game stays pure: extras are mods (`docs/port/modding.md`).

## Build and test

```sh
cmake --preset <preset>          # windows-x64, linux-x64, macos-arm64, ...
cmake --build --preset <preset>
ctest --preset <preset>
```

Presets and requirements: `docs/port/building.md`. Consoles and phones:
`tools/<target>/`, and `docs/port/<target>.md`.

- **Be sure you test what you built.** Check the build's own exit code; a
  pipe into `tail`, `findstr` or the like hides a failure, and the old
  program then runs and "passes".
- On Windows, build from PowerShell with the Visual Studio environment and
  llvm-mingw on `PATH`. Starting `vcvars64.bat` from Git Bash can fail silently.
- On a device, check the version in the log's first line, and that `config/`
  and `data/` were copied with the program.
- After physics, AI or race changes: `replaycheck` against `tests/replays/`,
  and `racecheck`. After career or save changes: `careercheck`. Rebase a
  baseline only when the change is meant, and say so in the commit.
- After editing a `.hlsl` file: `python -I tools/compile_shaders.py`. A
  shading exists twice: `gfx/sdl_gpu` (HLSL) and `gfx/vitagl` (Cg).

Trying the game by script (developer builds):

```sh
engstrom --mute --settings out/test-settings --first menu --keys "until:menu,1,shot,quit"
```

- Always `--mute` (unless testing sound) and a scratch `--settings` folder,
  never the user's own. Drive it with `--keys`, never system-wide key presses.
- Wait for screens with `until:<window>`, not guessed times. Close every
  instance you start.
- Say what was checked and how; "not run on the device" is worth writing down.

## Code

- One job per file, in the subfolder for its area; mains stay thin. Do not
  add screens to `src/apps/engstrom/front_end.cpp`: give them their own files.
- The original runs at 60 fps, displays may not: a rule it applies once a
  frame ticks on a 1/60 s clock here.
- Nothing wasteful in the frame loop: no file I/O, allocations or string
  lookups there.
- Tables the game keeps in its program go in `config/*.toml`, not in code.
- Messages to the player are in-game boxes, never the system's dialogs.
- Format only the files you touch, with `.clang-format`; keep
  `} // namespace` (one space). If it reflows unrelated lines, undo that.
- Files are UTF-8 without a BOM, with LF line ends. PowerShell's
  `Set-Content` and `Out-File` break both.

## Git

- Pull `main` before starting: work is pushed from more than one machine.
- Short commit messages: a subject, a few lines of body at most.
- Commit as you go. Push when the maintainer says so, usually once at the end
  of a session: every push builds all targets, and a newer push cancels the
  run before it. Then check that run.
- Releases: `docs/port/building.md`, "Releases".
