#!/usr/bin/env bash
# Copy each release file under a name without its version, beside it:
# FlowtoysUpdater-osx-1.4.0.pkg also becomes FlowtoysUpdater-osx.pkg. With the
# same names in every release, GitHub's /releases/latest/download/<name> links
# always give the newest version.
#
#   scripts/unversioned-copies.sh <version> <directory>
#
# Run it only on finished files: notarizing changes the macOS ones. Used by
# release.yml's publish job and by scripts/release-mac.sh.

set -euo pipefail

[ $# -eq 2 ] || {
  echo "usage: ${0##*/} <version> <directory>" >&2
  exit 2
}
version="$1"
dir="$2"

found=false
for path in "$dir"/FlowtoysUpdater-*-"$version".*; do
  [ -f "$path" ] || continue
  found=true
  name="${path##*/}"
  # Only the extension follows the version.
  cp -f "$path" "$dir/${name%%-"$version".*}.${name##*-"$version".}"
done
[ "$found" = "true" ] || {
  echo "error: no FlowtoysUpdater-*-$version.* files in $dir" >&2
  exit 1
}
