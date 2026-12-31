# Third-party licences

The licences of the code Engstrom is built with, for the downloads that carry
them. Engstrom's own is [../LICENSE](../LICENSE) (GPL 3.0 or later).

- This folder: libraries every target uses. FFmpeg (movies and music) is under
  the LGPL 2.1 or later, built by `tools/build_ffmpeg.sh` without its GPL
  parts. Mbed TLS is used under Apache 2.0. The root certificates
  (`data/certs/`) are Mozilla's, under the MPL 2.0. The font's licence is
  beside it (`data/fonts/`).
- `vita/`: what the PS Vita build links besides, from VitaSDK. The LGPL 3.0
  (vitaGL, vitaShaRK) adds to the GPL 3.0, whose text is there too.

Where the libraries come from, and their versions: `cmake/Dependencies.cmake`,
`tools/build_ffmpeg.sh` and, for the Vita, VitaSDK's packages
(docs/port/vita.md). When one is added or changes its licence, update this folder.
