#!/usr/bin/env bash
# The version a CI build carries in its files' names (.github/workflows/build.yml):
# the project's version (CMakeLists.txt, project(... VERSION x.y.z ...)), and
# on a build that is not a release tag also its commit, so two builds between
# releases never share a name:
#
#   tag v0.0.2        -> 0.0.2
#   any other build   -> 0.0.2-1a2b3c4
#
# On a tag it also checks the tag is v<version>, so a release can't be cut
# from a commit whose version says otherwise. Writes name=... to
# $GITHUB_OUTPUT when set; prints it either way.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
version=$(sed -n 's/^project(Engstrom VERSION \([0-9]*\.[0-9]*\.[0-9]*\) .*/\1/p' "$here/CMakeLists.txt")
[[ -n $version ]] || { echo "no version in CMakeLists.txt's project()" >&2; exit 1; }
if [[ ${GITHUB_REF_TYPE:-} == tag ]]; then
    [[ $GITHUB_REF_NAME == "v$version" ]] ||
        { echo "tag $GITHUB_REF_NAME, but CMakeLists.txt says version $version (tag v$version)" >&2; exit 1; }
    name=$version
else
    sha=${GITHUB_SHA:-$(git -C "$here" rev-parse HEAD)}
    name=$version-${sha:0:7}
fi
echo "$name"
[[ -n ${GITHUB_OUTPUT:-} ]] && echo "name=$name" >> "$GITHUB_OUTPUT"
exit 0
