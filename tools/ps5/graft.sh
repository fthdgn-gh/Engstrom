#!/usr/bin/env bash
# Build (and optionally push) the Engstrom PS5 loader helper that grafts the
# player's /data/engstrom into the installed game's sandbox so the packaged
# title can read its own files (docs/port/ps5.md, "Reading the game files").
# On Linux or WSL, with ps5-payload-dev/sdk installed:
#
#   PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk tools/ps5/graft.sh
#       -> tools/ps5/graft/engstrom-graft.elf
#
#   PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk tools/ps5/graft.sh 192.168.1.15
#       builds and pushes it to the console's ELF loader (port 9021).
#
# The title id is read from cmake/ps5/sce_sys/param.json so it always matches
# the package. SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail

here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd) # the repository
graft=$here/tools/ps5/graft
host=${1:-}

[[ -n ${PS5_PAYLOAD_SDK:-} ]] || {
    echo "PS5_PAYLOAD_SDK is not set. Install ps5-payload-dev/sdk and point" >&2
    echo "PS5_PAYLOAD_SDK at it (see its README)." >&2
    exit 1
}

title_id=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["titleId"])' \
    "$here/cmake/ps5/sce_sys/param.json")
echo "title id: $title_id"

make -C "$graft" clean
make -C "$graft" TITLE_ID="$title_id"
echo "built: $graft/engstrom-graft.elf"

if [[ -n $host ]]; then
    echo "pushing to $host:9021"
    make -C "$graft" test TITLE_ID="$title_id" PS5_HOST="$host"
fi
