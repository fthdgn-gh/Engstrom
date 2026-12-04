#!/usr/bin/env bash
# Deletes the repository's GitHub Actions caches whose key starts with
# PREFIX (.github/workflows/build.yml and desktop.yml):
#
#   tools/ci_cache_prune.sh ccache-linux-x64-
#
# A job's compiled objects (ccache) are saved under a new key every run
# (PREFIX plus the run), so the older copies pile up against the
# repository's 10 GiB and push out caches that are slow to rebuild (the
# PS5's dependencies). Run once the job's copy has been restored, it leaves
# only the one the job saves at its end. Needs GITHUB_TOKEN with
# actions: write and GITHUB_REPOSITORY; curl only, as in the consoles'
# containers. A failure only warns: the build stands either way.
set -uo pipefail
prefix=${1:?usage: ci_cache_prune.sh KEY-PREFIX}
api=${GITHUB_API_URL:-https://api.github.com}/repos/${GITHUB_REPOSITORY:?}/actions/caches
auth=(-H "Authorization: Bearer ${GITHUB_TOKEN:?}" -H "Accept: application/vnd.github+json")

list=$(curl -fsS "${auth[@]}" "$api?key=$prefix&per_page=100") ||
    { echo "::warning::caches not listed; nothing pruned"; exit 0; }
ids=$(printf '%s' "$list" | grep -o '"id": *[0-9]*' | grep -o '[0-9]*$' || true)
count=0
for id in $ids; do
    if curl -fsS -X DELETE "${auth[@]}" "$api/$id" > /dev/null; then
        count=$((count + 1))
    else
        echo "::warning::cache $id not deleted"
    fi
done
echo "pruned $count cache(s) starting $prefix"
