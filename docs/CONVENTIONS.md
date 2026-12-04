# Conventions

Engstrom is meant to be read. Every name, comment and document should help the
next person (or agent) find their way around the game without redoing our work.
When in doubt, prefer clarity over brevity and evidence over guesses.

## 1. Ground rules

1. **Bring your own game.** The repository never contains game data, the
   original executables, or decompiler output. The port loads assets from
   a copy of Juiced the user owns.
2. **Rewritten code only.** Code under `src/` is written by us from our
   understanding of the game's behaviour. Keep the original *behaviour*, not
   the original code's shape: the port has its own structure and never
   mirrors the original's functions one to one.
3. **Record it once.** Facts about file formats and behaviour live in
   `docs/formats/`; the code points to them instead of repeating them.

## 2. Repository layout

| Path | Contents |
|---|---|
| `docs/` | Conventions, roadmap, file formats, port design |
| `src/` | The port: core, asset readers, scene, game, gfx and platform backends, apps |
| `tools/*.py` | Our format readers and helper scripts |
| `config/` | Game tables the port needs, as plain text |
| `tests/` | Unit tests and recorded races |

## 3. Referring to the original game

Comments and documents describe what the game *does*, never how its code is
organised:

- Say "the game" and describe the behaviour: what is computed, from which
  data, in which order, with which numbers. Do not name the original's
  functions, classes or variables, and never cite addresses or offsets in
  its executable or memory.
- Name things the data itself names: file names, keys and sections of the
  game's text files, UI window and element names, effect and marker names.
  They are part of the file formats.
- Code points to the document and section that describes the behaviour it
  implements, e.g. `// docs/formats/cameras.md, "Chase camera".` If the
  behaviour is not written up yet, write it up first.
- The port's own names (`game::RaceSession`, `scene::SkidMarks`) are ours to
  use anywhere.

## 4. Code style for `src/`

- C++17, portable: no OS, SDL or GPU headers outside `src/platform/*` and
  `src/gfx/*` backends (see [port/architecture.md](port/architecture.md)).
- Formatting follows `.clang-format` (4 spaces, 120 columns).
- Names: namespaces lower case by layer (`core`, `assets`, `scene`, `gfx`,
  `platform`); types `PascalCase`; functions and variables `camelCase`;
  private members end in `_`; constants `kPascalCase`.
- Files are parsed field by field with `core::ByteReader`, never by casting
  bytes to structs.
- Errors in game files throw `core::ParseError` with the file name and
  offset; code that can carry on (a missing texture) logs a warning instead.
- Log levels (`core/log.h`): `logError` / `logWarning` for problems,
  `logInfo` for what happened, `logDiagnostic` for timings and statistics
  (off unless turned on; none in a release). Work done only to make a
  diagnostic sits behind `core::diagnosticsOn()`.
- No file I/O once a frame, on any target (files are slow on a console's
  card): cache what is read, read ahead on a job, let the log batch.
- A file that implements part of the game's behaviour starts with a comment
  saying what it covers and which document describes it (section 3).
  Readers name the format document they implement.
- Comments explain *why* and point to `docs/` for formats.

## 5. Writing docs

- One topic per file, plain Markdown, tables for layouts.
- Layouts list offset, type, name and meaning; say how a fact was confirmed
  (the game's behaviour, an oracle tool, file statistics). No addresses in
  the original executable.
- Mark open questions with **Open:** so they are easy to search for.
