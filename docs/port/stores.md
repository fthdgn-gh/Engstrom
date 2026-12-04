# Homebrew stores

Where the console builds are listed, and what each listing needs. Every
listing points at the release's own files (building.md, "Releases"), so a
store download is the attested artifact itself. No store gets game data:
each says the player needs their own copy of Juiced.

| Console | Store | How it is sent | Updates |
|---|---|---|---|
| Switch 2 | Brewstore (its catalog is also Sphaira's Appstore) | a pull request to HerXayah/brewstore-repo adding `packages/engstrom/manifest.json` | by itself: the catalog follows the newest release |
| PS Vita | VitaDB | an issue in Rinnegatamante/VitaDB-contributions, template "New content or new version" | a new issue per release, `[NEW/UPDATE]` |
| PS5 | ProsperoStore | a pull request to darkxex/ps5-homebrew-catalog filling `apps/PPSA98371.json` (reserved) | its bot opens a pull request per release; `contentVersion` must rise |

Sent with 0.1.0 (2026-12-04):

- **ProsperoStore**: darkxex/ps5-homebrew-catalog#1636, merged by the
  catalog's bot within minutes (a release from the reservation's owner).
  `python3 -m catalog check` and `verify PPSA98371` passed first.
- **Brewstore**: HerXayah/brewstore-repo#26, merged the same day. Its
  `build_catalog.py --only engstrom` resolved v0.1.0 and its sha256.
- **VitaDB**: Rinnegatamante/VitaDB-contributions#409 (`[NEW] Engstrom`),
  awaiting review; no screenshots yet (the template's are optional; console shots can be
  added to the issue).

## Switch 2: Brewstore

`packages/engstrom/manifest.json` (checked with the repository's
`python3 scripts/build_catalog.py --validate-only` before sending):

```json
{
  "packages": [
    {
      "name": "engstrom",
      "title": "Engstrom",
      "author": "Fatih Doğan",
      "description": "An open-source engine for Juiced (2005): street racing, crews, bets and pink slips. Needs your own copy of the PC game's files in sdmc:/switch/engstrom/.",
      "icon": "https://raw.githubusercontent.com/fthdgn-gh/Engstrom/v<version>/cmake/switch2/icon.jpg",
      "url": "https://github.com/fthdgn-gh/Engstrom",
      "release": "latest",
      "assetTemplate": "engstrom-{version}-switch2.zip",
      "stripPrefix": "switch/engstrom/",
      "extractOnly": ["engstrom.nro", "LICENSE", "README.md", "licenses/"],
      "target": "sdmc:/switch/engstrom",
      "marker": "sdmc:/switch/engstrom/engstrom.nro"
    }
  ]
}
```

- `target` is fixed because Engstrom keeps its files and looks for the
  game's in `sdmc:/switch/engstrom/` (switch2.md). Brewstore keeps a list
  of the files it installed and, on an update or an uninstall, removes only
  those (and not one the player changed): the game's files, settings and
  saves in the folder stay (read in its source, 2026-12-04).
- `icon`: pinned to the release's tag, the first one the listing is sent
  with.

## PS Vita: VitaDB

An issue with the template's fields (the release links are the tag's):

- **Name:** Engstrom
- **Version:** `<version>`
- **Author:** Fatih Doğan
- **AI status:** AI assisted (the commits are co-authored with Claude).
- **Short Description:** An open-source engine for the street racer Juiced (2005).
- **Description:** Engstrom is an open-source reimplementation of the
  engine of Juiced (THQ, 2005), the street racing game of crews, bets and
  pink slips (sent: the issue's own, longer text; this is the short form).
  It plays the game's races with its own files: the handling model,
  opponents, sound, music and movies, the arcade races and the career. It
  contains no game data: the PC game's files are needed.
- **Download Link:** `https://github.com/fthdgn-gh/Engstrom/releases/download/v<version>/engstrom-<version>-vita.vpk`
- **Release Link:** `https://github.com/fthdgn-gh/Engstrom/releases/tag/v<version>`
- **Sourcecode Link:** https://github.com/fthdgn-gh/Engstrom
- **Data Files Link:** none (the game's own files: not ours to give).
- **Requirements:** libshacccg.suprx; Game Data Files: PC (Juiced, in `ux0:data/Engstrom/`).
- **Screenshots:** from the console, attached to the issue.

NeoVitaDB (a community catalog read by a fork of VitaDB Downloader) takes
a pull request with an entry and a 128 x 128 PNG icon; its entry would
name the asset `*.vpk`.

## PS5: ProsperoStore

A pull request (from the account holding the reservation, which owns the
repository) filling `apps/PPSA98371.json`: `titleid` PPSA98371, `name`
Engstrom, `kind` game, `category`, `description`, `license`
GPL-3.0 (the identifier GitHub shows for the repository), `author` Fatih Doğan, `version` (the tag's),
`source_repo`, `artifact_url` (the release's `PPSA98371.zip`), its
`sha256` (from `SHA256SUMS`), `icon_url` (square, 512 x 512, pinned to the
tag). The store's own submit page can make the pull request. A listed
release file is never replaced: a changed checksum withdraws the listing.
